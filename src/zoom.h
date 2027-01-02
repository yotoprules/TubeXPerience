// Zoom: the videos, the comments, Up next and the live chat larger or smaller, with Ctrl and the mouse wheel, two
// fingers on a touchpad, which Windows and the drivers pass on as just that, Ctrl and plus, minus or 0, or the button
// in the status bar. Included once, by main.cpp. How the two sizes work is in scale.h, see also Rescale in main.cpp.
//
// The size of the window's own parts is an option, [Window] InterfaceSize.

static const int ZOOMS[] = { 50, 60, 70, 80, 90, 100, 110, 125, 150, 175, 200 };
enum { ZOOM_COUNT = sizeof ZOOMS / sizeof *ZOOMS, TIMER_ZOOM = 81, TIMER_ZOOM_DONE = 83, ZOOM_WAIT = 10 };
static int g_zoomWant = 100, g_zoomWheel;
static bool g_zoomDue;                 // TIMER_ZOOM is on
static struct { int steps, all, longest; } g_zoomTimes;       // for the log

static void ReadSize() {
    int z = _wtoi(Ini(L"Window", L"InterfaceSize", L"100").c_str());
    g_uiSize = z < 50 || z > 200 ? 100 : z;
}

static void ReadZoom() {
    int z = _wtoi(Ini(L"Window", L"Zoom", L"100").c_str());
    g_zoom = g_zoomWant = z < ZOOMS[0] ? 100 : z > ZOOMS[ZOOM_COUNT - 1] ? ZOOMS[ZOOM_COUNT - 1] : z;
    ReadSize();
}

static void ZoomTo(int z) {
    if (z == g_zoomWant) return;
    g_zoomWant = z;
    // Several steps that come at once are one, but it does not wait until no more of them come.
    if (!g_zoomDue) SetTimer(g_main, TIMER_ZOOM, ZOOM_WAIT, NULL);
    g_zoomDue = true;
}

static void ZoomBy(int steps) {
    int at = 0, z = g_zoomWant;
    while (at < ZOOM_COUNT - 1 && ZOOMS[at] < z) at++;
    for (; steps > 0 && at < ZOOM_COUNT - 1; steps--) z = ZOOMS[++at];
    for (; steps < 0 && at > 0; steps++) z = ZOOMS[--at];
    ZoomTo(z);
}

static void Rescale(int screenDpi, const RECT* place);

static void ShowZoom();
static void ApplySize() {
    g_sizeDue = false;
    int was = g_uiSize;
    ReadSize();
    if (g_uiSize != was) Rescale(g_screenDpi, NULL);
}

static void ZoomTimer() {
    KillTimer(g_main, TIMER_ZOOM);
    g_zoomDue = false;
    if (g_zoomWant == g_zoom) return;
    LONGLONG start = Micros();
    g_zoom = g_zoomWant;
    Rescale(g_screenDpi, NULL);
    HWND lists[] = { g_list, g_sideList, g_pageList };
    for (int i = 0; i < 3; i++) UpdateWindow(lists[i]);
    ShowZoom();
    int took = (int)(Micros() - start) / 1000;
    g_zoomTimes.steps++;
    g_zoomTimes.all += took;
    if (took > g_zoomTimes.longest) g_zoomTimes.longest = took;
    SetTimer(g_main, TIMER_ZOOM_DONE, 1000, NULL);
    Status(L"Zoom: " + Num(g_zoom) + L"%" + (g_zoom == 100 ? L"" : L". Press Ctrl+0 for the normal size."));
}

// A while after the last step. A disk or a virus scanner would hold up each of them.
static void ZoomDone() {
    KillTimer(g_main, TIMER_ZOOM_DONE);
    if (!g_zoomTimes.steps) return;
    WritePrivateProfileStringW(L"Window", L"Zoom", Num(g_zoom).c_str(), g_ini.c_str());
    Log(L"Zoom: " + Num(g_zoom) + L"%, " + Num(g_zoomTimes.steps) + L" steps, " + Num(g_zoomTimes.all / g_zoomTimes.steps) + L" ms for one, at most " + Num(g_zoomTimes.longest) + L" ms");
    ZeroMemory(&g_zoomTimes, sizeof g_zoomTimes);
}

// ---------------------------------------------------------------- the button in the status bar

enum { TIMER_ZOOM_HOT = 82 };
static int g_zoomHot;                  // the mouse is on: 0 nothing, 1 the button, 2 its arrow

// Where it is in the status bar. SplitStatus has made room for it. Returns where the arrow begins.
static int ZoomSpot(RECT* r) {
    SendMessageW(g_status, SB_GETRECT, g_zoomPart, (LPARAM)r);
    r->left += S(5);
    r->right = r->left + ZoomWide();
    return r->right - S(17);
}

static void ShowZoom() {
    SplitStatus();
    RECT r;
    SendMessageW(g_status, SB_GETRECT, g_zoomPart, (LPARAM)&r);
    InvalidateRect(g_status, &r, FALSE);
}

// A magnifying glass with a plus, as Internet Explorer had it. x, y: its top left corner.
static void DrawGlass(HDC dc, int x, int y, int side) {
    using namespace Gdiplus;
    using namespace Gdiplus::DllExports;
    GpGraphics* g = NULL;
    if (GdipCreateFromHDC(dc, &g) != Ok) return;
    GdipSetSmoothingMode(g, SmoothingModeAntiAlias);
    GdipSetPixelOffsetMode(g, PixelOffsetModeHalf);
    REAL u = side / 16.0f;
    GpPen* pen = NULL;
    GpSolidFill* fill = NULL;
    GdipCreatePen1(Color::MakeARGB(255, 0x8A, 0x62, 0x48), 2.6f * u, UnitPixel, &pen);
    GdipSetPenLineCap197819(pen, LineCapRound, LineCapRound, DashCapFlat);
    GdipDrawLine(g, pen, x + 10.6f * u, y + 10.8f * u, x + 14.2f * u, y + 14.4f * u);
    GdipCreateSolidFill(Color::MakeARGB(255, 0xE2, 0xF1, 0xFC), &fill);
    GdipFillEllipse(g, fill, x + 0.8f * u, y + 0.8f * u, 11.4f * u, 11.4f * u);
    GdipSetPenColor(pen, Color::MakeARGB(255, 0x8C, 0xB2, 0xD2));
    GdipSetPenWidth(pen, 1.3f * u);
    GdipDrawEllipse(g, pen, x + 0.9f * u, y + 0.9f * u, 11.2f * u, 11.2f * u);
    GdipSetSolidFillColor(fill, Color::MakeARGB(255, 0x1F, 0x6F, 0xC4));
    GdipFillRectangle(g, fill, x + 5.3f * u, y + 3.2f * u, 2.4f * u, 6.6f * u);
    GdipFillRectangle(g, fill, x + 3.2f * u, y + 5.3f * u, 6.6f * u, 2.4f * u);
    GdipDeleteBrush(fill);
    GdipDeletePen(pen);
    GdipDeleteGraphics(g);
}

static void DrawZoom(HDC dc) {
    Sized as(WINDOW);
    RECT r;
    int arrow = ZoomSpot(&r), state = SaveDC(dc), side = S(16), mid = (r.top + r.bottom) / 2;
    if (g_zoomHot) {                   // like the buttons of a toolbar in Windows XP
        RECT f = { r.left, r.top + 1, r.right, r.bottom - 1 }, split = { arrow, f.top, arrow + 1, f.bottom };
        COLORREF line = g_dark ? ColorOf(SHADE_LINE) : RGB(0xCE, 0xCE, 0xC3);
        RoundGrade(dc, f, S(4), g_dark ? ColorOf(SHADE_HOT) : RGB(0xFC, 0xFC, 0xFA), g_dark ? ColorOf(SHADE_BUTTON) : RGB(0xF0, 0xEF, 0xE6), line);
        Plain(dc, split, line);
    }
    if (side > r.bottom - r.top - 2) side = r.bottom - r.top - 2;
    DrawGlass(dc, r.left + S(4), mid - side / 2, side);
    SelectObject(dc, g_font);
    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, ColorOf(SHADE_LABEL));
    RECT t = { r.left + S(23), r.top, arrow, r.bottom };
    DrawTextW(dc, (Num(g_zoom) + L"%").c_str(), -1, &t, DT_SINGLELINE | DT_VCENTER | DT_NOPREFIX | DT_NOCLIP);
    DrawArrow(dc, (arrow + r.right) / 2, mid, false, ColorOf(SHADE_LABEL));
    RestoreDC(dc, state);
}

static void ZoomHot() {
    Sized as(WINDOW);
    POINT p;
    RECT r;
    GetCursorPos(&p);
    bool over = WindowFromPoint(p) == g_status;
    ScreenToClient(g_status, &p);
    int arrow = ZoomSpot(&r), hot = !over || !PtInRect(&r, p) ? 0 : p.x >= arrow ? 2 : 1;
    if (hot) SetTimer(g_main, TIMER_ZOOM_HOT, 100, NULL); else KillTimer(g_main, TIMER_ZOOM_HOT);
    if (!hot == !g_zoomHot) return;
    g_zoomHot = hot;
    ShowZoom();
}

// The button goes through the usual sizes, and its arrow has all of them.
static void PressZoom() {
    Sized as(WINDOW);
    POINT p;
    RECT r;
    GetCursorPos(&p);
    ScreenToClient(g_status, &p);
    int arrow = ZoomSpot(&r);
    if (!PtInRect(&r, p)) return;
    if (p.x < arrow) { ZoomTo(g_zoomWant == 100 ? 125 : g_zoomWant == 125 ? 150 : 100); return; }
    HMENU menu = CreatePopupMenu();
    enum { LARGER = ZOOM_COUNT + 1, SMALLER };
    AppendMenuW(menu, MF_STRING, LARGER, L"Zoom in\tCtrl +");
    AppendMenuW(menu, MF_STRING, SMALLER, L"Zoom out\tCtrl -");
    AppendMenuW(menu, MF_SEPARATOR, 0, NULL);
    for (int i = ZOOM_COUNT; i-- > 0; )
        AppendMenuW(menu, MF_STRING, i + 1, (Num(ZOOMS[i]) + L"%" + (ZOOMS[i] == 100 ? L"\tCtrl+0" : L"")).c_str());
    for (int i = 0; i < ZOOM_COUNT; i++) if (ZOOMS[i] == g_zoomWant) CheckMenuRadioItem(menu, 1, ZOOM_COUNT, i + 1, MF_BYCOMMAND);
    MapWindowPoints(g_status, NULL, (POINT*)&r, 2);
    int pick = TrackPopupMenu(menu, TPM_RETURNCMD | TPM_NONOTIFY | TPM_BOTTOMALIGN | TPM_RIGHTALIGN, r.right, r.top, 0, g_main, NULL);
    DestroyMenu(menu);
    if (pick == LARGER || pick == SMALLER) ZoomBy(pick == LARGER ? 1 : -1);
    else if (pick) ZoomTo(ZOOMS[pick - 1]);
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
