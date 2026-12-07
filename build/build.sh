#!/usr/bin/env sh
# Builds pacer.exe and mouse_hz.exe for Windows x64 from Linux/macOS/WSL,
# without Visual Studio and without a CRT. Requires: clang, lld (lld-link) and llvm-dlltool.
#   Ubuntu/Debian: sudo apt install clang lld llvm
set -e
cd "$(dirname "$0")"
OUT=../BoosteroidPacer
mkdir -p obj "$OUT/tools"
for d in kernel32 winmm user32; do
  llvm-dlltool -m i386:x86-64 -d "def/$d.def" -l "obj/$d.lib"
done
CFLAGS="-target x86_64-pc-windows-msvc -O2 -ffreestanding -fno-builtin -mno-stack-arg-probe -fno-stack-protector -Wall -Wno-unused-function"
clang $CFLAGS -c ../src/pacer/win_main.c -o obj/pacer.obj
lld-link /nologo /subsystem:console /entry:mainCRTStartup /nodefaultlib /machine:x64 /Brepro \
  /out:"$OUT/pacer.exe" obj/pacer.obj obj/kernel32.lib obj/winmm.lib
clang $CFLAGS -c ../src/mouse_hz/mouse_hz.c -o obj/mouse_hz.obj
lld-link /nologo /subsystem:console /entry:mainCRTStartup /nodefaultlib /machine:x64 /Brepro \
  /out:"$OUT/tools/mouse_hz.exe" obj/mouse_hz.obj obj/kernel32.lib obj/user32.lib
echo "OK: $OUT/pacer.exe and $OUT/tools/mouse_hz.exe"

# Simulator (Linux): replays a packet capture through the buffer core
#   gcc -O2 -o sim ../src/pacer/sim.c && ./sim events.bin [margin_us] [fixed_us]
