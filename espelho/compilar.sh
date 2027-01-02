#!/usr/bin/env bash
# Compila o nws-espelho.exe num só ficheiro, no MSYS2 UCRT64. Uso: compilar.sh <pasta do UxPlay> <pasta do FFmpeg já compilado> <saída.exe>
set -euo pipefail
here=$(cd "$(dirname "$0")" && pwd)
src=$1/lib
ff=$2
out=$3
work=$(mktemp -d)
flags=(-O2 -fstack-protector-strong -D_FORTIFY_SOURCE=2 -DNOHOLD -DPLIST_210 -DPLIST_230 -DLIBPLIST_STATIC
  -DOPENSSL_API_COMPAT=0x10101000L -I"$src" -I"$src/mdnsd" -I"$src/llhttp" -I"$src/playfair" -I"$src/fairplay_v2")
i=0
for f in "$src"/*.c "$src"/{mdnsd,llhttp,playfair,fairplay_v2}/*.c; do
  i=$((i + 1))
  gcc "${flags[@]}" -w -c "$f" -o "$work/$i.o" &
  while (($(jobs -rp | wc -l) >= 4)); do wait -n; done
done
wait
g++ -std=c++17 "${flags[@]}" -Wall -Wextra -Wno-unused-parameter -I"$ff" -c "$here/espelho.cpp" -o "$work/espelho.o"
g++ -static -s -Wl,--dynamicbase,--nxcompat,--high-entropy-va -o "$out" "$work"/*.o "$ff/libavcodec/libavcodec.a" "$ff/libavutil/libavutil.a" \
  -lplist-2.0 -lcrypto -lws2_32 -lwsock32 -liphlpapi -lcrypt32 -lbcrypt -ladvapi32 -luser32 -lgdi32
rm -rf "$work"
