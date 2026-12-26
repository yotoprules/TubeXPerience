#!/bin/sh
# check.sh <folder made by make-release.sh>: stops a release that is not the tested version. Prints its version.
set -e
cd "$(dirname "$0")"
V=$(sed -n 's/.*"FileVersion", "\([0-9.]*\)".*/\1/p' ../src/app.rc)
[ -n "$V" ] || { echo "ERROR: no version in src/app.rc" >&2; exit 1; }
[ "$(head -1 notes.md | tr -d '\r')" = "# TubeXPerience $V" ] || { echo "ERROR: release/notes.md is not about $V" >&2; exit 1; }
BUILT=$(unzip -p "$1/TubeXPerience-$V.zip" "TubeXPerience-$V/TubeXPerience.exe" | sha256sum | cut -d' ' -f1)
TESTED=$(cut -d' ' -f1 tested.sha256)
[ "$BUILT" = "$TESTED" ] || { echo "ERROR: the program built here ($BUILT) is not the tested one ($TESTED)" >&2; exit 1; }
(cd "$1" && sha256sum -c SHA2-256SUMS >&2)
echo "$V"
