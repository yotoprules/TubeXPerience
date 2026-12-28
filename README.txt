TubeXPerience 0.21
==================

Setup
There are two ways to get TubeXPerience: the installer, TubeXPerience-<version>-setup.exe, or the .zip,
which you extract to any folder that it can write to.
The installer needs no administrator. It puts TubeXPerience in Local Settings\Application Data on
XP and in AppData\Local on newer Windows, for your Windows user only, because TubeXPerience keeps
its settings and logs in its own folder and updates itself there. Program Files does not allow that.
"Settings and logs" in the Start menu opens the folder. Uninstalling keeps your settings and
sign-in, unless you tick the box there. To take the settings of a .zip version along, copy its
TubeXPerience.ini to that folder.

1. Run TubeXPerience.exe. If yt-dlp or the player is missing, it
   offers to download them into this folder, 35 to 55 MB together with two small helpers. That needs up to 210 MB of
   disk space and takes a few minutes on a slow PC. The player is mpv on 64-bit Windows 10 and
   11, and MPlayer on all others. You can also put them there yourself: yt-dlp\yt-dlp.exe,
   mpv\mpv.exe and mplayer\mplayer.exe. MPlayer is also found in C:\mplayer.
   The helpers are qjs.exe, for age-restricted videos, and join.exe, for downloading videos. Until
   0.18 they were inside TubeXPerience.exe. To put them there yourself, extract helpers-<number>.zip
   from https://github.com/yotoprules/TubeXPerience/releases, and call its folder helpers.
2. With MPlayer: for Opus sound and for seeking, TubeXPerience makes a copy of MPlayer on the
   first start, called mplayer-opus4.exe, with a few bytes changed. Your mplayer.exe is not
   touched.

Newer versions of Windows
  TubeXPerience runs on Windows XP SP3 to Windows 11, and the same folder can be used on all of
  them. yt-dlp needs a different build for each, and TubeXPerience fetches the one that fits:
    Windows XP and Vista   yt-dlp_x86_winXP, from https://github.com/nicolaasjan/yt-dlp
    Windows 7, 8 and 8.1   yt-dlp_win7, from there too
    Windows 10 and 11      yt-dlp_win, from https://github.com/yt-dlp/yt-dlp
  If only the build for another Windows is there, TubeXPerience does not use it and offers the
  right one. The other one stays, so that the PC it belongs to can go on using it.
  The window follows the scaling that is set in Windows, such as 125% or 150%, and changes
  with it, also when you move it to a screen with another one. From 125% on, it gets larger
  pictures from YouTube, so that they stay sharp.

The list of videos
  At the start, and with the Home button, you get what YouTube recommends to you,
  or to anyone if you are not signed in. Click a video once to play it. The arrow keys,
  Page Up, Page Down and Enter work too.
  While you type into the search box, YouTube suggests searches. Click one, or go to it with the
  Down and Up keys and press Enter. Esc closes the list. What you type is sent to YouTube for that,
  without your account. Options has a switch for it.
  Above the results of a search are three lists to narrow them down: when a video was uploaded, how
  long it is or whether it is live now, and whether the most relevant or the most popular come first.
  They stay as they are for the next search, until you go to Home or another page.
  Lists and pictures come straight from YouTube. If a search fails that way,
  yt-dlp does it instead, which is slower and has no channel pictures.
  The right mouse button on a video, here, in a channel or in Up next, opens a
  menu: Play, Go to channel, Download, Play next, Add to queue, Copy video link, Copy title, Open in web browser. For a video
  of several channels, "Go to channel" opens the first one.

Subscriptions, Watch later, Playlists and History
  When you are signed in, there is a row of buttons above the videos. Recommended is what Home
  opens. Subscriptions shows the newest videos of the channels you follow, from new to old, and
  gets more while you scroll. Playlists shows all of yours. Click one to open it, and Back to
  return. History shows the videos that you watched last with your account, here or on another
  device, the newest first, and gets more while you scroll. A red line shows how far you got.
  Shorts are left out. Press History again to get the list anew. YouTube gives some accounts only
  about 15 videos there. With the website sign-in, see below, you get all of them.
  To put a video in a list, click it with the right mouse button. "Add to Watch later" does it
  at once. "Add to playlist..." shows your playlists, to tick the ones it should be in. Unticking
  takes it out. In Watch later and in your own playlists there is also "Remove from ...".
  These changes are made in your YouTube account. New playlists can't be made here.

What plays next
  When a video is over, the next one starts by itself. Up next, below the video, shows what follows:
  - In Watch later or any other playlist, the videos below the one you clicked, to the end of the list.
  - Everywhere else, similar videos. More of them load as you scroll down. The first one plays next.
    Live streams are passed over, and so are videos that you have already played, unless there is
    nothing else.
  Take the check mark off "Play the next video automatically" at the top of the panel, or in Options,
  if you don't want that. The video then stays open at its end until you press Back. Replay starts it
  again, and Next video or the N key goes on.
  Click a video in the panel to play it now. Videos that are private or deleted are passed over. After
  three in a row that can't be played, it stops.
  You can also make a queue. It plays before everything else. Click videos with the right mouse
  button, in a list or in Up next, and pick "Add to queue", or "Play next" to put one at the front.
  If no video is playing, pick "Start the queue" in the same menu. After the queue, a playlist goes on
  where it was. Remove, in the panel, takes a video out of the queue. The queue is gone when you
  close TubeXPerience.
  If you are writing a comment or a chat message when a video ends, the next one waits until you
  press N.

Downloading videos
  Press Download below a video that is playing, or click a video in a list with the right mouse
  button and pick "Download...". A window opens and asks YouTube what there is, which takes as long
  as starting a video. Then you can choose:
  - Video and sound, video only, or sound only.
  - Resolution, video codec and sound. At first they are what would be played.
  - The file type: MP4, MKV or WebM for videos, and MP3, OPUS, M4A or AAC for sound. WebM only
    holds VP9 or AV1 with Opus. The type that you pick is suggested again the next time.
  - The folder. It is used for this download only, unless you tick "Make this the default folder".
    Options has the default folder too. At first it is the one that Windows has for videos.
  YouTube has no MP3. It is made from the Opus sound, at 192 kbit/s, which takes a while on a slow
  PC. Everything else is only packed differently, so nothing gets worse.
  Opus in MP4 does not play in some older players. Take AAC for those, or MKV.
  The window can be minimized, and you can go on watching or start more downloads. Closing it stops
  the download. Until it is finished, the parts are in a folder that ends in .download. They need
  about twice the space of the video, for a short time.
  Live videos can be downloaded once they are over.
  The program that makes the files is join.exe, one of the helpers. TubeXPerience offers to
  download them if they are not there.

Subtitles
  Press Subtitles below a video that is playing, and pick a language. "(automatic)" is what YouTube
  has made from the speech by itself, so it has mistakes, and not every video has it. The button is
  grey if there is nothing. The key C switches subtitles on and off.
  The choice is kept for the next videos. If one does not have your language, you get the one that is
  spoken. Options has the language too, and the size of the text. Live videos have no subtitles here.
  Some letters, such as Japanese or Hindi, need the fonts for them, which XP has in Control Panel,
  Regional and Language Options, Languages.

Going on where you stopped
  Videos of 3 minutes and more continue where you stopped. The red line in a picture shows how
  far you got. The Home key goes back to the beginning, and so does "Play from the beginning"
  in the menu of the right mouse button.
  When you are signed in, videos that you play for more than 5 seconds are added to your YouTube
  history, with the time you got to, so that your phone or TV can go on from there, and the
  other way around. Options has a switch for each of the two, under History.
  The times are kept in Application Data\TubeXPerience\positions.txt on this PC.

Channels
  Type a name and press Channels instead of Search. Click a channel to open its
  page, with the banner, description, links and newest videos. The tabs show its Shorts,
  Live, Podcasts, Courses, Releases and Playlists, as far as it has them, and About has
  the whole description, all links and the details. Links open in your web browser.
  More entries load as you scroll down. Back or Esc goes back step by step.
  Subscribe at the top right needs you to be signed in, and uses the channel that you
  picked there. If you are subscribed, the button says Unsubscribe.
  Searching for channels does not use your account. The logs say whether subscribing
  worked, but not to which channel.

Signing in
  Press Sign in at the top right. TubeXPerience shows a code, as a TV does. On a phone
  or another PC, open the address it shows, type in the code and allow access. Google
  calls TubeXPerience "YouTube on TV". You never type a password into TubeXPerience.
  The top right then shows your picture, your name and "Signed in", and Home shows
  what YouTube recommends to you on a TV, the list that SmartTube uses. More videos
  load as you scroll down. Shorts and mixes are left out. The channel
  pictures of this list come a moment after the thumbnails. Their addresses are
  remembered for 30 days in Application Data\TubeXPerience\channel-pictures.txt.
  If your account has more than one channel, click your name to switch.
  Searching works as before and does not use your account. The videos you play here
  are added to your YouTube history, unless you switch that off in Options.
  The sign-in is kept for your Windows user on this PC, encrypted by Windows, in
  Application Data\TubeXPerience and not in this folder. So it survives a new version,
  each PC needs its own, and you can share this folder and the logs: neither has your
  name or your sign-in in it.
  Sign out removes it from this PC. To end it at Google too, open
  myaccount.google.com/connections. That may also sign out your TVs and SmartTube.

Options
  The Options button is at the top right of the start page.
  - Default resolution, and whether one that you pick during a video becomes the default.
  - Video codec: H.264, VP9 or AV1, see VP9, AV1 and the graphics card.
  - Sound codec: Opus or AAC.
  - Avoid 60 fps, and faster decoding with a slightly less clean picture. Both help slow PCs.
  - Continue long videos where you stopped, and add videos to your YouTube history, both on
    at first.
  - The folder for downloads.
  - Subtitles: whether to show them, in which language and how large. They are off at first.
  - Colors: light, dark, or as in Windows. Windows 10 and 11 have a setting for light or dark
    apps, and "As in Windows" follows it, also while TubeXPerience is open. On older versions of
    Windows it means light, but you can pick dark there too. The title bar, menus and message
    boxes then keep the colors of Windows.
  - Smooth scrolling, off at first. It follows the refresh rate of the monitor. While MPlayer plays a
    video it takes longer steps, to leave the processor to MPlayer.
  - Slide the full screen controls and the side panel in and out, on at first.
  - Toolbar with playback buttons in the taskbar, off at first, see below.
  - Fade to black when full screen begins or ends, off at first.
  - The Windows "Start Navigation" sound when you search or go somewhere, on at first.
    It is the one set for Windows Explorer in Sounds and Audio Devices.
  - Suggest searches while you type, on at first.
  - Skip sponsors automatically, off at first: the paid parts of a video are skipped, as
    reported by the users of SponsorBlock (https://sponsor.ajay.app). MPlayer, unlike mpv, can only
    start at certain points about 5 seconds apart, so the last seconds of a sponsor can
    remain, and very short ones are not skipped. To see a skipped part, go back into it
    with the Left key or the seek bar.
  - Show estimated dislikes, off at first: an estimate by Return YouTube Dislike
    (https://returnyoutubedislike.com) on the Dislike button. The real number is not public.
  While the last two are off, nothing is sent to those services. SponsorBlock gets the
  first 4 digits of a checksum of the video's id, not the id itself. Return YouTube
  Dislike gets the id. Both see your IP address, neither gets your account.
  Sponsor times: SponsorBlock data, CC BY-NC-SA 4.0.

The toolbar in the taskbar
  On Windows XP to 10, Options can add a small toolbar to the taskbar: open TubeXPerience, stop,
  previous, play or pause, and next. Rest the mouse on it to see the title, and to change the
  position and the volume. If TubeXPerience is closed, the television starts it.
  Windows 7 to 10 ask whether you want the toolbar. If it does not show up, and always on XP, click an
  empty part of the taskbar with the right mouse button, and pick Toolbars, TubeXPerience. If it is
  not in that menu yet, log off and on again. To move it, unlock the taskbar in the same menu.
  It is set up for your Windows user only and needs no administrator. If you have several copies of
  TubeXPerience, it starts the one that you used last with this option on. Before you delete a copy
  that you did not install, switch the option off there. Windows 11 has no such toolbars.

VP9, AV1 and the graphics card
  YouTube has H.264 up to 1080p, and VP9 and AV1 up to 4K. These look better at the same
  resolution or need less data, but take more work to decode. With VP9 or AV1 in Options,
  resolutions up to 2160p60 are in the list next to the volume. If a video does not have
  the codec that you picked, the next best is used: VP9 for AV1, and H.264 after that.
  They need 64-bit Windows 10 or 11, where mpv plays all videos. If it is missing, TubeXPerience
  offers to download it (30 MB, 120 MB on the disk) into the mpv folder. It is mpv 0.41 from
  https://sourceforge.net/projects/mpv-player-windows. Current versions of mpv do not run on
  older Windows. There these options are grey, and MPlayer plays H.264.
  mpv decodes on the graphics card if that can do it for the codec, and otherwise on the
  processor. The line under the controls then says "decoded by the graphics card". AV1 needs
  a fairly new card, such as a GeForce RTX 30, a Radeon RX 6000 or newer. VP9 and H.264 work
  with many older ones.
  Live videos have VP9 or AV1 only now and then. YouTube makes them for some, and many, such as those of
  news channels, only have H.264, which is then used.
  If the picture is not right, switch off "Decode on the graphics card" in Options.
  If YouTube refuses the VP9 or AV1 video, H.264 is used. If mpv is not there or does not work,
  MPlayer plays the videos, if you have it.

Updates of yt-dlp, the player and the helpers
  About 20 seconds after the start, once a day, TubeXPerience asks GitHub for the version of the
  newest yt-dlp for your Windows (see Newer versions of Windows). If yours is older it asks
  whether to update. If you say no, it does not offer that version again. Options has a switch
  for this, and Check now, which always tells you the result. Nothing is downloaded before you
  say yes. While a download runs, the button there says Stop download.
  Where MPlayer is used, it has to be build 38677 of March 9, 2025, because the changes for
  Opus, seeking and sync only fit that one. A different one is offered to be replaced by it,
  never by a newer one. It comes from https://sourceforge.net/projects/mplayer-win32, without
  mencoder.exe.
  The helpers in the helpers folder have to be the ones that belong to this version of
  TubeXPerience. If they are missing or different, for example after an update, it offers the right
  ones, 2 MB from https://github.com/yotoprules/TubeXPerience. If you say no, it asks again when you
  need them. Those that 0.18 has put next to TubeXPerience.exe are used as long as they are right.
  An old MPlayer in the mplayer folder is kept as mplayer-old. One in C:\mplayer is not touched.
  Every download is checked before the old program is replaced, and unpacking waits until no
  video is playing. After an installation, the addresses of these programs in the .ini
  are emptied.

Updates of TubeXPerience
  Once a day, TubeXPerience also asks GitHub whether there is a newer TubeXPerience
  (https://github.com/yotoprules/TubeXPerience), and asks you before it downloads anything. The
  new one takes the place of TubeXPerience.exe and README.txt, and runs once you start it again.
  Your settings, sign-in and logs stay. After "No" you are not asked about that version again,
  but Check now in Options still offers it. Options also has a switch for this.

Keys while playing
  Space        pause / play
  Left, Right  10 seconds back / forward
  Up, Down     volume
  Home         back to the beginning
  +, -         faster / slower
  F            full screen (or double-click the video)
  N            next video, from the queue or the playlist
  C            subtitles on / off
  The keyboard's media keys play, pause and stop, and go to the next and the previous video, also
  while you use another program. Previous goes back to the beginning first, and within the first 5
  seconds to the video you watched before. Windows 8.1 and newer show the video in their media box,
  as with a browser. On older versions of Windows, TubeXPerience takes these keys while a video is
  open, so other players don't get them until you press Back.
  Live videos play what is happening now and have no seek bar. With MPlayer, one that was paused for
  long goes on with what is happening then.
  While a video is loading or has to wait for more data, a ring of dots turns in the middle of it.
  On the seek bar, red is what you have watched and grey is what has been loaded already. A gap
  marks the beginning of a chapter, if the video has them. On a short bar, gaps too close to the
  one before are left out. Hold the mouse over the bar to see the time and the name of the chapter.
  Move the mouse near the bottom in full screen to show the controls.
  The list next to the volume sets the resolution, and is remembered (see Options). Only
  those that the video really has are listed.
  The list below the Info button sets the speed, from 0.25x to 2x. The sound keeps its pitch. It
  stays for the next videos until you close TubeXPerience. Live videos always play at 1x. Faster
  means more work: if a slow PC leaves out pictures, pick a lower resolution.
  In the narrowest windows there is no room for the list, but the keys work.
  Videos made at 60 fps have no 30 fps version above 480p. They play at 480p unless
  you pick 720p60 or 1080p60 yourself, which is remembered too. With Avoid60fps=0
  in TubeXPerience.ini, 60 fps is used whenever it is the best fit.
  The right end of the status bar shows the codec, size and bit rate of the video
  and sound, and the views. The bit rates are what YouTube states for the
  whole stream, not a live measurement.
  Esc          leave full screen, then close the panel, then back to the results

Next to the video
  Info, Up next and Comments open a panel on the right, also in full screen. Press
  the button again, X or Esc to close it. The mouse wheel or Page Up and Page Down scroll it.
  Info shows the title, views, date, likes, channel (or channels) and full description. Click a time in
  the description to go there, the channel to open its page, or a link to open it.
  Links to YouTube videos play here, other links open in your web browser.
  The buttons above it subscribe to the channel, copy the video's link, and add the video to
  Watch later or your playlists. If several channels made the video, Subscribe... shows them all.
  Those with a check mark are the ones you are subscribed to, and a click on one ends that.
  Up next shows similar videos, or the rest of the playlist. See "What plays next" above.
  Comments start with the top ones, or press Newest first. Click "12 replies" to read
  the replies. A reply to another reply is shown below that one, if it starts with the name of
  the person it answers. YouTube does not say it for the others, so they stand below the comment.
  Emoji are shown in titles and comments. Ones newer than Unicode 16 are left out, and so are emoji in Arabic and Hebrew texts.
  Click the name or picture of someone who wrote a comment to open their channel. Back
  returns to the video, at the same place in it.

Live chat
  While a video is live, the Comments button is called Live chat and shows the chat as it goes on.
  Names are green for members of the channel, blue for moderators and on yellow for the owner.
  Paid messages have the color that YouTube gives them. A channel's own emoji are shown as their
  names, such as :wave:.
  Scroll up to read older messages. The list then stays where it is until you press Newest messages.
  YouTube leaves some messages out, as on its website. All messages shows those too.
  To write, sign in, type at the bottom and press Enter or Send. Everybody can see it. If YouTube
  does not take a message, the reason is shown above your text. Some chats are only for subscribers
  or members, or let you write only now and then.
  YouTube refuses most chat messages from a sign-in with a code. Send then becomes Set up, for the
  sign-in of YouTube's website, see below. There you can also open the chat in your browser instead.
  The chat only uses the internet while it is open. Replays of old chats are not shown.

Age-restricted videos
  YouTube shows these only to accounts that it knows to be of age. When a video turns out to be
  age-restricted and you are signed in, TubeXPerience asks for it once more with your account. All
  other videos are still asked for without it. If YouTube refuses, confirm your age on its website,
  signed in with the same account, and try again. With a website sign-in, see below, TubeXPerience
  tries that too.
  The first one takes longer, because a part of YouTube's player has to be worked out: almost a
  minute on a Pentium 4. That is only needed again when YouTube changes its player, every few days
  or weeks. The program for that is qjs.exe, one of the helpers, which TubeXPerience offers to
  download if they are not there. What it has worked out is next to it, in up to three files named
  qjs-....cache. You can delete those at any time.
  The similar videos next to such a video are those that YouTube shows at its end on other websites.

Website sign-in
  Some things, such as live chat messages and the whole watch history, need the sign-in of YouTube's
  website. TubeXPerience can use the one of a browser, if you copy its cookies over once. Click your
  name at the top right and choose Website sign-in, or press Set up in the live chat.
  1. On any PC with a current browser, install an add-on that saves cookies as a cookies.txt file, and
     allow it in private windows. Take one that keeps them on your PC: whoever gets them can use your
     account.
  2. Open a private window and sign in at youtube.com with the same Google account as here.
  3. Save the cookies of youtube.com with the add-on. Then close the private window without signing
     out, because signing out, or going on in it, can end these cookies.
  4. Press Open file in TubeXPerience, or paste the text of the file, and delete the file afterwards.
  The cookies are encrypted by Windows for your Windows user on this PC, so each PC needs them once,
  and they are sent only to YouTube. If YouTube ends them after some time, copy them again.
  Remove deletes them, and Sign out does too. To end that sign-in at Google as well, open
  myaccount.google.com/device-activity.

Likes and writing comments
  These need you to be signed in, and use the channel that you picked at the top right.
  Everybody can see your comments, so read them once more before you press the button.
  Press Like or Dislike again to take it back. The number on Like is the video's likes.
  The button only changes once YouTube has confirmed it. Until then it shows dots.
  To like a comment, press Like below it. Press Liked to take it back.
  To answer someone, press Reply below the comment. You write in the box at the bottom.
  If YouTube refuses a comment, the reason is shown above the text and your text is kept.
  The logs say whether it worked, but not what you wrote.

You can also paste a YouTube link into the search box.

If something goes wrong
  YouTube sometimes refuses a new link for a few seconds. TubeXPerience waits, then
  asks for new links, and uses AAC sound if Opus stays refused, also in the middle
  of a video. The line under the controls shows which one you hear.
  The logs folder has one log per run, named after the PC and the time. It
  starts with the PC's name, Windows version, processor, memory, graphics card,
  screen and BIOS. Stream links are left out, but your search words are in it.
  No sound: set Audio=234,233 in TubeXPerience.ini to use AAC.
  Sound but no picture on Windows XP to 8: some old graphics cards refuse Direct3D.
  TubeXPerience notices that, plays on with DirectDraw or OpenGL, and keeps what worked
  as VideoOutput in TubeXPerience.ini. Delete that line to have it try again.
  Boxes instead of Japanese, Chinese or Korean titles: install the East Asian
  language files in Control Panel > Regional and Language Options > Languages.

1080p
  Your graphics card must be able to show it, and the processor to decode it. If
  the card refuses the full size, TubeXPerience tries again with a smaller picture.

Building
  src/build.sh cross-compiles on Linux with MinGW-w64 GCC (Ubuntu package
  g++-mingw-w64-i686). src/mbedtls holds the parts of mbed TLS 4.1.2 that are
  needed for secure connections, because Windows XP's own are too old for YouTube.
  Its license is in src/mbedtls/LICENSE.
  The emoji pictures are Google's Noto Emoji (Apache License 2.0,
  https://github.com/googlefonts/noto-emoji). src/art has the scripts that prepare
  them and the icons.
  src/installer.nsi makes the installer with NSIS 3 (Ubuntu package nsis).

License
  Copyright (C) 2026 yotoprules, https://github.com/yotoprules/TubeXPerience
  TubeXPerience is free software under the GNU General Public License, version 3,
  with an added term about credit, and comes without any warranty. See LICENSE and
  COPYRIGHT.txt. Parts made by others are listed in THIRD-PARTY.txt.
