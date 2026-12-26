# TubeXPerience 0.17

This version adds VP9 and AV1, up to 4K, and decoding on the graphics card, for 64-bit Windows 10 and 11. On Windows XP and other versions, videos play as before.

**What is new**
- Options has a video codec: H.264, VP9 or AV1. With VP9 or AV1 you can pick resolutions up to 2160p60. If a video does not have the codec that you picked, the next best is used.
- Videos can be decoded on the graphics card. The line under the controls shows when that is so. If the card cannot do it, the processor does.
- Both need a second player, mpv. TubeXPerience offers to download it (30 MB) when you pick one of these options.
- Uninstalling now also removes the yt-dlp for newer versions of Windows.

**To install:** download and run `TubeXPerience-0.17-setup.exe`. It needs no administrator. If you prefer no installer, extract `TubeXPerience-0.17.zip` to a folder that the program can write to, and run `TubeXPerience.exe`. If yt-dlp or MPlayer is missing, TubeXPerience offers to download them, 33 to 38 MB together. TubeXPerience 0.14 and newer offer this update themselves.

It needs a processor with SSE2, such as a Pentium 4. The manual is in `README.txt`. TubeXPerience is free software under the GPL 3, see `LICENSE` and `COPYRIGHT.txt`. It is not made or endorsed by YouTube or Google.
