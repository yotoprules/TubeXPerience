// The screen goes black and comes back when full screen begins or ends, if the user wants that. Included once, by
// main.cpp. See smooth.h for the steps.
//
// A black window lies over the whole monitor. Since Vista, Windows puts the windows together on the graphics card, and
// can show it as transparent as we like for next to nothing. XP cannot, and there MPlayer would paint over a
// window that is transparent. So there the window hides everything and shows a still of the screen that gets
// darker. Afterwards nobody can say what the screen will look like under it, so what gets brighter is put together:
// the still of the video in its new place, and around it what was there before full screen began.
// The window under it only changes while all is black.

enum { FADE_OFF, FADE_OUT, FADE_BLACK, FADE_IN };
enum { FADE_MS = 220, BLACK_MS = 150 };        // the player needs a moment to follow the new size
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

static void ShowFade(double black) {
    if (g_fadeGlass) { SetLayeredWindowAttributes(g_fade, 0, (BYTE)(black * 255 + 0.5), LWA_ALPHA); return; }
    HDC dc = GetDC(g_fade);
    RECT r = { 0, 0, g_fadeRect.right - g_fadeRect.left, g_fadeRect.bottom - g_fadeRect.top };
    if (black >= 1 || !g_still.picture || !MakeStill(&g_shade, g_still.w, g_still.h)) FillRect(dc, &r, (HBRUSH)GetStockObject(BLACK_BRUSH));
    else {
        GdiFlush();
        DWORD part = (DWORD)((1 - black) * 256);
        const DWORD* from = g_still.bits;
        DWORD* to = g_shade.bits;
        for (int n = g_still.w * g_still.h; n-- > 0; from++)
            *to++ = ((*from & 0xFF00FF) * part >> 8 & 0xFF00FF) | ((*from & 0xFF00) * part >> 8 & 0xFF00);
        HDC mem = CreateCompatibleDC(dc);
        HGDIOBJ old = SelectObject(mem, g_shade.picture);
        BitBlt(dc, 0, 0, r.right, r.bottom, mem, 0, 0, SRCCOPY);
        SelectObject(mem, old);
        DeleteDC(mem);
    }
    ReleaseDC(g_fade, dc);
}

static LRESULT CALLBACK FadeProc(HWND h, UINT m, WPARAM wp, LPARAM lp) {
    if (m == WM_ERASEBKGND) return 1;
    if (m == WM_MOUSEACTIVATE) return MA_NOACTIVATE;
    if (m != WM_PAINT) return DefWindowProcW(h, m, wp, lp);
    PAINTSTRUCT ps;
    HDC dc = BeginPaint(h, &ps);
    if (g_fadeGlass) FillRect(dc, &ps.rcPaint, (HBRUSH)GetStockObject(BLACK_BRUSH));
    EndPaint(h, &ps);
    if (!g_fadeGlass && h == g_fade) ShowFade(g_fadeSlide.now);
    return 0;
}

static void EndFade() {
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
    g_fadeRect = MonitorOf(g_main);
    int w = g_fadeRect.right - g_fadeRect.left, h = g_fadeRect.bottom - g_fadeRect.top;
    g_fadeGlass = GlassOn();
    if (!OptionOn(L"FadeFullscreen") || !IsWindowVisible(g_main) || IsIconic(g_main) || (!g_fadeGlass && !MakeStill(&g_still, w, h))) {
        SwitchFullscreen(on);
        return;
    }
    if (!g_fadeGlass) {
        HDC screen = GetDC(NULL), mem = CreateCompatibleDC(screen);
        HGDIOBJ old = SelectObject(mem, g_still.picture);
        BitBlt(mem, 0, 0, w, h, screen, g_fadeRect.left, g_fadeRect.top, SRCCOPY);
        SelectObject(mem, old);
        DeleteDC(mem);
        ReleaseDC(NULL, screen);
        g_filmRect = FilmRect();
    }
    g_fade = CreateWindowExW(WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE | (g_fadeGlass ? WS_EX_LAYERED | WS_EX_TRANSPARENT : 0),
                             L"TxpFade", L"", WS_POPUP, g_fadeRect.left, g_fadeRect.top, w, h, g_main, NULL, g_inst, NULL);
    if (!g_fade) { EndFade(); SwitchFullscreen(on); return; }
    g_fadeWish = on;
    g_fading = FADE_OUT;
    SlideTo(&g_fadeSlide, 1);
    if (g_fadeGlass) ShowFade(0);
    ShowWindow(g_fade, SW_SHOWNOACTIVATE);
    UpdateWindow(g_fade);
}

// One step, see OnFrame.
static void FadeStep() {
    if (g_fading == FADE_BLACK) {
        // Two more pictures of the monitor, so that it has shown the black one.
        if (g_blackSteps++ < 2) return;
        if (!g_blackSince) {
            SwitchFullscreen(g_fadeWish);
            if (!g_fading) return;
            if (!g_fadeGlass) NextStill();
            g_blackSince = Micros();
        }
        if (Micros() - g_blackSince < BLACK_MS * 1000) return;
        if (!g_fadeGlass && !g_still.picture) { EndFade(); return; }
        g_fading = FADE_IN;
        SlideTo(&g_fadeSlide, 0);
        return;
    }
    SlideStep(&g_fadeSlide);
    ShowFade(g_fadeSlide.now);
    if (g_fadeSlide.on) return;
    if (g_fading == FADE_IN) { EndFade(); return; }
    g_fading = FADE_BLACK;
    g_blackSteps = 0;
    g_blackSince = 0;
}
