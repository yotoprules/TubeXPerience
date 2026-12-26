# TubeXPerience 0.17

On 64-bit Windows 10 and 11, videos are now played by mpv, with VP9 and AV1 up to 4K and decoding on the graphics card. On Windows XP and other versions, MPlayer plays them as before.

**What is new**
- Options has a video codec: H.264, VP9 or AV1. With VP9 or AV1 you can pick resolutions up to 2160p60. If a video does not have the codec that you picked, the next best is used.
- Videos can be decoded on the graphics card. The line under the controls shows when that is so. If the card cannot do it, the processor does.
- TubeXPerience offers to download mpv (30 MB) on 64-bit Windows 10 and 11. MPlayer is no longer needed there.
- Skipping sponsors is exact with mpv.
- Uninstalling now also removes the yt-dlp for newer versions of Windows.

**To install:** download and run `TubeXPerience-0.17-setup.exe`. It needs no administrator. If you prefer no installer, extract `TubeXPerience-0.17.zip` to a folder that the program can write to, and run `TubeXPerience.exe`. If yt-dlp or the player is missing, TubeXPerience offers to download them, 33 to 53 MB together. TubeXPerience 0.14 and newer offer this update themselves.

It needs a processor with SSE2, such as a Pentium 4. The manual is in `README.txt`. TubeXPerience is free software under the GPL 3, see `LICENSE` and `COPYRIGHT.txt`. It is not made or endorsed by YouTube or Google.
