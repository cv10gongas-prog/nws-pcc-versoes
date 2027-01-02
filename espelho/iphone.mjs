// Um iPhone de ensaio: percorre a ligação de «Duplicar ecrã» até ao fim e confirma que o recetor aguenta.
// A imagem vai cifrada como a do telemóvel verdadeiro e tem de sair do outro lado byte a byte igual.
import { spawn } from 'node:child_process';
import { createCipheriv, createHash } from 'node:crypto';
import { createSocket } from 'node:dgram';
import { readFileSync } from 'node:fs';
import { connect } from 'node:net';

const wait = (ms) => new Promise((r) => setTimeout(r, ms));
let over = null;
const child = spawn(process.argv[2], ['NWS ensaio', '02005E005301'], { stdio: ['pipe', 'pipe', 'inherit'] });
child.on('exit', (code) => (over = code));
const limit = setTimeout(() => stop('sem resposta a tempo'), 30_000);
function stop(why) {
  console.error(
    `FALHOU  ${why}${over === null ? '' : ` (o recetor acabou com 0x${(over >>> 0).toString(16)})`}`,
  );
  child.kill();
  process.exit(1);
}
const alive = (step) => (over === null ? console.log(`OK  ${step}`) : stop(step));

const blocks = [];
let data = Buffer.alloc(0);
child.stdout.on('data', (d) => {
  data = Buffer.concat([data, d]);
  while (data.length >= 5 && data.length >= 5 + data.readUInt32LE(1)) {
    const end = 5 + data.readUInt32LE(1);
    blocks.push([String.fromCharCode(data[0]), data.subarray(5, end)]);
    data = data.subarray(end);
  }
});
const has = async (kind) => {
  for (let i = 0; i < 100 && !blocks.some((b) => b[0] === kind); i++) await wait(100);
  return blocks.find((b) => b[0] === kind)?.[1] ?? stop(`não chegou «${kind}»`);
};

/** Só os tipos que o telemóvel manda: textos, números, sim ou não, dados, listas e dicionários. */
function bplist(root) {
  const out = [];
  const size = (tag, n) => (n < 15 ? Buffer.from([tag | n]) : Buffer.from([tag | 15, 0x11, n >> 8, n & 255]));
  const add = (v) => {
    const at = out.push(null) - 1;
    if (typeof v === 'boolean') out[at] = Buffer.from([v ? 9 : 8]);
    else if (typeof v === 'string') out[at] = Buffer.concat([size(0x50, v.length), Buffer.from(v, 'ascii')]);
    else if (Buffer.isBuffer(v)) out[at] = Buffer.concat([size(0x40, v.length), v]);
    else if (Array.isArray(v)) out[at] = Buffer.concat([size(0xa0, v.length), Buffer.from(v.map(add))]);
    else if (typeof v === 'object') {
      const keys = Object.keys(v).map(add);
      const values = Object.values(v).map(add);
      out[at] = Buffer.concat([size(0xd0, keys.length), Buffer.from([...keys, ...values])]);
    } else {
      const b = Buffer.alloc(9);
      b[0] = 0x13;
      b.writeBigUInt64BE(BigInt(v), 1);
      out[at] = b;
    }
    return at;
  };
  add(root);
  let pos = 8;
  const table = Buffer.concat(
    out.map((b) => {
      const o = Buffer.alloc(2);
      o.writeUInt16BE(pos);
      pos += b.length;
      return o;
    }),
  );
  const tail = Buffer.alloc(32);
  tail[6] = 2;
  tail[7] = 1;
  tail.writeBigUInt64BE(BigInt(out.length), 8);
  tail.writeBigUInt64BE(BigInt(pos), 24);
  return Buffer.concat([Buffer.from('bplist00'), ...out, table, tail]);
}

/** O número guardado com este nome numa resposta. */
function numberIn(b, name) {
  const tail = b.subarray(b.length - 32);
  const [wide, ref] = [tail[6], tail[7]];
  const table = Number(tail.readBigUInt64BE(24));
  const at = (i) => b.readUIntBE(table + i * wide, wide);
  for (let i = 0; i < Number(tail.readBigUInt64BE(8)); i++) {
    const o = at(i);
    const n = b[o] & 15;
    if (b[o] >> 4 !== 0xd) continue;
    for (let k = 0; k < n; k++) {
      const key = at(b.readUIntBE(o + 1 + k * ref, ref));
      const long = (b[key] & 15) === 15;
      const from = key + (long ? 3 : 1);
      if (b.toString('latin1', from, from + (long ? b[key + 2] : b[key] & 15)) !== name) continue;
      const value = at(b.readUIntBE(o + 1 + (n + k) * ref, ref));
      const size = 1 << (b[value] & 15);
      return size > 6 ? Number(b.readBigUInt64BE(value + 1)) : b.readUIntBE(value + 1, size);
    }
  }
  return stop(`a resposta não traz ${name}`);
}

const port = Number(await has('P'));
const line = connect(port, '127.0.0.1');
line.on('error', () => {});
let seq = 0;
const ask = (method, url, body = Buffer.alloc(0), type = 'application/x-apple-binary-plist') =>
  new Promise((done) => {
    let got = Buffer.alloc(0);
    const more = (d) => {
      got = Buffer.concat([got, d]);
      const end = got.indexOf('\r\n\r\n');
      if (end < 0) return;
      const size = Number(/content-length: *(\d+)/i.exec(got.subarray(0, end).toString())?.[1] ?? 0);
      if (got.length < end + 4 + size) return;
      line.off('data', more);
      clearTimeout(late);
      done({ status: Number(got.toString('latin1', 9, 12)), body: got.subarray(end + 4) });
    };
    const late = setTimeout(() => stop(`${method} ${url} sem resposta`), 6000);
    line.on('data', more);
    const length = body.length ? `Content-Type: ${type}\r\nContent-Length: ${body.length}\r\n` : '';
    line.write(
      `${method} ${url} RTSP/1.0\r\nCSeq: ${++seq}\r\nUser-Agent: AirPlay/870.14.1\r\n${length}\r\n`,
    );
    if (body.length) line.write(body);
  });
const good = async (step, ...args) => {
  const r = await ask(...args);
  if (r.status !== 200) stop(`${step}: resposta ${r.status}`);
  alive(step);
  return r.body;
};

// O relógio do telemóvel: o recetor pergunta-lhe as horas e é por elas que acerta a imagem.
const clock = createSocket('udp4');
let asked = 0;
clock.on('message', (m, from) => {
  asked++;
  const r = Buffer.alloc(32);
  r.set([0x80, 0xd3, 0, 7]);
  m.copy(r, 8, 24, 32);
  const now = BigInt(Math.round(performance.now() * 1000)) * 4294n + (2208988800n << 32n);
  r.writeBigUInt64BE(now, 16);
  r.writeBigUInt64BE(now + 4294n, 24);
  clock.send(r, from.port, from.address);
});
await new Promise((r) => clock.bind(0, '127.0.0.1', r));

const url = 'rtsp://127.0.0.1/1';
const fair = (n) => {
  const b = Buffer.alloc(n);
  b.write('FPLY');
  b.set([3, 1, n === 16 ? 1 : 3], 4);
  return b;
};
await good('troca de chaves, 1.ª parte', 'POST', '/fp-setup', fair(16), 'application/octet-stream');
await good('troca de chaves, 2.ª parte', 'POST', '/fp-setup', fair(164), 'application/octet-stream');
await good(
  'pedido de ligação',
  'SETUP',
  url,
  bplist({
    deviceID: '02:00:5E:00:53:02',
    model: 'iPhone0,0',
    name: 'iPhone de ensaio',
    ekey: Buffer.alloc(72, 7),
    eiv: Buffer.alloc(16, 9),
    timingProtocol: 'NTP',
    timingPort: clock.address().port,
    isScreenMirroringSession: true,
  }),
);
if (!(await has('L')).includes('iPhone de ensaio')) stop('o nome do telemóvel não chegou');
for (let i = 0; i < 80 && asked < 2 && over === null; i++) await wait(100);
if (!asked) stop('o recetor não perguntou as horas');
await wait(500);
alive('acerto do relógio');
const stream = 1234567;
const channel = numberIn(
  await good(
    'canal da imagem',
    'SETUP',
    url,
    bplist({ streams: [{ type: 110, streamConnectionID: stream }] }),
  ),
  'dataPort',
);
const sound = numberIn(
  await good(
    'canal do som',
    'SETUP',
    url,
    bplist({
      streams: [
        {
          type: 96,
          ct: 8,
          sr: 44100,
          spf: 480,
          audioFormat: 16777216,
          controlPort: clock.address().port,
          isMedia: true,
          usingScreen: true,
        },
      ],
    }),
  ),
  'dataPort',
);
await good('começo da transmissão', 'RECORD', url);
await good('volume', 'SET_PARAMETER', url, Buffer.from('volume: -20.000000\r\n'), 'text/parameters');
await good('sinal de vida', 'POST', '/feedback');

// O que o «playfair» tira da troca de chaves e do «ekey» acima, que são sempre os mesmos.
const KEY = Buffer.from('b68a38bc54485ff064a759b023233e44', 'hex');
const mix = (what) => createHash('sha512').update(`${what}${stream}`).update(KEY).digest().subarray(0, 16);
const cipher = createCipheriv('aes-128-ctr', mix('AirPlayStreamKey'), mix('AirPlayStreamIV'));
const sps = Buffer.from('6742c01ed9005005bb0110000003001000000303c0f162e480', 'hex');
const pps = Buffer.from('68cb83cb20', 'hex');
const short = (n) => Buffer.from([n >> 8, n & 255]);
const long = (n) => Buffer.from([n >>> 24, (n >> 16) & 255, (n >> 8) & 255, n & 255]);
const video = connect(channel, '127.0.0.1');
video.on('error', () => {});
const packet = (kind, time, body) => {
  const head = Buffer.alloc(128);
  head.writeUInt32LE(body.length);
  head[4] = kind;
  head[6] = kind ? 0x16 : 0;
  head.writeBigUInt64LE((2208988800n + 50n + time) << 32n, 8);
  for (const at of [16, 40, 56]) head.writeFloatLE(1170, at);
  for (const at of [20, 44, 60]) head.writeFloatLE(2532, at);
  video.write(Buffer.concat([head, body]));
};
const config = [Buffer.from([1, 0x42, 0xc0, 0x1e, 0xff, 0xe1]), short(sps.length), sps];
packet(1, 1n, Buffer.concat([...config, Buffer.from([1]), short(pps.length), pps]));
// Tamanhos que não acertam nos blocos de 16 da cifra: o resto de um quadro passa para o seguinte.
const pictures = [5001, 37, 16, 2050].map((n, i) =>
  Buffer.concat([Buffer.from([i ? 0x41 : 0x65]), Buffer.alloc(n - 1, 0x80 + i)]),
);
pictures.forEach((p, i) => packet(0, BigInt(i + 1), cipher.update(Buffer.concat([long(p.length), p]))));
const frames = () => blocks.filter((b) => b[0] === 'V').map((b) => b[1]);
for (let i = 0; i < 50 && frames().length < pictures.length && over === null; i++) await wait(100);
const mark = Buffer.from([0, 0, 0, 1]);
const expected = pictures.map((p, i) => Buffer.concat(i ? [mark, p] : [mark, sps, mark, pps, mark, p]));
if (!Buffer.concat(frames()).equals(Buffer.concat(expected)))
  stop(`a imagem não chegou inteira: ${frames().length} de ${pictures.length} quadros`);
alive('a imagem cifrada chega inteira');
// O som vai cifrado de outra maneira: cada pacote por si, e o resto que não enche 16 bytes segue às claras.
const packets = [];
for (let b = readFileSync(new URL('som.bin', import.meta.url)), at = 0; at < b.length;) {
  const size = b.readUInt16LE(at);
  packets.push(b.subarray(at + 2, at + 2 + size));
  at += 2 + size;
}
for (const [i, p] of packets.entries()) {
  const head = Buffer.alloc(12);
  head.set([0x80, 0x60]);
  head.writeUInt16BE(100 + i, 2);
  head.writeUInt32BE(5000 + i * 480, 4);
  const whole = p.length - (p.length % 16);
  const c = createCipheriv('aes-128-cbc', KEY, Buffer.alloc(16, 9)).setAutoPadding(false);
  clock.send(Buffer.concat([head, c.update(p.subarray(0, whole)), p.subarray(whole)]), sound, '127.0.0.1');
  await wait(8);
}
const heard = () => Buffer.concat(blocks.filter((b) => b[0] === 'S').map((b) => b[1]));
for (let i = 0; i < 30 && heard().length < packets.length * 480 * 4 && over === null; i++) await wait(100);
const pcm = heard();
let [ups, peak, was] = [0, 0, 0];
const from = 20 * 480 * 4;
for (let at = from; at + 4 <= pcm.length; at += 4) {
  const v = pcm.readInt16LE(at);
  if (was < 0 && v >= 0) ups++;
  was = v;
  peak = Math.max(peak, Math.abs(pcm.readInt16LE(at + 2)));
}
const tone = (ups * 44100) / ((pcm.length - from) / 4);
// O volume pedido acima, -20 dB, é um décimo: 16000 passa a 1600.
if (pcm.length < (packets.length - 5) * 480 * 4 || Math.abs(tone - 1000) > 15 || Math.abs(peak - 1600) > 200)
  stop(`o som não chegou inteiro: ${pcm.length} bytes, ${tone.toFixed()} Hz, pico ${peak}`);
alive('o som cifrado chega inteiro e com o volume do iPhone');
await wait(3500);
alive('ligação estável durante uns segundos');
child.stdin.end();
for (let i = 0; i < 50 && over === null; i++) await wait(100);
if (over !== 0) stop('não acabou bem');
console.log('OK  acaba sozinho quando a aplicação fecha');
clearTimeout(limit);
process.exit(0);
