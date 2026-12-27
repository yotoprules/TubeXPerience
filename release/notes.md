# TubeXPerience 0.20

Subtitles, playback speed, a queue, chapters on the seek bar, and search filters.

**What is new**
- Subtitles, also the ones that YouTube makes from the speech. Press Subtitles below the video, or C. Options has the language and the text size.
- Playback speed from 0.25x to 2x, in the list at the lower right of the video or with the keys + and -.
- The button Up next shows what comes: your queue, then the rest of the playlist, or else similar videos. The next video now starts by itself; a check box there turns that off, and then a video stays open at its end. To fill the queue, right-click a video and choose Play next or Add to queue. N goes on at once.
- The seek bar shows in red what you have watched and in grey what is loaded, and has gaps where chapters begin. Hold the mouse over it for the time and the chapter's name.
- Search has filters for upload date, length, live videos and popularity, and suggests searches while you type. For that, what you type is sent to YouTube; Options can turn it off.
- The full screen controls and the panel next to the video slide in and out. Options can turn that off. The codec, resolution and bit rates are now at the right end of the status bar.
- Like and Dislike now only look pressed once YouTube has confirmed the rating, and the status bar names the channel that it belongs to.
- The secure connections use a newer library, mbed TLS 4.1.2, with TLS 1.3.
- Videos that are less than two days old start sooner on slow PCs, and very long lists need less memory and are quicker to draw.

**To install:** download and run `TubeXPerience-0.20-setup.exe`. It needs no administrator. If you prefer no installer, extract `TubeXPerience-0.20.zip` to a folder that the program can write to, and run `TubeXPerience.exe`. If yt-dlp or the player is missing, TubeXPerience offers to download them, 35 to 55 MB together with the helpers. TubeXPerience 0.14 and newer offer this update themselves.

It needs a processor with SSE2, such as a Pentium 4. The manual is in `README.txt`. TubeXPerience is free software under the GPL 3, see `LICENSE` and `COPYRIGHT.txt`. It is not made or endorsed by YouTube or Google.
