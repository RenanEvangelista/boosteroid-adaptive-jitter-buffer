#!/usr/bin/env sh
# Compila pacer.exe e mouse_hz.exe para Windows x64 a partir de Linux/macOS/WSL,
# sem Visual Studio e sem CRT. Requer: clang, lld (lld-link) e llvm-dlltool.
#   Ubuntu/Debian: sudo apt install clang lld llvm
set -e
cd "$(dirname "$0")"
OUT=../BoosteroidPacer
mkdir -p obj "$OUT/ferramentas"
for d in kernel32 winmm user32; do
  llvm-dlltool -m i386:x86-64 -d "def/$d.def" -l "obj/$d.lib"
done
CFLAGS="-target x86_64-pc-windows-msvc -O2 -ffreestanding -fno-builtin -mno-stack-arg-probe -fno-stack-protector -Wall -Wno-unused-function"
clang $CFLAGS -c ../src/pacer/win_main.c -o obj/pacer.obj
lld-link /nologo /subsystem:console /entry:mainCRTStartup /nodefaultlib /machine:x64 /Brepro \
  /out:"$OUT/pacer.exe" obj/pacer.obj obj/kernel32.lib obj/winmm.lib
clang $CFLAGS -c ../src/mouse_hz/mouse_hz.c -o obj/mouse_hz.obj
lld-link /nologo /subsystem:console /entry:mainCRTStartup /nodefaultlib /machine:x64 /Brepro \
  /out:"$OUT/ferramentas/mouse_hz.exe" obj/mouse_hz.obj obj/kernel32.lib obj/user32.lib
echo "OK: $OUT/pacer.exe e $OUT/ferramentas/mouse_hz.exe"

# Simulador (Linux): reproduz uma captura de pacotes no nucleo do buffer
#   gcc -O2 -o sim ../src/pacer/sim.c && ./sim eventos.bin
