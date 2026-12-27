// The menu for the right mouse button on a video, channel or playlist, in every list.
// Part of the window, included once, by main.cpp.

static void CopyText(const Str& s) {
    if (!OpenClipboard(g_main)) { Status(L"Another program is using the clipboard. Please try again."); return; }
    EmptyClipboard();
    HGLOBAL mem = GlobalAlloc(GMEM_MOVEABLE, (s.size() + 1) * sizeof(wchar_t));
    if (mem) {
        memcpy(GlobalLock(mem), s.c_str(), (s.size() + 1) * sizeof(wchar_t));
        GlobalUnlock(mem);
        if (!SetClipboardData(CF_UNICODETEXT, mem)) { GlobalFree(mem); mem = NULL; }
    }
    CloseClipboard();
    Status(mem ? L"Copied: " + s : Str(L"This could not be copied."));
}

static Str VideoLink(const Str& id) { return L"https://www.youtube.com/watch?v=" + id; }

static void OpenWeb(const Str& address) {
    if (address.compare(0, 7, L"http://") != 0 && address.compare(0, 8, L"https://") != 0) return;
    if ((INT_PTR)ShellExecuteW(g_main, L"open", address.c_str(), NULL, NULL, SW_SHOWNORMAL) <= 32)
        Status(L"Windows has no browser for this link.");
}

static void OpenVideo(const Video& v) {
    if (v.isChannel) OpenChannel(v);
    else if (v.isPlaylist) OpenPlaylist(v);
    else if (g_playerView && ShowsNext() && PlayFromPanel(v.id)) return;
    else { TakeListed(v); Play(v.id, v.title); }
}

// at: on the screen. from: the entry, which is copied because the list can change while the menu is open.
static void VideoMenu(const Video& from, POINT at) {
    enum { OPEN = 1, RESTART, CHANNEL, LINK, TITLE, WEB, DOWNLOAD };
    Video v = from;
    v.thumb.bitmap = v.avatar.bitmap = NULL;
    const wchar_t* kind = v.isChannel ? L"channel" : v.isPlaylist ? L"playlist" : L"video";
    Str link = v.isChannel ? L"https://www.youtube.com/channel/" + v.id :
               v.isPlaylist ? L"https://www.youtube.com/playlist?list=" + v.id : VideoLink(v.id);
    HMENU menu = CreatePopupMenu();
    int start = StartOf(v);            // where the user stopped
    AppendMenuW(menu, MF_STRING, OPEN, v.isChannel || v.isPlaylist ? (Str(L"&Open ") + kind).c_str() :
                start ? (L"&Play from " + Clock(start)).c_str() : L"&Play");
    if (start) AppendMenuW(menu, MF_STRING, RESTART, L"Play from the &beginning");
    SetMenuDefaultItem(menu, OPEN, FALSE);
    if (!v.isChannel) AppendMenuW(menu, MF_STRING | (v.isPlaylist && v.channelId.empty() ? MF_GRAYED : 0), CHANNEL, L"&Go to channel");
    if (!v.isChannel && !v.isPlaylist) AppendMenuW(menu, MF_STRING | (v.duration == L"Live" ? MF_GRAYED : 0), DOWNLOAD, L"&Download...");
    Str shown = ShownList();
    if (!v.isChannel && !v.isPlaylist) { AddQueueMenu(menu, v); AddListMenu(menu); }
    AppendMenuW(menu, MF_SEPARATOR, 0, NULL);
    AppendMenuW(menu, MF_STRING, LINK, (Str(L"&Copy ") + kind + L" link").c_str());
    AppendMenuW(menu, MF_STRING, TITLE, v.isChannel ? L"Copy &name" : L"Copy &title");
    AppendMenuW(menu, MF_STRING, WEB, L"Open in web &browser");
    int pick = TrackPopupMenu(menu, TPM_RETURNCMD | TPM_NONOTIFY | TPM_RIGHTBUTTON, at.x, at.y, 0, g_main, NULL);
    DestroyMenu(menu);
    switch (pick) {
    case OPEN: OpenVideo(v); break;
    case RESTART: g_fromStart = true; OpenVideo(v); break;
    case CHANNEL:
        if (v.channelId.empty()) OpenChannelByVideo(v.id, v.channel);
        else OpenChannelById(FromUtf8(v.channelId), v.channel);
        break;
    case DOWNLOAD: SaveVideo(v.id, v.title); break;
    case LINK: CopyText(link); break;
    case TITLE: CopyText(NoEmoji(v.title)); break;
    case WEB: OpenWeb(link); break;
    default: QueueMenuPick(pick, v); ListMenuPick(pick, v, shown);
    }
}
