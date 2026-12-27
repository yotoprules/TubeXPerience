// The controls and the panel next to the video slide in and out. Included once, by main.cpp. See smooth.h.
//
// The video gets its new size once and not with every step: MPlayer and mpv both need a moment for that. So it
// makes room before the panel comes and takes the room back after the panel has gone, and in between what is
// not covered is black. The panel never covers the video, because MPlayer would paint over it.

// The controls in full screen. They grow from the lower edge, because there can be another monitor below.
static void PlaceBar() {
    RECT rc;
    GetClientRect(g_main, &rc);
    int h = g_barSlide.on ? (int)(BAR_HEIGHT * g_barSlide.now + 0.5) : (int)BAR_HEIGHT;
    if (h < 1) h = 1;
    POINT p = { 0, rc.bottom - h };
    ClientToScreen(g_main, &p);
    SetWindowPos(g_bar, NULL, p.x, p.y, g_barWidth, h, SWP_NOZORDER | SWP_NOOWNERZORDER | SWP_NOACTIVATE);
}

static void ShowBar(bool on) {
    g_barShown = on;
    if (g_animate) SlideTo(&g_barSlide, on);
    if (on) { PlaceBar(); ShowWindow(g_bar, SW_SHOWNA); }
    else if (!g_animate) ShowWindow(g_bar, SW_HIDE);
}

// Left edge of the panel, if it has all its room from x on.
static int PanelAt(int x, int w) { return g_panelSlide.on ? x + w - (int)(w * g_panelSlide.now + 0.5) : x; }

// The place that the panel is about to take or has just left.
static bool ErasePanelGap(HDC dc) {
    if (!g_playerView || !g_panelSlide.on) return false;
    RECT rc, v;
    GetClientRect(g_main, &rc);
    FillRect(dc, &rc, BrushOf(SHADE_FACE));
    GetClientRect(g_video, &v);
    rc.left = v.right;
    rc.bottom = v.bottom;
    FillRect(dc, &rc, (HBRUSH)GetStockObject(BLACK_BRUSH));
    return true;
}

static void StopSlides() { g_barSlide.on = g_panelSlide.on = g_sideLeaving = false; }

// Says in the log how well scrolling goes on this PC, now and then.
static void LogSteps(LONGLONG took) {
    static int steps, all, longest;
    static DWORD said;
    steps++;
    all += (int)took;
    if (took > longest) longest = (int)took;
    if (g_glide.on || g_sideGlide.on || steps < 20 || (said && GetTickCount() - said < 60000)) return;
    wchar_t s[160];
    wsprintfW(s, L"Smooth scrolling: %d steps, %d.%d ms for one, at most %d ms, %d ms apart", steps,
              all / steps / 1000, all / steps / 100 % 10, longest / 1000, g_stepGap / 1000);
    Log(s);
    said = GetTickCount();
    steps = all = longest = 0;
}

static void OnFrame() {
    LONGLONG start = Micros();
    bool scrolls = g_glide.on || g_sideGlide.on;
    GlideStep(&g_glide);
    GlideStep(&g_sideGlide);
    if (scrolls) LogSteps(Micros() - start);
    if (g_barSlide.on) {
        SlideStep(&g_barSlide);
        if (!g_barSlide.on && !g_barShown) ShowWindow(g_bar, SW_HIDE);
        PlaceBar();
        RedrawWindow(g_bar, NULL, NULL, RDW_UPDATENOW | RDW_ALLCHILDREN);
    }
    if (g_panelSlide.on) {
        SlideStep(&g_panelSlide);
        if (!g_panelSlide.on && g_sideLeaving) {
            g_sideLeaving = false;
            Layout();
            SetTimer(g_main, TIMER_REDRAW, 700, NULL);     // see SetFullscreen
        } else {
            RECT v, s;
            GetClientRect(g_video, &v);
            GetClientRect(g_side, &s);
            SetWindowPos(g_side, NULL, PanelAt(v.right, s.right), 0, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
            RedrawWindow(g_side, NULL, NULL, RDW_UPDATENOW | RDW_ALLCHILDREN);
            RedrawWindow(g_main, NULL, NULL, RDW_UPDATENOW | RDW_NOCHILDREN);     // not the player: it may be stuck
        }
    }
    if (!g_glide.on && !g_sideGlide.on && !g_barSlide.on && !g_panelSlide.on) ResetEvent(g_frames);
    LONGLONG end = Micros();
    bool busy = g_started && !g_paused && !g_mpv;
    InterlockedExchange(&g_frameAfter, (LONG)(end + (busy ? end - start : (end - start) / 2)));
    InterlockedExchange(&g_frameAsked, 0);
}
