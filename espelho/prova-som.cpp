// Prova do som: cria um tom de 1000 Hz nos três formatos do AirPlay, descodifica-o e confirma que é o mesmo tom.
// Deixa os pacotes do formato que o iPhone usa ao duplicar o ecrã num ficheiro, para o iPhone de ensaio os mandar.
// O codificador (fdk-aac) só serve para esta prova: não vai no programa.
#include "som.h"

#include <cstdio>
#include <fdk-aac/aacenc_lib.h>

using Bytes = std::vector<unsigned char>;
static int16_t tone(long n) { return (int16_t)std::lrint(16000 * std::sin(2 * 3.14159265358979 * 1000 * n / 44100)); }

static std::vector<Bytes> aac(int type, int length, Bytes &head) {
    std::vector<Bytes> all;
    HANDLE_AACENCODER e = nullptr;
    if (aacEncOpen(&e, 0, 2)) return all;
    bool bad = aacEncoder_SetParam(e, AACENC_AOT, type) || aacEncoder_SetParam(e, AACENC_SAMPLERATE, 44100) ||
               aacEncoder_SetParam(e, AACENC_CHANNELMODE, MODE_2) || aacEncoder_SetParam(e, AACENC_BITRATE, 128000) ||
               aacEncoder_SetParam(e, AACENC_TRANSMUX, TT_MP4_RAW) ||
               aacEncoder_SetParam(e, AACENC_GRANULE_LENGTH, length) ||
               (type == 39 && aacEncoder_SetParam(e, AACENC_SBR_MODE, 0)) ||
               aacEncEncode(e, nullptr, nullptr, nullptr, nullptr);
    AACENC_InfoStruct info{};
    if (bad || aacEncInfo(e, &info)) return all;
    head.assign(info.confBuf, info.confBuf + info.confSize);
    long n = 0;
    for (int k = 0; k < 150; k++) {
        std::vector<int16_t> pcm(length * 2);
        for (int i = 0; i < length; i++, n++) pcm[2 * i] = pcm[2 * i + 1] = tone(n);
        Bytes out(4096);
        void *in = pcm.data(), *to = out.data();
        int in_id = IN_AUDIO_DATA, in_size = (int)pcm.size() * 2, in_el = 2;
        int out_id = OUT_BITSTREAM_DATA, out_size = (int)out.size(), out_el = 1;
        AACENC_BufDesc from{1, &in, &in_id, &in_size, &in_el}, dest{1, &to, &out_id, &out_size, &out_el};
        AACENC_InArgs args{(int)pcm.size(), 0};
        AACENC_OutArgs got{};
        if (aacEncEncode(e, &from, &dest, &args, &got)) break;
        out.resize(got.numOutBytes);
        if (!out.empty()) all.push_back(out);
    }
    aacEncClose(&e);
    return all;
}
// Sem compressão, que o formato permite: 23 bits de cabeçalho, as amostras e a marca do fim.
static std::vector<Bytes> alac() {
    std::vector<Bytes> all;
    long n = 0;
    for (int k = 0; k < 150; k++) {
        Bytes out;
        int used = 0;
        auto put = [&](unsigned v, int bits) {
            while (bits--) {
                if (used++ % 8 == 0) out.push_back(0);
                out.back() |= ((v >> bits) & 1) << (7 - (used - 1) % 8);
            }
        };
        put(1, 3), put(0, 19), put(1, 1);
        for (int i = 0; i < 352; i++, n++) put((uint16_t)tone(n), 16), put((uint16_t)tone(n), 16);
        put(7, 3);
        all.push_back(out);
    }
    return all;
}
static bool same_tone(const char *name, unsigned char ct, const std::vector<Bytes> &all, int length) {
    Sound s;
    std::vector<int16_t> pcm;
    for (auto &p : all) {
        auto d = s.decode(ct, p.data(), (int)p.size(), 0.5f);
        pcm.insert(pcm.end(), d.begin(), d.end());
    }
    long from = 20 * length, to = (long)pcm.size() / 2, ups = 0;
    int peak = 0;
    for (long i = from + 1; i < to; i++) {
        ups += pcm[2 * i - 2] < 0 && pcm[2 * i] >= 0;
        peak = std::max(peak, std::abs((int)pcm[2 * i + 1]));
    }
    double hz = to > from ? ups * 44100.0 / (to - from) : 0;
    bool ok = all.size() > 100 && to >= 140L * length && std::abs(hz - 1000) < 15 && std::abs(peak - 8000) < 800;
    // Lixo no meio não pode estragar o resto.
    Bytes junk(300, 0xa7);
    s.decode(ct, junk.data(), (int)junk.size(), 1);
    printf("%s  som %s: %zu pacotes, %ld amostras, %.0f Hz, pico %d\n", ok ? "OK" : "FALHOU", name, all.size(), to, hz, peak);
    return ok;
}

int main(int argc, char **argv) {
    Bytes eld_head, lc_head;
    auto eld = aac(39, 480, eld_head), lc = aac(2, 1024, lc_head);
    bool ok = eld_head == Bytes{0xf8, 0xe8, 0x50, 0x00} && lc_head.size() >= 2 && lc_head[0] == 0x12 && lc_head[1] == 0x10;
    printf("%s  cabeçalhos do som iguais aos do iPhone\n", ok ? "OK" : "FALHOU");
    ok &= same_tone("AAC-ELD", 8, eld, 480);
    ok &= same_tone("AAC-LC", 4, lc, 1024);
    ok &= same_tone("ALAC", 2, alac(), 352);
    FILE *f = argc > 1 ? fopen(argv[1], "wb") : nullptr;
    if (!f) return 1;
    for (auto &p : eld) {
        unsigned char n[2] = {(unsigned char)p.size(), (unsigned char)(p.size() >> 8)};
        fwrite(n, 1, 2, f);
        fwrite(p.data(), 1, p.size(), f);
    }
    fclose(f);
    return ok ? 0 : 1;
}
