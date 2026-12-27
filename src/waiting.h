// The turning ring in the middle of the video while it is being fetched. Included once, by main.cpp.
//
// It is a window of its own above the video, because MPlayer paints over everything inside g_video. Its dots
// have their own opacity, and the mouse goes through it. Nothing is drawn while a video plays.

static HWND g_ring;
static bool g_ringShown;
static bool g_idle;                    // mpv says that it stands still
static DWORD g_idleAt;                 // since when, or when MPlayer last moved on

enum { RING_AFTER_MS = 400, MPLAYER_STUCK_MS = 2500, RING_DOTS = 12, RING_TURN_MS = 1200 };

// To be called when the video starts, goes on or is sent to another place.
static void NotStuck() { g_idleAt = GetTickCount(); }

static bool Waiting() {
    if (!g_playerView || g_ended || IsIconic(g_main)) return false;
    if (!g_started) return !g_busyText.empty() && GetTickCount() - g_busySince > RING_AFTER_MS;
    if (g_paused) return false;
    // mpv tells. MPlayer is asked for its place once a second, and does not answer or stays there.
    return g_mpv ? g_idle && GetTickCount() - g_idleAt > RING_AFTER_MS : GetTickCount() - g_idleAt > MPLAYER_STUCK_MS;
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
    bool on = Waiting() && !SavingInFront();       // it would be drawn over that window
    if (on) {
        if (!g_ring) g_ring = CreateWindowExW(WS_EX_LAYERED | WS_EX_TRANSPARENT | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE,
            L"STATIC", L"", WS_POPUP, 0, 0, 1, 1, g_main, NULL, g_inst, NULL);
        DrawRing(GetTickCount() % RING_TURN_MS * RING_DOTS / RING_TURN_MS);
    }
    if (on == g_ringShown) return;
    g_ringShown = on;
    ShowWindow(g_ring, on ? SW_SHOWNOACTIVATE : SW_HIDE);
}
