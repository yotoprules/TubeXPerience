# TubeXPerience
Lightweight YouTube client for Windows XP, with account login, watch history, subscriptions, comments, etc. Designed with early 2000s hardware in mind.

It needs Windows XP SP3 or newer and a processor with SSE2, such as a Pentium 4. It is written in C++ with plain Win32 and has no browser engine. [yt-dlp](https://github.com/nicolaasjan/yt-dlp) (the Windows XP build) finds the streams and [MPlayer](https://sourceforge.net/projects/mplayer-win32/) plays them. Neither is part of this repository.

How to set it up and use it is in [README.txt](README.txt).

## Building
On Ubuntu:

```sh
sudo apt install g++-mingw-w64-i686
src/build.sh
```

This makes `TubeXPerience.exe` next to `README.txt`. The script stops if the program uses a function that Windows XP does not have.

## License
Copyright (C) 2026 yotoprules. TubeXPerience is free software under the [GNU General Public License, version 3](LICENSE), with an added term: versions made from it must keep the credit to this repository. The exact words are in [COPYRIGHT.txt](COPYRIGHT.txt).

You are welcome to make your own version under your own name. Please credit this repository on its main page or website.

Parts made by others keep their own licenses, see [THIRD-PARTY.txt](THIRD-PARTY.txt).

TubeXPerience is not made or endorsed by YouTube or Google.
