// The task pane at the left, as in Windows XP's folders: the pages, what can be done with the selected video, and
// what is known about it. It can be folded to a narrow strip, separately for the lists and for the video page.
// Part of the window, included once, by main.cpp, after lists.h and menu.h.
//
// What is in it is put together each time that it is drawn, see BuildPane. To add a line: a number in PaneCmd, a
// PaneLine in BuildPane, and what it does in PanePress.

enum PaneCmd { TASK_NONE, TASK_FOLD, TASK_BOX, TASK_PAGE = 10, TASK_START = 20, TASK_SIGN_IN, TASK_PLAY, TASK_NEXT, TASK_LATER,
               TASK_LISTS, TASK_DOWNLOAD, TASK_CHANNEL, TASK_LINK, TASK_LARGE };
enum { PANE_BOXES = 3, HOVER_MS = 400 };
static const wchar_t* const PANE_TITLES[PANE_BOXES] = { L"Videos", L"Video Tasks", L"Details" };
static const Px PANE_OPEN = { 196 }, PANE_SHUT = { 22 };

struct PaneLine { RECT at; int cmd, box, icon; Str text; bool on, off; };
static std::vector<PaneLine> g_paneLines;
static RECT g_paneBodies[PANE_BOXES];
static HWND g_pane;
static int g_paneHot = TASK_NONE, g_paneAt = -1;      // the line under the mouse, and the one for the keyboard
static bool g_paneOn[2] = { true, false }, g_boxShut[PANE_BOXES];   // g_paneOn: for the lists, and for the video page
static int g_paneScroll, g_paneHigh, g_paneWheel;
static Str g_paneFor;                  // what it was drawn for, see PaneCheck

static bool PaneOpen() { return g_paneOn[g_playerView]; }
static int PaneWidth() { return PaneOpen() ? PANE_OPEN : PANE_SHUT; }

static void ReadPane() {
    g_paneOn[0] = Ini(L"Window", L"TaskPane", L"1") != L"0";
    g_paneOn[1] = Ini(L"Window", L"TaskPaneVideo", L"0") != L"0";
    Str shut = Ini(L"Window", L"TaskPaneShut", L"");
    for (int i = 0; i < PANE_BOXES; i++) g_boxShut[i] = shut.find((wchar_t)(L'1' + i)) != Str::npos;
}

static void FoldPane() {
    bool& on = g_paneOn[g_playerView];
    on = !on;
    g_paneScroll = 0;
    WritePrivateProfileStringW(L"Window", g_playerView ? L"TaskPaneVideo" : L"TaskPane", on ? L"1" : L"0", g_ini.c_str());
    Layout();
    InvalidateRect(g_pane, NULL, FALSE);
    if (g_playerView) SetTimer(g_main, TIMER_REDRAW, 700, NULL);
}

// The video that the tasks are for.
static const Video* PaneVideo() {
    if (g_playerView) return g_now.id.empty() ? NULL : &g_now;
    return g_selected >= 0 && g_selected < (int)g_videos.size() ? &g_videos[g_selected] : NULL;
}

static Str PaneState() {
    const Video* v = PaneVideo();
    Str s = Num(g_page) + (g_searched ? L"s" : L"") + (AccountSignedIn() ? L"a" : L"") + (g_channelOpen ? L"c" : L"") + (g_playerView ? L"p" + g_playTitle : Str());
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

static int PaneRow() { return High(16) + S(5); }
static int PaneHead() { return High(16) + S(8); }

static void AddLine(int* y, int box, int cmd, int icon, const Str& text, bool on = false, bool off = false) {
    PaneLine l = { { S(16), *y, PANE_OPEN - S(16), *y + PaneRow() }, cmd, box, icon, text, on, off };
    g_paneLines.push_back(l);
    *y += PaneRow();
}

// The texts about the selected video. Returns where they end.
static int PaneDetails(HDC dc, const Video& v, int y, bool draw) {
    int x = S(20), w = PANE_OPEN - S(40);
    SetTextColor(dc, ColorOf(SHADE_TEXT));
    SelectObject(dc, g_bold);
    y += Paragraph(dc, g_playerView ? g_playTitle : v.title, x, y, w, 4, draw) + S(2);
    SelectObject(dc, g_font);
    Str by = g_playerView && !g_playChannel.empty() ? g_playChannel : v.channel;
    if (!by.empty()) y += Paragraph(dc, by, x, y, w, 2, draw);
    y += S(5);
    Str length = g_playerView && g_length > 0 && !g_live ? Clock(g_length) : v.duration, all;
    if (!length.empty()) all = length == L"Live" || (g_playerView && g_live) ? Str(L"Live now\n") : (v.isPlaylist && !g_playerView ? Str() : Str(L"Length: ")) + length + L"\n";
    if (!v.views.empty()) all += (v.views.size() > 6 && v.views.compare(v.views.size() - 6, 6, L" views") == 0 ? L"Views: " + v.views.substr(0, v.views.size() - 6) : v.views) + L"\n";
    if (!v.age.empty()) all += L"Uploaded: " + v.age + L"\n";
    if (!v.isChannel && !v.isPlaylist && WatchedPercent(v)) all += L"Watched: " + Num(WatchedPercent(v)) + L"%\n";
    if (!all.empty()) { all.erase(all.size() - 1); y += Paragraph(dc, all, x, y, w, 6, draw); }
    return y;
}

static void BuildPane(HDC dc) {
    g_paneLines.clear();
    int y = S(6) - g_paneScroll, r = PANE_OPEN - S(12);
    PaneLine fold = { { r - S(18), y, r, y + S(18) }, TASK_FOLD, 0, -1, Str(), false, false };
    g_paneLines.push_back(fold);
    y += S(22);
    const Video* v = PaneVideo();
    for (int box = 0; box < PANE_BOXES; box++) {
        SetRectEmpty(&g_paneBodies[box]);
        if (box && !v) continue;
        PaneLine head = { { S(12), y, r, y + PaneHead() }, TASK_BOX + box, box, -1, PANE_TITLES[box], false, false };
        g_paneLines.push_back(head);
        y += PaneHead();
        if (!g_boxShut[box]) {
            int top = y;
            y += S(6);
            if (box == 0) {
                if (AccountSignedIn()) for (int i = 0; i < PAGE_COUNT; i++)
                    AddLine(&y, box, TASK_PAGE + i, IconOf(PAGES[i].button), PAGES[i].button, i == g_page && !g_channelOpen && !g_playerView);
                else {
                    AddLine(&y, box, TASK_START, ICON_VIDEOS, L"Recommended", !g_searched && !g_channelOpen && !g_playerView && !g_signing);
                    AddLine(&y, box, TASK_SIGN_IN, ICON_SIGN_IN, L"Sign in for more");
                }
            } else if (box == 1) {
                bool plain = !v->isChannel && !v->isPlaylist, live = v->duration == L"Live" || (g_playerView && g_live);
                if (!g_playerView) AddLine(&y, box, TASK_PLAY, v->isChannel ? ICON_CHANNEL : v->isPlaylist ? ICON_PLAYLISTS : ICON_PLAY,
                    v->isChannel ? L"Open this channel" : v->isPlaylist ? L"Open this playlist" : StartOf(*v) ? L"Go on with this video" : L"Play this video");
                if (!g_playerView && plain) AddLine(&y, box, TASK_NEXT, ICON_SKIP, L"Play it next");
                if (plain) {
                    AddLine(&y, box, TASK_LATER, ICON_NEWEST, L"Save to Watch later");
                    if (g_playerView) AddLine(&y, box, TASK_LISTS, ICON_PLAYLISTS, L"Add to a playlist");
                    AddLine(&y, box, TASK_DOWNLOAD, ICON_DOWNLOAD, L"Download it", false, live);
                }
                if (!v->isChannel) AddLine(&y, box, TASK_CHANNEL, ICON_CHANNEL, L"Go to the channel", false, v->isPlaylist && v->channelId.empty());
                AddLine(&y, box, TASK_LINK, ICON_LINK, L"Copy the link");
            } else y = PaneDetails(dc, *v, y + S(2), false) + S(2);
            y += S(6);
            SetRect(&g_paneBodies[box], S(12), top, r, y);
        }
        y += S(12);
    }
    g_paneHigh = y + g_paneScroll;
}

// Two small arrows, as on the titles of Windows XP's boxes.
static void Chevrons(HDC dc, int x, int y, int way, COLORREF color) {          // way: 0 up, 1 down, 2 left, 3 right
    HPEN pen = CreatePen(PS_SOLID, S(1) > 1 ? S(1) : 1, color);
    HGDIOBJ old = SelectObject(dc, pen);
    int a = S(3);
    for (int k = 0; k < 2; k++) for (int n = 0; n < 2; n++) {
        int o = k * S(4) - S(2) - (way == 0 || way == 2 ? 1 : 0), d = way == 0 || way == 2 ? 1 : -1;
        int e = o + n * (S(1) > 1 ? 0 : d);                // two pixels thick
        POINT up[] = { { x - a, y + e + d * a }, { x, y + e }, { x + a + 1, y + e + d * (a + 1) } };
        POINT side[] = { { x + e + d * a, y - a }, { x + e, y }, { x + e + d * (a + 1), y + a + 1 } };
        Polyline(dc, way < 2 ? up : side, 3);
    }
    SelectObject(dc, old);
    DeleteObject(pen);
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
    HBITMAP bmp = CreateCompatibleBitmap(to, rc.right, rc.bottom);
    int state = SaveDC(dc);
    SelectObject(dc, bmp);
    SetBkMode(dc, TRANSPARENT);
    const Skin& s = Look();
    Grade(dc, rc, s.pane[0], s.pane[1]);
    g_paneFor = PaneState();
    if (!PaneOpen()) DrawPaneStrip(dc, rc.bottom);
    else {
        BuildPane(dc);
        if (g_paneScroll && g_paneHigh - g_paneScroll < rc.bottom) {       // it has become shorter, or the window larger
            g_paneScroll = g_paneHigh > rc.bottom ? g_paneHigh - rc.bottom : 0;
            BuildPane(dc);
        }
        for (int i = 0; i < PANE_BOXES; i++) if (!IsRectEmpty(&g_paneBodies[i])) {
            Plain(dc, g_paneBodies[i], s.body);
            PlainFrame(dc, g_paneBodies[i], s.edge);
        }
        for (size_t i = 0; i < g_paneLines.size(); i++) {
            const PaneLine& l = g_paneLines[i];
            bool hot = l.cmd == g_paneHot && !l.off;
            RECT r = l.at;
            if (l.cmd == TASK_FOLD) {
                RoundGrade(dc, r, S(18), s.head[0], s.head[1], s.head[1]);
                Chevrons(dc, (r.left + r.right) / 2, (r.top + r.bottom) / 2, 2, hot ? s.itemHot : s.headText);
            } else if (l.icon < 0) {
                int keep = SaveDC(dc);
                IntersectClipRect(dc, r.left, r.top, r.right, r.bottom);
                HRGN shape = CreateRoundRectRgn(r.left, r.top, r.right + 1, r.bottom + S(8), S(7), S(7));
                ExtSelectClipRgn(dc, shape, RGN_AND);
                Grade(dc, r, s.head[0], s.head[1], true);
                RestoreDC(dc, keep);
                DeleteObject(shape);
                SelectObject(dc, g_bold);
                SetTextColor(dc, hot ? s.itemHot : s.headText);
                Text(dc, l.text, r.left + S(10), r.top + (PaneHead() - TextHeight(dc)) / 2, r.right - r.left - S(36), PaneHead(), DT_SINGLELINE);
                int x = r.right - S(14), y = (r.top + r.bottom) / 2;
                RECT round = { x - S(8), y - S(8), x + S(8), y + S(8) };
                RoundGrade(dc, round, S(16), s.head[0], s.head[0], s.head[1]);
                Chevrons(dc, x, y, g_boxShut[l.box] ? 1 : 0, hot ? s.itemHot : s.headText);
            } else {
                if (l.on) { Plain(dc, r, s.itemOn); }
                DrawIconAt(dc, l.icon, r.left + S(6), (r.top + r.bottom - ICON_SIZE) / 2, l.off);
                SelectObject(dc, l.on ? g_bold : g_font);
                SetTextColor(dc, l.off ? ColorOf(SHADE_GREY) : hot ? s.itemHot : s.item);
                RECT t = { r.left + S(28), r.top, r.right, r.bottom }, line = t;
                DrawTextW(dc, l.text.c_str(), -1, &t, DT_SINGLELINE | DT_VCENTER | DT_END_ELLIPSIS | DT_NOPREFIX);
                if (hot) {             // underlined, like a link
                    SIZE size;
                    GetTextExtentPoint32W(dc, l.text.c_str(), (int)l.text.size(), &size);
                    line.top = (r.top + r.bottom + size.cy) / 2 - S(2);
                    line.bottom = line.top + S(1);
                    if (line.left + size.cx < line.right) line.right = line.left + size.cx;
                    Plain(dc, line, s.itemHot);
                }
            }
            if ((int)i == g_paneAt && GetFocus() == g_pane) {
                SetTextColor(dc, 0);
                SetBkColor(dc, RGB(255, 255, 255));
                DrawFocusRect(dc, &r);
            }
        }
        const Video* v = PaneVideo();
        if (v && !g_boxShut[2] && !IsRectEmpty(&g_paneBodies[2])) PaneDetails(dc, *v, g_paneBodies[2].top + S(8), true);
    }
    BitBlt(to, 0, 0, rc.right, rc.bottom, dc, 0, 0, SRCCOPY);
    RestoreDC(dc, state);
    DeleteObject(bmp);
    DeleteDC(dc);
    EndPaint(g_pane, &ps);
}

static int PaneAt(int x, int y) {
    POINT p = { x, y };
    for (size_t i = 0; i < g_paneLines.size(); i++) if (!g_paneLines[i].off && PtInRect(&g_paneLines[i].at, p)) return (int)i;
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
        g_boxShut[cmd - TASK_BOX] = !g_boxShut[cmd - TASK_BOX];
        Str s;
        for (int i = 0; i < PANE_BOXES; i++) if (g_boxShut[i]) s += (wchar_t)(L'1' + i);
        WritePrivateProfileStringW(L"Window", L"TaskPaneShut", s.c_str(), g_ini.c_str());
        InvalidateRect(g_pane, NULL, FALSE);
        return;
    }
    if (cmd >= TASK_PAGE && cmd < TASK_PAGE + PAGE_COUNT) { PageCommand(IDC_PAGE + cmd - TASK_PAGE); return; }
    if (cmd == TASK_START) { SendMessageW(g_main, WM_COMMAND, IDC_HOME, 0); return; }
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
    if (!g_pane) return DefWindowProcW(h, m, wp, lp);
    int i;
    switch (m) {
    case WM_PAINT: PaintPane(); return 0;
    case WM_ERASEBKGND: return 1;
    case WM_SIZE: InvalidateRect(h, NULL, FALSE); return 0;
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
