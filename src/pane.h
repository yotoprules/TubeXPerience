// The task pane at the left, as in Windows XP's folders: the pages, what can be done with the selected video, and
// what is known about it. An open channel has a box here too. It can be folded to a narrow strip, separately for the lists and for the video page.
// Part of the window, included once, by main.cpp, after lists.h and menu.h.
//
// What is in it is put together each time that it is drawn, see BuildPane. To add a line: a number in PaneCmd, a
// PaneLine in BuildPane, and what it does in PanePress.

enum PaneCmd { TASK_NONE, TASK_FOLD, TASK_BOX, TASK_PAGE = 10, TASK_START = 20, TASK_SIGN_IN, TASK_PLAY, TASK_NEXT, TASK_LATER,
               TASK_LISTS, TASK_DOWNLOAD, TASK_CHANNEL, TASK_LINK, TASK_LARGE, TASK_SUBSCRIBE, TASK_TAB = 40 };
enum { BOX_LISTS, BOX_TASKS, BOX_DETAILS, BOX_CHANNEL, PANE_BOXES, HOVER_MS = 400 };
static const wchar_t* const PANE_TITLES[PANE_BOXES] = { L"Videos", L"Video Tasks", L"Details", L"Channel" };
static const int PANE_ORDER[PANE_BOXES] = { BOX_LISTS, BOX_CHANNEL, BOX_TASKS, BOX_DETAILS };      // from the top
static const Px PANE_OPEN = { 209 }, PANE_SHUT = { 22 };

struct PaneLine { RECT at; int cmd, box, icon; Str text; bool on, off; };
static std::vector<PaneLine> g_paneLines;
static RECT g_paneBodies[PANE_BOXES];
static int g_paneOut[PANE_BOXES];      // how much of it is still, or already, under the title
static int g_paneHot = TASK_NONE, g_paneAt = -1;      // the line under the mouse, and the one for the keyboard
static bool g_paneOn[2] = { true, false }, g_boxShut[PANE_BOXES];   // g_paneOn: for the lists, and for the video page
static Slide g_boxSlide[PANE_BOXES] = { { 200 }, { 200 }, { 200 }, { 200 } };        // a box that opens or closes
static bool g_paneLeaving, g_paneView;  // g_paneView: whether that is the one of the video page
static HBITMAP g_paneStill;            // what it looks like while it slides
static int g_paneScroll, g_paneHigh, g_paneWheel;
static Str g_paneFor;                  // what it was drawn for, see PaneCheck

static bool PaneOpen() { return g_paneOn[g_playerView]; }
static bool PaneDrawnOpen() { return PaneOpen() || g_paneLeaving; }
static int PaneWidth() { return PaneDrawnOpen() ? PANE_OPEN : PANE_SHUT; }

// Its left edge. What is left of it out there, when it is folded, is as wide as the strip that takes its place.
static int PaneX() {
    if (g_paneSlide.on && g_paneView != g_playerView) g_paneSlide.on = g_paneLeaving = false;
    return g_paneSlide.on && !g_movePane.on ? -(int)((PANE_OPEN - PANE_SHUT) * (1 - g_paneSlide.now) + 0.5) : 0;
}

static void ReadPane() {
    g_paneOn[0] = Ini(L"Window", L"TaskPane", L"1") != L"0";
    g_paneOn[1] = Ini(L"Window", L"TaskPaneVideo", L"0") != L"0";
    Str shut = Ini(L"Window", L"TaskPaneShut", L"");
    for (int i = 0; i < PANE_BOXES; i++) g_boxShut[i] = shut.find((wchar_t)(L'1' + i)) != Str::npos;
}

static void FoldPane() {
    bool& on = g_paneOn[g_playerView];
    on = !on;
    if (!on) SetFocus(g_playerView ? g_video : g_list);
    WritePrivateProfileStringW(L"Window", g_playerView ? L"TaskPaneVideo" : L"TaskPane", on ? L"1" : L"0", g_ini.c_str());
    if (g_animate) {
        bool room = g_paneLeaving;     // it was on its way out and turns back
        SlideTo(&g_paneSlide, on);
        g_paneView = g_playerView;
        g_paneLeaving = !on;
        if (!on || room) return;       // the rest when it has gone, see PaneMoves
    }
    g_paneScroll = 0;
    Layout();
    InvalidateRect(g_pane, NULL, FALSE);
    if (g_playerView) SetTimer(g_main, TIMER_REDRAW, 700, NULL);
}

// The video that the tasks are for.
static const Video* PaneVideo() {
    if (g_playerView) return g_now.id.empty() ? NULL : &g_now;
    return g_selected >= 0 && g_selected < (int)g_videos.size() ? &g_videos[g_selected] : NULL;
}

static bool PaneChannelHere() { return g_channelOpen && !g_playerView; }

static Str PaneState() {
    const Video* v = PaneVideo();
    Str s = Num(g_page) + (g_searched ? L"s" : L"") + (AccountSignedIn() ? L"a" : L"") + (g_channelOpen ? L"c" : L"") + (g_playerView ? L"p" + g_playTitle : Str());
    if (PaneChannelHere()) {
        s += g_ch.name + FromUtf8(g_ch.page.info) + g_ch.preview + g_ch.links + Num(g_ch.tab) + g_ch.playlistId + Num(g_ch.photo.state);
        s += Num(Subscribed() | (g_subBusy && g_subId == g_ch.id) << 1 | g_subBusy << 2 | g_ch.pageHere << 3);
        for (int t = 0; t < TAB_COUNT; t++) s += g_ch.tabs[t].here ? L"1" : L"0";
    }
    return v ? s + v->id + v->title + v->views + v->age : s;
}

// Called whenever another video may have been selected. Draws the pane again if it has.
static void PaneCheck() {
    if (!g_pane || !IsWindowVisible(g_pane)) return;
    Str now = PaneState();
    if (now == g_paneFor) return;
    g_paneFor = now;
    InvalidateRect(g_pane, NULL, FALSE);
}

static int PaneRow() { return High(16) + S(4); }
static int PaneHead() { return High(16) + S(9); }

// A text that is too long for the line goes on below it.
static void AddLine(HDC dc, int* y, int box, int cmd, int icon, const Str& text, bool on = false, bool off = false) {
    RECT t = { 0, 0, PANE_OPEN - S(69), 0 };
    SelectObject(dc, on ? g_bold : g_font);
    DrawTextW(dc, text.c_str(), -1, &t, DT_WORDBREAK | DT_NOPREFIX | DT_CALCRECT);
    int more = t.bottom - TextHeight(dc);
    PaneLine l = { { S(18), *y, PANE_OPEN - S(18), *y + PaneRow() + more }, cmd, box, icon, text, on, off };
    g_paneLines.push_back(l);
    *y += PaneRow() + more;
}

// The texts about the selected video. Returns where they end.
static int PaneDetails(HDC dc, const Video& v, int y, bool draw) {
    int x = S(25), w = PANE_OPEN - S(47);
    SetTextColor(dc, ColorOf(SHADE_TEXT));
    SelectObject(dc, g_bold);
    y += Paragraph(dc, g_playerView ? g_playTitle : v.title, x, y, w, 4, draw);
    SelectObject(dc, g_font);
    Str by = g_playerView && !g_playChannel.empty() ? g_playChannel : v.channel;
    if (!by.empty()) y += Paragraph(dc, by, x, y, w, 2, draw);
    y += S(5);
    Str length = g_playerView && g_length > 0 && !g_live ? Clock(g_length) : v.duration, all;
    if (!length.empty()) all = length == L"Live" || (g_playerView && g_live) ? Str(L"Live now\n") : (v.isPlaylist && !g_playerView ? Str() : Str(L"Length: ")) + length + L"\n";
    if (!v.views.empty()) all += (v.views.size() > 6 && v.views.compare(v.views.size() - 6, 6, L" views") == 0 ? L"Views: " + v.views.substr(0, v.views.size() - 6) : v.views) + L"\n";
    if (!v.age.empty()) all += L"Uploaded: " + v.age + L"\n";
    if (!v.isChannel && !v.isPlaylist && WatchedPercent(v)) all += L"Watched: " + Num(WatchedPercent(v)) + L"%\n";
    // Each with some room above it
    for (size_t from = 0, to; (to = all.find(L'\n', from)) != Str::npos; from = to + 1)
        y += Paragraph(dc, all.substr(from, to - from), x, y, w, 2, draw) + S(5);
    return all.empty() ? y : y - S(4);
}

// The same for the open channel, or for a playlist of the user's own.
static int PaneChannel(HDC dc, int y, bool draw) {
    int x = S(25), w = PANE_OPEN - S(47), top = y, side = g_ch.own ? 0 : HEAD_PHOTO + S(8);
    if (side && draw) {
        PhotoOn(Look().body);
        HDC mem = CreateCompatibleDC(dc);
        DrawPicture(dc, mem, &g_ch.photo, x, y, HEAD_PHOTO, HEAD_PHOTO, HEAD_PHOTO / 2, Look().body);
        DeleteDC(mem);
    }
    SetTextColor(dc, ColorOf(SHADE_TEXT));
    SelectObject(dc, g_bold);
    y += Paragraph(dc, g_ch.name, x + side, y, w - side, 3, draw) + S(1);
    SelectObject(dc, g_font);
    Str info = Plain(FromUtf8(g_ch.page.info));
    // What is in one line above the videos has a line for each part here.
    for (size_t at; (at = info.find(L'\x2022')) != Str::npos; ) {
        size_t from = at, to = at + 1;
        while (from && info[from - 1] == L' ') from--;
        while (to < info.size() && info[to] == L' ') to++;
        info.replace(from, to - from, L"\n");
    }
    if (!info.empty()) y += Paragraph(dc, info, x + side, y, w - side, 4, draw);
    if (side && y < top + HEAD_PHOTO) y = top + HEAD_PHOTO;
    if (!g_ch.preview.empty() && g_ch.playlistId.empty()) { y += S(7); y += Paragraph(dc, g_ch.preview, x, y, w, 4, draw); }
    return y + S(7);
}

// From the title to the first line.
static int PaneTop(int box) { return S(box == BOX_DETAILS || box == BOX_CHANNEL ? 16 : 7); }

static void BuildPane(HDC dc, int high) {
    g_paneLines.clear();
    int y = S(12) - g_paneScroll, r = PANE_OPEN - S(12);
    const Video* v = PaneVideo();
    for (int n = 0; n < PANE_BOXES; n++) {
        int box = PANE_ORDER[n];
        SetRectEmpty(&g_paneBodies[box]);
        if (box == BOX_CHANNEL ? !PaneChannelHere() : box && !v) continue;
        PaneLine head = { { S(12), y, r, y + PaneHead() }, TASK_BOX + box, box, -1, box == BOX_CHANNEL && g_ch.own ? L"Playlist" : PANE_TITLES[box], false, false };
        g_paneLines.push_back(head);
        y += PaneHead();
        const Slide& slide = g_boxSlide[box];
        if (!g_boxShut[box] || slide.on) {
            int top = y;
            size_t first = g_paneLines.size();
            y += PaneTop(box);
            if (box == 0) {
                if (AccountSignedIn()) for (int i = 0; i < PAGE_COUNT; i++)
                    AddLine(dc, &y, box, TASK_PAGE + i, IconOf(PAGES[i].button), PAGES[i].button, i == g_page && !g_channelOpen && !g_playerView);
                else {
                    AddLine(dc, &y, box, TASK_START, ICON_VIDEOS, L"Recommended", !g_searched && !g_channelOpen && !g_playerView && !g_signing);
                    AddLine(dc, &y, box, TASK_SIGN_IN, ICON_SIGN_IN, L"Sign in for more");
                }
            } else if (box == BOX_CHANNEL) {
                y = PaneChannel(dc, y, false);
                if (!g_ch.own) {
                    bool wait = g_subBusy && g_subId == g_ch.id;
                    const wchar_t* name = Subscribed() ? L"Unsubscribe" : L"Subscribe";
                    AddLine(dc, &y, box, TASK_SUBSCRIBE, IconOf(name), wait ? L"Wait..." : name, false, !g_ch.pageHere || g_subBusy);
                    for (int t = 0; t < TAB_COUNT; t++) if (g_ch.tabs[t].here)
                        AddLine(dc, &y, box, TASK_TAB + t, IconOf(TAB_NAMES[t]), TAB_NAMES[t], t == g_ch.tab && g_ch.playlistId.empty());
                }
            } else if (box == BOX_TASKS) {
                bool plain = !v->isChannel && !v->isPlaylist, live = v->duration == L"Live" || (g_playerView && g_live);
                if (!g_playerView) AddLine(dc, &y, box, TASK_PLAY, v->isChannel ? ICON_CHANNEL : v->isPlaylist ? ICON_PLAYLISTS : ICON_PLAY,
                    v->isChannel ? L"Open this channel" : v->isPlaylist ? L"Open this playlist" : StartOf(*v) ? L"Go on with this video" : L"Play this video");
                if (!g_playerView && plain) AddLine(dc, &y, box, TASK_NEXT, ICON_SKIP, L"Play it next");
                if (plain) {
                    AddLine(dc, &y, box, TASK_LATER, ICON_NEWEST, L"Save to Watch later");
                    if (g_playerView) AddLine(dc, &y, box, TASK_LISTS, ICON_PLAYLISTS, L"Add to a playlist");
                    AddLine(dc, &y, box, TASK_DOWNLOAD, ICON_DOWNLOAD, L"Download it", false, live);
                }
                if (!v->isChannel) AddLine(dc, &y, box, TASK_CHANNEL, ICON_CHANNEL, L"Go to the channel", false, v->isPlaylist && v->channelId.empty());
                AddLine(dc, &y, box, TASK_LINK, ICON_LINK, L"Copy the link");
            } else y = PaneDetails(dc, *v, y, false);
            y += S(10);
            // On its way, what is in it comes out from under the title.
            int out = slide.on ? (int)((y - top) * (1 - slide.now) + 0.5) : 0;
            y -= out;
            for (size_t i = first; out && i < g_paneLines.size(); i++) OffsetRect(&g_paneLines[i].at, 0, -out);
            g_paneOut[box] = out;
            SetRect(&g_paneBodies[box], S(12), top, r, y);
        }
        y += S(15);
    }
    // At the lower end, what folds the whole pane.
    y = y + S(24) > high ? y : high - S(24);
    PaneLine fold = { { r - S(18), y, r, y + S(18) }, TASK_FOLD, 0, -1, Str(), false, false };
    g_paneLines.push_back(fold);
    g_paneHigh = y + S(24) + g_paneScroll;
}

static bool BoxesOnTheirWay() { return g_paneSlide.on || g_boxSlide[0].on || g_boxSlide[1].on || g_boxSlide[2].on || g_boxSlide[3].on; }

// A step of the pane itself. The list or the video gets its new size only once, as with the panel at the right.
static void PaneMoves() {
    if (!g_paneSlide.on) return;
    if (!g_movePane.on && !g_paneSlide.start && g_toolsShown) {
        RECT rc, all = { 0, TOOL_HEIGHT, PANE_OPEN, 0 };
        GetClientRect(g_pane, &rc);
        all.bottom = all.top + rc.bottom;
        CardLeave(g_pane);
        if (MoverBegin(&g_movePane, g_pane, all, false)) return;      // that took a while, so it starts with the next step
    }
    SlideStep(&g_paneSlide);
    if (g_movePane.on) {
        MoverStep(&g_movePane, PANE_SHUT + (int)((PANE_OPEN - PANE_SHUT) * g_paneSlide.now + 0.5), false);
        if (g_paneSlide.on) return;
    }
    if (g_paneSlide.on && g_toolsShown) {
        SetWindowPos(g_pane, NULL, PaneX(), TOOL_HEIGHT, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
        RedrawWindow(g_pane, NULL, NULL, RDW_UPDATENOW);
        RedrawWindow(g_main, NULL, NULL, RDW_UPDATENOW | RDW_NOCHILDREN);
        return;
    }
    if (g_paneStill) DeleteObject(g_paneStill);
    g_paneStill = NULL;
    if (g_paneLeaving) g_paneScroll = 0;
    bool left = g_paneLeaving;
    g_paneSlide.on = g_paneLeaving = false;
    g_movesLast = true;
    Layout();
    g_movesLast = false;
    MoverEnd(&g_movePane, left);
    InvalidateRect(g_pane, NULL, FALSE);
    if (g_playerView) SetTimer(g_main, TIMER_REDRAW, 700, NULL);
}

// A step of the boxes that are on their way, see OnFrame.
static bool BoxesMove() {
    PaneMoves();
    bool any = false;
    for (int i = 0; i < PANE_BOXES; i++) if (g_boxSlide[i].on) { any = true; SlideStep(&g_boxSlide[i]); }
    if (!any) return false;
    if (g_cardState == 2 && !CardOf(g_pane) && !g_movePane.on) CardEnter(g_pane);
    RedrawWindow(g_pane, NULL, NULL, RDW_INVALIDATE | RDW_UPDATENOW);
    return true;
}

// Two small arrows, as on the titles of Windows XP's boxes: each is four pixels high at 100%, its lines are two thick,
// and there is nothing between them. x, y: the middle.
static void Chevrons(HDC dc, int x, int y, int way, COLORREF color) {          // way: 0 up, 1 down, 2 left, 3 right
    int high = S(4), thick = S(2);
    for (int k = 0; k < 2; k++) for (int row = 0; row < high; row++) {
        int at = (way == 0 || way == 2 ? row : high - 1 - row) + (k - 1) * high;
        for (int side = -1; side < 2; side += 2) {
            int from = row, to = row - thick + 1;      // how far from the middle
            if (to < 0) to = 0;
            int a = side < 0 ? -from : to, b = (side < 0 ? -to : from) + 1;
            RECT up = { x + a, y + at, x + b, y + at + 1 }, left = { x + at, y + a, x + at + 1, y + b };
            Plain(dc, way < 2 ? up : left, color);
        }
    }
}

static void DrawPaneStrip(HDC dc, int h) {
    int mid = PANE_SHUT / 2;
    RECT b = { mid - S(8), S(8), mid + S(8), S(24) };
    RoundGrade(dc, b, S(16), Look().head[0], Look().head[1], Look().head[1]);
    Chevrons(dc, mid, S(16), 3, Look().headText);
    LOGFONTW f;
    GetObjectW(g_bold, sizeof f, &f);
    f.lfEscapement = f.lfOrientation = 2700;
    HFONT turned = CreateFontIndirectW(&f);
    HGDIOBJ old = SelectObject(dc, turned);
    SetTextColor(dc, RGB(255, 255, 255));
    int line = High(13), x = mid + line / 2;
    if (h > S(140)) TextOutW(dc, x, S(34), L"Videos and tasks", 16);
    SelectObject(dc, old);
    DeleteObject(turned);
}

static void PaintPane() {
    PAINTSTRUCT ps;
    HDC to = BeginPaint(g_pane, &ps), dc = CreateCompatibleDC(to);
    RECT rc;
    GetClientRect(g_pane, &rc);
    if (g_paneSlide.on && g_paneStill && !g_movePane.on) {
        HGDIOBJ old = SelectObject(dc, g_paneStill);
        BitBlt(to, 0, 0, rc.right, rc.bottom, dc, 0, 0, SRCCOPY);
        SelectObject(dc, old);
        DeleteDC(dc);
        EndPaint(g_pane, &ps);
        return;
    }
    HBITMAP bmp = CardOf(g_pane) ? MemoryPicture(to, rc.right, rc.bottom) : CreateCompatibleBitmap(to, rc.right, rc.bottom);
    int state = SaveDC(dc);
    SelectObject(dc, bmp);
    SetBkMode(dc, TRANSPARENT);
    const Skin& s = Look();
    Grade(dc, rc, s.pane[0], s.pane[1]);
    g_paneFor = PaneState();
    if (!PaneDrawnOpen()) DrawPaneStrip(dc, rc.bottom);
    else {
        BuildPane(dc, rc.bottom);
        if (g_paneScroll && g_paneHigh - g_paneScroll < rc.bottom) {       // it has become shorter, or the window larger
            g_paneScroll = g_paneHigh > rc.bottom ? g_paneHigh - rc.bottom : 0;
            BuildPane(dc, rc.bottom);
        }
        for (int i = 0; i < PANE_BOXES; i++) if (!IsRectEmpty(&g_paneBodies[i])) {
            Plain(dc, g_paneBodies[i], s.body);
            // Its title has no line below it.
            RECT b = g_paneBodies[i], left = { b.left, b.top, b.left + 1, b.bottom }, right = { b.right - 1, b.top, b.right, b.bottom }, low = { b.left, b.bottom - 1, b.right, b.bottom };
            Plain(dc, left, s.edge);
            Plain(dc, right, s.edge);
            Plain(dc, low, s.edge);
        }
        for (size_t i = 0; i < g_paneLines.size(); i++) {
            const PaneLine& l = g_paneLines[i];
            bool hot = l.cmd == g_paneHot && !l.off;
            RECT r = l.at;
            if (l.cmd == TASK_FOLD) {
                Chevrons(dc, (r.left + r.right) / 2, (r.top + r.bottom) / 2, 2, hot ? s.itemHot : RGB(255, 255, 255));
            } else if (l.icon < 0) {
                int keep = SaveDC(dc);
                IntersectClipRect(dc, r.left, r.top, r.right, r.bottom);
                HRGN shape = CreateRoundRectRgn(r.left, r.top, r.right + 1, r.bottom + S(8), S(6), S(6));
                ExtSelectClipRgn(dc, shape, RGN_AND);
                TitleGrade(dc, r);
                RestoreDC(dc, keep);
                DeleteObject(shape);
                SelectObject(dc, g_bold);
                SetTextColor(dc, hot ? s.itemHot : s.headText);
                Text(dc, l.text, r.left + S(12), r.top + S(1) + (PaneHead() - TextHeight(dc)) / 2, r.right - r.left - S(38), PaneHead(), DT_SINGLELINE);
                int x = r.right - S(14), y = r.top + (PaneHead() - S(3)) / 2;
                TitleButton(dc, x, y, S(16));
                Chevrons(dc, x, y, g_boxShut[l.box] ? 1 : 0, hot ? s.itemHot : s.arrows);
            } else {
                const RECT& body = g_paneBodies[l.box];
                int keep = SaveDC(dc), line = TextHeight(dc), first = r.top + (PaneRow() - line) / 2;
                IntersectClipRect(dc, body.left + 1, body.top, body.right - 1, body.bottom - 1);
                if (l.on && g_dark) Plain(dc, r, s.itemOn);
                DrawIconAt(dc, l.icon, r.left + S(6), r.top + (PaneRow() - ICON_SIZE) / 2, l.off);
                SelectObject(dc, l.on ? g_bold : g_font);
                SetTextColor(dc, l.off ? ColorOf(SHADE_GREY) : hot ? s.itemHot : s.item);
                HFONT link = NULL;
                if (hot) {             // underlined, like a link
                    LOGFONTW f;
                    GetObjectW(l.on ? g_bold : g_font, sizeof f, &f);
                    f.lfUnderline = TRUE;
                    SelectObject(dc, link = CreateFontIndirectW(&f));
                }
                RECT t = { r.left + S(30), first, r.right + S(1), r.bottom };
                DrawTextW(dc, l.text.c_str(), -1, &t, DT_WORDBREAK | DT_END_ELLIPSIS | DT_NOPREFIX);
                RestoreDC(dc, keep);
                if (link) DeleteObject(link);
            }
            if ((int)i == g_paneAt && GetFocus() == g_pane) {
                SetTextColor(dc, 0);
                SetBkColor(dc, RGB(255, 255, 255));
                DrawFocusRect(dc, &r);
            }
        }
        if (!IsRectEmpty(&g_paneBodies[BOX_CHANNEL])) {
            const RECT& b = g_paneBodies[BOX_CHANNEL];
            int keep = SaveDC(dc);
            IntersectClipRect(dc, b.left + 1, b.top, b.right - 1, b.bottom - 1);
            PaneChannel(dc, b.top + PaneTop(BOX_CHANNEL) - g_paneOut[BOX_CHANNEL], true);
            RestoreDC(dc, keep);
        }
        const Video* v = PaneVideo();
        if (v && !IsRectEmpty(&g_paneBodies[2])) {
            const RECT& b = g_paneBodies[2];
            IntersectClipRect(dc, b.left + 1, b.top, b.right - 1, b.bottom - 1);
            PaneDetails(dc, *v, b.top + PaneTop(2) - g_paneOut[2], true);
        }
    }
    if (!CardPut(g_pane, rc, bmp, 0, 0)) BitBlt(to, 0, 0, rc.right, rc.bottom, dc, 0, 0, SRCCOPY);
    RestoreDC(dc, state);
    if (g_paneSlide.on && !g_movePane.on) g_paneStill = bmp; else DeleteObject(bmp);
    DeleteDC(dc);
    EndPaint(g_pane, &ps);
    if (!g_inStep && !CardsMove()) CardShow(NULL);
}

static int PaneAt(int x, int y) {
    POINT p = { x, y };
    for (size_t i = 0; i < g_paneLines.size(); i++) {
        const PaneLine& l = g_paneLines[i];
        if (!l.off && PtInRect(&l.at, p) && (l.icon < 0 || PtInRect(&g_paneBodies[l.box], p))) return (int)i;
    }
    return -1;
}

static void PaneHot(int cmd) {
    if (cmd == g_paneHot) return;
    g_paneHot = cmd;
    InvalidateRect(g_pane, NULL, FALSE);
}

static void PanePress(int cmd) {
    if (cmd == TASK_FOLD) { FoldPane(); return; }
    if (cmd >= TASK_BOX && cmd < TASK_BOX + PANE_BOXES) {
        int box = cmd - TASK_BOX;
        g_boxShut[box] = !g_boxShut[box];
        if (g_animate) SlideTo(&g_boxSlide[box], !g_boxShut[box]);
        Str s;
        for (int i = 0; i < PANE_BOXES; i++) if (g_boxShut[i]) s += (wchar_t)(L'1' + i);
        WritePrivateProfileStringW(L"Window", L"TaskPaneShut", s.c_str(), g_ini.c_str());
        InvalidateRect(g_pane, NULL, FALSE);
        return;
    }
    if (cmd >= TASK_PAGE && cmd < TASK_PAGE + PAGE_COUNT) { PageCommand(IDC_PAGE + cmd - TASK_PAGE); return; }
    if (cmd == TASK_START) { SendMessageW(g_main, WM_COMMAND, IDC_HOME, 0); return; }
    if (cmd == TASK_SUBSCRIBE) { PressSubscribe(); return; }
    if (cmd >= TASK_TAB && cmd < TASK_TAB + TAB_COUNT) { ShowTab(cmd - TASK_TAB); SetFocus(g_list); return; }
    if (cmd == TASK_SIGN_IN) { SendMessageW(g_main, WM_COMMAND, IDC_SIGNIN, 0); return; }
    const Video* of = PaneVideo();
    if (!of) return;
    Video v = Kept(*of);               // its list can go away
    if (g_playerView) { v.id = g_playId; v.title = g_playTitle; }
    switch (cmd) {
    case TASK_PLAY: PlaySelected(); break;
    case TASK_NEXT: AddToQueue(v, true); break;
    case TASK_LATER: ListMenuPick(MENU_LATER, v, Str()); break;
    case TASK_LISTS: ChoosePlaylists(v); break;
    case TASK_DOWNLOAD: SaveVideo(v.id, v.title); break;
    case TASK_LINK:
        CopyText(v.isChannel ? L"https://www.youtube.com/channel/" + v.id : v.isPlaylist ? L"https://www.youtube.com/playlist?list=" + v.id : VideoLink(v.id));
        break;
    case TASK_CHANNEL:
        if (!v.channelId.empty()) OpenChannelById(FromUtf8(v.channelId), v.channel);
        else if (g_playerView && g_watchHere && !g_watch.owners.empty() && !g_watch.owners[0].id.empty())
            OpenChannelById(FromUtf8(g_watch.owners[0].id), Rich(FromUtf8(g_watch.owners[0].name)));
        else OpenChannelByVideo(v.id, v.channel);
        break;
    }
}

// The wheel, if it is over the pane and not all of that has room.
static bool PaneScrolls(WPARAM wp, LPARAM lp) {
    POINT p = { GET_X_LPARAM(lp), GET_Y_LPARAM(lp) };
    if (WindowFromPoint(p) != g_pane) return false;
    RECT rc;
    GetClientRect(g_pane, &rc);
    int most = PaneOpen() ? g_paneHigh - rc.bottom : 0, y = g_paneScroll + WheelWay(&g_paneWheel, wp, S(60));
    y = y > most ? most : y;
    y = y < 0 ? 0 : y;
    if (most <= 0 && !g_paneScroll) return false;
    if (y != g_paneScroll) { g_paneScroll = y; InvalidateRect(g_pane, NULL, FALSE); }
    return true;
}

static bool PaneKey(WPARAM key) {
    int n = (int)g_paneLines.size();
    if (key == VK_RETURN || key == VK_SPACE) {
        if (!PaneOpen()) FoldPane();
        else if (g_paneAt >= 0 && g_paneAt < n && !g_paneLines[g_paneAt].off) PanePress(g_paneLines[g_paneAt].cmd);
        return true;
    }
    if (key != VK_UP && key != VK_DOWN) return false;
    for (int k = 0, at = g_paneAt; k < n; k++) {
        at = (at + (key == VK_DOWN ? 1 : n - 1) + (at < 0 && key == VK_UP)) % n;
        if (!g_paneLines[at].off) { g_paneAt = at; break; }
    }
    InvalidateRect(g_pane, NULL, FALSE);
    return true;
}

static LRESULT CALLBACK PaneProc(HWND h, UINT m, WPARAM wp, LPARAM lp) {
    Sized as(WINDOW);
    if (!g_pane) return DefWindowProcW(h, m, wp, lp);
    int i;
    switch (m) {
    case WM_PAINT: PaintPane(); return 0;
    case WM_ERASEBKGND: return 1;
    case WM_SIZE: CardLeave(h, false); InvalidateRect(h, NULL, FALSE); return 0;
    case WM_GETDLGCODE: return DLGC_WANTARROWS;
    case WM_SETFOCUS: if (g_paneAt < 0) g_paneAt = 0;    // fall through
    case WM_KILLFOCUS: InvalidateRect(h, NULL, FALSE); return 0;
    case WM_KEYDOWN: PaneKey(wp); return 0;
    case WM_MOUSEMOVE: {
        TRACKMOUSEEVENT t = { sizeof t, TME_LEAVE, h, 0 };
        TrackMouseEvent(&t);
        i = PaneOpen() ? PaneAt(GET_X_LPARAM(lp), GET_Y_LPARAM(lp)) : -1;
        PaneHot(i < 0 ? (int)TASK_NONE : g_paneLines[i].cmd);
        return 0; }
    case WM_MOUSELEAVE: PaneHot(TASK_NONE); return 0;
    case WM_SETCURSOR:
        SetCursor(LoadCursorW(NULL, (LPCWSTR)(!PaneOpen() || g_paneHot != TASK_NONE ? IDC_HAND : IDC_ARROW)));
        return TRUE;
    case WM_LBUTTONUP:
        if (!PaneOpen()) { FoldPane(); return 0; }
        i = PaneAt(GET_X_LPARAM(lp), GET_Y_LPARAM(lp));
        if (i >= 0) PanePress(g_paneLines[i].cmd);
        return 0;
    }
    return DefWindowProcW(h, m, wp, lp);
}

static void CreatePane() {
    WNDCLASSW wc;
    ZeroMemory(&wc, sizeof wc);
    wc.hInstance = g_inst;
    wc.lpfnWndProc = PaneProc;
    wc.lpszClassName = L"TxpPane";
    RegisterClassW(&wc);
    ReadPane();
    g_pane = Child(L"TxpPane", L"", WS_TABSTOP, 0);
}

// ---------------------------------------------------------------- pointing at a video selects it

static int g_hoverAt = -1;

static void HoverMoves(HWND list, int at) {
    if (at == g_hoverAt) return;
    g_hoverAt = at;
    if (at >= 0 && at != g_selected && PaneOpen()) SetTimer(list, TIMER_HOVER, HOVER_MS, NULL); else KillTimer(list, TIMER_HOVER);
}

static void HoverTimer(HWND list) {
    KillTimer(list, TIMER_HOVER);
    POINT p;
    GetCursorPos(&p);
    if (WindowFromPoint(p) != list || GetForegroundWindow() != g_main || g_glide.on) { g_hoverAt = -1; return; }
    ScreenToClient(list, &p);
    int at = ItemAt(MAKELPARAM(p.x, p.y));
    if (at < 0 || at != g_hoverAt || at == g_selected) { g_hoverAt = -1; return; }
    int was = g_selected;
    g_selected = at;
    RedrawItem(was);
    RedrawItem(at);
}
