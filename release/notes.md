# TubeXPerience 0.21

Media keys, a toolbar for the taskbar, smoother scrolling, and videos on graphics cards that refuse Direct3D.

**What is new**
- The media keys of the keyboard play, pause and stop, and go to the next and the previous video, also while another program is in front. Windows 8.1 and newer show the video in their media box.
- On Windows XP to 10, Options can add a toolbar with playback buttons to the taskbar. Resting the mouse on it shows the title, the position and the volume. It is off at first. On Windows XP, then right-click an empty part of the taskbar and pick Toolbars, TubeXPerience. Windows 11 has no such toolbars.
- The screen fades to black and back when full screen begins or ends. Options can turn this off.
- YouTube sometimes stops giving a video while it plays. The picture then stood still or was missing while the sound went on. TubeXPerience now gets a new link for the picture too, and plays on.
- On Windows XP to 8, some old graphics cards, such as the SiS M650, said that they can do Direct3D and then refused it: there was sound but no picture, the processor was at its limit, and the log grew without end. TubeXPerience now goes on with DirectDraw or OpenGL by itself, and remembers what worked. Videos that are too wide for the graphics card's overlay are made to fit it, because without the overlay an old processor has far more to do.
- The log stays short: a line that the player repeats again and again is left out, and a log ends at 4 MB.
- Touchpads whose driver does not send the wheel to the window under the pointer now also scroll the panels next to a video.
- Smooth scrolling is more even on fast PCs, above all in large windows and on the start page while more videos arrive.

**To install:** download and run `TubeXPerience-0.21-setup.exe`. It needs no administrator. If you prefer no installer, extract `TubeXPerience-0.21.zip` to a folder that the program can write to, and run `TubeXPerience.exe`. If yt-dlp or the player is missing, TubeXPerience offers to download them, 35 to 55 MB together with the helpers. TubeXPerience 0.14 and newer offer this update themselves.

It needs a processor with SSE2, such as a Pentium 4. The manual is in `README.txt`. TubeXPerience is free software under the GPL 3, see `LICENSE` and `COPYRIGHT.txt`. It is not made or endorsed by YouTube or Google.
