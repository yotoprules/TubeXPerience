# How a version gets published

`.github/workflows/release.yml` publishes a version by itself when a merge into `main` changes the version in `src/app.rc`. Such a merge must also bring:

- `notes.md`: the text of the release. Its first line is `# TubeXPerience <version>`, and is left out of the release.
- `tested.sha256`: the SHA-256 of the `TubeXPerience.exe` that was tested. The build at GitHub must give exactly the same file, or nothing is published.

`make-release.sh . <folder>` builds the installer, the zip and `SHA2-256SUMS`. TubeXPerience updates itself with the last two, so their names must not change.

## The helper programs

`qjs.exe` and `join.exe` are not part of a version. TubeXPerience downloads them from a release of their own, `helpers-<number>`, and accepts only the two files whose checksums are in `src/helpers.h`. So they are only downloaded again when they really change.

`.github/workflows/helpers.yml` publishes them when a merge into `main` changes them. After a change to `qjs.c`, `join.c` or what they are made of:

1. Build them with `sh src/build-helpers.sh <folder>`, and test them.
2. Raise the number in `HELPERS_TAG` in `src/helpers.h`, and put in the new checksums.

Old `helpers-<number>` releases must stay, because older versions of TubeXPerience download from them. They are never marked as the latest release: that is where TubeXPerience looks for a newer version of itself. A version is not published before its helpers are.
