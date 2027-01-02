// The toolbar at the top and the player's bar below the video: where their buttons are, and what is drawn here because
// Windows has nothing that looks like it. Included once, by main.cpp, after everything that makes those buttons.

static HWND g_previous, g_forward, g_mute, g_early, g_late, g_tip;
static int g_loud;                     // the volume before the sound was switched off, or 0

// ---------------------------------------------------------------- the names of buttons without a text

static void HideTip() {
    if (g_tip) DestroyWindow(g_tip);
    g_tip = NULL;
}

static Str TipOf(HWND h) {
    Str s = WindowText(h);
    if (h == g_back) return g_playerView ? L"Back to the videos (Esc)" : L"Back (Esc)";
    if (h == g_home) return L"Home";
    if (h == g_find) return L"Search for channels";
    if (h == g_search) return L"Search for videos, or open a link";
    if (h == g_largeButton) return g_bigVideo ? L"Back to the video page (T)" : L"Large video (T)";
    if (h == g_full) return g_fullscreen ? L"Leave full screen (F)" : L"Full screen (F)";
    if (h == g_subButton) return L"Subtitles (C)";
    if (h == g_forward) return L"Next video (N)";
    if (h == g_previous) return L"Previous video";
    if (h == g_pause) return s + L" (space bar)";
    if (h == g_early) return s + L" (left arrow)";
    if (h == g_late) return s + L" (right arrow)";
    if (h == g_infoButton) return L"About this video";
    return s;
}

// A tooltip of our own, see SeekTipProc.
static void ShowTip(HWND h) {
    Sized as(WINDOW);
    HideTip();
    Str text = TipOf(h);
    if (text.empty() || !IsWindowVisible(h)) return;
    g_tip = CreateWindowExW(WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE, L"TxpSeekTip", text.c_str(), WS_POPUP, 0, 0, 1, 1, g_main, NULL, g_inst, NULL);
    if (!g_tip) return;
    HDC dc = GetDC(g_tip);
    HGDIOBJ old = SelectObject(dc, g_font);
    SIZE size;
    GetTextExtentPoint32W(dc, text.c_str(), (int)text.size(), &size);
    SelectObject(dc, old);
    ReleaseDC(g_tip, dc);
    RECT w;
    GetWindowRect(h, &w);
    MONITORINFO mi;
    mi.cbSize = sizeof mi;
    GetMonitorInfoW(MonitorFromWindow(h, MONITOR_DEFAULTTONEAREST), &mi);
    int wide = size.cx + S(10), high = size.cy + S(6), x = (w.left + w.right - wide) / 2, y = w.top - high - S(4);
    if (x > mi.rcMonitor.right - wide) x = mi.rcMonitor.right - wide;
    if (x < mi.rcMonitor.left) x = mi.rcMonitor.left;
    if (y < mi.rcMonitor.top) y = w.bottom + S(4);
    Dressed* b = FindDressed(h);
    if (b && b->look == LOOK_TOOL) y = w.bottom + S(4);
    SetWindowPos(g_tip, HWND_TOPMOST, x, y, wide, high, SWP_NOACTIVATE | SWP_NOOWNERZORDER | SWP_SHOWWINDOW);
}

// ---------------------------------------------------------------- the time and the volume

static LRESULT CALLBACK TimeProc(HWND h, UINT m, WPARAM wp, LPARAM lp) {
    Sized as(WINDOW);
    if (m == WM_ERASEBKGND) return 1;
    if (m == WM_SETTEXT) InvalidateRect(h, NULL, FALSE);
    if (m != WM_PAINT) return DefWindowProcW(h, m, wp, lp);
    PAINTSTRUCT ps;
    HDC to = BeginPaint(h, &ps), dc = CreateCompatibleDC(to);
    RECT rc;
    GetClientRect(h, &rc);
    HBITMAP bmp = CreateCompatibleBitmap(to, rc.right, rc.bottom);
    int state = SaveDC(dc);
    SelectObject(dc, bmp);
    PaintBehind(dc, h, rc.right, rc.bottom);
    SelectObject(dc, g_font);
    SetBkMode(dc, TRANSPARENT);
    // A black display with bright figures
    RoundGrade(dc, rc, S(9), 0, 0, g_dark ? RGB(0x50, 0x50, 0x50) : Look().bar[0]);
    SetTextColor(dc, Look().lit[0]);
    DrawTextW(dc, WindowText(h).c_str(), -1, &rc, DT_SINGLELINE | DT_VCENTER | DT_CENTER | DT_NOPREFIX);
    BitBlt(to, 0, 0, rc.right, rc.bottom, dc, 0, 0, SRCCOPY);
    RestoreDC(dc, state);
    DeleteObject(bmp);
    DeleteDC(dc);
    EndPaint(h, &ps);
    return 0;
}

static WNDPROC g_volumeProc;
static LRESULT CALLBACK VolumeProc(HWND h, UINT m, WPARAM wp, LPARAM lp) {
    Sized as(WINDOW);
    if (m == WM_ERASEBKGND) return 1;
    if (m == WM_LBUTTONDOWN) {         // jumps to that spot instead of paging
        RECT t;
        CallWindowProcW(g_volumeProc, h, TBM_GETTHUMBRECT, 0, (LPARAM)&t);
        int x = GET_X_LPARAM(lp);
        SeekPlace p = FindSeek(h);
        if ((x < t.left || x >= t.right) && p.span > 0) {
            int v = MulDiv(x - p.start, 100, p.span);
            SetVolume(v < 0 ? 0 : v > 100 ? 100 : v);
            SetFocus(g_video);
            return 0;
        }
    }
    if (m != WM_PAINT) {
        LRESULT r = CallWindowProcW(g_volumeProc, h, m, wp, lp);
        if (m == TBM_SETPOS || m == WM_MOUSEMOVE || m == WM_SIZE || m == WM_ENABLE || m == WM_KEYDOWN) InvalidateRect(h, NULL, FALSE);
        if (g_mute && (m == TBM_SETPOS || m == WM_MOUSEMOVE || m == WM_KEYDOWN)) SetWindowTextW(g_mute, CallWindowProcW(g_volumeProc, h, TBM_GETPOS, 0, 0) ? L"Mute" : L"Sound on");
        return r;
    }
    PAINTSTRUCT ps;
    HDC to = BeginPaint(h, &ps), dc = CreateCompatibleDC(to);
    RECT rc;
    GetClientRect(h, &rc);
    HBITMAP bmp = CreateCompatibleBitmap(to, rc.right, rc.bottom);
    int state = SaveDC(dc);
    SelectObject(dc, bmp);
    PaintBehind(dc, h, rc.right, rc.bottom);
    SeekPlace p = FindSeek(h);
    // A wedge that gets higher to the right
    int y = (p.line.top + p.line.bottom) / 2 + S(4), l = p.line.left, r = p.line.right, at = (p.thumb.left + p.thumb.right) / 2, up = S(9);
    for (int x = l; x < r; x++) {
        RECT part = { x, y - S(2) - (up - S(2)) * (x - l) / (r - l), x + 1, y };
        if (x < at) Grade(dc, part, Look().lit[0], Look().lit[1]); else Plain(dc, part, Look().groove);
    }
    DrawThumb(h, dc, p.thumb);
    BitBlt(to, 0, 0, rc.right, rc.bottom, dc, 0, 0, SRCCOPY);
    RestoreDC(dc, state);
    DeleteObject(bmp);
    DeleteDC(dc);
    EndPaint(h, &ps);
    return 0;
}

static void PressMute() {
    int v = (int)SendMessageW(g_volume, TBM_GETPOS, 0, 0), to = v ? 0 : g_loud ? g_loud : 50;
    g_loud = v;
    SetVolume(to);
}

// ---------------------------------------------------------------- the player's bar

static int TextWide(const Str& s, HFONT font = NULL) {
    HDC dc = GetDC(g_main);
    HGDIOBJ old = SelectObject(dc, font ? font : g_font);
    SIZE size;
    GetTextExtentPoint32W(dc, s.c_str(), (int)s.size(), &size);
    SelectObject(dc, old);
    ReleaseDC(g_main, dc);
    return size.cx;
}

static int TimeWide() {
    Str s = g_live || g_length <= 0 ? Str(L"0:00 / 0:00") : Clock(g_length) + L" / " + Clock(g_length);
    return TextWide(s) + S(16);
}

static void Put(HWND h, int x, int y, int w, int height, bool show = true) {
    if (show) MoveWindow(h, x, y, w, height, TRUE);
    ShowWindow(h, show ? SW_SHOW : SW_HIDE);
}

// Puts the controls into the bar. Where it is narrow, labels go first and then what is needed the least.
static void LayoutBar(int x, int y, int w, bool withBack) {
    struct Key { HWND h; int wide, small; bool want; } keys[] = {       // from the left to the right
        { g_like, 0, 28, true }, { g_dislike, 0, 28, true }, { g_downloadButton, 0, 28, true }, { g_subButton, 0, 28, true },
        { g_quality, 0, 0, true }, { g_speedList, 0, 0, true },
        { g_commentsButton, 0, 28, !PageOn() || !g_chatMark.empty() }, { g_infoButton, 0, 28, !PageOn() },
        { g_nextButton, 0, 28, !PageOn() || !g_sideMode || g_sideHidden || g_sideMode == SIDE_CHAT }, { g_largeButton, 0, 28, !g_fullscreen }, { g_full, 0, 28, true } };
    enum { LIKE, DISLIKE, DOWNLOAD, SUBTITLES, QUALITY, SPEED, COMMENTS, INFO, NEXT, LARGE, FULL, KEYS };
    int gap = S(3), loud = T(72), time = TimeWide(), edge = withBack ? S(49) : 0, left = edge + S(withBack ? 140 : 138);
    g_timeWide = time;
    bool full = false;
    for (int level = 0; !full; level++) {
        for (int i = 0; i < KEYS; i++) {
            Str s = WindowText(keys[i].h);
            bool label = (i == LIKE && level < 4) || (i == DISLIKE && level < 2 && s.size() > 7) || (i == LARGE && level < 5) ||
                         ((i == COMMENTS || i == INFO || i == NEXT || i == FULL) && level < 1);
            if (i == LIKE) s = s.size() > 5 ? s.substr(5) : Str();
            if (i == DISLIKE) s = s.size() > 8 ? s.substr(8) : Str();
            keys[i].wide = i == QUALITY ? T(level < 3 ? 74 : 68) : i == SPEED ? T(60) : label && !s.empty() ? TextWide(s) + S(32) : S(28);
            Dress(keys[i].h, LOOK_KEY, !label || s.empty());
        }
        if (level >= 3) loud = T(50);
        if (level >= 6) keys[DISLIKE].want = false;
        if (level >= 7) keys[SPEED].want = false;
        if (level >= 8) keys[DOWNLOAD].want = false;
        if (level >= 9) loud = 0;
        if (level >= 10) keys[LIKE].want = false;
        if (level >= 11) time = 0;
        int all = left + (loud ? S(34) + loud : 0) + S(28);
        for (int i = 0; i < KEYS; i++) if (keys[i].want) all += keys[i].wide + gap;
        full = all <= w || level >= 11;
    }
    int at = x + edge + S(withBack ? 70 : 68), mid = y + S(51), row = y + S(14);
    if (withBack) Put(g_back, x + S(6), mid - S(14), S(28), S(28));
    Put(g_pause, x + edge + (withBack ? S(13) : S(11)), y + S(14), S(50), S(50));
    int end = x + w - S(8) - time;
    Put(g_time, end, row - S(10), time, S(20), time > 0);
    end -= time ? S(6) : 0;
    Put(g_early, at, row - S(10), S(20), S(20));
    Put(g_late, end - S(20), row - S(10), S(20), S(20));
    Put(g_seek, at + S(20), row - S(10), end - at - S(40), S(20));
    Put(g_previous, at, mid - S(10), S(30), S(21));
    Put(g_forward, at + S(34), mid - S(10), S(30), S(21));
    at += S(70);
    Put(g_mute, at, mid - S(10), S(30), S(21), loud > 0);
    Put(g_volume, at + S(32), mid - S(11), loud, S(22), loud > 0);
    at += loud ? S(34) + loud : 0;
    BarShape shape = { w, edge, at - x };
    if (memcmp(&shape, &g_barShape, sizeof shape)) {
        g_barShape = shape;
        RECT all = { x, y, x + w, y + BAR_HEIGHT };
        RedrawWindow(GetParent(g_seek), &all, NULL, RDW_INVALIDATE | RDW_ERASE | RDW_ALLCHILDREN);
    }
    at = x + w - S(8);
    for (int i = KEYS; i-- > 0; ) {
        if (!keys[i].want) { ShowWindow(keys[i].h, SW_HIDE); continue; }
        at -= keys[i].wide;
        bool list = i == QUALITY || i == SPEED;        // the height of those is for the open list
        Put(keys[i].h, at, list ? mid - S(11) : mid - S(14), keys[i].wide, list ? S(240) : S(28));
        at -= gap;
    }
}

// The bar is at r in the main window. Draws what is behind its controls.
static void PaintBar(HDC dc, const RECT& r) {
    int state = SaveDC(dc);
    SetViewportOrgEx(dc, r.left, r.top, NULL);
    BarBack(dc, 0, 0, r.right - r.left);
    RestoreDC(dc, state);
}

// ---------------------------------------------------------------- the toolbar

static int ToolWide(HWND h, bool bare) { return bare ? S(36) : TextWide(WindowText(h)) + S(24) + S(20); }

static void LayoutTools(int w) {
    bool signing = g_signing || !AccountSignedIn();
    HWND all[] = { g_back, g_home, g_search, g_find, g_signButton, g_options };
    bool bare[6] = { false, false, false, false, false, false };
    int account = T(AccountSignedIn() ? 150 : 0), wide[6], query = 0;
    static const int drop[] = { -1, 3, 1, 5, 0, 2, 6 };
    for (int level = 0; level < 7; level++) {
        if (drop[level] == 6) account = account ? S(36) : 0; else if (drop[level] >= 0) bare[drop[level]] = true;
        query = w - account - S(4 + 10 + 4 + 10 + 4) - (account ? S(6) : 0);
        for (int i = 0; i < 6; i++) { wide[i] = i == 4 && !signing ? 0 : ToolWide(all[i], bare[i]); query -= wide[i] + S(2); }
        if (query >= T(250)) break;
    }
    if (query < S(60)) query = S(60);
    int y = S(3), h = S(36), x = S(4);
    for (int i = 0; i < 6; i++) Dress(all[i], LOOK_TOOL, bare[i]);
    Put(g_back, x, y, wide[0], h); x += wide[0] + S(2);
    Put(g_home, x, y, wide[1], h); x += wide[1] + S(2);
    int lines[2] = { g_toolLines[0], g_toolLines[1] };
    g_toolLines[0] = x + S(3);
    x += S(10);
    int edit = High(16) + S(6);
    Put(g_query, x, (TOOL_HEIGHT - edit) / 2, query, edit); x += query + S(4);
    Put(g_search, x, y, wide[2], h); x += wide[2] + S(2);
    Put(g_find, x, y, wide[3], h); x += wide[3] + S(2);
    g_toolLines[1] = x + S(3);
    if (lines[0] != g_toolLines[0] || lines[1] != g_toolLines[1]) {
        RECT all = { 0, 0, w, TOOL_HEIGHT };
        InvalidateRect(g_main, &all, TRUE);
    }
    x += S(10);
    Put(g_account, x, S(4), account, S(33), account > 0);
    if (account) x += account + S(6);
    Put(g_signButton, x, y, wide[4], h, signing);
    x += wide[4] + (signing ? S(2) : 0);
    Put(g_options, w - S(4) - wide[5], y, wide[5], h);
}

static void ShowTools(bool on) {
    HWND all[] = { g_home, g_query, g_search, g_find, g_options };
    for (int i = 0; i < 5; i++) ShowWindow(all[i], on ? SW_SHOW : SW_HIDE);
    if (!on) { ShowWindow(g_account, SW_HIDE); ShowWindow(g_signButton, SW_HIDE); HideSuggestions(); }
    EnableWindow(g_back, g_playerView || g_channelOpen);
}

// What is behind everything in the main window.
static void PaintMain(HDC dc) {
    RECT rc;
    GetClientRect(g_main, &rc);
    int top = g_toolsShown ? (int)TOOL_HEIGHT : 0;
    RECT page = { 0, top, rc.right, rc.bottom };
    if (g_playerView && g_panelSlide.on && !PageOn()) {             // what the panel is about to cover, or has just left
        RECT v;
        GetClientRect(g_video, &v);
        RECT gap = { v.right, 0, rc.right, v.bottom };
        FillRect(dc, &gap, (HBRUSH)GetStockObject(BLACK_BRUSH));
        page.top = v.bottom;
    }
    FillRect(dc, &page, BrushOf(SHADE_PAGE));
    if (g_toolsShown) {
        ToolBack(dc, 0, rc.right);
        for (int i = 0; i < 2; i++) {
            RECT l = { g_toolLines[i], S(7), g_toolLines[i] + 1, TOOL_HEIGHT - S(7) };
            Plain(dc, l, Look().toolLine);
        }
    }
    if (!IsRectEmpty(&g_barAt)) PaintBar(dc, g_barAt);
}

static void CreateBar() {
    WNDCLASSW wc;
    ZeroMemory(&wc, sizeof wc);
    wc.hInstance = g_inst;
    wc.hCursor = LoadCursorW(NULL, (LPCWSTR)IDC_ARROW);
    wc.lpfnWndProc = TimeProc;
    wc.lpszClassName = L"TxpTime";
    RegisterClassW(&wc);
    g_time = Child(L"TxpTime", L"", 0, IDC_TIME);
    g_previous = Child(L"BUTTON", L"Previous video", WS_TABSTOP, IDC_PREVIOUS);
    g_forward = Child(L"BUTTON", L"Next video", WS_TABSTOP, IDC_PLAY_NEXT);
    g_mute = Child(L"BUTTON", L"Mute", WS_TABSTOP, IDC_MUTE);
    g_early = Child(L"BUTTON", L"10 seconds back", 0, IDC_EARLY);
    g_late = Child(L"BUTTON", L"10 seconds on", 0, IDC_LATE);
    g_largeButton = Child(L"BUTTON", L"Large", WS_TABSTOP, IDC_LARGE);
    g_volumeProc = (WNDPROC)(INT_PTR)SetWindowLongW(g_volume, GWL_WNDPROC, (LONG)(INT_PTR)VolumeProc);
}

static void DressBar() {
    Dress(g_pause, LOOK_ROUND, true);
    Dress(g_previous, LOOK_ROUND, true);
    HWND more[] = { g_forward, g_mute, g_early, g_late };
    for (int i = 0; i < 4; i++) Dress(more[i], LOOK_ROUND, true);
}

// ---------------------------------------------------------------- from one way to watch to the other

// The page is about to go away, for the large video, full screen or the list. Its panel goes with it.
static void PageLeaves() {
    if (!PageOn()) return;
    g_writeOpen = false;
    g_pageGlide.on = false;
    if (g_sideMode == SIDE_NEXT) { g_sideMode = SIDE_NONE; MarkPanels(); }
    g_sideMeasured = g_infoWidth = 0;
}

// It is there now. Comments and the description are on it and not in the panel.
static void PageComes() {
    SetWindowTextW(g_largeButton, g_bigVideo ? L"Small" : L"Large");
    if (!PageOn()) return;
    if (g_sideMode != SIDE_CHAT) g_sideMode = g_pageNext ? SIDE_NEXT : SIDE_NONE;
    g_panelSlide.on = g_sideLeaving = false;
    g_sideScroll = 0;
    g_sideMeasured = g_infoWidth = 0;
    MarkPanels();
}

// Between the video page and the large video.
static void SetBigVideo(bool on) {
    if (on == g_bigVideo || !g_playerView || g_fullscreen) return;
    PageLeaves();
    g_bigVideo = on;
    PageComes();
    WritePrivateProfileStringW(L"Window", L"LargeVideo", on ? L"1" : L"0", g_ini.c_str());
    Log(on ? L"Large video" : L"Video page");
    Layout();
    SideChanged();
    FillSide();
    SetFocus(g_video);
    SetTimer(g_main, TIMER_REDRAW, 700, NULL);
}
