// Abre o nws-espelho, confirma que se anuncia na rede como ecrã AirPlay e que acaba quando a entrada fecha.
import { spawn } from 'node:child_process';
import { createSocket } from 'node:dgram';
import { connect } from 'node:net';

const child = spawn(process.argv[2], ['NWS ensaio', '02005E005301'], { stdio: ['pipe', 'pipe', 'inherit'] });
const limit = setTimeout(() => stop('sem resposta a tempo'), 30_000);
function stop(why) {
  console.error(`FALHOU  ${why}`);
  child.kill();
  process.exit(1);
}
let data = Buffer.alloc(0);
const block = () =>
  new Promise((done) => {
    const look = () => {
      if (data.length < 5 || data.length < 5 + data.readUInt32LE(1)) return;
      child.stdout.off('data', more);
      const size = data.readUInt32LE(1);
      const b = { kind: String.fromCharCode(data[0]), body: data.subarray(5, 5 + size) };
      data = data.subarray(5 + size);
      done(b);
    };
    const more = (d) => {
      data = Buffer.concat([data, d]);
      look();
    };
    child.stdout.on('data', more);
    look();
  });
const first = await block();
if (first.kind !== 'P') stop(`${first.kind} ${first.body}`);
const port = Number(first.body);
console.log(`OK  pronto na porta ${port}`);

const info = await new Promise((done) => {
  const s = connect(port, '127.0.0.1', () =>
    s.write('GET /info RTSP/1.0\r\nCSeq: 1\r\nContent-Length: 0\r\n\r\n'),
  );
  s.once('data', (d) => {
    done(d.toString('latin1'));
    s.destroy();
  });
  s.once('error', (e) => stop(e.message));
});
if (!/^RTSP\/1\.0 200/.test(info) || !info.includes('bplist')) stop(info.slice(0, 80));
console.log('OK  responde como recetor de ecrã');

const found = await new Promise((done) => {
  const s = createSocket({ type: 'udp4', reuseAddr: true });
  const name = ['_airplay', '_tcp', 'local'].map((p) =>
    Buffer.concat([Buffer.from([p.length]), Buffer.from(p)]),
  );
  const ask = Buffer.concat([
    Buffer.from([0, 0, 0, 0, 0, 1, 0, 0, 0, 0, 0, 0]),
    ...name,
    Buffer.from([0, 0, 12, 0, 1]),
  ]);
  s.on('message', (m) => m.includes('NWS ensaio') && (s.close(), done(true)));
  s.bind(0, () => s.send(ask, 5353, '224.0.0.251'));
  setTimeout(() => done(false), 5000);
});
// A máquina do GitHub pode não ter difusão na rede: aqui só se regista.
console.log(found ? 'OK  anunciado na rede' : 'AVISO  sem resposta ao anúncio na rede desta máquina');

child.stdin.end();
const code = await new Promise((done) => child.once('exit', done));
if (code !== 0) stop(`acabou com ${code}`);
console.log('OK  acaba sozinho quando a aplicação fecha');
clearTimeout(limit);
process.exit(0);
