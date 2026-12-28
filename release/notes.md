# TubeXPerience 0.21

Videos on graphics cards that refuse Direct3D, and better scrolling.

**What is new**
- On Windows XP to 8, some old graphics cards, such as the SiS M650, said that they can do Direct3D and then refused it: there was sound but no picture, the processor was at its limit, and the log grew without end. TubeXPerience now goes on with DirectDraw or OpenGL by itself, and remembers what worked. Videos that are too wide for the graphics card's overlay are made to fit it, because without the overlay an old processor has far more to do.
- The log stays short: a line that the player repeats again and again is left out, and a log ends at 4 MB.
- Touchpads whose driver does not send the wheel to the window under the pointer now also scroll the panels next to a video.
- Scrolling is more even on fast PCs, above all on the start page while more videos arrive.

**To install:** download and run `TubeXPerience-0.21-setup.exe`. It needs no administrator. If you prefer no installer, extract `TubeXPerience-0.21.zip` to a folder that the program can write to, and run `TubeXPerience.exe`. If yt-dlp or the player is missing, TubeXPerience offers to download them, 35 to 55 MB together with the helpers. TubeXPerience 0.14 and newer offer this update themselves.

It needs a processor with SSE2, such as a Pentium 4. The manual is in `README.txt`. TubeXPerience is free software under the GPL 3, see `LICENSE` and `COPYRIGHT.txt`. It is not made or endorsed by YouTube or Google.
