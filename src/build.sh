#!/bin/sh
# Cross-compiles TubeXPerience.exe for Windows XP SP3 / Pentium 4.
# Needs: apt install g++-mingw-w64-i686
set -e
cd "$(dirname "$0")"
OUT=${1:-..}
T=i686-w64-mingw32
OBJ=$(mktemp -d)
FLAGS="-march=pentium4 -mtune=pentium4 -ffunction-sections -fdata-sections
  -DUNICODE -D_UNICODE -DWINVER=0x0501 -D_WIN32_WINNT=0x0501 -D_WIN32_IE=0x0600
  -Imbedtls/include -DMBEDTLS_CONFIG_FILE=<mbedtls-config.h> -I."
$T-windres app.rc "$OBJ/res.o"
for f in main net relay account website watch livechat channel download unpack playlist; do
  $T-g++ -std=c++17 -Os $FLAGS -Wall -Wextra -fno-rtti -fno-exceptions -fno-threadsafe-statics -c $f.cpp -o "$OBJ/$f.o" &
done
# mbed TLS 2.28.10, only the files that a TLS 1.2 client needs. Its code is unchanged.
# -O2 here: the P4 spends most of a new connection in this code.
ls mbedtls/library/*.c | xargs -P 4 -I{} sh -c '
  "$0" -O2 "$@" -c {} -o "'"$OBJ"'/tls-$(basename {} .c).o"' $T-gcc $FLAGS
# zlib 1.3 and the LZMA SDK 24.09, only the files that unpack .zip and .7z. Their code is unchanged.
ls zlib/*.c lzma/*.c | xargs -P 4 -I{} sh -c '
  "$0" -O2 "$@" -DZ_SOLO -c {} -o "'"$OBJ"'/$(dirname {})-$(basename {} .c).o"' $T-gcc $FLAGS
wait
# Linked with gcc, not g++: libstdc++ would pull in functions that XP lacks.
# No time stamp and always the same order, so that the same source gives exactly the same file.
LC_ALL=C
export LC_ALL
$T-gcc "$OBJ"/*.o -o "$OUT/TubeXPerience.exe" \
  -mwindows -municode -static -s -Wl,--gc-sections -Wl,--no-insert-timestamp \
  -Wl,--major-os-version,5,--minor-os-version,1 \
  -Wl,--major-subsystem-version,5,--minor-subsystem-version,1 \
  -lcomctl32 -lcomdlg32 -lgdi32 -ladvapi32 -lgdiplus -lole32 -lws2_32 -lcrypt32 -lshell32 -lmsimg32 -luxtheme -lwinmm -lversion
rm -rf "$OBJ"

# Stop if a function that arrived after XP slipped in.
if $T-objdump -p "$OUT/TubeXPerience.exe" | grep -wE 'GetThreadId|GetTickCount64|InitializeSRWLock|AcquireSRWLock[A-Za-z]*|[A-Za-z]*ConditionVariable[A-Za-z]*|InitOnce[A-Za-z]*|InitializeCriticalSectionEx|FlsAlloc|CancelIoEx|_?v?[a-z]*_s|inet_pton|inet_ntop|bcrypt.dll|api-ms-win[a-z0-9.-]*|ucrtbase.dll'; then
  echo "ERROR: the functions above do not exist on Windows XP" >&2; exit 1
fi
