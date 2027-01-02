// nws-espelho: recebe o ecrã do iPhone («Duplicar ecrã») e entrega a imagem a quem o abriu, sem a mostrar.
// Copyright (C) 2027 Nova Web Studio
// Usa a biblioteca do UxPlay (https://github.com/FDH2/UxPlay), GPL-3.0. Por isso este programa também é
// distribuído com a licença GPL-3.0 ou posterior; o código está junto da versão publicada.
//
// Uso: nws-espelho <nome> <endereço de 6 bytes em hexadecimal>
// Saída: blocos [tipo: 1 byte][tamanho: 4 bytes, little-endian][conteúdo]
//   P pronto, com a porta em texto       L ligado, com o nome do telemóvel
//   V um quadro H.264 em formato Annex B E falha, com a razão em texto
//   S som: 16 bits little-endian, dois canais, 44 100 Hz
// Acaba quando a entrada fecha (quem o abriu saiu) ou quando o telemóvel deixa de duplicar o ecrã.
#include <winsock2.h>
#include <windows.h>

#include <atomic>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fcntl.h>
#include <io.h>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

extern "C" {
#include "dnssd.h"
#include "logger.h"
#include "raop.h"
#include "raop_ntp.h"
#include "stream.h"
}
#include "som.h"

static std::mutex out;
static std::atomic<int> open_links{0};
static std::atomic<bool> showing{false};
static std::atomic<bool> over{false};
static std::atomic<ULONGLONG> heard{0};
static HANDLE wake;
static Sound sound;
static std::atomic<float> gain{1.0f};

static void finish() {
    over = true;
    SetEvent(wake);
}
static void tell(char kind, const void *data, size_t size) {
    std::lock_guard<std::mutex> hold(out);
    unsigned char head[5] = {(unsigned char)kind, (unsigned char)size, (unsigned char)(size >> 8),
                             (unsigned char)(size >> 16), (unsigned char)(size >> 24)};
    if (fwrite(head, 1, 5, stdout) != 5 || fwrite(data, 1, size, stdout) != size || fflush(stdout)) finish();
}
static void tell(char kind, const std::string &s) { tell(kind, s.data(), s.size()); }

extern "C" {
// Chega sempre na mesma linha de execução, tal como o aviso para esvaziar.
static void audio_process(void *, raop_ntp_t *, audio_decode_struct *a) {
    auto pcm = sound.decode(a->ct, a->data, a->data_len, gain);
    if (!pcm.empty()) tell('S', pcm.data(), pcm.size() * sizeof pcm[0]);
}
static void audio_flush(void *) { sound.flush(); }
// O volume do iPhone vem em decibéis, de -30 a 0; -144 é sem som.
static void audio_volume(void *, float db) { gain = db <= -100 ? 0.0f : std::pow(10.0f, std::min(db, 0.0f) / 20); }
static void video_process(void *, raop_ntp_t *, video_decode_struct *d) {
    heard = GetTickCount64();
    // A biblioteca marca com 1 no início o que não conseguiu decifrar.
    if (d->is_h265 || d->data_len <= 0 || d->data[0]) return;
    showing = true;
    tell('V', d->data, (size_t)d->data_len);
}
static void nothing(void *) {}
static void feedback(void *) { heard = GetTickCount64(); }
static void conn_init(void *) { open_links++; }
static void conn_destroy(void *) {
    if (--open_links <= 0 && showing) finish();
}
static void conn_reset(void *, int) { finish(); }
static void video_reset(void *, reset_type_t) {
    if (showing) finish();
}
static int set_codec(void *, video_codec_t codec, unsigned short, unsigned short, unsigned short, unsigned short,
                     unsigned short, unsigned short) {
    return codec == VIDEO_CODEC_H264 ? 0 : -1;
}
static double client_volume(void *) { return 0.0; }
// A biblioteca chama estas duas sem ver se existem. Não há palavra-passe.
static void audio_format(void *, unsigned char *, unsigned short *, bool *, bool *, uint64_t *) {}
static const char *password(void *, int *len) {
    *len = 0;
    return nullptr;
}
static void report_client(void *, char *, char *, char *name, bool *admit) {
    *admit = true;
    heard = GetTickCount64();
    tell('L', name ? name : "");
}
static void video_play(void *, const char *, const float) {}
static void video_number(void *, const float) {}
static float playlist_remove(void *) { return 0.0f; }
static void playback_info(void *, playback_info_t *i) { memset(i, 0, sizeof *i); }
// O registo da biblioteca leva nomes e identificadores do telemóvel: não sai daqui.
static void quiet(void *, int, const char *) {}
}

static int fail(const char *why) {
    tell('E', why);
    return 1;
}

int main(int argc, char **argv) {
    _setmode(_fileno(stdout), _O_BINARY);
    if (argc != 3 || strlen(argv[2]) != 12) return fail("argumentos");
    wake = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    std::vector<char> mac;
    std::string id;
    for (int i = 0; i < 6; i++) {
        std::string pair(argv[2] + 2 * i, 2);
        mac.push_back((char)strtoul(pair.c_str(), nullptr, 16));
        id += (i ? ":" : "") + pair;
    }

    int error = 0;
    dnssd_t *dnssd = dnssd_init(argv[1], (int)strlen(argv[1]), mac.data(), (int)mac.size(), 0, &error);
    if (!dnssd || error) return fail("anuncio");
    dnssd_set_airplay_features(dnssd, 0, 0);   // vídeos da internet: não
    dnssd_set_airplay_features(dnssd, 42, 0);  // H.265: não

    raop_callbacks_t cb;
    memset(&cb, 0, sizeof cb);
    cb.audio_process = audio_process;
    cb.video_process = video_process;
    cb.video_pause = nothing;
    cb.video_resume = nothing;
    cb.conn_feedback = feedback;
    cb.conn_init = conn_init;
    cb.conn_destroy = conn_destroy;
    cb.conn_reset = conn_reset;
    cb.video_reset = video_reset;
    cb.video_set_codec_and_size = set_codec;
    cb.audio_flush = audio_flush;
    cb.audio_set_volume = audio_volume;
    cb.audio_set_client_volume = client_volume;
    cb.audio_get_format = audio_format;
    cb.passwd = password;
    cb.report_client_request = report_client;
    cb.on_video_play = video_play;
    cb.on_video_scrub = video_number;
    cb.on_video_rate = video_number;
    cb.on_video_stop = nothing;
    cb.on_video_playlist_remove = playlist_remove;
    cb.on_video_acquire_playback_info = playback_info;

    // Sem isto o acerto do relógio com o telemóvel divide por zero.
    raop_ntp_global_init();
    raop_t *raop = raop_init(&cb);
    if (!raop) return fail("receptor");
    raop_set_log_callback(raop, quiet, nullptr);
    raop_set_log_level(raop, LOGGER_ERR);
    // Um telemóvel de cada vez: outro não toma o lugar do que está ligado.
    if (raop_init2(raop, 0, id.c_str(), "")) return fail("receptor");
    raop_set_plist(raop, "width", 1920);
    raop_set_plist(raop, "height", 1920);
    raop_set_plist(raop, "refreshRate", 60);
    raop_set_plist(raop, "maxFPS", 60);
    unsigned short none[3] = {0, 0, 0};
    raop_set_tcp_ports(raop, none);
    raop_set_udp_ports(raop, none);
    unsigned short port = raop_get_port(raop);
    if (raop_start_httpd(raop, &port) < 0) return fail("rede");
    raop_set_port(raop, port);
    raop_set_dnssd(raop, dnssd);
    if (dnssd_register_raop(dnssd, port) || dnssd_register_airplay(dnssd, port)) return fail("anuncio");

    std::thread([] {
        char c;
        while (fread(&c, 1, 1, stdin) == 1) {}
        finish();
    }).detach();
    tell('P', std::to_string(port));

    while (WaitForSingleObject(wake, 2000) == WAIT_TIMEOUT)
        // O telemóvel dá sinal de vida de dois em dois segundos, mesmo com o ecrã parado.
        if (showing && GetTickCount64() - heard > 20000) break;

    dnssd_unregister_raop(dnssd);
    dnssd_unregister_airplay(dnssd);
    fflush(stdout);
    // Fechar a biblioteca pode ficar à espera do telemóvel; o Windows liberta tudo ao terminar.
    _exit(0);
}
