// The screen goes black and comes back when full screen begins or ends, if the user wants that. Included once, by
// main.cpp. See smooth.h for the steps.
//
// A black window lies over the whole monitor. Since Vista, Windows puts the windows together on the graphics card, and
// can show it as transparent as we like for next to nothing. XP cannot, and there MPlayer would paint over a
// window that is transparent. So there the window hides everything and shows a still of the screen that gets
// darker. Afterwards nobody can say what the screen will look like under it, so what gets brighter is put together:
// the still of the video in its new place, and around it what was there before full screen began.
// The window under it only changes while all is black.
//
// An old graphics card needs up to a twentieth of a second to get a whole screen from the processor, and longer to give
// one back. So where a step would take too long, it only does every second, third or fourth row of pixels, and the next
// step the ones below. The screen is not read before the first step either: XP leaves in a new window what was there
// before, until something is drawn, so each row is read when its turn comes.

enum { FADE_OFF, FADE_OUT, FADE_BLACK, FADE_IN };
enum { FADE_MS = 220, BLACK_MS = 150 };        // the player needs a moment to follow the new size
enum { ROWS_APART = 4, ROWS_US = 9000 };       // at most so many rows from one to the next, and what a step may take
enum { ROW_READ = 1, ROW_KNOWN = 2, ROW_DONE = 4 };    // it is in the still, was looked at, is black and stays so
struct Still { HBITMAP picture = NULL; DWORD* bits = NULL; int w = 0, h = 0; };
static HWND g_fade;
static int g_fading;                   // one of the above
static bool g_fadeWish, g_fadeGlass;   // glass: Windows puts the windows together
static Slide g_fadeSlide = { FADE_MS };
static int g_blackSteps;
static LONGLONG g_blackSince;
static RECT g_fadeRect;                // the monitor
static Still g_still, g_shade, g_beforeFull;       // of the whole monitor: the picture, how it is shown now, and before full screen
static RECT g_filmRect;                // the video in the still
static std::vector<BYTE> g_rows;       // for each row of the still, some of the above
static int g_rowTurn, g_rowEvery = ROWS_APART;         // the next step does this row, and each so many below it
static LONGLONG g_fadeStart;           // of this half
static double g_fadeLevel;             // how black it is, without glass
static struct { LONGLONG asked; int first, out, in, longest, read; } g_fadeLog;        // in microseconds, and steps

static void DropStill(Still* s) {
    if (s->picture) DeleteObject(s->picture);
    *s = Still();
}

static bool MakeStill(Still* s, int w, int h) {
    if (s->picture && s->w == w && s->h == h) return true;
    DropStill(s);
    BITMAPINFO bi;
    ZeroMemory(&bi, sizeof bi);
    bi.bmiHeader.biSize = sizeof bi.bmiHeader;
    bi.bmiHeader.biWidth = w;
    bi.bmiHeader.biHeight = -h;
    bi.bmiHeader.biPlanes = 1;
    bi.bmiHeader.biBitCount = 32;
    s->picture = CreateDIBSection(NULL, &bi, DIB_RGB_COLORS, (void**)&s->bits, NULL, 0);
    if (!s->picture) return false;
    s->w = w;
    s->h = h;
    return true;
}

// Where the picture of the video is now, as seen in the still. The player keeps its shape and centers it.
static RECT FilmRect() {
    RECT r = { 0, 0, 0, 0 };
    if (!g_started || g_streams.empty()) return r;
    const Stream& st = g_streams[g_stream];
    GetWindowRect(g_video, &r);
    OffsetRect(&r, -g_fadeRect.left, -g_fadeRect.top);
    int w = r.right - r.left, h = r.bottom - r.top;
    if (st.width <= 0 || st.tall <= 0 || w <= 0 || h <= 0) { SetRectEmpty(&r); return r; }
    int fw = w, fh = MulDiv(w, st.tall, st.width);
    if (fh > h) { fh = h; fw = MulDiv(h, st.width, st.tall); }
    r.left += (w - fw) / 2;
    r.top += (h - fh) / 2;
    r.right = r.left + fw;
    r.bottom = r.top + fh;
    return r;
}

static void Blacken() {
    HDC dc = GetDC(g_fade);
    RECT r = { 0, 0, g_fadeRect.right - g_fadeRect.left, g_fadeRect.bottom - g_fadeRect.top };
    FillRect(dc, &r, (HBRUSH)GetStockObject(BLACK_BRUSH));
    ReleaseDC(g_fade, dc);
}

// Gets rows into the still that are not there yet.
static void ReadRows(HDC dc, HDC still, int first, int every) {
    LONGLONG start = Micros();
    for (int y = first; y < g_still.h; y += every) {
        if (g_rows[y] & ROW_READ) continue;
        BitBlt(still, 0, y, g_still.w, 1, dc, 0, y, SRCCOPY);
        g_rows[y] |= ROW_READ;
    }
    GdiFlush();
    g_fadeLog.read += (int)(Micros() - start);
}

// Shows the still darker, or some rows of it.
static void ShowRows(double black) {
    if (!g_still.picture || !MakeStill(&g_shade, g_still.w, g_still.h)) return;
    HDC dc = GetDC(g_fade), still = CreateCompatibleDC(dc), shade = CreateCompatibleDC(dc);
    HGDIOBJ oldStill = SelectObject(still, g_still.picture), oldShade = SelectObject(shade, g_shade.picture);
    int every = g_rowEvery, turn = g_rowTurn, w = g_still.w, h = g_still.h, rows = 0;
    ReadRows(dc, still, turn, every);
    LONGLONG start = Micros();
    DWORD part = (DWORD)((1 - black) * 256);
    for (int y = turn; y < h; y += every) {
        if (g_rows[y] & ROW_DONE) continue;
        const DWORD* from = g_still.bits + y * w;
        DWORD* to = g_shade.bits + y * w;
        DWORD any = 0;
        for (int n = w; n-- > 0; from++) {
            any |= *from;
            *to++ = ((*from & 0xFF00FF) * part >> 8 & 0xFF00FF) | ((*from & 0xFF00) * part >> 8 & 0xFF00);
        }
        bool dark = !(any & 0xF0F0F0);         // the borders of a video, mostly
        if (dark && g_fading == FADE_IN) g_rows[y] |= ROW_DONE;        // it is black already
        else if (dark) ZeroMemory(g_shade.bits + y * w, w * 4);
        if (dark) g_rows[y] |= ROW_KNOWN;
    }
    for (int y = turn; y < h; y += every) {
        if (g_rows[y] & ROW_DONE) continue;
        int end = y + 1;
        while (every == 1 && end < h && !(g_rows[end] & ROW_DONE)) end++;
        BitBlt(dc, 0, y, w, end - y, shade, 0, y, SRCCOPY);
        for (int i = y; i < end; i++) if (g_rows[i] & ROW_KNOWN) g_rows[i] |= ROW_DONE;
        rows += end - y;
        if (every == 1) y = end - 1;
    }
    GdiFlush();
    if (++g_rowTurn >= every) {
        g_rowTurn = 0;
        // Once around: as many rows as there is time for.
        if (rows) {
            int all = MulDiv((int)(Micros() - start), h, rows);
            g_rowEvery = all / ROWS_US + 1 < ROWS_APART ? all / ROWS_US + 1 : ROWS_APART;
        }
    }
    SelectObject(still, oldStill);
    SelectObject(shade, oldShade);
    DeleteDC(still);
    DeleteDC(shade);
    ReleaseDC(g_fade, dc);
}

// All of the still is needed later, also what no step has got to.
static void ReadRest() {
    HDC dc = GetDC(g_fade), still = CreateCompatibleDC(dc);
    HGDIOBJ old = SelectObject(still, g_still.picture);
    ReadRows(dc, still, 0, 1);
    SelectObject(still, old);
    DeleteDC(still);
    ReleaseDC(g_fade, dc);
}

// Whether a new window shows what was there before. Not if Windows puts the windows together, and not in Wine.
static bool KeepsPixels() {
    return LOBYTE(GetVersion()) < 6 && !GetProcAddress(GetModuleHandleW(L"ntdll.dll"), "wine_get_version");
}

static void SetGlass(double black) { SetLayeredWindowAttributes(g_fade, 0, (BYTE)(black * 255 + 0.5), LWA_ALPHA); }

static LRESULT CALLBACK FadeProc(HWND h, UINT m, WPARAM wp, LPARAM lp) {
    if (m == WM_ERASEBKGND) return 1;
    if (m == WM_MOUSEACTIVATE) return MA_NOACTIVATE;
    if (m != WM_PAINT) return DefWindowProcW(h, m, wp, lp);
    PAINTSTRUCT ps;
    HDC dc = BeginPaint(h, &ps);
    if (g_fadeGlass) FillRect(dc, &ps.rcPaint, (HBRUSH)GetStockObject(BLACK_BRUSH));
    EndPaint(h, &ps);
    if (!g_fadeGlass && h == g_fade && g_fading == FADE_BLACK) Blacken();      // else the steps do it
    return 0;
}

static void EndFade() {
    if (g_fading) {
        wchar_t s[200];
        wsprintfW(s, L"Full screen fade: first step after %d ms, %d steps to black and %d back, at most %d ms for one, %d ms for "
                  L"reading the screen, %s", g_fadeLog.first / 1000, g_fadeLog.out, g_fadeLog.in, g_fadeLog.longest / 1000,
                  g_fadeLog.read / 1000, g_fadeGlass ? L"by Windows" : (L"1 of " + Num(g_rowEvery) + L" rows at a time").c_str());
        Log(s);
    }
    if (g_fade) DestroyWindow(g_fade);
    g_fade = NULL;
    g_fading = FADE_OFF;
    g_fadeSlide.on = false;
    DropStill(&g_still);
    DropStill(&g_shade);
    if (!g_fullscreen) DropStill(&g_beforeFull);
}

static bool GlassOn() {
    static HRESULT (WINAPI *enabled)(BOOL*);
    static bool asked;
    if (!asked) {
        asked = true;
        HMODULE dwm = LoadLibraryW(L"dwmapi.dll");
        if (dwm) enabled = (HRESULT (WINAPI*)(BOOL*))(void*)GetProcAddress(dwm, "DwmIsCompositionEnabled");
    }
    BOOL on = FALSE;
    return enabled && enabled(&on) == S_OK && on;
}

static RECT MonitorOf(HWND h) {
    MONITORINFO mi = { sizeof mi, {0,0,0,0}, {0,0,0,0}, 0 };
    GetMonitorInfoW(MonitorFromWindow(h, MONITOR_DEFAULTTONEAREST), &mi);
    return mi.rcMonitor;
}

// The still that gets brighter, once the window has its new size.
static void NextStill() {
    int w = g_fadeRect.right - g_fadeRect.left, h = g_fadeRect.bottom - g_fadeRect.top;
    RECT was = g_filmRect, now = FilmRect(), all = { 0, 0, w, h };
    Still next;
    // Without the picture from before, there is nothing right to show around the video.
    if ((!g_fullscreen && (g_beforeFull.w != w || g_beforeFull.h != h)) || !g_still.picture || !MakeStill(&next, w, h)) { DropStill(&g_still); return; }
    HDC from = CreateCompatibleDC(NULL), to = CreateCompatibleDC(NULL);
    HGDIOBJ oldTo = SelectObject(to, next.picture), oldFrom = SelectObject(from, g_fullscreen ? g_still.picture : g_beforeFull.picture);
    if (g_fullscreen) FillRect(to, &all, (HBRUSH)GetStockObject(BLACK_BRUSH));
    else BitBlt(to, 0, 0, w, h, from, 0, 0, SRCCOPY);
    SelectObject(from, g_still.picture);
    if (!IsRectEmpty(&was) && !IsRectEmpty(&now)) {
        SetStretchBltMode(to, COLORONCOLOR);
        StretchBlt(to, now.left, now.top, now.right - now.left, now.bottom - now.top,
                   from, was.left, was.top, was.right - was.left, was.bottom - was.top, SRCCOPY);
    }
    SelectObject(to, oldTo);
    SelectObject(from, oldFrom);
    DeleteDC(from);
    DeleteDC(to);
    if (g_fullscreen) { DropStill(&g_beforeFull); g_beforeFull = g_still; g_still = Still(); }
    DropStill(&g_still);
    g_still = next;
}

static void SwitchFullscreen(bool on);

// What the user asks for goes through here. Leaving the video also ends full screen, but at once.
static void SetFullscreen(bool on) {
    if (g_fading == FADE_OUT || g_fading == FADE_BLACK) return;        // it is on the way
    if (on == g_fullscreen) return;
    if (g_fading) EndFade();
    ZeroMemory(&g_fadeLog, sizeof g_fadeLog);
    g_fadeLog.asked = Micros();
    g_fadeRect = MonitorOf(g_main);
    int w = g_fadeRect.right - g_fadeRect.left, h = g_fadeRect.bottom - g_fadeRect.top;
    g_fadeGlass = GlassOn();
    if (!OptionOn(L"FadeFullscreen") || !IsWindowVisible(g_main) || IsIconic(g_main) || (!g_fadeGlass && !MakeStill(&g_still, w, h))) {
        SwitchFullscreen(on);
        return;
    }
    if (!g_fadeGlass) {
        g_rows.assign(h, 0);
        g_rowTurn = 0;
        g_rowEvery = ROWS_APART;
        if (!KeepsPixels()) {
            LONGLONG start = Micros();
            HDC screen = GetDC(NULL), mem = CreateCompatibleDC(screen);
            HGDIOBJ old = SelectObject(mem, g_still.picture);
            BitBlt(mem, 0, 0, w, h, screen, g_fadeRect.left, g_fadeRect.top, SRCCOPY);
            SelectObject(mem, old);
            DeleteDC(mem);
            ReleaseDC(NULL, screen);
            g_rows.assign(h, ROW_READ);
            g_fadeLog.read = (int)(Micros() - start);
        }
        g_filmRect = FilmRect();
    }
    g_fade = CreateWindowExW(WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE | (g_fadeGlass ? WS_EX_LAYERED | WS_EX_TRANSPARENT : 0),
                             L"TxpFade", L"", WS_POPUP, g_fadeRect.left, g_fadeRect.top, w, h, g_main, NULL, g_inst, NULL);
    if (!g_fade) { EndFade(); SwitchFullscreen(on); return; }
    g_fadeWish = on;
    g_fading = FADE_OUT;
    SlideTo(&g_fadeSlide, 1);
    g_fadeLevel = 0;
    g_fadeStart = Micros();
    if (g_fadeGlass) SetGlass(0);
    ShowWindow(g_fade, SW_SHOWNOACTIVATE);
    UpdateWindow(g_fade);
}

// One step, see OnFrame.
static void FadeStep() {
    LONGLONG start = Micros();
    if (g_fading == FADE_BLACK) {
        // Two more pictures of the monitor, so that it has shown the black one.
        if (g_blackSteps++ < 2) return;
        if (!g_blackSince) {
            SwitchFullscreen(g_fadeWish);
            if (!g_fading) return;
            g_blackSince = Micros();
            if (!g_fadeGlass) NextStill();
        }
        if (Micros() - g_blackSince < BLACK_MS * 1000) return;
        if (!g_fadeGlass && !g_still.picture) { EndFade(); return; }
        g_fading = FADE_IN;
        SlideTo(&g_fadeSlide, 0);
        g_fadeStart = Micros();
        g_rows.assign(g_still.h, ROW_READ);
        g_rowTurn = 0;
        return;
    }
    bool out = g_fading == FADE_OUT, done;
    if (g_fadeGlass) {
        SlideStep(&g_fadeSlide);
        done = !g_fadeSlide.on;
        SetGlass(g_fadeSlide.now);
    } else {
        // The way is even, because a soft start would be seen as a delay. No step is so long that it would be a jump.
        double way = (double)(start - g_fadeStart) / (FADE_MS * 1000), was = out ? g_fadeLevel : 1 - g_fadeLevel;
        if (way > was + 0.2) { way = was + 0.2; g_fadeStart = start - (LONGLONG)(way * FADE_MS * 1000); }
        done = way >= 1;
        g_fadeLevel = done ? out : out ? way : 1 - way;
        if (!done) ShowRows(g_fadeLevel);
        else if (out) { ReadRest(); Blacken(); }
    }
    int took = (int)(Micros() - start);
    if (!g_fadeLog.out) g_fadeLog.first = (int)(start + took - g_fadeLog.asked);
    (out ? g_fadeLog.out : g_fadeLog.in)++;
    if (took > g_fadeLog.longest) g_fadeLog.longest = took;
    if (!done) return;
    if (!out) { EndFade(); return; }
    g_fading = FADE_BLACK;
    g_blackSteps = 0;
    g_blackSince = 0;
}
