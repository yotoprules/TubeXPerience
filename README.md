# <img src="docs/images/icon.png" width="40" alt=""> TubeXPerience

A lightweight YouTube program for Windows XP and newer, made with early 2000s hardware in mind. It is written in C++ with plain Win32 and has no browser engine, so a Pentium 4 with 512 MB of memory is enough.

[**Download for Windows**](https://github.com/yotoprules/TubeXPerience/releases/latest)

![TubeXPerience on Windows XP with recommended videos, next to the system properties: Service Pack 3, Pentium 4 at 2.80 GHz, 504 MB of RAM](docs/images/windows-xp.png)

*A real Pentium 4 PC with Windows XP. The playback buttons in the taskbar belong to TubeXPerience too.*

TubeXPerience is not made or endorsed by YouTube or Google.

## What it does

**Watching**

- Plays videos and live streams, from 144p to 1080p, and up to 4K with VP9 or AV1 on 64-bit Windows 10 and 11
- Shows subtitles and chapters, and plays at 0.25x to 2x speed
- Goes on with the next video, a playlist or your own queue
- Continues long videos where you stopped
- Saves videos as MP4, MKV or WebM, or only the sound, for example as MP3
- Skips sponsors with SponsorBlock and shows estimated dislikes, if you turn that on

**Your account**

- Signs in with a code, like a TV, so you never type your password into it
- Shows your recommendations, subscriptions, playlists, Watch later and watch history
- Lets you like, comment, reply, subscribe and write in live chats
- Plays age-restricted videos, if your account is allowed to see them

**On your PC**

- Looks like Windows XP in Luna Blue, Olive Green or Silver, or like the dark Zune theme
- Zooms videos, comments and chat with Ctrl and the mouse wheel, and stays sharp when Windows is scaled to 125% or more
- Works with media keys, and has an optional toolbar for the taskbar on Windows XP to 10
- Updates itself, after asking you

## Setup guide

You need Windows XP SP3 or newer, up to Windows 11, and a processor with SSE2, such as a Pentium 4. An administrator account isn't needed.

### 1. Install TubeXPerience

Get one of these from the [newest release](https://github.com/yotoprules/TubeXPerience/releases/latest).

| File | How to start it |
|---|---|
| `TubeXPerience-<version>-setup.exe` | Run it. Windows may warn about an unknown publisher, because the program isn't signed |
| `TubeXPerience-<version>.zip`, without installing | Extract it to a folder that you can write to, and run `TubeXPerience.exe` |

If the old PC can't open GitHub, download the file on another one and copy it over.

### 2. Let it download the player

At the first start, TubeXPerience offers to download what it needs to find and play videos. That is 35 to 55 MB, takes up to 210 MB on the disk, and can take a few minutes on a slow PC.

| Windows | Finds the videos | Plays them |
|---|---|---|
| XP and Vista | [yt-dlp for XP](https://github.com/nicolaasjan/yt-dlp) | [MPlayer](https://sourceforge.net/projects/mplayer-win32/) |
| 7, 8 and 8.1 | [yt-dlp for Windows 7](https://github.com/nicolaasjan/yt-dlp) | MPlayer |
| 10 and 11 | [yt-dlp](https://github.com/yt-dlp/yt-dlp) | [mpv](https://mpv.io), or MPlayer on 32-bit Windows |

### 3. Sign in, if you like

Press **Sign in**, open the address it shows on your phone or another PC, and type in the code. Google calls TubeXPerience "YouTube on TV" there.

You can search and watch without an account too.

## Keys

| While a video plays | |
|---|---|
| Space | Pause or play |
| Left, Right | 10 seconds back or forward |
| Up, Down | Volume |
| Home | Back to the beginning |
| +, - | Faster or slower |
| F, or double-click | Full screen |
| N | Next video |
| C | Subtitles on or off |
| T | Large video, or the page with the comments |
| Ctrl with the wheel, plus or minus | Videos, comments and chat larger or smaller |
| Esc | Leave full screen, close the panel, then go back to the list |

Right-click a video in a list to download it, add it to the queue or a playlist, or open its channel.

Everything else is in the [manual](docs/manual.md).

## Good to know

- On a slow PC, stay at 480p or lower and keep **Avoid 60 fps** on in Options. Both are set that way at first.
- VP9, AV1 and decoding on the graphics card need 64-bit Windows 10 or 11. Older versions play H.264, up to 1080p.
- Most live chats refuse messages from a sign-in with a code, and some accounts only get about 15 videos of their watch history. The [website sign-in](docs/manual.md#website-sign-in) solves both.
- The first age-restricted video can take almost a minute to start on a Pentium 4. Later ones are faster.
- YouTube changes often. If videos stop playing, press **Check now** in Options to look for updates.

## Privacy

TubeXPerience has no ads, trackers or server of its own. It talks to YouTube, and to these:

| Service | When |
|---|---|
| GitHub | Once a day, to look for a new TubeXPerience or yt-dlp. You can turn both off in Options |
| GitHub and SourceForge | To download programs, after you say yes |
| [SponsorBlock](https://sponsor.ajay.app) | Only if you turn on **Skip sponsors automatically** |
| [Return YouTube Dislike](https://returnyoutubedislike.com) | Only if you turn on **Show estimated dislikes** |

What you type into the search box is sent to YouTube for suggestions, without your account. Videos you play are added to your YouTube history when you are signed in. Options has a switch for each.

Your sign-in is encrypted by Windows for your user account and stays on your PC. The logs don't contain it, but they do contain your search words, and your PC's name and hardware.

## Reporting a problem

[Open an issue](https://github.com/yotoprules/TubeXPerience/issues) and say what you did, what happened and your version of Windows. The newest file in the `logs` folder helps a lot. In the Start menu, **Settings and logs** opens the folder that it is in. Remove search words you don't want to share, and never post your cookies.

## Building

On Ubuntu:

```sh
sudo apt install g++-mingw-w64-i686 g++-mingw-w64-x86-64
src/build.sh
```

This makes `TubeXPerience.exe` next to `README.txt`. The script stops if the program uses a function that Windows XP doesn't have.

The second compiler is only for the taskbar toolbar in `src/toolbar`, because a 64-bit Windows Explorer needs a 64-bit DLL. Both DLLs become part of `TubeXPerience.exe`.

`src/build-helpers.sh` makes two helper programs, `qjs.exe` for age-restricted videos and `join.exe` for saving videos. TubeXPerience downloads them by itself, and only accepts the ones whose checksums are in `src/helpers.h`.

How a version is published is in [release/README.md](release/README.md).

## Licence

Copyright (C) 2026 yotoprules. [GNU General Public License version 3](LICENSE), with an [added term](COPYRIGHT.txt): anything you build from TubeXPerience must credit it.

You are welcome to make your own version under your own name. Please also credit this repository on its main page or website.

Parts made by others keep their own licences, see [THIRD-PARTY.txt](THIRD-PARTY.txt).
