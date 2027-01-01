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
here=$(cygpath -m "$PWD")
msys() { MSYSTEM=UCRT64 /c/msys64/usr/bin/bash.exe -lc "cd '$here' && $1"; }
msys 'pacman -Sy --noconfirm --needed mingw-w64-ucrt-x86_64-gcc mingw-w64-ucrt-x86_64-libplist mingw-w64-ucrt-x86_64-openssl >/dev/null'
msys "bash compilar.sh uxplay $exe"
msys "objdump -p $exe | grep 'DLL Name'"
ls -l "$exe"
node prova.mjs "./$exe"
node iphone.mjs "./$exe"
