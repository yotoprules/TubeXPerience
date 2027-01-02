// Smooth scrolling and animations, both off unless the user turns them on. Included once, by main.cpp.
//
// Whatever moves gets one step for each picture that the monitor shows. A small thread waits for the monitor,
// or for the clock where Windows cannot tell (XP), and posts WM_FRAME. How far a step goes follows from the time
// that has passed, so an old PC takes fewer steps and is not later at the end. With only one or two processors the
// window then rests, so that the rest of the PC gets its turn: for
// half the time that the step took, and for as long as it took while MPlayer needs the processor for a video.
// What comes into view is drawn once for the whole way and then copied, so most steps only move pixels.
// When nothing moves, there are no steps and the thread sleeps.

enum { TIMER_AHEAD = 51 };
static bool g_smooth, g_animate;

static LONGLONG Micros() {
    static LARGE_INTEGER f;
    LARGE_INTEGER n;
    if (!f.QuadPart) QueryPerformanceFrequency(&f);
    QueryPerformanceCounter(&n);
    return n.QuadPart / f.QuadPart * 1000000 + n.QuadPart % f.QuadPart * 1000000 / f.QuadPart;
}

// ---------------------------------------------------------------- the steps

static HANDLE g_frames;                // set while something moves
static HANDLE g_frameDone;             // set when a step is done
static bool g_paced;                   // the steps follow the graphics card, see card.h
static volatile LONG g_frameAsked;     // WM_FRAME is on its way or being worked on
static volatile LONG g_frameAfter;     // the next one not before this, in Micros()
static int g_frameLong = 16667;        // time between two pictures of the monitor, in microseconds
static bool CardsMove();               // see animate.h
static bool g_inStep;                  // OnFrame is at work, and shows what the card has at the end of the step
static LONGLONG g_frameTime;           // when the monitor began with the picture before this step, 0 if not known

static bool OneProcessor() {           // or two, which on a Pentium 4 are one that says it is two
    static int n;
    if (!n) { SYSTEM_INFO si; GetSystemInfo(&si); n = si.dwNumberOfProcessors; }
    return n < 3;
}

// Windows wakes us a little earlier or later each time, and other work can hold up a step, but the monitor shows
// its pictures evenly. So the steps are measured on the monitor's clock: it goes on by whole pictures, and only
// follows the time of waking up slowly.
static LONGLONG MonitorTime(LONGLONG was, LONGLONG now, int frame) {
    LONGLONG n = was ? (now - was + frame / 2) / frame : 0;
    if (n < 1 || n > 8) return now;
    LONGLONG next = was + n * frame;
    return next + (now - next) / 8;
}

static int FrameMicros() {
    HDC dc = GetDC(NULL);
    int hz = GetDeviceCaps(dc, VREFRESH);
    ReleaseDC(NULL, dc);
    return 1000000 / (hz < 30 ? 60 : hz > 500 ? 500 : hz);     // 0 and 1 mean that it is not known
}

// The moment when the monitor has shown a picture and begins with the next, from the driver of the graphics card. DwmFlush
// waits for Windows to put the windows together instead, which comes at odd times next to a video: some steps then
// shared one picture of the monitor, and the next picture had none. Since Windows Vista.
static bool g_vblank;                  // it is used
struct VBlank {
    struct Open { HDC dc; UINT adapter; LUID id; UINT source; };
    struct Wait { UINT adapter, device, source; };
    LONG (WINAPI *open)(Open*);
    LONG (WINAPI *wait)(const Wait*);
    LONG (WINAPI *close)(const UINT*);
    Wait at;
    HMONITOR monitor;
    VBlank() : at(), monitor(NULL) {
        HMODULE gdi = GetModuleHandleW(L"gdi32.dll");
        open = (LONG (WINAPI*)(Open*))(void*)GetProcAddress(gdi, "D3DKMTOpenAdapterFromHdc");
        wait = (LONG (WINAPI*)(const Wait*))(void*)GetProcAddress(gdi, "D3DKMTWaitForVerticalBlankEvent");
        close = (LONG (WINAPI*)(const UINT*))(void*)GetProcAddress(gdi, "D3DKMTCloseAdapter");
    }
    void End() { if (at.adapter) close(&at.adapter); at.adapter = 0; monitor = NULL; }
    // For the monitor that the window is on. hz: how many pictures it shows in a second
    bool Begin(int* hz) {
        if (!open || !wait || !close) return false;
        HMONITOR m = MonitorFromWindow(g_main, MONITOR_DEFAULTTONEAREST);
        MONITORINFOEXW mi;
        mi.cbSize = sizeof mi;
        if (!GetMonitorInfoW(m, &mi)) return false;
        HDC dc = CreateDCW(NULL, mi.szDevice, NULL, NULL);
        if (!dc) return false;
        *hz = GetDeviceCaps(dc, VREFRESH);
        if (m != monitor || !at.adapter) {
            End();
            Open o;
            ZeroMemory(&o, sizeof o);
            o.dc = dc;
            if (open(&o) >= 0) { at.adapter = o.adapter; at.source = o.source; monitor = m; }
        }
        DeleteDC(dc);
        return at.adapter != 0;
    }
};

// For the log: when Windows puts the windows together, and when our steps begin, both counted from the moment of the
// monitor, in microseconds.
struct Phase {
    int least, most, count;
    void Add(int us) { if (!count || us < least) least = us; if (!count || us > most) most = us; count++; }
};
static Phase g_composed, g_stepped;

// A step that is not done yet when Windows puts the windows together is seen in the next picture of the monitor, or half
// of it in this one. Windows does that soon after the monitor's moment, when a step of several milliseconds would still
// be on its way. So where there is time for it, a step begins later, and is done well before the next time.
static int StepDelay(int frame) { return OneProcessor() || frame < 10000 ? 0 : frame * 2 / 5; }

static DWORD WINAPI FrameThread(void*) {
    static VBlank blank;
    HMODULE dwm = LoadLibraryW(L"dwmapi.dll");                 // since Vista
    HRESULT (WINAPI *flush)() = dwm ? (HRESULT (WINAPI*)())(void*)GetProcAddress(dwm, "DwmFlush") : NULL;
    HRESULT (WINAPI *enabled)(BOOL*) = dwm ? (HRESULT (WINAPI*)(BOOL*))(void*)GetProcAddress(dwm, "DwmIsCompositionEnabled") : NULL;
    HRESULT (WINAPI *timing)(HWND, DWM_TIMING_INFO*) =
        dwm ? (HRESULT (WINAPI*)(HWND, DWM_TIMING_INFO*))(void*)GetProcAddress(dwm, "DwmGetCompositionTimingInfo") : NULL;
    for (;;) {
        WaitForSingleObject(g_frames, INFINITE);
        BOOL on = FALSE;
        bool monitor = flush && enabled && enabled(&on) == S_OK && on;
        int frame = FrameMicros(), quick = 0;
        DWM_TIMING_INFO info;
        ZeroMemory(&info, sizeof info);
        info.cbSize = sizeof info;
        LARGE_INTEGER f = {};
        // With several monitors, this is the one that DwmFlush waits for.
        if (monitor && timing && timing(NULL, &info) == S_OK && QueryPerformanceFrequency(&f)) {
            LONGLONG us = (LONGLONG)info.qpcRefreshPeriod * 1000000 / f.QuadPart;
            if (us >= 2000 && us <= 40000) frame = (int)us;
        }
        int hz = 0;
        bool direct = monitor && blank.Begin(&hz);
        if (direct && hz >= 30 && hz <= 500 && abs(1000000 / hz - frame) > 500) frame = 1000000 / hz;      // another monitor
        g_vblank = direct;
        g_frameLong = frame;
        LONGLONG clock = 0;
        timeBeginPeriod(1);
        LONGLONG next = Micros();
        while (WaitForSingleObject(g_frames, 0) == WAIT_OBJECT_0) {
            LONGLONG before = Micros();
            // The graphics card has room for another picture. Every step is one picture of the monitor further than the
            // last, whenever it gets its turn.
            CardView* pace = g_cardPace;
            if (pace && g_frameAsked) { WaitForSingleObject(g_frameDone, 100); continue; }     // the last step uses up its wait first
            if (pace && (pace->waited || WaitForSingleObject(pace->ready, 100) == WAIT_OBJECT_0)) {
                InterlockedExchange(&pace->waited, 1);
                if (WaitForSingleObject(g_frames, 0) != WAIT_OBJECT_0) break;
                if (g_cardPace != pace) continue;
                next = Micros();
                clock = clock ? clock + frame : next;
                // After pictures that were missed, it catches up little by little.
                int late = next - clock > 6 * frame || clock - next > 6 * frame ? 1 << 30 : (int)(next - clock);
                if (late == 1 << 30) clock = next;
                else if (late > frame * 3 / 2) clock += frame / 8;
                else if (late < -frame * 3 / 2) clock -= frame / 8;
                g_frameTime = clock;
                g_paced = true;
                InterlockedExchange(&g_frameAsked, 1);
                if (!PostMessageW(g_main, WM_FRAME, 0, 0)) InterlockedExchange(&g_frameAsked, 0);
                continue;
            }
            if (direct && blank.wait(&blank.at) < 0) { blank.End(); direct = g_vblank = false; }      // the monitor has changed
            if (monitor && (direct || flush() == S_OK)) {
                // It must not run without a pause if Windows does not really wait.
                quick = Micros() - before < 1000 ? quick + 1 : 0;
                if (quick > 3 && direct) { direct = g_vblank = false; quick = 0; }
                else if (quick > 3) monitor = false;
                next = Micros();
                clock = MonitorTime(clock, next, frame);
                if (direct) {
                    info.cbSize = sizeof info;
                    if (timing && timing(NULL, &info) == S_OK && f.QuadPart) {
                        LONGLONG at = (LONGLONG)(info.qpcCompose / f.QuadPart * 1000000 + info.qpcCompose % f.QuadPart * 1000000 / f.QuadPart);
                        int after = (int)((at - next) % frame);
                        g_composed.Add(after < 0 ? after + frame : after);
                    }
                    int rest = StepDelay(frame) - (int)(Micros() - next);
                    if (rest >= 1000) Sleep((rest + 500) / 1000);
                    g_stepped.Add((int)(Micros() - next));
                }
            } else {
                clock = 0;
                next += frame;
                if (next < before) next = before;
                if (next - before >= 1000) Sleep((DWORD)((next - before + 500) / 1000));
            }
            // Half a millisecond early is not early: neither clock is that exact.
            if (g_frameAsked || (LONG)((ULONG)Micros() - (ULONG)g_frameAfter) < -500) continue;
            g_paced = false;
            g_frameTime = clock;       // nobody reads it now, see OnFrame
            InterlockedExchange(&g_frameAsked, 1);
            if (!PostMessageW(g_main, WM_FRAME, 0, 0)) InterlockedExchange(&g_frameAsked, 0);
        }
        timeEndPeriod(1);
    }
}

static void StartFrames() {
    if (!g_frames) {
        g_frames = CreateEventW(NULL, TRUE, FALSE, NULL);
        g_frameDone = CreateEventW(NULL, FALSE, FALSE, NULL);
        HANDLE th = CreateThread(NULL, 0, FrameThread, NULL, 0, NULL);
        if (th) { SetThreadPriority(th, THREAD_PRIORITY_ABOVE_NORMAL); CloseHandle(th); }
    }
    if (WaitForSingleObject(g_frames, 0) == WAIT_OBJECT_0) return;
    InterlockedExchange(&g_frameAfter, (LONG)Micros());        // the last one can be so old that it seems to be ahead
    SetEvent(g_frames);
}

// ---------------------------------------------------------------- scrolling

struct Glide {
    void (*move)(int);                 // scrolls the list to a place, and corrects it if there is none
    const int* pos;                    // where the list is
    void (*changed)(const RECT*) = NULL;       // is told of what looks different, see DrawAgain
    bool on = false;
    int to = 0, at = 0;                // at: where we left it, to notice if someone else has moved it
    double x = 0, speed = 0;           // the exact place, and pixels for each second
    LONGLONG when = 0;                 // of the last step
    int bar = 0;                       // the place that the scroll bar shows
    int pull = 0;                      // see GlideTo
    HWND barOf = NULL;                 // a scroll bar that is still to be drawn, and what it will show
    SCROLLINFO barNext = {};
    HBITMAP strip = NULL;              // the part of the list that is about to come into view
    int stripW = 0, stripH = 0;        // size of that picture
    int left = 0, top = 0, bottom = 0; // what is in it: from which column on, and which rows of the list
    int base = 0;                      // the row of the list that its first one stands for. Some can still be empty
    HWND window = NULL;                // for StripAhead: whose list it is, and how it is drawn
    HBRUSH page = NULL;
    void (*draw)(HDC, HDC, const RECT&) = NULL;
};

// Where the list is, or will be in a moment.
static int GlideEnd(const Glide& g) { return g.on && *g.pos == g.at ? g.to : *g.pos; }

// For the log: where the time of the steps goes, in microseconds, and how often a picture was unpacked.
// ahead: next to the steps, for later ones. parts: what a step had to draw itself, see bands.h.
static struct { int bar, barMost, move, draw, copy, unpack, unpacked, ahead, parts; } g_spent;

// Drawing the scroll bar can take longer than all the rest. On the way it is then only drawn now and then, and with more
// than two processors only after the step, when the monitor has what it needs.
static void SetBar(Glide* g, HWND h, const SCROLLINFO& si, bool after = false) {
    static LONGLONG drawn, cost;       // when, and how long it took, at worst in the last times
    if (g->on && !after && !OneProcessor()) { g->barOf = h; g->barNext = si; return; }
    g->barOf = NULL;
    if (g->on) {
        int moved = si.nPos > g->bar ? si.nPos - g->bar : g->bar - si.nPos;
        // Where a step must be done sooner than that, each time would be seen.
        int rare = !OneProcessor() && cost > g_frameLong / 4 ? 300000 : 100000;
        if (MulDiv(moved, si.nPage, si.nMax + 1) < 1 || (cost > 1000 && Micros() - drawn < rare)) return;
    }
    LONGLONG start = Micros();
    SetBar(h, &si);
    drawn = Micros();
    int took = (int)(drawn - start);
    cost = OneProcessor() || took > cost * 7 / 8 ? took : cost * 7 / 8;
    g_spent.bar += took;
    if (took > g_spent.barMost) g_spent.barMost = took;
    g->bar = si.nPos;
}

// How much of a list is drawn ahead at once. A fast PC shows every picture of the monitor, and has to be done with each
// in time, so there it is less. An old one draws as seldom as it can.
static int AheadMost(int height) {
    int part = height / 6, least = S(90);
    return OneProcessor() ? height / 2 : part > least ? part : least;
}

static void DropStrip(Glide* g) {
    if (g->strip) DeleteObject(g->strip);
    g->strip = NULL;
}

// Instead of InvalidateRect: something in the list looks different now, maybe also below what is visible.
static void DrawAgain(Glide* g, HWND h, const RECT* r) {
    DropStrip(g);
    if (g->changed) g->changed(r);
    InvalidateRect(h, r, FALSE);
}

// A picture in our own memory. The one that the graphics driver would make can be in the memory of the
// graphics card, where drawing smooth letters is slow, because what is behind them has to be read back.
static HBITMAP MemoryPicture(HDC dc, int w, int h) {
    if (GetDeviceCaps(dc, BITSPIXEL) != 32) return CreateCompatibleBitmap(dc, w, h);
    BITMAPINFO bi;
    ZeroMemory(&bi, sizeof bi);
    bi.bmiHeader.biSize = sizeof bi.bmiHeader;
    bi.bmiHeader.biWidth = w;
    bi.bmiHeader.biHeight = -h;
    bi.bmiHeader.biPlanes = 1;
    bi.bmiHeader.biBitCount = 32;
    void* bits;
    return CreateDIBSection(NULL, &bi, DIB_RGB_COLORS, &bits, NULL, 0);
}

// Like DrawAgain, for a small part that draw can already draw as it is now. What was drawn ahead stays, with
// this part of it corrected.
static void RedrawPart(Glide* g, HWND h, const RECT& r, HBRUSH page, void (*draw)(HDC, HDC, const RECT&)) {
    RECT s = { g->left, g->top - *g->pos, g->left + g->stripW, g->bottom - *g->pos }, x;
    if (g->strip && IntersectRect(&x, &r, &s)) {
        HDC back = CreateCompatibleDC(NULL), mem = CreateCompatibleDC(NULL);
        int state = SaveDC(back);
        SelectObject(back, g->strip);
        SetWindowOrgEx(back, s.left, g->base - *g->pos, NULL);
        IntersectClipRect(back, x.left, x.top, x.right, x.bottom);
        FillRect(back, &x, page);
        SetBkMode(back, TRANSPARENT);
        draw(back, mem, x);
        RestoreDC(back, state);
        DeleteDC(mem);
        DeleteDC(back);
    }
    InvalidateRect(h, &r, FALSE);
}

// Draws the rows from one place to another into the strip, which has room for them.
static void StripRows(HDC dc, Glide* g, int from, int to) {
    HDC back = CreateCompatibleDC(dc), mem = CreateCompatibleDC(dc);
    int state = SaveDC(back), pos = *g->pos;
    SelectObject(back, g->strip);
    SetWindowOrgEx(back, g->left, g->base - pos, NULL);
    RECT part = { g->left, from - pos, g->left + g->stripW, to - pos };
    IntersectClipRect(back, part.left, part.top, part.right, part.bottom);
    FillRect(back, &part, g->page);
    SetBkMode(back, TRANSPARENT);
    g->draw(back, mem, part);
    RestoreDC(back, state);
    DeleteDC(mem);
    DeleteDC(back);
}

// Draws the rows of a list from one place to another, for a part that begins at left and is w wide. most: room for so
// many rows, so that more can follow: below them, or above them if the list is on its way up.
static void FillStrip(HDC dc, Glide* g, int left, int w, int from, int to, HBRUSH page, void (*draw)(HDC, HDC, const RECT&), int most = 0) {
    if (most < to - from) most = to - from;
    if (g->strip && (g->stripW != w || g->stripH < most)) DropStrip(g);
    if (!g->strip) {
        g->strip = MemoryPicture(dc, w, most);
        g->stripW = w;
        g->stripH = most;
    }
    g->left = left;
    g->top = from;
    g->bottom = to;
    g->base = g->on && g->to < *g->pos ? to - g->stripH : from;
    g->page = page;
    g->draw = draw;
    StripRows(dc, g, from, to);
}

// Before a step to y: draws what will come into view, up to where the list is going. If this came after the list
// has moved, the monitor could show a picture in between, with the old rows twice.
static void DrawAhead(HWND h, Glide* g, int y, HBRUSH page, void (*draw)(HDC, HDC, const RECT&)) {
    RECT rc;
    GetClientRect(h, &rc);
    int pos = *g->pos, d = y - pos, most = AheadMost(rc.bottom), more = g->to - y;
    if (!g->on || !d || d >= rc.bottom || -d >= rc.bottom || rc.right <= 0) return;
    int from = d > 0 ? pos + rc.bottom : y, to = d > 0 ? y + rc.bottom : pos;
    if (g->strip && !g->left && g->stripW == rc.right && from >= g->top && to <= g->bottom) return;
    if (!OneProcessor()) {
        // Only what this step needs, and behind what is there already, if there is room. The rest comes after the step.
        LONGLONG start = Micros();
        HDC dc = GetDC(h);
        g->window = h;
        bool fits = g->strip && !g->left && g->stripW == rc.right;
        if (fits && d > 0 && from >= g->top && from <= g->bottom && to <= g->base + g->stripH) { StripRows(dc, g, g->bottom, to); g->bottom = to; }
        else if (fits && d < 0 && to <= g->bottom && to >= g->top && from >= g->base) { StripRows(dc, g, from, g->top); g->top = from; }
        else FillStrip(dc, g, 0, rc.right, from, to, page, draw, rc.bottom);
        ReleaseDC(h, dc);
        g_spent.draw += (int)(Micros() - start);
        g_spent.parts++;
        return;
    }
    if (d > 0 && more > 0) to += more < most ? more : most;
    if (d < 0 && more < 0) from -= -more < most ? -more : most;
    LONGLONG start = Micros();
    HDC dc = GetDC(h);
    FillStrip(dc, g, 0, rc.right, from, to, page, draw);
    ReleaseDC(h, dc);
    g_spent.draw += (int)(Micros() - start);
}

// WM_PAINT of a list. draw gets a rectangle of the window, which can go on above or below what is visible.
static void PaintList(HWND h, Glide* list, HBRUSH page, void (*draw)(HDC, HDC, const RECT&)) {
    PAINTSTRUCT ps;
    HDC dc = BeginPaint(h, &ps);
    RECT c = ps.rcPaint, rc;
    GetClientRect(h, &rc);
    // A single picture must not take the place of what was drawn ahead over the whole width.
    Glide small = *list, *g = list;
    bool there = list->strip && !list->left && list->stripW == rc.right && c.top + *list->pos >= list->top && c.bottom + *list->pos <= list->bottom;
    if (c.left || c.right != rc.right || (list->on && list->strip && !there && !OneProcessor())) { g = &small; g->strip = NULL; g->on = false; }
    LONGLONG start = Micros(), drawn = start;
    int w = c.right - c.left, pos = *g->pos, top = c.top + pos, bottom = c.bottom + pos;
    if (w > 0 && bottom > top) {
        if (!g->strip || g->left != c.left || g->stripW != w || top < g->top || bottom > g->bottom) {
            int from = top, to = bottom, more = g->on ? g->to - pos : 0, most = AheadMost(rc.bottom);
            if (more > 0 && c.bottom == rc.bottom) to += more < most ? more : most;
            if (more < 0 && !c.top) from -= -more < most ? -more : most;
            FillStrip(dc, g, c.left, w, from, to, page, draw);
        }
        HDC back = CreateCompatibleDC(dc);
        int state = SaveDC(back);
        SelectObject(back, g->strip);
        drawn = Micros();
        if (!CardPut(h, c, g->strip, 0, top - g->base)) BitBlt(dc, c.left, c.top, w, bottom - top, back, 0, top - g->base, SRCCOPY);
        RestoreDC(back, state);
        DeleteDC(back);
    }
    if (!g->on) DropStrip(g);
    EndPaint(h, &ps);
    if (!g_inStep && !CardsMove()) CardShow(NULL);
    g_spent.draw += (int)(drawn - start);
    g_spent.copy += (int)(Micros() - drawn);
}

// After a step, while there is time: draws more of what the next ones bring into view, a little at a time.
static void StripAhead(Glide* g, LONGLONG start, int time) {
    if (!g->on || !g->strip || !g->window || g->left) return;
    RECT rc;
    GetClientRect(g->window, &rc);
    int pos = *g->pos, part = S(40);
    HDC dc = GetDC(g->window);
    while (Micros() - start < time) {
        if (g->to > pos) {
            int last = g->to + rc.bottom, end = g->base + g->stripH, to = g->bottom + part;
            to = to > last ? last : to;
            to = to > end ? end : to;
            if (to <= g->bottom) break;
            StripRows(dc, g, g->bottom, to);
            g->bottom = to;
        } else {
            int from = g->top - part;
            from = from < g->to ? g->to : from;
            from = from < g->base ? g->base : from;
            if (from >= g->top) break;
            StripRows(dc, g, from, g->top);
            g->top = from;
        }
    }
    ReleaseDC(g->window, dc);
}

// How hard the target pulls: a larger number is quicker. A PC that only manages a few steps cannot show the
// soft start and end anyway, and there they would just feel slow.
enum { PULL = 26, PULL_SLOW = 40, SLOW_STEP = 25000 };
static int g_stepGap;                  // time between two steps, on average, in microseconds

// Speeds up softly and slows down softly, as if a spring without any swing pulled the list to its target.
// Turning the wheel again only moves the target, so the list never jerks.
static void GlideStep(Glide* g) {
    if (!g->on) return;
    if (*g->pos != g->at) { g->on = false; g->move(*g->pos); return; }
    LONGLONG now = Micros();
    if (g_frameTime && now - g_frameTime < (g_paced ? 8 : 2) * g_frameLong) now = g_frameTime;
    double t = (double)(now - g->when) / 1000000, away = g->x - g->to;
    g->when = now;
    if (t < 0) t = 0;
    if (t < 0.2) g_stepGap += ((int)(t * 1000000) - g_stepGap) / 8;
    double left = exp(-g->pull * t), turn = (g->speed + g->pull * away) * t;
    g->x = g->to + (away + turn) * left;
    g->speed = (g->speed - g->pull * turn) * left;
    double rest = g->x > g->to ? g->x - g->to : g->to - g->x;
    int y = rest < 0.6 ? g->to : (int)(g->x + 0.5);
    if (rest < 0.6) g->on = false;     // before the last step, so that the list knows it is the last
    g->move(y);
    g->at = *g->pos;
    if (g->at != y) g->on = false;     // the list has become shorter
}

// last: the lowest place that the list can be at.
static void GlideTo(Glide* g, int to, int last) {
    if (to > last) to = last;
    if (to < 0) to = 0;
    if (!g_smooth || to == *g->pos) { g->on = false; g->move(to); return; }
    if (!g->on || *g->pos != g->at) {
        g->x = g->at = *g->pos;
        g->speed = 0;
        g->when = Micros();
        g->pull = g_stepGap > SLOW_STEP ? PULL_SLOW : PULL;
        g->on = true;
    }
    g->to = to;
    // Never so fast that it would go past the target.
    double most = g->pull * (to > g->x ? to - g->x : g->x - to);
    if (g->speed > most) g->speed = most;
    if (g->speed < -most) g->speed = -most;
    StartFrames();
}

// Touchpads and some mice send small parts of a step. Returns how far to go, and keeps what is less than a pixel.
static int WheelWay(int* wheel, WPARAM wp, int step) {
    *wheel += GET_WHEEL_DELTA_WPARAM(wp);
    int way = *wheel * step / WHEEL_DELTA;
    *wheel -= way * WHEEL_DELTA / step;
    return -way;
}

// ---------------------------------------------------------------- what slides in and out

struct Slide {
    int time;                          // for the whole way, in milliseconds
    bool on = false;
    double now = 0, from = 0, to = 0;  // 0: out of sight, 1: all of it is there
    LONGLONG start = 0;                // 0: with the next step
};

static void SlideTo(Slide* s, int to) {
    s->from = s->now = s->on ? s->now : 1 - to;
    s->to = to;
    s->start = 0;
    s->on = true;
    StartFrames();
}

static void SlideStep(Slide* s) {
    LONGLONG now = Micros(), from = now - g_frameTime;
    if (g_frameTime && from < 4 * g_frameLong && from > -4 * g_frameLong) now = g_frameTime;       // see GlideStep
    if (!s->start) s->start = now;
    double way = s->to - s->from, t = way ? (double)(now - s->start) / (s->time * 1000 * (way < 0 ? -way : way)) : 1;
    if (t >= 1) { s->now = s->to; s->on = false; }
    else s->now = s->from + way * t * t * (3 - 2 * t);
}
