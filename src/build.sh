#!/bin/sh
# Cross-compiles TubeXPerience.exe for Windows XP SP3 / Pentium 4.
# Needs: apt install g++-mingw-w64-i686 g++-mingw-w64-x86-64, the second for the toolbar in a 64-bit taskbar
# The helpers, qjs.exe and join.exe, are not part of it: build-helpers.sh makes those.
set -e
cd "$(dirname "$0")"
OUT=${1:-..}
T=i686-w64-mingw32
OBJ=$(mktemp -d)
FLAGS="-march=pentium4 -mtune=pentium4 -ffunction-sections -fdata-sections
  -DUNICODE -D_UNICODE -DWINVER=0x0501 -D_WIN32_WINNT=0x0501 -D_WIN32_IE=0x0600
  -DMBEDTLS_CONFIG_FILE=<mbedtls-config.h> -DTF_PSA_CRYPTO_CONFIG_FILE=<crypto-config.h>
  -Imbedtls/include -Imbedtls/tf-psa-crypto/include -Imbedtls/tf-psa-crypto/drivers/builtin/include -I."
sh toolbar/build.sh "$OBJ"
$T-windres -I . -I "$OBJ" app.rc "$OBJ/res.o"
for f in main net crypto relay account website browser watch livechat channel download unpack playlist; do
  $T-g++ -std=c++17 -Os $FLAGS -Wall -Wextra -fno-rtti -fno-exceptions -fno-threadsafe-statics -c $f.cpp -o "$OBJ/$f.o" &
done
# mbed TLS 4.1.2, only the files that a client for TLS 1.2 and 1.3 needs. Its code is unchanged. psa_crypto_driver_wrappers
# is made by its own scripts and not part of its repository.
# -O2 here: the P4 spends most of a new connection in this code.
TLS=mbedtls/tf-psa-crypto
find mbedtls -name '*.c' | xargs -P 4 -I{} sh -c '
  "$0" -O2 "$@" -c {} -o "'"$OBJ"'/tls-$(basename {} .c).o"' $T-gcc $FLAGS -Imbedtls/library -I$TLS/core -I$TLS/dispatch \
  -I$TLS/drivers/builtin/src -I$TLS/extras -I$TLS/platform -I$TLS/utilities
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

# Stop if a function that arrived after XP slipped in.
if $T-objdump -p "$OUT/TubeXPerience.exe" | grep -wE -f newer-than-xp; then
  echo "ERROR: the functions above do not exist on Windows XP" >&2; exit 1
fi
rm -rf "$OBJ"
