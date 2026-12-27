// The turning ring in the middle of the video while it is being fetched. Included once, by main.cpp.
//
// It is a window of its own above the video, because MPlayer paints over everything inside g_video. Its dots
// have their own opacity, and the mouse goes through it. Nothing is drawn while a video plays.

static void PlayerCmd(const Str& s);

static HWND g_ring;
static bool g_ringShown;
static bool g_idle;                    // mpv says that it stands still
static DWORD g_idleAt;                 // since when
static bool g_moving;                  // the time in the video goes on
static bool g_fresh;                   // MPlayer's answers are from after the last seek
static int g_mark;                     // which of these it is asked to find that out. Each seek takes the other one,
static const char* const MARKS[] = { "loop", "osdlevel" };    // so that an answer from the seek before does not count
static double g_lastTime;              // the last answer, below 0 if there is none to compare with
static DWORD g_changedAt, g_answerAt;  // when the time was last a new one, and when there was an answer at all

enum { RING_AFTER_MS = 150, SAME_TIME_MS = 1200, NO_ANSWER_MS = 2500, RING_DOTS = 12, RING_TURN_MS = 1200 };

// To be called when the player goes on, and does so at once.
static void NotStuck() {
    if (g_fresh) g_moving = true;
    g_lastTime = -1;
    g_changedAt = g_answerAt = g_idleAt = GetTickCount();
}

// The same when it may have to wait for data first: at the start, and when it is sent to another place (sought).
static void MayWait(bool sought) {
    g_moving = false;
    g_fresh = !sought || g_mpv;
    if (sought) g_mark = !g_mark;
    g_lastTime = -1;
    g_changedAt = g_answerAt = GetTickCount();
}

// Asks for the time in the video: once a second while it goes on, else more often.
// While MPlayer waits for data it throws away what it is told, so a question can stay without an answer. That does
// not mean that the video stands still: the question is just asked again.
static void AskTime() {
    if (!g_started || g_paused) return;
    DWORD since = GetTickCount() - g_askedAt;
    if (since < (g_asked ? 600u : g_moving && GetTickCount() - g_changedAt < 1100 ? 950u : 200u)) return;
    g_asked = true;
    g_askedAt = GetTickCount();
    // It answers in turn. When it gets to the first question here, the seek is over.
    if (!g_fresh) PlayerCmd(L"pausing_keep_force get_property " + FromUtf8(MARKS[g_mark]));
    PlayerCmd(L"pausing_keep_force get_property time_pos");
    AskSpeed();
}

// Whether this is an answer to that first question.
static bool SeekAnswered(const std::string& line) {
    for (int i = 0; i < 2; i++) {
        std::string start = std::string("ANS_") + MARKS[i] + "=";
        if (line.compare(0, start.size(), start)) continue;
        if (i == g_mark) g_fresh = true;
        return true;
    }
    return false;
}

// The answer. False if it is from before the last seek.
static bool TimeAnswered(double now) {
    if (!g_fresh) return false;
    DWORD tick = GetTickCount();
    if (now != g_lastTime) {
        if (g_lastTime >= 0) g_moving = true;
        g_changedAt = tick;
    } else if (!g_mpv && tick - g_changedAt > SAME_TIME_MS) g_moving = false;
    g_lastTime = now;
    g_answerAt = tick;
    return true;
}

static bool Waiting() {
    if (!g_playerView || g_ended || IsIconic(g_main)) return false;
    if (!g_started) return !g_busyText.empty();
    if (g_paused) return false;
    if (g_mpv) return !g_moving || (g_idle && GetTickCount() - g_idleAt > RING_AFTER_MS);
    if (!g_live && g_length > 0 && g_pos >= g_length - 2) return false;      // it stops there before it ends
    return !g_moving || GetTickCount() - g_answerAt > NO_ANSWER_MS;
}

static int Cover(double inside) { return inside <= 0 ? 0 : inside >= 1 ? 255 : (int)(inside * 255); }

static void DrawRing(int step) {
    static const signed char ROUND[RING_DOTS][2] = { { 0, -100 }, { 50, -87 }, { 87, -50 }, { 100, 0 }, { 87, 50 }, { 50, 87 },
        { 0, 100 }, { -50, 87 }, { -87, 50 }, { -100, 0 }, { -87, -50 }, { -50, -87 } };
    const int size = S(76);
    RECT v;
    GetWindowRect(g_video, &v);
    POINT at = { (v.left + v.right - size) / 2, (v.top + v.bottom - size) / 2 }, zero = { 0, 0 };
    SIZE sz = { size, size };
    BITMAPINFO bi;
    ZeroMemory(&bi, sizeof bi);
    bi.bmiHeader.biSize = sizeof bi.bmiHeader;
    bi.bmiHeader.biWidth = size;
    bi.bmiHeader.biHeight = -size;
    bi.bmiHeader.biPlanes = 1;
    bi.bmiHeader.biBitCount = 32;
    DWORD* bits = NULL;
    HDC dc = CreateCompatibleDC(NULL);
    HBITMAP bmp = CreateDIBSection(dc, &bi, DIB_RGB_COLORS, (void**)&bits, NULL, 0);
    if (bmp) {
        double unit = size / 76.0, corner = 14 * unit, half = size / 2.0;
        for (int y = 0; y < size; y++) for (int x = 0; x < size; x++) {
            // How far the middle of this dot is from the middle of the ring.
            double px = x + 0.5 - half, py = y + 0.5 - half;
            double cx = (px < 0 ? -px : px) - (half - corner), cy = (py < 0 ? -py : py) - (half - corner);
            double out = cx > 0 && cy > 0 ? sqrt(cx * cx + cy * cy) : cx > cy ? cx : cy;
            int alpha = Cover(corner - out + 0.5) * 150 / 255, white = 0;
            for (int i = 0; i < RING_DOTS; i++) {
                double dx = px - ROUND[i][0] * 0.21 * unit, dy = py - ROUND[i][1] * 0.21 * unit;
                double d2 = dx * dx + dy * dy, r = 3.6 * unit;
                if (d2 > (r + 1) * (r + 1)) continue;
                int age = (step - i + RING_DOTS) % RING_DOTS;
                white = Cover(r - sqrt(d2) + 0.5) * (255 - age * 18) / 255;
            }
            alpha += (255 - alpha) * white / 255;
            bits[y * size + x] = (DWORD)alpha << 24 | white << 16 | white << 8 | white;    // times its opacity
        }
        HGDIOBJ old = SelectObject(dc, bmp);
        BLENDFUNCTION bf = { AC_SRC_OVER, 0, 255, AC_SRC_ALPHA };
        UpdateLayeredWindow(g_ring, NULL, &at, &sz, dc, &zero, 0, &bf, ULW_ALPHA);
        SelectObject(dc, old);
        DeleteObject(bmp);
    }
    DeleteDC(dc);
}

// Ten times a second while there is a video, and when the window moves.
static bool SavingInFront();           // see saving.h
static void RingTick() {
    bool on = Waiting() && IsWindowEnabled(g_main) && !SavingInFront();      // it would be drawn over a question or that window
    if (on) {
        if (!g_ring) g_ring = CreateWindowExW(WS_EX_LAYERED | WS_EX_TRANSPARENT | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE,
            L"STATIC", L"", WS_POPUP, 0, 0, 1, 1, g_main, NULL, g_inst, NULL);
        DrawRing(GetTickCount() % RING_TURN_MS * RING_DOTS / RING_TURN_MS);
    }
    if (on == g_ringShown) return;
    g_ringShown = on;
    ShowWindow(g_ring, on ? SW_SHOWNOACTIVATE : SW_HIDE);
}
