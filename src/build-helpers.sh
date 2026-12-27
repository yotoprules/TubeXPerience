#!/bin/sh
# build-helpers.sh [folder]: cross-compiles qjs.exe and join.exe for Windows XP SP3 / Pentium 4.
# They are published on their own, and TubeXPerience downloads them: see helpers.h, which also has the checksums that
# they must have. The same source gives exactly the same files. Needs: apt install g++-mingw-w64-i686
set -e
cd "$(dirname "$0")"
OUT=${1:-..}
T=i686-w64-mingw32
FLAGS="-march=pentium4 -mtune=pentium4 -ffunction-sections -fdata-sections
  -DUNICODE -D_UNICODE -DWINVER=0x0501 -D_WIN32_WINNT=0x0501 -D_WIN32_IE=0x0600
  -Imbedtls/include -DMBEDTLS_CONFIG_FILE=<mbedtls-config.h> -I."
# QuickJS 2026-06-04 becomes a program: yt-dlp needs one to run YouTube's player.
# Its code is unchanged but for the Atomics, which are left out in quickjs.c: they need pthread.
JS=$(mktemp -d)
for f in qjs.c quickjs/*.c; do
  $T-gcc -O2 $FLAGS -fwrapv -D_GNU_SOURCE -D__USE_MINGW_ANSI_STDIO -DCONFIG_VERSION='"2026-06-04"' -c $f -o "$JS/$(basename $f .c).o" &
done
wait
(LC_ALL=C; export LC_ALL
$T-gcc "$JS"/*.o -o "$OUT/qjs.exe" -municode -static -s -Wl,--gc-sections -Wl,--no-insert-timestamp -Wl,--stack,16777216 \
  -Wl,--major-os-version,5,--minor-os-version,1 -Wl,--major-subsystem-version,5,--minor-subsystem-version,1)
rm -rf "$JS"
# FFmpeg 6.1.1 and LAME 3.100, only the files that are needed and unchanged, become another one, which makes one file
# out of a downloaded picture and sound. ffmpeg/files.list names those that are compiled, and ffmpeg/config.h says how
# FFmpeg's configure was called.
AV=$(mktemp -d)
xargs -P 4 -I{} sh -c '
  "$0" -std=c11 -O2 -fomit-frame-pointer -fno-math-errno -fno-signed-zeros -fno-tree-vectorize -march=pentium4 -mtune=pentium4 \
    -ffunction-sections -w -Iffmpeg -DHAVE_AV_CONFIG_H -D_ISOC99_SOURCE -D_FILE_OFFSET_BITS=64 -DWIN32_LEAN_AND_MEAN -U__STRICT_ANSI__ \
    -D__USE_MINGW_ANSI_STDIO=1 -D__printf__=__gnu_printf__ -D_POSIX_C_SOURCE=200112 -D_XOPEN_SOURCE=600 -DWC_ERR_INVALID_CHARS=0 -DWINVER=0x0501 -D_WIN32_WINNT=0x0501 \
    -c ffmpeg/{} -o "'"$AV"'/$(echo {} | tr / - | sed "s/c$/o/")"' $T-gcc < ffmpeg/files.list
ls lame/*.c | xargs -P 4 -I{} sh -c '
  "$0" -O2 "$@" -w -DHAVE_CONFIG_H -Ilame -c {} -o "'"$AV"'/lame-$(basename {} .c).o"' $T-gcc $FLAGS
$T-gcc -O2 $FLAGS -Wall -Wextra -Iffmpeg -c join.c -o "$AV/join.o"
(LC_ALL=C; export LC_ALL
$T-gcc "$AV"/*.o -o "$OUT/join.exe" -municode -static -s -Wl,--gc-sections -Wl,--no-insert-timestamp \
  -Wl,--major-os-version,5,--minor-os-version,1 -Wl,--major-subsystem-version,5,--minor-subsystem-version,1 -ladvapi32)
rm -rf "$AV"

# Stop if a function that arrived after XP slipped in.
if { $T-objdump -p "$OUT/qjs.exe"; $T-objdump -p "$OUT/join.exe"; } | grep -wE -f newer-than-xp; then
  echo "ERROR: the functions above do not exist on Windows XP" >&2; exit 1
fi
