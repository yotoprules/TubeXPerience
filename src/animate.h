// The controls and the panel next to the video slide in and out. Included once, by main.cpp. See smooth.h.
//
// The video gets its new size once and not with every step: MPlayer and mpv both need a moment for that. So it
// makes room before the panel comes and takes the room back after the panel has gone, and in between what is
// not covered is black. The panel never covers the video, because MPlayer would paint over it.

static bool g_barWhole;                // for the log

// Whether the controls in full screen can come up from below the screen with their whole size. That is much less work for
// Windows than another size with each step, but not without composition, where what comes into view has to be drawn, and
// not with another monitor below, where they would be seen.
static bool BarMoves(const RECT& below) { return GlassOn() && !MonitorFromRect(&below, MONITOR_DEFAULTTONULL); }

// The controls in full screen. Where they cannot move, they grow from the lower edge.
static void PlaceBar() {
    Sized as(WINDOW);
    RECT rc;
    GetClientRect(g_main, &rc);
    int h = g_barSlide.on ? (int)(BAR_HEIGHT * g_barSlide.now + 0.5) : (int)BAR_HEIGHT;
    if (h < 1) h = 1;
    POINT p = { 0, rc.bottom - h };
    ClientToScreen(g_main, &p);
    RECT below = { p.x, p.y + h, p.x + g_barWidth, p.y + h + BAR_HEIGHT };
    g_barWhole = g_barSlide.on && BarMoves(below);
    if (g_barWhole) h = BAR_HEIGHT;
    SetWindowPos(g_bar, NULL, p.x, p.y, g_barWidth, h, SWP_NOZORDER | SWP_NOOWNERZORDER | SWP_NOACTIVATE);
}

static void ShowBar(bool on) {
    g_barShown = on;
    if (g_animate) SlideTo(&g_barSlide, on);
    if (on) { PlaceBar(); ShowWindow(g_bar, SW_SHOWNA); }
    else if (!g_animate) ShowWindow(g_bar, SW_HIDE);
}

// Left edge of the panel, if it has all its room from x on.
static int PanelAt(int x, int w) { return g_panelSlide.on && !g_moveSide.on ? x + w - (int)(w * g_panelSlide.now + 0.5) : x; }

// For the log, now and then: how evenly the controls came or went.
static void LogBar() {
    static int steps, longest;
    static LONGLONG last;
    static DWORD said;
    LONGLONG now = Micros();
    if (steps && now - last > longest) longest = (int)(now - last);
    last = now;
    steps++;
    if (g_barSlide.on) return;
    if (!said || GetTickCount() - said > 10000) {
        said = GetTickCount();
        Log(L"The controls slid in " + Num(steps) + (g_barWhole ? L" steps as a whole" : L" steps, growing") + L", at most " + Num(longest / 1000) + L" ms apart");
    }
    steps = longest = 0;
}

static void StopSlides() { g_barSlide.on = g_panelSlide.on = g_sideLeaving = false; }

// Says in the log how well scrolling goes on this PC, now and then, for the videos and for the side panel.
static void LogSteps(bool side, LONGLONG start) {
    static struct { int steps, all, longest, late, gap, uneven; DWORD said; LONGLONG last; } logs[2];
    static bool was;
    auto& l = logs[side];
    int took = (int)(Micros() - start);
    if (side != was || !l.steps) {       // what was spent on the other list does not count
        l.steps = l.all = l.longest = l.late = l.gap = l.uneven = 0;
        ZeroMemory(&g_spent, sizeof g_spent);
        g_composed = g_stepped = Phase();
        ZeroMemory(&g_cardSeen, sizeof g_cardSeen);
        was = side;
    }
    int gap = l.last ? (int)(start - l.last) : 0;
    l.last = g_glide.on || g_sideGlide.on || g_pageGlide.on ? start : 0;
    l.steps++;
    l.all += took;
    if (took > l.longest) l.longest = took;
    if (gap > 2 * g_frameLong - 2000) l.late++;
    if (gap > l.gap) l.gap = gap;
    if (gap && (gap < g_frameLong * 6 / 10 || gap > g_frameLong * 14 / 10)) l.uneven++;
    if (l.last || l.steps < 20 || (l.said && GetTickCount() - l.said < 30000)) return;
    int n = l.steps;
    wchar_t s[900];
    wsprintfW(s, L"Smooth scrolling, %s: %d steps, %d us for one (scroll bar %d and at most %d, move %d, draw %d, copy %d), at most %d ms. "
              L"%d of them after more than one picture of the monitor (%d us, %s), at most %d ms apart. %d pictures unpacked, %d us for one. %d us ahead, %d parts late, %d uneven%s. Windows composes %d to %d us after the monitor, steps begin %d to %d after", side ? L"side panel" : L"videos", n, l.all / n,
              g_spent.bar / n, g_spent.barMost, g_spent.move / n, g_spent.draw / n, g_spent.copy / n, l.longest / 1000, l.late, g_frameLong, g_paced ? L"in step with the card" : g_frameTime ? g_vblank ? L"with the monitor" : L"in step" : L"by the clock", l.gap / 1000,
              g_spent.unpacked, g_spent.unpacked ? g_spent.unpack / g_spent.unpacked : 0, g_spent.ahead / n, g_spent.parts, l.uneven, g_started ? L", next to a video" : L"",
              g_composed.least, g_composed.most, g_stepped.least, g_stepped.most);
    Log(s);
    if (g_cardSeen.pictures) {
        wsprintfW(s, L"Shown by the graphics card: %d steps, %d pictures of the monitor without a new one", g_cardSeen.pictures, g_cardSeen.held);
        Log(s);
    }
    l.said = GetTickCount();
    l.steps = 0;
}

// The scroll bars of the lists next to and below the video, which could wait until now.
static void BarsAfterStep() {
    Glide* all[] = { &g_sideGlide, &g_pageGlide };
    for (int i = 0; i < 2; i++) if (all[i]->barOf) SetBar(all[i], all[i]->barOf, all[i]->barNext, true);
}

static bool BoxesMove();                // see pane.h
static bool BoxesOnTheirWay();

static bool ListsMove() { return g_glide.on || g_sideGlide.on || g_pageGlide.on; }

// True if the card takes over the panel, whose slide then starts with the next step.
static bool PanelBegins() {
    if (g_moveSide.on || g_panelSlide.start || !g_playerView) return false;
    RECT v, s, all;
    GetClientRect(g_video, &v);
    GetClientRect(g_side, &s);
    GetClientRect(g_main, &all);
    int x = PageOn() ? all.right - s.right : v.right, y = PageOn() ? (int)TOOL_HEIGHT : 0;
    RECT area = { x, y, x + s.right, y + s.bottom };
    return MoverBegin(&g_moveSide, g_side, area, g_sideLeaving);
}

// Something moves that the card shows, so whatever else is new can wait for the next step.
static bool CardsMove() { return ListsMove() || g_movePane.on || g_moveSide.on || (BoxesOnTheirWay() && CardOf(g_pane)); }

static void OnFrame() {
    LONGLONG start = Micros();
    bool videos = g_glide.on, side = g_sideGlide.on || g_pageGlide.on;
    // XP lets a thread run for up to a tenth of a second before one of the same rank gets its turn, and those
    // that fetch the pictures have a lot to decrypt. Not next to a video, where the player needs its turn too.
    static bool first;
    if ((videos || (side && !OneProcessor())) && !first) first = SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_ABOVE_NORMAL);
    g_inStep = true;
    GlideStep(&g_glide);
    GlideStep(&g_sideGlide);
    GlideStep(&g_pageGlide);
    HWND moving = g_glide.on ? g_list : g_sideGlide.on ? g_sideList : g_pageGlide.on ? g_pageList : NULL;
    CardView* pace = moving ? CardOf(moving) : NULL;
    CardShow(pace);
    if (videos || side) LogSteps(!videos, start);
    BarsAfterStep();
    if (side && !OneProcessor()) {     // and then more of what comes next
        LONGLONG from = Micros();
        // Where the card keeps a picture in hand, more of it can be drawn now, and less is left for the steps.
        int time = g_cardPace ? g_frameLong * 2 / 5 : g_frameLong / 4;
        StripAhead(&g_sideGlide, from, time);
        StripAhead(&g_pageGlide, from, time);
        g_spent.ahead += (int)(Micros() - from);
    }
    if (videos && UseBands()) AfterStep();
    if (first && !ListsMove()) { SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_NORMAL); first = false; }
    if (g_barSlide.on) {
        SlideStep(&g_barSlide);
        LogBar();
        if (!g_barSlide.on && !g_barShown) ShowWindow(g_bar, SW_HIDE);
        PlaceBar();
        RedrawWindow(g_bar, NULL, NULL, RDW_UPDATENOW | RDW_ALLCHILDREN);
    }
    CheckMovers();
    if (g_panelSlide.on && !PanelBegins()) {
        SlideStep(&g_panelSlide);
        if (g_moveSide.on) {
            MoverStep(&g_moveSide, (int)(g_moveSide.v->w * g_panelSlide.now + 0.5), true);
            if (!g_panelSlide.on && !g_sideLeaving) MoverEnd(&g_moveSide, false);
        }
        if (!g_panelSlide.on && g_sideLeaving) {
            g_sideLeaving = false;
            g_movesLast = true;
            Layout();
            g_movesLast = false;
            MoverEnd(&g_moveSide);
            SetTimer(g_main, TIMER_REDRAW, 700, NULL);     // see SetFullscreen
        } else if (!g_moveSide.on) {
            RECT v, s;
            GetClientRect(g_video, &v);
            GetClientRect(g_side, &s);
            RECT all;
            GetClientRect(g_main, &all);
            SetWindowPos(g_side, NULL, PanelAt(PageOn() ? all.right - s.right : v.right, s.right), PageOn() ? (int)TOOL_HEIGHT : 0, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
            RedrawWindow(g_side, NULL, NULL, RDW_UPDATENOW | RDW_ALLCHILDREN);
            RedrawWindow(g_main, NULL, NULL, RDW_UPDATENOW | RDW_NOCHILDREN);     // not the player: it may be stuck
        }
    }
    BoxesMove();
    g_inStep = false;
    if (pace) CardShow(pace, true);
    else CardShow(g_moveSide.on ? g_moveSide.v : g_movePane.on ? g_movePane.v : BoxesOnTheirWay() ? CardOf(g_pane) : NULL);
    bool fading = g_fading != 0;
    if (fading) FadeStep();
    if (!g_glide.on && !g_sideGlide.on && !g_pageGlide.on && !g_barSlide.on && !g_panelSlide.on && !BoxesOnTheirWay() && !g_fading) ResetEvent(g_frames);
    LONGLONG end = Micros();
    bool busy = g_started && !g_paused && !g_mpv;
    InterlockedExchange(&g_frameAfter, (LONG)(end + (!OneProcessor() ? 0 : fading ? (end - start) / 3 : busy ? end - start : (end - start) / 2)));
    InterlockedExchange(&g_frameAsked, 0);
    SetEvent(g_frameDone);
}
