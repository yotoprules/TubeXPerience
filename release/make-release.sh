#!/bin/sh
# make-release.sh <folder with src, README.txt ...> <output folder>
# Builds the program and makes the three files of a release at GitHub: the installer, the zip and the checksums.
# TubeXPerience updates itself with the last two, see src/selfupdate.h. Needs g++-mingw-w64-i686, g++-mingw-w64-x86-64 and nsis.
# The release must be called v<version>, with the version of src/app.rc.
set -e
IN=$(cd "$1" && pwd); mkdir -p "$2"; OUT=$(cd "$2" && pwd)
V=$(sed -n 's/.*"FileVersion", "\([0-9.]*\)".*/\1/p' "$IN/src/app.rc")
grep -q "^FILEVERSION $(echo "$V" | tr . ,)," "$IN/src/app.rc" || { echo "ERROR: app.rc has two different versions" >&2; exit 1; }
T=$(mktemp -d); D=$T/TubeXPerience-$V; mkdir "$D"
sh "$IN/src/build.sh" "$D"
for f in TubeXPerience.ini README.txt LICENSE COPYRIGHT.txt THIRD-PARTY.txt; do
  sed 's/\r$//; s/$/\r/' "$IN/$f" > "$D/$f"      # XP's Notepad needs CRLF
done
rm -f "$OUT/TubeXPerience-$V.zip"
(cd "$T" && python3 -m zipfile -c "$OUT/TubeXPerience-$V.zip" "TubeXPerience-$V")
makensis -V2 "-DIN=$D" "-DOUT=$OUT/TubeXPerience-$V-setup.exe" "$IN/src/installer.nsi"
(cd "$OUT" && sha256sum "TubeXPerience-$V.zip" "TubeXPerience-$V-setup.exe" > SHA2-256SUMS)
rm -rf "$T"
echo "v$V"
