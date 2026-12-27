# TubeXPerience 0.18

Videos can be downloaded, live videos get their chat and better picture codecs, and there is a dark mode, smoother scrolling and more to do in the video info.

**What is new**
- Download videos, or only their sound: click a video with the right mouse button, or press Download below a playing one. You choose resolution, codecs, folder and file type: MP4, MKV, WebM, MP3, OPUS, M4A or AAC.
- The Comments button of a live video opens the live chat. You can read it in real time. To write in it, YouTube wants the sign-in of its website: click your name, choose Website sign-in, and open a cookies.txt file from your browser. The cookies are encrypted for your Windows user.
- Live videos can play in VP9 and AV1 on 64-bit Windows 10 and 11, if YouTube has them for that video. Many live videos only have H.264.
- Age-restricted videos play with your own account, if YouTube knows that it is of age. The first one takes longer to start, almost a minute on a Pentium 4.
- Dark mode. On Windows 10 and 11 it follows the setting for apps. Options has light and dark too, on every version of Windows.
- Smooth scrolling follows the refresh rate of the monitor, also in the panels next to the video. It is an option.
- The full screen controls and the side panel can slide in and out. This is an option too, off at first.
- A ring of dots in the middle of the video shows that it is loading or has to wait for more data.
- History, in the row of buttons above the videos, shows the watch history of your account. For some accounts YouTube sends only the latest videos of it, and a few old ones after them.
- The video info has Subscribe, Copy link and Add to playlist.
- The box for writing a comment is at the bottom of the panel.
- The options window fits on screens of 800x600.
- Fixed: with MPlayer, live videos stopped after a few seconds, and sound and picture were not together.
- Fixed: short videos with hardly any sound took 10 seconds longer to start.
- Fixed: on slow PCs, videos could stutter every 5 seconds and fall behind the sound. MPlayer now gets the video as one file and reads far ahead.
- Fixed: with MPlayer and AAC chosen as the sound, seeking could leave a grey picture and start the sound from the beginning.

**To install:** download and run `TubeXPerience-0.18-setup.exe`. It needs no administrator. If you prefer no installer, extract `TubeXPerience-0.18.zip` to a folder that the program can write to, and run `TubeXPerience.exe`. If yt-dlp or the player is missing, TubeXPerience offers to download them, 33 to 53 MB together. TubeXPerience 0.14 and newer offer this update themselves.

It needs a processor with SSE2, such as a Pentium 4. The manual is in `README.txt`. TubeXPerience is free software under the GPL 3, see `LICENSE` and `COPYRIGHT.txt`. It is not made or endorsed by YouTube or Google.
