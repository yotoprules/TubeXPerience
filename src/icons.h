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
            ICON_LIVE, ICON_PODCASTS, ICON_DOWNLOAD, ICON_HISTORY, ICON_SUBTITLES,
            ICON_COUNT };
static const Px ICON_SIZE = { 16 };

// The picture follows from what the button says, so it changes together with the text.
// A number can follow, as in "Like 45K", or dots, as in "Like ...".
static const struct { const wchar_t* text; Icon icon; } BUTTON_ICONS[] = {
    { L"Home", ICON_HOME }, { L"Search", ICON_SEARCH }, { L"Sign in", ICON_SIGN_IN }, { L"Sign out", ICON_SIGN_OUT },
    { L"Cancel", ICON_CANCEL }, { L"X", ICON_CANCEL }, { L"Back", ICON_BACK }, { L"Pause", ICON_PAUSE }, { L"Play", ICON_PLAY },
    { L"Replay", ICON_REPLAY }, { L"Full screen", ICON_FULL }, { L"Large", ICON_VIDEOS }, { L"Small", ICON_VIDEOS }, { L"Exit", ICON_EXIT_FULL }, { L"Like", ICON_LIKE },
    { L"Dislike", ICON_DISLIKE }, { L"Comments", ICON_COMMENTS },
    { L"Live chat", ICON_COMMENTS }, { L"Send", ICON_SEND }, { L"Set up...", ICON_SIGN_IN }, { L"Open file...", ICON_LINK }, { L"Remove", ICON_CANCEL }, { L"Chat in browser", ICON_COMMENTS }, { L"All messages", ICON_SIMILAR },
    { L"Newest messages", ICON_NEWEST }, { L"Newest first", ICON_NEWEST }, { L"Comment", ICON_SEND }, { L"Sending...", ICON_SEND }, { L"Reply", ICON_ANSWER },
    { L"Subscribe", ICON_SUBSCRIBE }, { L"Subscribed", ICON_SUBSCRIBED }, { L"Unsubscribe", ICON_CANCEL },
    { L"Channel", ICON_CHANNEL }, { L"Channels", ICON_CHANNEL }, { L"Videos", ICON_VIDEOS }, { L"Recommended", ICON_VIDEOS },
    { L"Watch later", ICON_NEWEST }, { L"History", ICON_HISTORY },
    { L"Subscriptions", ICON_SUBSCRIBED }, { L"Options", ICON_OPTIONS }, { L"Settings", ICON_OPTIONS },
    { L"Info", ICON_INFO }, { L"Video info", ICON_INFO }, { L"About", ICON_INFO }, { L"OK", ICON_OK }, { L"Save", ICON_OK },
    { L"Apply", ICON_OK }, { L"Close", ICON_CANCEL }, { L"Skip", ICON_SKIP }, { L"Shorts", ICON_SHORTS },
    { L"Playlists", ICON_PLAYLISTS }, { L"Links", ICON_LINK }, { L"Copy link", ICON_LINK }, { L"Copied", ICON_OK },
    { L"Subscribe...", ICON_SUBSCRIBE }, { L"Add to playlist", ICON_PLAYLISTS },
    { L"Up next", ICON_SIMILAR }, { L"Next video", ICON_SKIP },
    { L"Download", ICON_DOWNLOAD }, { L"Subtitles", ICON_SUBTITLES }, { L"Try again", ICON_REPLAY }, { L"Open folder", ICON_VIDEOS },
    { L"Live", ICON_LIVE }, { L"Podcasts", ICON_PODCASTS }, { L"Courses", ICON_PLAYLISTS }, { L"Releases", ICON_PLAYLISTS },
};

// How a button looks: as any other, flat in the toolbar, small in the player's bar, or round there.
enum ButtonLook { LOOK_PUSH, LOOK_TOOL, LOOK_KEY, LOOK_ROUND };
struct Dressed { HWND window; bool checked, hot, box; ButtonLook look; bool bare; };       // box: a check box, only in dark mode. bare: without its text
enum { TIMER_TIP = 82, TIP_MS = 600 };
static void ShowTip(HWND h);           // see controls.h
static void HideTip();
static std::vector<Dressed> g_dressed;
static WNDPROC g_buttonProc;

static Dressed* FindDressed(HWND h) {
    for (size_t i = 0; i < g_dressed.size(); i++) if (g_dressed[i].window == h) return &g_dressed[i];
    return NULL;
}

static int IconOf(const Str& s) {
    for (size_t i = 0; i < sizeof BUTTON_ICONS / sizeof BUTTON_ICONS[0]; i++) {
        size_t n = lstrlenW(BUTTON_ICONS[i].text);
        if (s.compare(0, n, BUTTON_ICONS[i].text) != 0) continue;
        if (s.size() == n || (s.size() > n + 1 && s[n] == L' ' && ((s[n + 1] >= L'0' && s[n + 1] <= L'9') || s[n + 1] == L'.'))) return BUTTON_ICONS[i].icon;
    }
    return -1;
}

// All icons are in the program once, large and packed. The size that is needed is made from that.
enum { ICON_LARGE = 64 };

static void DrawIconAt(HDC dc, int icon, int x, int y, bool grey, int side = ICON_SIZE) {
    // All of them below each other, and then the grey ones. made: the size that they have there
    static struct { HDC mem; HBITMAP bmp; int made; } kept[2];
    auto& k = kept[side != ICON_SIZE];
    HDC& mem = k.mem;
    HBITMAP& bmp = k.bmp;
    int& made = k.made;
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
    // The grey ones would be too dark on a dark button, so there the colored ones are made faint.
    BLENDFUNCTION f = { AC_SRC_OVER, 0, (BYTE)(grey && g_dark ? 90 : 255), AC_SRC_ALPHA };
    AlphaBlend(dc, x, y, side, side, mem, 0, (icon + (grey && !g_dark ? ICON_COUNT : 0)) * side, side, side, f);
}

static RECT g_barAt;                   // the player's bar in the main window, empty if it is not there
static bool g_toolsShown;              // the toolbar
static int g_toolLines[2];             // in it
static HWND g_headSubscribe;

// Draws what is behind a control with round corners or without a background of its own.
static void PaintBehind(HDC dc, HWND h, int w, int height) {
    HWND parent = GetParent(h);
    RECT r, all = { 0, 0, w, height };
    GetWindowRect(h, &r);
    MapWindowPoints(NULL, parent, (POINT*)&r, 2);
    POINT p = { r.left, r.top };
    if (parent == g_bar) BarBack(dc, r.left, r.top, w);
    else if (parent == g_main && g_toolsShown && r.top < TOOL_HEIGHT) ToolBack(dc, r.top, w);
    else if (parent == g_main && PtInRect(&g_barAt, p)) BarBack(dc, r.left - g_barAt.left, r.top - g_barAt.top, w);
    else FillRect(dc, &all, BrushOf(parent == g_side || parent == g_main ? SHADE_PAGE : SHADE_FACE));
}

static void DrawBox(HDC dc, const Dressed& b, RECT rc, bool off, bool focus) {
    int side = S(13), y = (rc.bottom - side) / 2;
    RECT box = { 0, y, side, y + side };
    FillRect(dc, &rc, BrushOf(GetParent(b.window) == g_side ? SHADE_PAGE : SHADE_FACE));
    FillRect(dc, &box, BrushOf(off ? SHADE_FACE : b.checked ? SHADE_DOWN : b.hot ? SHADE_HOT : SHADE_FIELD));
    FrameRect(dc, &box, BrushOf(off ? SHADE_LINE : b.checked || b.hot ? SHADE_MARK : SHADE_THUMB));
    if (b.checked) {
        HPEN pen = CreatePen(PS_SOLID, S(2), ColorOf(off ? SHADE_OFF : SHADE_TEXT));
        POINT tick[] = { { S(3), y + S(6) }, { S(5), y + S(9) }, { S(10), y + S(3) } };
        HGDIOBJ was = SelectObject(dc, pen);
        Polyline(dc, tick, 3);
        SelectObject(dc, was);
        DeleteObject(pen);
    }
    Str s = WindowText(b.window);
    RECT t = { side + S(4), 0, rc.right, rc.bottom }, all = t;
    SelectObject(dc, (HFONT)SendMessageW(b.window, WM_GETFONT, 0, 0));
    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, ColorOf(off ? SHADE_OFF : SHADE_TEXT));
    DrawTextW(dc, s.c_str(), -1, &t, DT_SINGLELINE | DT_VCENTER);
    if (!focus) return;
    DrawTextW(dc, s.c_str(), -1, &all, DT_SINGLELINE | DT_CALCRECT);
    OffsetRect(&all, 0, (rc.bottom - all.bottom) / 2);
    InflateRect(&all, 1, 1);
    SetTextColor(dc, 0);
    SetBkColor(dc, RGB(255, 255, 255));
    DrawFocusRect(dc, &all);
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
    if (b->box) {
        DrawBox(dc, *b, rc, off, (d->itemState & ODS_FOCUS) && !(d->itemState & ODS_NOFOCUSRECT));
        BitBlt(d->hDC, 0, 0, w, h, dc, 0, 0, SRCCOPY);
        RestoreDC(dc, state);
        DeleteObject(bmp);
        DeleteDC(dc);
        return TRUE;
    }
    // The corners are round, so what is behind the button shows there.
    PaintBehind(dc, b->window, w, h);
    Str s = WindowText(b->window);
    const Skin& look = Look();
    int icon = IconOf(s), side = b->look == LOOK_TOOL ? S(24) : (int)ICON_SIZE;
    if (b->look == LOOK_ROUND) {
        static const struct { const wchar_t* text; int kind; } KINDS[] = { { L"Pause", ROUND_PAUSE }, { L"Replay", ROUND_AGAIN }, { L"Next video", ROUND_NEXT }, { L"Previous video", ROUND_PREVIOUS },
            { L"Mute", ROUND_SOUND }, { L"Sound on", ROUND_SILENT }, { L"10 seconds back", ROUND_BACK }, { L"10 seconds on", ROUND_ON } };
        int kind = ROUND_PLAY;
        for (size_t i = 0; i < sizeof KINDS / sizeof *KINDS; i++) if (s == KINDS[i].text) kind = KINDS[i].kind;
        RoundButton(dc, w, h, kind, off, b->hot, (d->itemState & ODS_SELECTED) != 0);
    } else if (b->look == LOOK_TOOL) {
        if (!off && (down || b->hot)) RoundGrade(dc, rc, S(6), down ? look.buttonOn[0] : look.button[0], down ? look.buttonOn[1] : look.button[1], look.toolLine);
    } else if (b->look == LOOK_KEY) {
        const COLORREF* c = down ? look.keyOn : b->hot && !off ? look.keyHot : look.key;
        RoundGrade(dc, rc, S(6), c[0], c[1], look.keyEdge);
    } else if (off) RoundGrade(dc, rc, S(6), g_dark ? ColorOf(SHADE_FACE) : RGB(245, 244, 234), g_dark ? ColorOf(SHADE_FACE) : RGB(245, 244, 234), g_dark ? ColorOf(SHADE_BUTTON) : RGB(201, 199, 186));
    else {
        RoundGrade(dc, rc, S(6), down ? look.buttonOn[0] : look.button[0], down ? look.buttonOn[1] : look.button[1], look.buttonEdge);
        if (b->hot && !down) {         // the ring that Windows XP draws around a button under the mouse
            HPEN pen = CreatePen(PS_SOLID, S(2), look.buttonHot);
            HGDIOBJ was = SelectObject(dc, pen);
            SelectObject(dc, GetStockObject(NULL_BRUSH));
            RoundRect(dc, S(1) + 1, S(1) + 1, w - S(1), h - S(1), S(4), S(4));
            SelectObject(dc, was);
            DeleteObject(pen);
        }
    }
    if (s == L"X") s.clear();
    if (b->look == LOOK_ROUND || b->bare) s.clear();
    // The thumb says it, and only the number has room.
    if (b->look == LOOK_KEY && s.compare(0, 5, L"Like ") == 0) s.erase(0, 5);
    if (b->look == LOOK_KEY && s.compare(0, 8, L"Dislike ") == 0) s.erase(0, 8);
    SelectObject(dc, (HFONT)SendMessageW(b->window, WM_GETFONT, 0, 0));
    SIZE size = { 0, 0 };
    if (!s.empty()) GetTextExtentPoint32W(dc, s.c_str(), (int)s.size(), &size);
    if (b->look == LOOK_ROUND) icon = -1;
    int gap = icon >= 0 && !s.empty() ? S(4) : 0, x = (w - size.cx - gap - (icon >= 0 ? side : 0)) / 2;
    if (x < S(4)) x = S(4);
    if (icon >= 0) {
        if (s.empty()) x = (w - side) / 2;
        DrawIconAt(dc, icon, x, (h - side) / 2, off, side);
        x += side + gap;
    }
    if (!s.empty()) {
        SetBkMode(dc, TRANSPARENT);
        SetTextColor(dc, off ? ColorOf(SHADE_OFF) : b->look == LOOK_KEY ? look.keyText : ColorOf(SHADE_LABEL));
        RECT t = { x, 0, w - S(3), h };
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
    Sized as(WINDOW);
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
            if (b->bare || b->look == LOOK_KEY) SetTimer(h, TIMER_TIP, TIP_MS, NULL);
        }
        break;
    case WM_TIMER:
        if (wp != TIMER_TIP) break;
        KillTimer(h, TIMER_TIP);
        if (b->hot) ShowTip(h);
        return 0;
    case WM_SHOWWINDOW: case WM_LBUTTONDOWN:
        KillTimer(h, TIMER_TIP);
        HideTip();
        break;
    case WM_MOUSELEAVE:
        KillTimer(h, TIMER_TIP);
        HideTip();
        b->hot = false;
        InvalidateRect(h, NULL, FALSE);
        break;
    case WM_LBUTTONUP: case WM_KEYUP:  // a click, unless the mouse has left it
        if (b->box && (m == WM_LBUTTONUP || wp == VK_SPACE) && (CallWindowProcW(g_buttonProc, h, BM_GETSTATE, 0, 0) & BST_PUSHED)) b->checked = !b->checked;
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
    }
    return CallWindowProcW(g_buttonProc, h, m, wp, lp);
}

static BOOL CALLBACK DressButton(HWND h, LPARAM) {
    wchar_t cls[16];
    GetClassNameW(h, cls, 16);
    LONG style = GetWindowLongW(h, GWL_STYLE), type = style & BS_TYPEMASK;
    if (lstrcmpiW(cls, L"Button") != 0 || FindDressed(h)) return TRUE;
    bool box = g_dark && type == BS_AUTOCHECKBOX && !(style & BS_PUSHLIKE);
    if (!box && type != BS_PUSHBUTTON && type != BS_DEFPUSHBUTTON && !(type == BS_CHECKBOX && (style & BS_PUSHLIKE))) return TRUE;
    Dressed b = { h, box && SendMessageW(h, BM_GETCHECK, 0, 0) == BST_CHECKED, false, box, LOOK_PUSH, false };
    g_dressed.push_back(b);
    SetWindowLongW(h, GWL_STYLE, (style & ~(BS_TYPEMASK | BS_PUSHLIKE)) | BS_OWNERDRAW);
    g_buttonProc = (WNDPROC)(INT_PTR)SetWindowLongW(h, GWL_WNDPROC, (LONG)(INT_PTR)ButtonProc);
    return TRUE;
}

static void Dress(HWND h, ButtonLook look, bool bare) {
    Dressed* b = FindDressed(h);
    if (!b || (b->look == look && b->bare == bare)) return;
    b->look = look;
    b->bare = bare;
    InvalidateRect(h, NULL, FALSE);
}

// Takes over every push button that a window has by now, also those further inside. The windows that
// the buttons are in must pass WM_DRAWITEM to DrawButton.
// The other controls and the title bar get the colors of the theme.
static void DressButtons(HWND parent) {
    EnumChildWindows(parent, DressButton, 0);
    EnumChildWindows(parent, ThemeControl, FALSE);
    if (!(GetWindowLongW(parent, GWL_STYLE) & WS_CHILD)) ThemeTitleBar(parent);
}
