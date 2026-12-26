# How a version gets published

`.github/workflows/release.yml` publishes a version by itself when a merge into `main` changes the version in `src/app.rc`. Such a merge must also bring:

- `notes.md`: the text of the release. Its first line is `# TubeXPerience <version>`, and is left out of the release.
- `tested.sha256`: the SHA-256 of the `TubeXPerience.exe` that was tested. The build at GitHub must give exactly the same file, or nothing is published.

`make-release.sh . <folder>` builds the installer, the zip and `SHA2-256SUMS`. TubeXPerience updates itself with the last two, so their names must not change.
