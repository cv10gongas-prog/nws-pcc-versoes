#!/usr/bin/env bash
# Compila do FFmpeg só o que o som precisa. Uso: som.sh <pasta do FFmpeg>
set -euo pipefail
cd "$1"
./configure --disable-everything --disable-autodetect --disable-programs --disable-doc --disable-network \
  --disable-avdevice --disable-avformat --disable-avfilter --disable-swscale --disable-swresample --disable-debug \
  --disable-x86asm --enable-decoder=aac,alac --extra-cflags=-fstack-protector-strong >/dev/null
make -s -j4 libavcodec/libavcodec.a libavutil/libavutil.a 2>&1 | grep -i 'error' || true
ls -l libavcodec/libavcodec.a libavutil/libavutil.a
