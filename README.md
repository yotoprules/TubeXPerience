# TubeXPerience
Lightweight YouTube client for Windows XP and newer, with account login, watch history, subscriptions, comments, etc. Designed with early 2000s hardware in mind.

It needs Windows XP SP3 or newer, up to Windows 11, and a processor with SSE2, such as a Pentium 4. It is written in C++ with plain Win32 and has no browser engine. [yt-dlp](https://github.com/yt-dlp/yt-dlp) (on Windows 8.1 and older, the builds by [nicolaasjan](https://github.com/nicolaasjan/yt-dlp)) finds the streams and [mpv](https://mpv.io) (on 64-bit Windows 10 and 11) or [MPlayer](https://sourceforge.net/projects/mplayer-win32/) plays them. None of them is part of this repository.

## Download
Get the installer, `TubeXPerience-<version>-setup.exe`, from [the newest release](https://github.com/yotoprules/TubeXPerience/releases/latest). It needs no administrator. Or get the zip, extract it to a folder that the program can write to, and run `TubeXPerience.exe`. If yt-dlp or the player is missing, it offers to download them. Later versions are offered by the program itself.

How to use it is in [README.txt](README.txt).

## Building
On Ubuntu:

```sh
sudo apt install g++-mingw-w64-i686 g++-mingw-w64-x86-64
src/build.sh
```

This makes `TubeXPerience.exe` next to `README.txt`. The script stops if the program uses a function that Windows XP does not have.

The second compiler is only for the toolbar in the taskbar, `src/toolbar`: a 64-bit Windows Explorer needs a 64-bit DLL. Both DLLs become part of `TubeXPerience.exe`.

`src/build-helpers.sh` makes the two helper programs, `qjs.exe` for age-restricted videos and `join.exe` for saving videos. TubeXPerience downloads them by itself, and only accepts the ones whose checksums are in `src/helpers.h`.

## License
Copyright (C) 2026 yotoprules. TubeXPerience is free software under the [GNU General Public License, version 3](LICENSE), with an added term: versions made from it must keep the credit to this repository. The exact words are in [COPYRIGHT.txt](COPYRIGHT.txt).

You are welcome to make your own version under your own name. Please credit this repository on its main page or website.

Parts made by others keep their own licenses, see [THIRD-PARTY.txt](THIRD-PARTY.txt).

TubeXPerience is not made or endorsed by YouTube or Google.
