// Zoom: everything in the window larger or smaller, with Ctrl and the mouse wheel, two fingers on a touchpad, which
// Windows and the drivers pass on as just that, or Ctrl and plus, minus or 0. Included once, by main.cpp.
//
// It works like another scaling in Windows: g_dpi is that of the screen times the zoom. See Rescale, in main.cpp.

static const int ZOOMS[] = { 50, 60, 70, 80, 90, 100, 110, 125, 150, 175, 200 };
enum { ZOOM_COUNT = sizeof ZOOMS / sizeof *ZOOMS, TIMER_ZOOM = 81, ZOOM_WAIT = 40, LEAST_WIDE = 640 };
static int g_zoomWant = 100, g_zoomWheel;

static void ReadZoom() {
    int z = _wtoi(Ini(L"Window", L"Zoom", L"100").c_str());
    g_zoom = g_zoomWant = z < ZOOMS[0] ? 100 : z > ZOOMS[ZOOM_COUNT - 1] ? ZOOMS[ZOOM_COUNT - 1] : z;
}

// Whether what is in the window still has room at this zoom.
static bool ZoomFits(int z) {
    RECT rc;
    GetClientRect(g_main, &rc);
    return z <= 100 || rc.right >= MulDiv(MulDiv(LEAST_WIDE, g_textWide, 1000), MulDiv(g_screenDpi, z, 100), 96);
}

static void ZoomTo(int z) {
    if (z == g_zoomWant) return;
    if (z > g_zoomWant && !ZoomFits(z)) { Status(L"Zoom: " + Num(g_zoomWant) + L"%. The window is too small for more."); return; }
    g_zoomWant = z;
    SetTimer(g_main, TIMER_ZOOM, ZOOM_WAIT, NULL);     // several steps that come at once are one
}

static void ZoomBy(int steps) {
    int at = 0, z = g_zoomWant;
    while (at < ZOOM_COUNT - 1 && ZOOMS[at] < z) at++;
    for (; steps > 0 && at < ZOOM_COUNT - 1; steps--) {
        if (!ZoomFits(ZOOMS[at + 1])) { if (z == g_zoomWant) { ZoomTo(ZOOMS[at + 1]); return; } break; }
        z = ZOOMS[++at];
    }
    for (; steps < 0 && at > 0; steps++) z = ZOOMS[--at];
    ZoomTo(z);
}

static void Rescale(int screenDpi, const RECT* place);
static void ZoomTimer() {
    KillTimer(g_main, TIMER_ZOOM);
    if (g_zoomWant == g_zoom) return;
    g_zoom = g_zoomWant;
    Rescale(g_screenDpi, NULL);
    WritePrivateProfileStringW(L"Window", L"Zoom", Num(g_zoom).c_str(), g_ini.c_str());
    Status(L"Zoom: " + Num(g_zoom) + L"%" + (g_zoom == 100 ? L"" : L". Press Ctrl+0 for the normal size."));
}

// True if the message was meant for the zoom.
static bool ZoomMessage(const MSG& msg) {
    bool ctrl = GetKeyState(VK_CONTROL) < 0;
    if (msg.hwnd != g_main && !IsChild(g_main, msg.hwnd) && msg.hwnd != g_bar && !IsChild(g_bar, msg.hwnd)) return false;
    if (msg.message == WM_MOUSEWHEEL && (ctrl || (LOWORD(msg.wParam) & MK_CONTROL))) {
        int turn = GET_WHEEL_DELTA_WPARAM(msg.wParam);
        if ((turn > 0) != (g_zoomWheel > 0)) g_zoomWheel = 0;
        g_zoomWheel += turn;
        int steps = g_zoomWheel / WHEEL_DELTA;
        g_zoomWheel -= steps * WHEEL_DELTA;
        if (steps) ZoomBy(steps);
        return true;
    }
    // Drivers of old touchpads send this instead of a wheel, see SideScrolls.
    if (msg.message == WM_VSCROLL && ctrl && !msg.lParam && (LOWORD(msg.wParam) == SB_LINEUP || LOWORD(msg.wParam) == SB_LINEDOWN)) {
        ZoomBy(LOWORD(msg.wParam) == SB_LINEUP ? 1 : -1);
        return true;
    }
    if (msg.message != WM_KEYDOWN || !ctrl || GetKeyState(VK_MENU) < 0) return false;
    switch (msg.wParam) {
    case VK_ADD: case VK_OEM_PLUS: ZoomBy(1); return true;
    case VK_SUBTRACT: case VK_OEM_MINUS: ZoomBy(-1); return true;
    case '0': case VK_NUMPAD0: ZoomTo(100); return true;
    }
    return false;
}
