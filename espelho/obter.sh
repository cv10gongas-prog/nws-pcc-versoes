#!/usr/bin/env bash
# No GitHub: obtém o UxPlay na versão fixa, compila e prova o nws-espelho.exe.
set -euo pipefail
cd "$(dirname "$0")"
exe=nws-espelho-x86_64-pc-windows-msvc.exe
rm -rf uxplay && git init -q uxplay
git -C uxplay config core.autocrlf false
git -C uxplay fetch -q --depth 1 https://github.com/FDH2/UxPlay.git 026f9ba0a59d41002958e32f594c50d4be12c687
git -C uxplay checkout -q FETCH_HEAD
# Anuncia-se pela placa da rede de casa, mesmo com uma VPN ligada.
git -C uxplay apply --ignore-whitespace "$PWD/placa.patch"
# Do FFmpeg só os dois descodificadores de som, sem nada da rede nem de ficheiros.
rm -rf ffmpeg && git init -q ffmpeg
git -C ffmpeg config core.autocrlf false
git -C ffmpeg fetch -q --depth 1 https://github.com/FFmpeg/FFmpeg.git bfc1195a2bc9b3d88cd4d1fddfb23193a6ef08ee
git -C ffmpeg checkout -q FETCH_HEAD
here=$(cygpath -m "$PWD")
msys() { MSYSTEM=UCRT64 /c/msys64/usr/bin/bash.exe -lc "cd '$here' && $1"; }
msys 'pacman -Sy --noconfirm --needed mingw-w64-ucrt-x86_64-gcc mingw-w64-ucrt-x86_64-libplist mingw-w64-ucrt-x86_64-openssl mingw-w64-ucrt-x86_64-fdk-aac make diffutils >/dev/null'
msys "bash som.sh ffmpeg"
msys "bash compilar.sh uxplay ffmpeg $exe"
# O codificador da prova não entra no programa.
msys "g++ -std=c++17 -static -Iffmpeg -o prova-som.exe prova-som.cpp ffmpeg/libavcodec/libavcodec.a ffmpeg/libavutil/libavutil.a -lfdk-aac -lbcrypt && ./prova-som.exe som.bin"
msys "objdump -p $exe | grep 'DLL Name'"
ls -l "$exe"
node prova.mjs "./$exe"
node iphone.mjs "./$exe"
