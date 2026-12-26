// Smooth scrolling, off unless the user turns it on. Included once, by main.cpp.
//
// To stay cheap on an old PC it only moves what is already drawn, by the same functions that scroll
// without it. The position follows from the clock and not from the number of steps, so a slow PC takes
// fewer steps and is not later at the end. Timer messages only come when nothing else is waiting.

enum { TIMER_GLIDE = 50, TIMER_AHEAD, GLIDE_TIME = 170 };
static bool g_smooth;

struct Glide {
    void (*move)(int);                 // scrolls the list to a place, and corrects it if there is none
    const int* pos;                    // where the list is
    bool on;
    int from, to, at;                  // at: where we left it, to notice if someone else has moved it
    DWORD start;
    int bar;                           // the place that the scroll bar shows
};

static void StopGlide(HWND h, Glide* g) {
    if (g->on) KillTimer(h, TIMER_GLIDE);
    g->on = false;
}

// Where the list is, or will be in a moment.
static int GlideEnd(const Glide& g) { return g.on && *g.pos == g.at ? g.to : *g.pos; }

// Drawing the scroll bar can take longer than all the rest. On the way it is only drawn when it would
// move by 3 pixels. all: height of the whole list, height: of the part that is visible.
static bool BarDue(Glide* g, int y, int all, int height) {
    if (g->on && MulDiv(y > g->bar ? y - g->bar : g->bar - y, height, all) < 3) return false;
    g->bar = y;
    return true;
}

static void GlideStep(HWND h, Glide* g) {
    if (!g->on) return;
    if (*g->pos != g->at) { StopGlide(h, g); g->move(*g->pos); return; }
    int t = (int)(GetTickCount() - g->start), y = g->to;
    if (t < GLIDE_TIME) {              // fast at first, then slower and slower
        double left = 1 - (double)t / GLIDE_TIME;
        y = g->to - (int)((g->to - g->from) * left * left * left);
    }
    if (y == g->to) StopGlide(h, g);   // before the last step, so that the list knows it is the last
    g->move(y);
    g->at = *g->pos;
}

// last: the lowest place that the list can be at. pause: time between two steps, in milliseconds.
static void GlideTo(HWND h, Glide* g, int to, int last, int pause) {
    if (to > last) to = last;
    if (to < 0) to = 0;
    if (!g_smooth || to == *g->pos) { StopGlide(h, g); g->move(to); return; }
    g->from = g->at = *g->pos;
    g->to = to;
    g->start = GetTickCount() - 16;    // the first step is made at once
    g->on = true;
    SetTimer(h, TIMER_GLIDE, pause, NULL);
    GlideStep(h, g);
}
