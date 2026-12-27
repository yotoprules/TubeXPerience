// The buttons: Windows' own look, with a small picture in front of the text.
// Part of the window, included once, by main.cpp.
//
// Windows XP cannot put a colored picture with soft edges on every kind of button, so the buttons
// are drawn here. They stay normal buttons otherwise: BM_SETCHECK, WM_SETTEXT and WM_COMMAND work.

// In the order of icons.bin, which art/icons.py makes.
enum Icon { ICON_HOME, ICON_SEARCH, ICON_SIGN_IN, ICON_SIGN_OUT, ICON_CANCEL, ICON_BACK, ICON_PAUSE, ICON_PLAY,
            ICON_REPLAY, ICON_FULL, ICON_EXIT_FULL, ICON_LIKE, ICON_DISLIKE, ICON_SIMILAR, ICON_COMMENTS,
            ICON_NEWEST, ICON_SEND, ICON_ANSWER, ICON_SUBSCRIBE, ICON_SUBSCRIBED, ICON_CHANNEL, ICON_VIDEOS,
            ICON_OPTIONS, ICON_INFO, ICON_OK, ICON_SKIP, ICON_SHORTS, ICON_PLAYLISTS, ICON_LINK,
            ICON_LIVE, ICON_PODCASTS,
            ICON_COUNT };
static const Px ICON_SIZE = { 16 };

// The picture follows from what the button says, so it changes together with the text.
// A number can follow, as in "Like 45K".
static const struct { const wchar_t* text; Icon icon; } BUTTON_ICONS[] = {
    { L"Home", ICON_HOME }, { L"Search", ICON_SEARCH }, { L"Sign in", ICON_SIGN_IN }, { L"Sign out", ICON_SIGN_OUT },
    { L"Cancel", ICON_CANCEL }, { L"X", ICON_CANCEL }, { L"Back", ICON_BACK }, { L"Pause", ICON_PAUSE }, { L"Play", ICON_PLAY },
    { L"Replay", ICON_REPLAY }, { L"Full screen", ICON_FULL }, { L"Exit", ICON_EXIT_FULL }, { L"Like", ICON_LIKE },
    { L"Dislike", ICON_DISLIKE }, { L"Similar videos", ICON_SIMILAR }, { L"Comments", ICON_COMMENTS },
    { L"Newest first", ICON_NEWEST }, { L"Comment", ICON_SEND }, { L"Sending...", ICON_SEND }, { L"Reply", ICON_ANSWER },
    { L"Subscribe", ICON_SUBSCRIBE }, { L"Subscribed", ICON_SUBSCRIBED }, { L"Unsubscribe", ICON_CANCEL },
    { L"Channel", ICON_CHANNEL }, { L"Channels", ICON_CHANNEL }, { L"Videos", ICON_VIDEOS }, { L"Recommended", ICON_VIDEOS },
    { L"Watch later", ICON_NEWEST },
    { L"Subscriptions", ICON_SUBSCRIBED }, { L"Options", ICON_OPTIONS }, { L"Settings", ICON_OPTIONS },
    { L"Info", ICON_INFO }, { L"Video info", ICON_INFO }, { L"About", ICON_INFO }, { L"OK", ICON_OK }, { L"Save", ICON_OK },
    { L"Apply", ICON_OK }, { L"Close", ICON_CANCEL }, { L"Skip", ICON_SKIP }, { L"Shorts", ICON_SHORTS },
    { L"Playlists", ICON_PLAYLISTS }, { L"Links", ICON_LINK }, { L"Copy link", ICON_LINK }, { L"Copied", ICON_OK },
    { L"Subscribe...", ICON_SUBSCRIBE }, { L"Add to playlist", ICON_PLAYLISTS },
    { L"Live", ICON_LIVE }, { L"Podcasts", ICON_PODCASTS }, { L"Courses", ICON_PLAYLISTS }, { L"Releases", ICON_PLAYLISTS },
};

struct Dressed { HWND window; bool checked, hot; };
static std::vector<Dressed> g_dressed;
static WNDPROC g_buttonProc;
static HTHEME g_buttonTheme;
static bool g_themeAsked;

static Dressed* FindDressed(HWND h) {
    for (size_t i = 0; i < g_dressed.size(); i++) if (g_dressed[i].window == h) return &g_dressed[i];
    return NULL;
}

static int IconOf(const Str& s) {
    for (size_t i = 0; i < sizeof BUTTON_ICONS / sizeof BUTTON_ICONS[0]; i++) {
        size_t n = lstrlenW(BUTTON_ICONS[i].text);
        if (s.compare(0, n, BUTTON_ICONS[i].text) != 0) continue;
        if (s.size() == n || (s.size() > n + 1 && s[n] == L' ' && s[n + 1] >= L'0' && s[n + 1] <= L'9')) return BUTTON_ICONS[i].icon;
    }
    return -1;
}

// All icons are in the program once, large and packed. The size that is needed is made from that.
enum { ICON_LARGE = 64 };

static void DrawIconAt(HDC dc, int icon, int x, int y, bool grey) {
    static HDC mem;                    // all of them below each other, and then the grey ones
    static HBITMAP bmp;
    static int made;                   // the size that they have there
    int side = ICON_SIZE;
    if (made != side) {
        HRSRC r = FindResourceW(g_inst, MAKEINTRESOURCEW(ICON_DATA), (LPCWSTR)RT_RCDATA);
        const int dots = ICON_LARGE * ICON_LARGE;
        DWORD* large = (DWORD*)malloc(dots * ICON_COUNT * 4);
        BITMAPINFO bi;
        ZeroMemory(&bi, sizeof bi);
        bi.bmiHeader.biSize = sizeof bi.bmiHeader;
        bi.bmiHeader.biWidth = side;
        bi.bmiHeader.biHeight = -side * ICON_COUNT * 2;
        bi.bmiHeader.biPlanes = 1;
        bi.bmiHeader.biBitCount = 32;
        BYTE* bits;
        HBITMAP fresh = NULL;
        if (r && large && Inflated(Resource(ICON_DATA), SizeofResource(g_inst, r), large, dots * ICON_COUNT * 4))
            fresh = CreateDIBSection(NULL, &bi, DIB_RGB_COLORS, (void**)&bits, NULL, 0);
        if (!fresh) { free(large); return; }
        for (int i = 0; i < ICON_COUNT; i++) Resample(large + i * dots, ICON_LARGE, (DWORD*)bits + i * side * side, side);
        free(large);
        int size = side * side * ICON_COUNT * 4;
        for (int i = 0; i < size; i += 4) {
            int light = (bits[i] * 29 + bits[i + 1] * 150 + bits[i + 2] * 77) >> 8;
            bits[size + i] = bits[size + i + 1] = bits[size + i + 2] = (BYTE)(light / 2);
            bits[size + i + 3] = bits[i + 3] / 2;
        }
        if (!mem) mem = CreateCompatibleDC(NULL);
        SelectObject(mem, fresh);
        if (bmp) DeleteObject(bmp);
        bmp = fresh;
        made = side;
    }
    BLENDFUNCTION f = { AC_SRC_OVER, 0, 255, AC_SRC_ALPHA };
    AlphaBlend(dc, x, y, side, side, mem, 0, (icon + (grey ? ICON_COUNT : 0)) * side, side, side, f);
}

// The answer to WM_DRAWITEM, which goes to the window that the button is in.
static LRESULT DrawButton(const DRAWITEMSTRUCT* d) {
    Dressed* b = d->CtlType == ODT_BUTTON ? FindDressed(d->hwndItem) : NULL;
    if (!b) return FALSE;
    int w = d->rcItem.right, h = d->rcItem.bottom;
    if (w <= 0 || h <= 0) return TRUE;
    bool off = (d->itemState & ODS_DISABLED) != 0, down = (d->itemState & ODS_SELECTED) != 0 || b->checked;
    HDC dc = CreateCompatibleDC(d->hDC);
    HBITMAP bmp = CreateCompatibleBitmap(d->hDC, w, h);
    int state = SaveDC(dc);
    SelectObject(dc, bmp);
    RECT rc = { 0, 0, w, h };
    // The corners are round, so what is behind the button shows there.
    FillRect(dc, &rc, GetParent(b->window) == g_side ? (HBRUSH)GetStockObject(WHITE_BRUSH) : GetSysColorBrush(COLOR_BTNFACE));
    if (!g_themeAsked) { g_themeAsked = true; g_buttonTheme = OpenThemeData(g_main, L"Button"); }
    if (g_buttonTheme)
        DrawThemeBackground(g_buttonTheme, dc, BP_PUSHBUTTON, off ? PBS_DISABLED : down ? PBS_PRESSED : b->hot ? PBS_HOT : PBS_NORMAL, &rc, NULL);
    else
        DrawFrameControl(dc, &rc, DFC_BUTTON, DFCS_BUTTONPUSH | (down ? DFCS_PUSHED : 0));

    Str s = WindowText(b->window);
    int icon = IconOf(s), push = down && !g_buttonTheme ? 1 : 0;
    if (s == L"X") s.clear();
    SelectObject(dc, (HFONT)SendMessageW(b->window, WM_GETFONT, 0, 0));
    SIZE size = { 0, 0 };
    if (!s.empty()) GetTextExtentPoint32W(dc, s.c_str(), (int)s.size(), &size);
    int gap = icon >= 0 && !s.empty() ? S(4) : 0, x = (w - size.cx - gap - (icon >= 0 ? ICON_SIZE : 0)) / 2;
    if (x < S(4)) x = S(4);
    if (icon >= 0) {
        if (s.empty()) x = (w - ICON_SIZE) / 2;
        DrawIconAt(dc, icon, x + push, (h - ICON_SIZE) / 2 + push, off);
        x += ICON_SIZE + gap;
    }
    if (!s.empty()) {
        SetBkMode(dc, TRANSPARENT);
        SetTextColor(dc, GetSysColor(off ? COLOR_GRAYTEXT : COLOR_BTNTEXT));
        RECT t = { x + push, push, w - S(3), h + push };
        DrawTextW(dc, s.c_str(), -1, &t, DT_SINGLELINE | DT_VCENTER | DT_NOPREFIX | DT_END_ELLIPSIS);
    }
    if ((d->itemState & ODS_FOCUS) && !(d->itemState & ODS_NOFOCUSRECT)) {
        InflateRect(&rc, -S(3), -S(3));
        SetTextColor(dc, 0);
        SetBkColor(dc, RGB(255, 255, 255));
        DrawFocusRect(dc, &rc);
    }
    BitBlt(d->hDC, 0, 0, w, h, dc, 0, 0, SRCCOPY);
    RestoreDC(dc, state);
    DeleteObject(bmp);
    DeleteDC(dc);
    return TRUE;
}

static LRESULT CALLBACK ButtonProc(HWND h, UINT m, WPARAM wp, LPARAM lp) {
    Dressed* b = FindDressed(h);
    if (b) switch (m) {
    case WM_ERASEBKGND: return 1;
    case WM_SETTEXT:                   // drawing takes time from the video, so only if something is new
        if (lp && WindowText(h) == (const wchar_t*)lp) return TRUE;
        break;
    case BM_GETCHECK: return b->checked ? BST_CHECKED : BST_UNCHECKED;
    case BM_SETCHECK:
        if (b->checked != (wp == BST_CHECKED)) { b->checked = !b->checked; InvalidateRect(h, NULL, FALSE); }
        return 0;
    case WM_MOUSEMOVE:
        if (!b->hot) {
            b->hot = true;
            TRACKMOUSEEVENT t = { sizeof t, TME_LEAVE, h, 0 };
            TrackMouseEvent(&t);
            InvalidateRect(h, NULL, FALSE);
        }
        break;
    case WM_MOUSELEAVE:
        b->hot = false;
        InvalidateRect(h, NULL, FALSE);
        break;
    case WM_LBUTTONDBLCLK: m = WM_LBUTTONDOWN; break;      // two quick clicks are two clicks
    case WM_GETDLGCODE:
        if (lp && ((MSG*)lp)->message == WM_KEYDOWN && ((MSG*)lp)->wParam == VK_RETURN) return DLGC_BUTTON | DLGC_WANTALLKEYS;
        break;
    case WM_KEYDOWN:
        if (wp == VK_RETURN) { SendMessageW(h, BM_CLICK, 0, 0); return 0; }
        break;
    case WM_NCDESTROY:
        g_dressed.erase(g_dressed.begin() + (b - &g_dressed[0]));
        break;
    case WM_THEMECHANGED:
        if (g_buttonTheme) CloseThemeData(g_buttonTheme);
        g_buttonTheme = NULL;
        g_themeAsked = false;
        InvalidateRect(h, NULL, FALSE);
        break;
    }
    return CallWindowProcW(g_buttonProc, h, m, wp, lp);
}

static BOOL CALLBACK DressButton(HWND h, LPARAM) {
    wchar_t cls[16];
    GetClassNameW(h, cls, 16);
    LONG style = GetWindowLongW(h, GWL_STYLE), type = style & BS_TYPEMASK;
    if (lstrcmpiW(cls, L"Button") != 0 || FindDressed(h)) return TRUE;
    if (type != BS_PUSHBUTTON && type != BS_DEFPUSHBUTTON && !(type == BS_CHECKBOX && (style & BS_PUSHLIKE))) return TRUE;
    Dressed b = { h, false, false };
    g_dressed.push_back(b);
    SetWindowLongW(h, GWL_STYLE, (style & ~(BS_TYPEMASK | BS_PUSHLIKE)) | BS_OWNERDRAW);
    g_buttonProc = (WNDPROC)(INT_PTR)SetWindowLongW(h, GWL_WNDPROC, (LONG)(INT_PTR)ButtonProc);
    return TRUE;
}

// Takes over every push button that a window has by now, also those further inside. The windows that
// the buttons are in must pass WM_DRAWITEM to DrawButton.
static void DressButtons(HWND parent) { EnumChildWindows(parent, DressButton, 0); }
