// The screen goes black and comes back when full screen begins or ends, if the user wants that. Included once, by
// main.cpp. See smooth.h for the steps.
//
// Three ways, the best that the PC can do:
// - Since Vista, Windows puts the windows together on the graphics card, and can show a black window over the whole
//   monitor as transparent as we like for next to nothing.
// - XP cannot, and there MPlayer would paint over a window that is transparent. But the graphics card has a table, the
//   gamma ramp, that says how bright each color is shown on the monitor. Changing that darkens everything, and not one
//   pixel has to be sent. Windows only allows about half the way with it, so a black window does the rest at once.
// - Where the card does not let us, the window hides everything and shows a still of the screen that gets darker.
//   Afterwards nobody can say what the screen will look like under it, so what gets brighter is put together: the still
//   of the video in its new place, and around it what was there before full screen began. An old graphics card needs up
//   to a tenth of a second for each step, so this is choppy there.
// The window under it only changes while all is black.

enum { FADE_OFF, FADE_OUT, FADE_BLACK, FADE_IN };
enum { FADE_MS = 220, BLACK_MS = 150, RAMP_BLACK_MS = 250 };   // the player needs a moment to follow the new size,
                                                               // and with the ramp nothing hides it afterwards
enum { BY_WINDOWS, BY_RAMP, BY_STILLS };
enum { ROW_KNOWN = 1, ROW_DONE = 2 };        // it was looked at, is black and stays so
struct Still { HBITMAP picture = NULL; DWORD* bits = NULL; int w = 0, h = 0; };
static HWND g_fade;
static int g_fading;                   // one of the above
static int g_fadeWay = BY_STILLS;
static bool g_fadeWish;
static Slide g_fadeSlide = { FADE_MS };
static int g_blackSteps;
static LONGLONG g_blackSince;
static RECT g_fadeRect;                // the monitor
static Still g_still, g_shade, g_beforeFull;       // of the whole monitor: the picture, how it is shown now, and before full screen
static RECT g_filmRect;                // the video in the still
static std::vector<BYTE> g_rows;       // for each row of the still, some of the above
static LONGLONG g_fadeStart;           // of this half
static double g_fadeLevel;             // how black it is, not by Windows
static struct { LONGLONG asked; int first, out, in, longest, read, refused; } g_fadeLog;        // in microseconds, and steps

typedef WORD Ramp[3][256];
static Ramp g_ramp, g_rampDark;        // as it was, and as dark as Windows allows
static HDC g_rampOf;                   // the monitor, as long as the ramp is not as it was

// Also called after a crash, so it takes no memory.
static void RestoreRamp() {
    if (!g_rampOf) return;
    SetDeviceGammaRamp(g_rampOf, g_ramp);
    DeleteDC(g_rampOf);
    g_rampOf = NULL;
}

// Whether the ramp can be changed. It may have been set for this monitor, so all goes from there and back to it.
static bool TakeRamp() {
    MONITORINFOEXW mi;
    ZeroMemory(&mi, sizeof mi);
    mi.cbSize = sizeof mi;
    if (!GetMonitorInfoW(MonitorFromWindow(g_main, MONITOR_DEFAULTTONEAREST), &mi)) return false;
    g_rampOf = CreateDCW(L"DISPLAY", mi.szDevice, NULL, NULL);
    if (!g_rampOf) return false;
    bool good = GetDeviceGammaRamp(g_rampOf, g_ramp);
    for (int c = 0; c < 3; c++) if (g_ramp[c][255] <= g_ramp[c][0]) good = false;      // some drivers only say that they can
    if (!good || !SetDeviceGammaRamp(g_rampOf, g_ramp)) {
        DeleteDC(g_rampOf);
        g_rampOf = NULL;
        return false;
    }
    // Windows refuses a ramp with an entry that is further than this from a straight line, in 256ths.
    DWORD range = 0, size = sizeof range, type = 0;
    HKEY k;
    if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, L"SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion\\ICM", 0, KEY_READ, &k) == ERROR_SUCCESS) {
        if (RegQueryValueExW(k, L"GdiICMGammaRange", NULL, &type, (BYTE*)&range, &size) != ERROR_SUCCESS || type != REG_DWORD) range = 0;
        RegCloseKey(k);
    }
    if (range < 128 || range > 256) range = 128;
    for (int c = 0; c < 3; c++) for (int i = 0; i < 256; i++) {
        int least = (i - (int)range + 1) * 256;            // one more, to be sure
        g_rampDark[c][i] = (WORD)(least < 0 ? 0 : least < g_ramp[c][i] ? least : g_ramp[c][i]);
    }
    return true;
}

static void SetRamp(double black) {
    Ramp now;
    for (int c = 0; c < 3; c++) for (int i = 0; i < 256; i++) now[c][i] = (WORD)(g_ramp[c][i] + (g_rampDark[c][i] - g_ramp[c][i]) * black);
    if (!SetDeviceGammaRamp(g_rampOf, now)) g_fadeLog.refused++;
}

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

// Shows the still darker.
static void ShowStill(double black) {
    if (!g_still.picture || !MakeStill(&g_shade, g_still.w, g_still.h)) return;
    int w = g_still.w, h = g_still.h;
    DWORD part = (DWORD)((1 - black) * 256);
    for (int y = 0; y < h; y++) {
        if (g_rows[y] & ROW_DONE) continue;
        const DWORD* from = g_still.bits + y * w;
        DWORD* to = g_shade.bits + y * w;
        DWORD any = 0;
        for (int n = w; n-- > 0; from++) {
            any |= *from;
            *to++ = ((*from & 0xFF00FF) * part >> 8 & 0xFF00FF) | ((*from & 0xFF00) * part >> 8 & 0xFF00);
        }
        if (any & 0xF0F0F0) continue;          // else it is a border of the video, mostly
        if (g_fading == FADE_IN) g_rows[y] |= ROW_DONE;        // it is black already
        else ZeroMemory(g_shade.bits + y * w, w * 4);
        g_rows[y] |= ROW_KNOWN;
    }
    HDC dc = GetDC(g_fade), shade = CreateCompatibleDC(dc);
    HGDIOBJ old = SelectObject(shade, g_shade.picture);
    for (int y = 0, end; y < h; y = end) {
        end = y + 1;
        if (g_rows[y] & ROW_DONE) continue;
        while (end < h && !(g_rows[end] & ROW_DONE)) end++;
        BitBlt(dc, 0, y, w, end - y, shade, 0, y, SRCCOPY);
        for (int i = y; i < end; i++) if (g_rows[i] & ROW_KNOWN) g_rows[i] |= ROW_DONE;
    }
    GdiFlush();
    SelectObject(shade, old);
    DeleteDC(shade);
    ReleaseDC(g_fade, dc);
}

static void ReadScreen() {
    LONGLONG start = Micros();
    HDC screen = GetDC(NULL), mem = CreateCompatibleDC(screen);
    HGDIOBJ old = SelectObject(mem, g_still.picture);
    BitBlt(mem, 0, 0, g_still.w, g_still.h, screen, g_fadeRect.left, g_fadeRect.top, SRCCOPY);
    GdiFlush();
    SelectObject(mem, old);
    DeleteDC(mem);
    ReleaseDC(NULL, screen);
    g_fadeLog.read = (int)(Micros() - start);
}

static void SetGlass(double black) { SetLayeredWindowAttributes(g_fade, 0, (BYTE)(black * 255 + 0.5), LWA_ALPHA); }

static LRESULT CALLBACK FadeProc(HWND h, UINT m, WPARAM wp, LPARAM lp) {
    Sized as(WINDOW);
    if (m == WM_ERASEBKGND) return 1;
    if (m == WM_MOUSEACTIVATE) return MA_NOACTIVATE;
    if (m != WM_PAINT) return DefWindowProcW(h, m, wp, lp);
    PAINTSTRUCT ps;
    HDC dc = BeginPaint(h, &ps);
    if (g_fadeWay == BY_WINDOWS) FillRect(dc, &ps.rcPaint, (HBRUSH)GetStockObject(BLACK_BRUSH));
    EndPaint(h, &ps);
    if (g_fadeWay != BY_WINDOWS && h == g_fade && g_fading == FADE_BLACK) Blacken();      // else the steps do it
    return 0;
}

static void EndFade() {
    if (g_fading) {
        wchar_t s[200];
        wsprintfW(s, L"Full screen fade: first step after %d ms, %d steps to black and %d back, at most %d ms for one, %d ms for "
                  L"reading the screen, %s, %d refused", g_fadeLog.first / 1000, g_fadeLog.out, g_fadeLog.in, g_fadeLog.longest / 1000,
                  g_fadeLog.read / 1000, g_fadeWay == BY_WINDOWS ? L"by Windows" : g_fadeWay == BY_RAMP ? L"by the gamma ramp" : L"with stills",
                  g_fadeLog.refused);
        Log(s);
    }
    if (g_fade) DestroyWindow(g_fade);
    RestoreRamp();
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
    bool fade = OptionOn(L"FadeFullscreen") && IsWindowVisible(g_main) && !IsIconic(g_main);
    if (fade) g_fadeWay = GlassOn() ? BY_WINDOWS : TakeRamp() ? BY_RAMP : BY_STILLS;
    if (!fade || (g_fadeWay == BY_STILLS && !MakeStill(&g_still, w, h))) {
        SwitchFullscreen(on);
        return;
    }
    if (g_fadeWay == BY_STILLS) {
        ReadScreen();
        g_rows.assign(h, 0);
        g_filmRect = FilmRect();
    }
    g_fade = CreateWindowExW(WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE | (g_fadeWay == BY_WINDOWS ? WS_EX_LAYERED | WS_EX_TRANSPARENT : 0),
                             L"TxpFade", L"", WS_POPUP, g_fadeRect.left, g_fadeRect.top, w, h, g_main, NULL, g_inst, NULL);
    if (!g_fade) { EndFade(); SwitchFullscreen(on); return; }
    g_fadeWish = on;
    g_fading = FADE_OUT;
    SlideTo(&g_fadeSlide, 1);
    g_fadeLevel = 0;
    g_fadeStart = Micros();
    if (g_fadeWay == BY_RAMP) return;          // the window comes when it is dark
    if (g_fadeWay == BY_WINDOWS) SetGlass(0);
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
            if (g_fadeWay == BY_STILLS) NextStill();
        }
        if (Micros() - g_blackSince < (g_fadeWay == BY_RAMP ? RAMP_BLACK_MS : BLACK_MS) * 1000) return;
        if (g_fadeWay == BY_STILLS && !g_still.picture) { EndFade(); return; }
        if (g_fadeWay == BY_RAMP) {
            ShowWindow(g_fade, SW_HIDE);
            RedrawWindow(g_main, NULL, NULL, RDW_UPDATENOW | RDW_ALLCHILDREN);     // what it hid, while it is still dark
        }
        g_fading = FADE_IN;
        SlideTo(&g_fadeSlide, 0);
        g_fadeStart = Micros();
        g_rows.assign(g_still.h, 0);
        return;
    }
    bool out = g_fading == FADE_OUT, done;
    if (g_fadeWay == BY_WINDOWS) {
        SlideStep(&g_fadeSlide);
        done = !g_fadeSlide.on;
        SetGlass(g_fadeSlide.now);
    } else {
        // The way is even, because a soft start would be seen as a delay. No step is so long that it would be a jump.
        double way = (double)(start - g_fadeStart) / (FADE_MS * 1000), was = out ? g_fadeLevel : 1 - g_fadeLevel;
        if (way > was + 0.2) { way = was + 0.2; g_fadeStart = start - (LONGLONG)(way * FADE_MS * 1000); }
        done = way >= 1;
        g_fadeLevel = done ? out : out ? way : 1 - way;
        if (g_fadeWay == BY_RAMP) SetRamp(g_fadeLevel);
        else if (!done) ShowStill(g_fadeLevel);
        if (done && out) {
            if (g_fadeWay == BY_RAMP) ShowWindow(g_fade, SW_SHOWNOACTIVATE);
            Blacken();
        }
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
