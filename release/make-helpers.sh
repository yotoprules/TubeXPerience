#!/bin/sh
# make-helpers.sh <folder with src, COPYRIGHT.txt ...> <output folder>
# Builds qjs.exe and join.exe and makes the release that TubeXPerience downloads them from, see src/helpers.h.
# Stops if they are not exactly the ones that src/helpers.h asks for. Needs g++-mingw-w64-i686.
set -e
IN=$(cd "$1" && pwd); mkdir -p "$2"; OUT=$(cd "$2" && pwd)
TAG=$(sed -n 's/.*HELPERS_TAG\[\] = "\(helpers-[0-9]*\)".*/\1/p' "$IN/src/helpers.h")
[ -n "$TAG" ] || { echo "ERROR: no HELPERS_TAG in src/helpers.h" >&2; exit 1; }
T=$(mktemp -d); D=$T/$TAG; mkdir "$D"
sh "$IN/src/build-helpers.sh" "$D" >&2
for f in qjs join; do
  WANT=$(sed -n "s/.*$(echo $f | tr a-z A-Z)_SUM\[\] = \"\([0-9a-f]*\)\".*/\1/p" "$IN/src/helpers.h")
  IS=$(sha256sum "$D/$f.exe" | cut -d' ' -f1)
  [ "$IS" = "$WANT" ] || { echo "ERROR: $f.exe is $IS, and src/helpers.h asks for $WANT" >&2; exit 1; }
done
crlf() { sed 's/\r$//; s/$/\r/' "$1" > "$D/$2"; }      # XP's Notepad needs CRLF
for f in LICENSE COPYRIGHT.txt THIRD-PARTY.txt; do crlf "$IN/$f" $f; done
crlf "$IN/src/ffmpeg/LICENSE" LICENSE-FFmpeg.txt
crlf "$IN/src/lame/LICENSE" LICENSE-LAME.txt
cat > "$T/readme" <<END
Two small programs that TubeXPerience uses, version ${TAG#helpers-}

qjs.exe runs a part of YouTube's player, which age-restricted videos need.
join.exe puts downloaded videos together and converts sound to MP3.

TubeXPerience downloads them by itself. To do it by hand, put them into a folder called helpers next
to TubeXPerience.exe.

Their source: https://github.com/yotoprules/TubeXPerience/tree/$TAG
src/build-helpers.sh there makes exactly these files. THIRD-PARTY.txt names what they are made of.
END
crlf "$T/readme" README.txt
rm -f "$OUT/$TAG.zip"
(cd "$T" && python3 -m zipfile -c "$OUT/$TAG.zip" "$TAG")
# The two programs are listed as well, so that a later check can tell what a release holds.
(cd "$OUT" && sha256sum "$TAG.zip" > SHA2-256SUMS && cd "$D" && sha256sum qjs.exe join.exe >> "$OUT/SHA2-256SUMS")
rm -rf "$T"
echo "$TAG"
