#!/bin/sh
# build.sh <folder>: makes toolbar32.dll and toolbar64.dll, which become part of TubeXPerience.exe. Called by ../build.sh.
# Needs: apt install g++-mingw-w64-i686 g++-mingw-w64-x86-64
# Without the compiler's start code, which a DLL as small as this does not need. The same source gives the same files:
# the linker would otherwise make the base address from the name of the folder.
set -e
cd "$(dirname "$0")"
OUT=$1
for BITS in 32 64; do
  T=x86_64-w64-mingw32; MORE=; ENTRY=DllMain; BASE=0x2B5A00000
  if [ $BITS = 32 ]; then T=i686-w64-mingw32; MORE="-march=pentium4 -mtune=pentium4 -fno-asynchronous-unwind-tables"; ENTRY=_DllMain@12; BASE=0x65A00000; fi
  $T-windres toolbar.rc "$OUT/toolbar$BITS-res.obj"
  $T-g++ -std=c++17 -Os $MORE -DUNICODE -D_UNICODE -DWINVER=0x0501 -D_WIN32_WINNT=0x0501 -D_WIN32_IE=0x0600 -Wall -Wextra \
    -fno-rtti -fno-exceptions -fno-threadsafe-statics -c toolbar.cpp -o "$OUT/toolbar$BITS.obj"
  (LC_ALL=C; export LC_ALL
  $T-gcc -shared -nostdlib -s -o "$OUT/toolbar$BITS.dll" "$OUT/toolbar$BITS.obj" "$OUT/toolbar$BITS-res.obj" toolbar.def \
    -Wl,-e,$ENTRY -Wl,--image-base,$BASE -Wl,--gc-sections -Wl,--no-insert-timestamp -Wl,--kill-at -Wl,--enable-stdcall-fixup \
    -Wl,--major-os-version,5,--minor-os-version,1 -Wl,--major-subsystem-version,5,--minor-subsystem-version,1 \
    -lole32 -luuid -lgdi32 -luxtheme -lshell32 -ladvapi32 -luser32 -lkernel32 -lmsvcrt -lgcc)
done
# Stop if a function that arrived after XP slipped in.
if i686-w64-mingw32-objdump -p "$OUT/toolbar32.dll" | grep -wE -f ../newer-than-xp; then
  echo "ERROR: the functions above do not exist on Windows XP" >&2; exit 1
fi
