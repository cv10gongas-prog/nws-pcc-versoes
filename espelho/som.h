// O som do iPhone: descodifica o que chega pela rede para 16 bits, 44 100 Hz, dois canais.
// Copyright (C) 2027 Nova Web Studio. GPL-3.0 ou posterior. Usa o FFmpeg (LGPL-2.1 ou posterior).
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <vector>

extern "C" {
#include <libavcodec/avcodec.h>
}

class Sound {
    AVCodecContext *codec = nullptr;
    AVPacket *packet = av_packet_alloc();
    AVFrame *frame = av_frame_alloc();
    unsigned char kind = 0;

    // Os três formatos do AirPlay. O iPhone não manda o cabeçalho de nenhum: são sempre estes.
    bool open(unsigned char ct) {
        static const unsigned char eld[] = {0xf8, 0xe8, 0x50, 0x00}, lc[] = {0x12, 0x10},
                                   alac[] = {0, 0, 0, 36, 'a', 'l', 'a', 'c', 0, 0, 0, 0, 0, 0, 1, 0x60, 0, 16,
                                             0x28, 0x0a, 0x0e, 2, 0, 0xff, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0xac, 0x44};
        avcodec_free_context(&codec);
        kind = ct;
        const unsigned char *head = ct == 8 ? eld : ct == 4 ? lc : alac;
        int size = ct == 8 ? sizeof eld : ct == 4 ? sizeof lc : sizeof alac;
        if (ct != 8 && ct != 4 && ct != 2) return false;
        const AVCodec *which = avcodec_find_decoder(ct == 2 ? AV_CODEC_ID_ALAC : AV_CODEC_ID_AAC);
        if (!which || !(codec = avcodec_alloc_context3(which))) return false;
        codec->extradata = (uint8_t *)av_mallocz(size + AV_INPUT_BUFFER_PADDING_SIZE);
        if (!codec->extradata) return false;
        memcpy(codec->extradata, head, size);
        codec->extradata_size = size;
        codec->sample_rate = 44100;
        av_channel_layout_default(&codec->ch_layout, 2);
        if (avcodec_open2(codec, which, nullptr) == 0) return true;
        avcodec_free_context(&codec);
        return false;
    }
    float at(int channel, int i) const {
        channel = std::min(channel, frame->ch_layout.nb_channels - 1);
        switch (frame->format) {
        case AV_SAMPLE_FMT_FLTP: return ((const float *)frame->extended_data[channel])[i];
        case AV_SAMPLE_FMT_S16P: return ((const int16_t *)frame->extended_data[channel])[i] / 32768.0f;
        default: return 0;
        }
    }

  public:
    ~Sound() {
        avcodec_free_context(&codec);
        av_packet_free(&packet);
        av_frame_free(&frame);
    }
    void flush() {
        if (codec) avcodec_flush_buffers(codec);
    }
    // Um pacote estragado ou de um formato desconhecido não dá som nenhum; o seguinte volta a tentar.
    std::vector<int16_t> decode(unsigned char ct, const unsigned char *data, int size, float gain) {
        std::vector<int16_t> out;
        if (size <= 0 || (ct != kind && !open(ct)) || !codec) return out;
        if (av_new_packet(packet, size)) return out;
        memcpy(packet->data, data, size);
        int sent = avcodec_send_packet(codec, packet);
        av_packet_unref(packet);
        if (sent) return out;
        while (avcodec_receive_frame(codec, frame) == 0) {
            if (frame->sample_rate == 44100 && frame->ch_layout.nb_channels > 0)
                for (int i = 0; i < frame->nb_samples; i++)
                    for (int c = 0; c < 2; c++)
                        out.push_back((int16_t)std::lrint(std::clamp(at(c, i) * gain, -1.0f, 1.0f) * 32767));
            av_frame_unref(frame);
        }
        return out;
    }
};
