// Light and dark. Included once, by main.cpp.
//
// Everything that is drawn here takes its colors from ColorOf() and BrushOf(), never from RGB(). The light ones
// are what they always were. Windows can only make its own controls dark from Windows 10 on, and not all of
// them, so in dark mode they are drawn here. That way it looks the same on XP. What Windows 10 and 11 do
// themselves, because they do it well, are the title bar, the menus and the scroll bars. On older versions the
// scroll bars are drawn here, and title bars and menus stay the way they are.
//
// A new window needs three things: DressButtons(window) once its controls are there, ControlColor() for the
// messages that ask for colors, and SetBar() and BarTrack() if it draws itself and has a scroll bar.

#include "skin.h"

enum Shade {
    SHADE_PAGE,                        // behind videos, comments and the other lists
    SHADE_FACE,                        // behind the buttons
    SHADE_TEXT, SHADE_GREY, SHADE_LINK,            // texts on both
    SHADE_LABEL, SHADE_OFF,            // texts of controls, and of those that cannot be used
    SHADE_SIGNED,                      // "Signed in"
    SHADE_NO_PICTURE,                  // the place of a picture that is not here yet
    SHADE_UNWATCHED,                   // the part of the red line that was not watched
    SHADE_PLAYED, SHADE_BUFFERED,      // the line under the video, see seekbar.h
    // Only used when it is dark
    SHADE_FIELD, SHADE_LINE,           // inside and around what can be typed or picked in
    SHADE_BUTTON, SHADE_HOT, SHADE_DOWN, SHADE_THUMB, SHADE_MARK,
    SHADE_COUNT };

static const struct { int system; COLORREF light, dark; } SHADES[SHADE_COUNT] = {
    { -1, RGB(255, 255, 255), RGB(22, 22, 22) },
    { COLOR_BTNFACE, 0, RGB(32, 32, 32) },
    { -1, RGB(15, 15, 15), RGB(241, 241, 241) },
    { -1, RGB(96, 96, 96), RGB(170, 170, 170) },
    { -1, RGB(6, 95, 212), RGB(255, 158, 70) },
    { COLOR_BTNTEXT, 0, RGB(241, 241, 241) },
    { COLOR_GRAYTEXT, 0, RGB(128, 128, 128) },
    { -1, RGB(0, 112, 0), RGB(108, 200, 108) },
    { -1, RGB(229, 229, 229), RGB(60, 60, 60) },
    { -1, RGB(190, 190, 190), RGB(110, 110, 110) },
    { -1, RGB(204, 0, 0), RGB(240, 110, 20) },
    { -1, RGB(150, 150, 150), RGB(150, 150, 150) },
    { COLOR_WINDOW, 0, RGB(45, 45, 45) },
    { COLOR_BTNSHADOW, 0, RGB(92, 92, 92) },
    { COLOR_BTNFACE, 0, RGB(55, 55, 55) },
    { COLOR_BTNFACE, 0, RGB(72, 72, 72) },
    { COLOR_HIGHLIGHT, 0, RGB(150, 74, 18) },
    { COLOR_BTNSHADOW, 0, RGB(104, 104, 104) },
    { COLOR_HIGHLIGHT, 0, RGB(255, 158, 70) },
};

static bool g_dark, g_themeDue;        // due: Windows or the user may have changed it

static COLORREF ColorOf(Shade s) {
    return g_dark ? SHADES[s].dark : SHADES[s].system >= 0 ? GetSysColor(SHADES[s].system) : SHADES[s].light;
}

// Stays ours, so it must not be deleted.
static HBRUSH BrushOf(Shade s) {
    static HBRUSH made[2][SHADE_COUNT];
    if (!g_dark && SHADES[s].system >= 0) return GetSysColorBrush(SHADES[s].system);
    HBRUSH& b = made[g_dark][s];
    if (!b) b = CreateSolidBrush(ColorOf(s));
    return b;
}

// ---------------------------------------------------------------- what Windows 10 and 11 do

static void ReadWindows(OSVERSIONINFOW* os);     // see ytdlp.h

// They have no names, only numbers, and have stayed the same since the October 2018 version, 17763.
static BOOL (WINAPI *g_allowWindow)(HWND, BOOL);
static int (WINAPI *g_setAppMode)(int);          // before version 18362 it takes a yes or no
static void (WINAPI *g_rereadColors)();
static void (WINAPI *g_flushMenus)();
static HRESULT (WINAPI *g_setFrame)(HWND, DWORD, const void*, DWORD);
static DWORD g_build;                  // of Windows 10 or 11, 0 for older ones

static void FindDarkParts() {
    OSVERSIONINFOW os;
    ReadWindows(&os);
    if (os.dwMajorVersion < 10) return;
    g_build = os.dwBuildNumber & 0xFFFF;
    if (g_build < 17763) return;
    HMODULE ux = GetModuleHandleW(L"uxtheme.dll"), dwm = LoadLibraryW(L"dwmapi.dll");
    if (ux) {
        g_rereadColors = (void (WINAPI*)())(void*)GetProcAddress(ux, MAKEINTRESOURCEA(104));
        g_allowWindow = (BOOL (WINAPI*)(HWND, BOOL))(void*)GetProcAddress(ux, MAKEINTRESOURCEA(133));
        g_setAppMode = (int (WINAPI*)(int))(void*)GetProcAddress(ux, MAKEINTRESOURCEA(135));
        g_flushMenus = (void (WINAPI*)())(void*)GetProcAddress(ux, MAKEINTRESOURCEA(136));
    }
    if (dwm) g_setFrame = (HRESULT (WINAPI*)(HWND, DWORD, const void*, DWORD))(void*)GetProcAddress(dwm, "DwmSetWindowAttribute");
}

static bool DarkParts() { return g_allowWindow && g_setAppMode; }

// Whether the scroll bars are drawn here.
static bool OwnBars() { return g_dark && !DarkParts(); }

// Whether Windows 10 or 11 is set to dark for apps.
static bool WindowsDark() {
    HIGHCONTRASTW hc;
    hc.cbSize = sizeof hc;
    if (!g_build || (SystemParametersInfoW(SPI_GETHIGHCONTRAST, sizeof hc, &hc, 0) && (hc.dwFlags & HCF_HIGHCONTRASTON))) return false;
    HKEY k;
    DWORD light = 1, n = sizeof light, type = 0;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize", 0, KEY_READ, &k)) return false;
    LONG e = RegQueryValueExW(k, L"AppsUseLightTheme", NULL, &type, (BYTE*)&light, &n);
    RegCloseKey(k);
    return !e && type == REG_DWORD && !light;
}

// Before 0.30 there were only "light" and "dark", which are still understood.
static int WantSkin() {
    Str t = Ini(L"Window", L"Theme", L"auto");
    for (int i = 0; i < SKIN_COUNT; i++) if (t == SKINS[i].name) return i;
    if (t == L"dark") return SKIN_ZUNE;
    if (t == L"light") return SKIN_BLUE;
    return WindowsDark() ? (int)SKIN_ZUNE : WindowsSkin();
}

// Decides which one it is. ApplyTheme, in main.cpp, then changes what is there already.
static void PickTheme() {
    static bool looked;
    if (!looked) { looked = true; FindDarkParts(); }
    g_skin = WantSkin();
    g_dark = g_skin == SKIN_ZUNE;
    if (!DarkParts()) return;
    g_setAppMode(g_build < 18362 ? (int)g_dark : g_dark ? 2 : 3);      // 2: always dark, 3: always light
    if (g_rereadColors) g_rereadColors();
    if (g_flushMenus) g_flushMenus();
}

static void ThemeTitleBar(HWND h) {
    if (!g_setFrame) return;
    BOOL on = g_dark;
    if (g_allowWindow) g_allowWindow(h, on);
    g_setFrame(h, g_build < 18985 ? 19 : 20, &on, sizeof on);          // DWMWA_USE_IMMERSIVE_DARK_MODE
    if (!IsWindowVisible(h)) return;
    // Windows 10 only draws the bar again when it changes between active and not.
    bool active = GetForegroundWindow() == h;
    SendMessageW(h, WM_NCACTIVATE, !active, 0);
    SendMessageW(h, WM_NCACTIVATE, active, 0);
}

// ---------------------------------------------------------------- scroll bars

enum { TIMER_BAR = 7001 };
enum BarPart { BAR_NONE, BAR_UP, BAR_ABOVE, BAR_THUMB, BAR_BELOW, BAR_DOWN };
static struct { HWND h; BarPart part; int grab, track; } g_hold;       // what the mouse button holds

struct BarPlace { RECT all; int top, bottom, thumb, size, range; SCROLLINFO si; };   // in pixels of the window

// False if the window has no scroll bar.
static bool FindBar(HWND h, BarPlace* b) {
    Sized as(WINDOW);
    if (!(GetWindowLongW(h, GWL_STYLE) & WS_VSCROLL)) return false;
    RECT w, c;
    GetWindowRect(h, &w);
    GetClientRect(h, &c);
    MapWindowPoints(h, NULL, (POINT*)&c, 2);
    OffsetRect(&c, -w.left, -w.top);
    SetRect(&b->all, c.right, c.top, c.right + GetSystemMetrics(SM_CXVSCROLL), c.bottom);
    int arrow = GetSystemMetrics(SM_CYVSCROLL), high = c.bottom - c.top;
    if (arrow * 2 > high) arrow = high / 2;
    b->top = c.top + arrow;
    b->bottom = c.bottom - arrow;
    ZeroMemory(&b->si, sizeof b->si);
    b->si.cbSize = sizeof b->si;
    b->si.fMask = SIF_RANGE | SIF_PAGE | SIF_POS;
    GetScrollInfo(h, SB_VERT, &b->si);
    int track = b->bottom - b->top, all = b->si.nMax - b->si.nMin + 1;
    b->range = all - (int)(b->si.nPage ? b->si.nPage : 1);
    b->size = 0;
    b->thumb = b->top;
    if (b->range <= 0 || track < S(12)) return true;                   // everything is in view
    b->size = MulDiv(track, b->si.nPage, all);
    if (b->size < S(20)) b->size = S(20) < track / 2 ? S(20) : track / 2;
    b->thumb += MulDiv(track - b->size, b->si.nPos - b->si.nMin, b->range);
    return true;
}

// An arrow head with its middle at x, y.
static void DrawArrow(HDC dc, int x, int y, bool up, COLORREF color) {
    HBRUSH was = (HBRUSH)SelectObject(dc, GetStockObject(DC_BRUSH));
    HGDIOBJ pen = SelectObject(dc, GetStockObject(NULL_PEN));
    SetDCBrushColor(dc, color);
    int n = S(4), rows = n / 2 + 1;
    for (int i = 0; i < rows + 1; i++) {
        int half = MulDiv(n, i, rows), line = up ? y - rows / 2 + i : y + rows / 2 - i;
        PatBlt(dc, x - half, line, 2 * half + 1, 1, PATCOPY);
    }
    SelectObject(dc, pen);
    SelectObject(dc, was);
}

static void DrawBar(HWND h, HDC dc) {
    BarPlace b;
    if (!FindBar(h, &b)) return;
    bool held = g_hold.h == h;
    RECT r = b.all;
    int x = (r.left + r.right) / 2;
    COLORREF arrow = ColorOf(b.size ? SHADE_GREY : SHADE_LINE);
    r.bottom = b.top;
    FillRect(dc, &r, BrushOf(held && g_hold.part == BAR_UP ? SHADE_BUTTON : SHADE_FACE));
    DrawArrow(dc, x, (r.top + r.bottom) / 2, true, arrow);
    SetRect(&r, r.left, b.bottom, r.right, b.all.bottom);
    FillRect(dc, &r, BrushOf(held && g_hold.part == BAR_DOWN ? SHADE_BUTTON : SHADE_FACE));
    DrawArrow(dc, x, (r.top + r.bottom) / 2, false, arrow);
    SetRect(&r, r.left, b.top, r.right, b.thumb);
    FillRect(dc, &r, BrushOf(SHADE_FACE));
    SetRect(&r, r.left, b.thumb + b.size, r.right, b.bottom);
    FillRect(dc, &r, BrushOf(SHADE_FACE));
    if (!b.size) return;
    SetRect(&r, r.left, b.thumb, r.left + S(3), b.thumb + b.size);
    FillRect(dc, &r, BrushOf(SHADE_FACE));
    SetRect(&r, b.all.right - S(3), b.thumb, b.all.right, b.thumb + b.size);
    FillRect(dc, &r, BrushOf(SHADE_FACE));
    SetRect(&r, b.all.left + S(3), b.thumb, b.all.right - S(3), b.thumb + b.size);
    FillRect(dc, &r, BrushOf(held && g_hold.part == BAR_THUMB ? SHADE_GREY : SHADE_THUMB));
}

static void DrawBar(HWND h) {
    HDC dc = GetWindowDC(h);
    DrawBar(h, dc);
    ReleaseDC(h, dc);
}

// Instead of SetScrollInfo.
static void SetBar(HWND h, const SCROLLINFO* si) {
    SetScrollInfo(h, SB_VERT, si, !OwnBars());
    if (OwnBars()) DrawBar(h);
}

// Where the thumb is being dragged to, for SB_THUMBTRACK and SB_THUMBPOSITION.
static int BarTrack(HWND h) {
    if (g_hold.h == h) return g_hold.track;
    SCROLLINFO si;
    ZeroMemory(&si, sizeof si);
    si.cbSize = sizeof si;
    si.fMask = SIF_TRACKPOS;
    GetScrollInfo(h, SB_VERT, &si);
    return si.nTrackPos;
}

static BarPart BarAt(const BarPlace& b, int y) {
    return y < b.top ? BAR_UP : y >= b.bottom ? BAR_DOWN : !b.size ? BAR_NONE :
           y < b.thumb ? BAR_ABOVE : y >= b.thumb + b.size ? BAR_BELOW : BAR_THUMB;
}

static void SendBar(HWND h, int code, int at = 0) { SendMessageW(h, WM_VSCROLL, MAKEWPARAM(code, at), 0); }

static void StepBar(HWND h) {
    static const int CODES[] = { 0, SB_LINEUP, SB_PAGEUP, 0, SB_PAGEDOWN, SB_LINEDOWN };
    SendBar(h, CODES[g_hold.part]);
}

static void LetGoOfBar(HWND h) {
    if (g_hold.h != h) return;
    if (g_hold.part == BAR_THUMB) SendBar(h, SB_THUMBPOSITION, g_hold.track);
    KillTimer(h, TIMER_BAR);
    g_hold.h = NULL;
    if (GetCapture() == h) ReleaseCapture();
    SendBar(h, SB_ENDSCROLL);
    DrawBar(h);
}

// The mouse on a scroll bar that is drawn here. True if the message was meant for it.
static bool BarMouse(HWND h, UINT m, WPARAM wp, LPARAM lp) {
    BarPlace b;
    if ((m == WM_NCLBUTTONDOWN || m == WM_NCLBUTTONDBLCLK) && wp == HTVSCROLL) {
        RECT w;
        GetWindowRect(h, &w);
        int y = GET_Y_LPARAM(lp) - w.top;
        if (!FindBar(h, &b) || !b.size) return true;
        g_hold.h = h;
        g_hold.part = BarAt(b, y);
        g_hold.grab = y - b.thumb;
        g_hold.track = b.si.nPos;
        SetCapture(h);
        if (g_hold.part != BAR_THUMB) { StepBar(h); SetTimer(h, TIMER_BAR, 300, NULL); }
        DrawBar(h);
        return true;
    }
    if (m == WM_NCMOUSEMOVE && wp == HTVSCROLL) return true;           // Windows would draw its own, lit up
    if (g_hold.h != h) return false;
    if (m == WM_LBUTTONUP || m == WM_CAPTURECHANGED) { LetGoOfBar(h); return true; }
    if (m != WM_MOUSEMOVE && (m != WM_TIMER || wp != TIMER_BAR)) return false;
    POINT p;
    RECT w;
    GetCursorPos(&p);
    GetWindowRect(h, &w);
    if (!FindBar(h, &b)) return true;
    if (m == WM_TIMER) {
        // Paging stops when the thumb has come to the mouse.
        if (BarAt(b, p.y - w.top) == g_hold.part) StepBar(h);
        SetTimer(h, TIMER_BAR, 60, NULL);
    } else if (g_hold.part == BAR_THUMB && b.size) {
        int span = b.bottom - b.top - b.size, at = p.y - w.top - g_hold.grab - b.top;
        at = at < 0 ? 0 : at > span ? span : at;
        int to = b.si.nMin + (span > 0 ? MulDiv(at, b.range, span) : 0);
        if (to != g_hold.track) { g_hold.track = to; SendBar(h, SB_THUMBTRACK, to); }
    }
    return true;
}

// ---------------------------------------------------------------- Windows' controls

enum ControlKind { CONTROL_NONE, CONTROL_EDIT, CONTROL_COMBO, CONTROL_GROUP, CONTROL_STATIC,
                   CONTROL_STATUS, CONTROL_LIST, CONTROL_OURS };

static ControlKind KindOf(HWND h) {
    static const struct { const wchar_t* cls; ControlKind kind; } KINDS[] = {
        { L"Edit", CONTROL_EDIT }, { L"ComboBox", CONTROL_COMBO }, { L"Static", CONTROL_STATIC },
        { STATUSCLASSNAMEW, CONTROL_STATUS }, { WC_LISTVIEWW, CONTROL_LIST } };
    wchar_t cls[32];
    GetClassNameW(h, cls, 32);
    LONG style = GetWindowLongW(h, GWL_STYLE);
    if (!lstrcmpiW(cls, L"Button")) return (style & BS_TYPEMASK) == BS_GROUPBOX ? CONTROL_GROUP : CONTROL_NONE;
    if (!wcsncmp(cls, L"Txp", 3)) return (style & WS_VSCROLL) || (GetWindowLongW(h, GWL_EXSTYLE) & WS_EX_CLIENTEDGE) ? CONTROL_OURS : CONTROL_NONE;
    for (size_t i = 0; i < sizeof KINDS / sizeof *KINDS; i++) if (!lstrcmpiW(cls, KINDS[i].cls)) return KINDS[i].kind;
    return CONTROL_NONE;
}

// The answer to the messages in which controls ask for their colors, WM_CTLCOLORSTATIC and so on. They go to the
// window that the control is in, whose color is behind. 0 if Windows' own colors are right.
static LRESULT ControlColor(UINT m, WPARAM wp, Shade behind) {
    if (!g_dark || (m != WM_CTLCOLOREDIT && m != WM_CTLCOLORLISTBOX && m != WM_CTLCOLORBTN && m != WM_CTLCOLORDLG && m != WM_CTLCOLORSTATIC)) return 0;
    if (m == WM_CTLCOLOREDIT || m == WM_CTLCOLORLISTBOX) behind = SHADE_FIELD;
    SetTextColor((HDC)wp, ColorOf(SHADE_TEXT));
    SetBkColor((HDC)wp, ColorOf(behind));
    return (LRESULT)BrushOf(behind);
}

static void PaintCombo(HWND h, HDC dc, RECT rc) {
    bool off = !IsWindowEnabled(h);
    FillRect(dc, &rc, BrushOf(off ? SHADE_FACE : SHADE_FIELD));
    FrameRect(dc, &rc, BrushOf(GetFocus() == h ? SHADE_MARK : SHADE_LINE));
    int at = (int)SendMessageW(h, CB_GETCURSEL, 0, 0), n = at < 0 ? 0 : (int)SendMessageW(h, CB_GETLBTEXTLEN, at, 0);
    int arrow = GetSystemMetrics(SM_CXVSCROLL);
    DrawArrow(dc, rc.right - arrow / 2 - 1, rc.bottom / 2, false, ColorOf(off ? SHADE_OFF : SHADE_TEXT));
    if (n <= 0) return;
    std::vector<wchar_t> s(n + 1);
    SendMessageW(h, CB_GETLBTEXT, at, (LPARAM)&s[0]);
    RECT r = { S(5), 0, rc.right - arrow, rc.bottom };
    SetTextColor(dc, ColorOf(off ? SHADE_OFF : SHADE_TEXT));
    DrawTextW(dc, &s[0], -1, &r, DT_SINGLELINE | DT_VCENTER | DT_NOPREFIX | DT_END_ELLIPSIS);
}

static void DrawZoom(HDC dc);          // see zoom.h
static void PaintStatus(HWND h, HDC dc, RECT rc) {
    FillRect(dc, &rc, BrushOf(SHADE_FACE));
    RECT line = { 0, 0, rc.right, 1 };
    FillRect(dc, &line, BrushOf(SHADE_BUTTON));
    bool grip = (GetWindowLongW(h, GWL_STYLE) & SBARS_SIZEGRIP) && !IsZoomed(GetParent(h));
    SetTextColor(dc, ColorOf(SHADE_TEXT));
    int parts = (int)SendMessageW(h, SB_GETPARTS, 0, 0);
    for (int i = 0; i < parts; i++) {
        if (HIWORD(SendMessageW(h, SB_GETTEXTLENGTHW, i, 0)) & SBT_OWNERDRAW) { DrawZoom(dc); continue; }
        std::vector<wchar_t> s(LOWORD(SendMessageW(h, SB_GETTEXTLENGTHW, i, 0)) + 1);
        SendMessageW(h, SB_GETTEXTW, i, (LPARAM)&s[0]);
        RECT r;
        SendMessageW(h, SB_GETRECT, i, (LPARAM)&r);
        r.left += S(4);
        r.right -= i == parts - 1 && grip ? S(18) : S(4);
        const wchar_t* text = &s[0];
        while (*text == L'\t') text++;           // at the right, see SplitStatus
        DrawTextW(dc, text, -1, &r, DT_SINGLELINE | DT_VCENTER | DT_NOPREFIX | DT_END_ELLIPSIS | (text > &s[0] ? DT_RIGHT : DT_LEFT));
    }
    for (int i = 0; grip && i < 3; i++) for (int k = 0; k <= i; k++) {
        int x = rc.right - S(4) * (k + 1), y = rc.bottom - S(4) * (3 - i);
        RECT dot = { x, y, x + S(2), y + S(2) };
        FillRect(dc, &dot, BrushOf(SHADE_LINE));
    }
}

static void PaintGroup(HWND h, HDC dc, RECT rc) {
    Str s = WindowText(h);
    SIZE size;
    GetTextExtentPoint32W(dc, s.c_str(), (int)s.size(), &size);
    HRGN rest = CreateRectRgn(0, 0, 0, 0);
    bool had = GetClipRgn(dc, rest) == 1;
    ExcludeClipRect(dc, S(7), 0, S(11) + size.cx, size.cy);
    rc.top = size.cy / 2;
    FrameRect(dc, &rc, BrushOf(SHADE_LINE));
    SelectClipRgn(dc, had ? rest : NULL);
    DeleteObject(rest);
    SetTextColor(dc, ColorOf(SHADE_TEXT));
    TextOutW(dc, S(9), 0, s.c_str(), (int)s.size());
}

static void PaintControl(HWND h, ControlKind kind) {
    Sized as(WINDOW);
    PAINTSTRUCT ps;
    HDC to = BeginPaint(h, &ps), dc = to;
    RECT rc;
    GetClientRect(h, &rc);
    HBITMAP bmp = NULL;
    if (kind != CONTROL_GROUP) {       // the group's middle belongs to the controls in it
        dc = CreateCompatibleDC(to);
        bmp = CreateCompatibleBitmap(to, rc.right, rc.bottom);
    }
    int state = SaveDC(dc);
    if (bmp) SelectObject(dc, bmp);
    HFONT font = (HFONT)SendMessageW(h, WM_GETFONT, 0, 0);
    if (font) SelectObject(dc, font);
    SetBkMode(dc, TRANSPARENT);
    switch (kind) {
    case CONTROL_COMBO: PaintCombo(h, dc, rc); break;
    case CONTROL_STATUS: PaintStatus(h, dc, rc); break;
    case CONTROL_GROUP: PaintGroup(h, dc, rc); break;
    default:                           // a text that is grey because the control is switched off
        FillRect(dc, &rc, BrushOf(SHADE_FACE));
        SetTextColor(dc, ColorOf(SHADE_GREY));
        DrawTextW(dc, WindowText(h).c_str(), -1, &rc, DT_WORDBREAK | DT_NOPREFIX);
    }
    if (bmp) BitBlt(to, 0, 0, rc.right, rc.bottom, dc, 0, 0, SRCCOPY);
    RestoreDC(dc, state);
    if (bmp) { DeleteObject(bmp); DeleteDC(dc); }
    EndPaint(h, &ps);
}

// The border, which Windows draws light, and the scroll bar if it is ours.
static void PaintFrame(HWND h, ControlKind kind) {
    HDC dc = GetWindowDC(h);
    RECT w, c;
    GetWindowRect(h, &w);
    GetClientRect(h, &c);
    MapWindowPoints(h, NULL, (POINT*)&c, 2);
    int edge = c.top - w.top;
    OffsetRect(&w, -w.left, -w.top);
    for (int i = 0; i < edge; i++) {
        FrameRect(dc, &w, BrushOf(!i ? SHADE_LINE : kind == CONTROL_EDIT && IsWindowEnabled(h) ? SHADE_FIELD : SHADE_PAGE));
        InflateRect(&w, -1, -1);
    }
    if (OwnBars() && kind != CONTROL_LIST) DrawBar(h, dc);
    ReleaseDC(h, dc);
}

// The same without the border: Windows would draw it light at first, and on a slow computer that can be seen as a flash.
// update: what WM_NCPAINT came with.
static LRESULT PaintInside(WNDPROC was, HWND h, WPARAM update) {
    RECT w;
    POINT c = { 0, 0 };
    GetWindowRect(h, &w);
    ClientToScreen(h, &c);
    int edge = c.y - w.top;
    if (edge < 1) return CallWindowProcW(was, h, WM_NCPAINT, update, 0);
    HRGN inside = CreateRectRgn(w.left + edge, w.top + edge, w.right - edge, w.bottom - edge);
    LRESULT r = 0;
    if (update <= 1 || CombineRgn(inside, inside, (HRGN)update, RGN_AND) > NULLREGION) r = CallWindowProcW(was, h, WM_NCPAINT, (WPARAM)inside, 0);
    DeleteObject(inside);
    return r;
}

static const wchar_t THEME_PROP[] = L"TxpWasProc";

static LRESULT CALLBACK ThemeProc(HWND h, UINT m, WPARAM wp, LPARAM lp) {
    Sized as(WINDOW);
    WNDPROC was = (WNDPROC)GetPropW(h, THEME_PROP);
    if (!was) return DefWindowProcW(h, m, wp, lp);
    if (m == WM_NCDESTROY) {
        RemovePropW(h, THEME_PROP);
        SetWindowLongW(h, GWL_WNDPROC, (LONG)(INT_PTR)was);
    }
    if (!g_dark || m == WM_NCDESTROY) return CallWindowProcW(was, h, m, wp, lp);
    ControlKind kind = KindOf(h);
    bool bar = OwnBars() && (kind == CONTROL_EDIT || kind == CONTROL_OURS) && (GetWindowLongW(h, GWL_STYLE) & WS_VSCROLL);
    if (bar && BarMouse(h, m, wp, lp)) return 0;

    if (kind == CONTROL_EDIT || kind == CONTROL_OURS || kind == CONTROL_LIST) {
        if (m == WM_NCPAINT) {
            // A text field asks for this whenever the mouse comes and goes, and without a scroll bar all of it is ours.
            bool all = bar || (kind == CONTROL_EDIT && !(GetWindowLongW(h, GWL_STYLE) & (WS_VSCROLL | WS_HSCROLL)));
            LRESULT r = all ? 0 : PaintInside(was, h, wp);
            PaintFrame(h, kind);
            return r;
        }
        LRESULT r = CallWindowProcW(was, h, m, wp, lp);
        // The text field moves its scroll bar itself, and Windows then draws it.
        if (bar && kind == CONTROL_EDIT && (m == WM_VSCROLL || m == WM_KEYDOWN || m == WM_CHAR || m == WM_MOUSEWHEEL || m == WM_SETTEXT ||
            m == WM_PASTE || m == WM_CUT || m == WM_CLEAR || m == WM_UNDO || m == WM_SIZE || m == WM_ENABLE || m == WM_TIMER ||
            m == EM_REPLACESEL || m == EM_SETSEL || m == EM_SCROLLCARET || m == WM_LBUTTONDOWN || (m == WM_MOUSEMOVE && GetCapture() == h))) DrawBar(h);
        return r;
    }
    if (kind == CONTROL_STATIC && IsWindowEnabled(h)) return CallWindowProcW(was, h, m, wp, lp);
    if (m == WM_PAINT) { PaintControl(h, kind); return 0; }
    if (m == WM_ERASEBKGND) return 1;
    if (kind == CONTROL_STATUS && (m == SB_SETTEXTW || m == WM_SETTEXT)) {
        bool shown = IsWindowVisible(h);         // while it is not, turning drawing on again would show it
        if (shown) SendMessageW(h, WM_SETREDRAW, FALSE, 0);
        LRESULT r = CallWindowProcW(was, h, m, wp, lp);
        if (shown) { SendMessageW(h, WM_SETREDRAW, TRUE, 0); InvalidateRect(h, NULL, FALSE); UpdateWindow(h); }
        return r;
    }
    if (kind == CONTROL_COMBO) {
        // Windows draws the closed list at once and not only when asked to, so ours follows.
        if ((m == WM_MOUSEMOVE || m == WM_MOUSELEAVE) && !GetCapture()) return 0;
        // These tell nobody, so the list can be kept from drawing meanwhile, which would be light for a moment.
        bool still = (m == CB_SETCURSEL || m == CB_RESETCONTENT || m == WM_ENABLE) && (GetWindowLongW(h, GWL_STYLE) & WS_VISIBLE);
        if (still) DefWindowProcW(h, WM_SETREDRAW, FALSE, 0);
        LRESULT r = CallWindowProcW(was, h, m, wp, lp);
        if (still) DefWindowProcW(h, WM_SETREDRAW, TRUE, 0);
        if (m == WM_SETFOCUS || m == WM_KILLFOCUS || m == WM_ENABLE || m == WM_COMMAND || m == WM_KEYDOWN || m == WM_MOUSEWHEEL || m == WM_CHAR ||
            m == WM_LBUTTONDOWN || m == WM_LBUTTONUP || m == WM_CAPTURECHANGED || m == CB_SETCURSEL || m == CB_SHOWDROPDOWN || m == CB_RESETCONTENT)
            InvalidateRect(h, NULL, FALSE);
        return r;
    }
    return CallWindowProcW(was, h, m, wp, lp);
}

// changed: it was the other way before, so what was set then has to go.
static BOOL CALLBACK ThemeControl(HWND h, LPARAM changed) {
    ControlKind kind = KindOf(h);
    if (kind == CONTROL_NONE) return TRUE;
    if (!GetPropW(h, THEME_PROP)) {
        if (!SetPropW(h, THEME_PROP, (HANDLE)(INT_PTR)GetWindowLongW(h, GWL_WNDPROC))) return TRUE;
        SetWindowLongW(h, GWL_WNDPROC, (LONG)(INT_PTR)ThemeProc);
    }
    if (!g_dark && !changed) return TRUE;
    HWND bars = (GetWindowLongW(h, GWL_STYLE) & WS_VSCROLL) || kind == CONTROL_LIST ? h : NULL;
    if (kind == CONTROL_COMBO) {
        COMBOBOXINFO ci;
        ci.cbSize = sizeof ci;
        bars = GetComboBoxInfo(h, &ci) ? ci.hwndList : NULL;
    }
    if (bars && DarkParts()) {
        g_allowWindow(bars, g_dark);
        SetWindowTheme(bars, g_dark ? L"DarkMode_Explorer" : NULL, NULL);
    }
    // So that Windows does not light up the border below the mouse.
    if (kind == CONTROL_EDIT && !bars) SetWindowTheme(h, g_dark ? L"" : NULL, g_dark ? L"" : NULL);
    if (kind == CONTROL_LIST) {
        ListView_SetBkColor(h, ColorOf(SHADE_FIELD));
        ListView_SetTextBkColor(h, ColorOf(SHADE_FIELD));
        ListView_SetTextColor(h, ColorOf(SHADE_LABEL));
    }
    return TRUE;
}
