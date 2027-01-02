// The task pane and the panel next to the video slide as one picture that the graphics card moves. Included once, by
// main.cpp, before animate.h. See card.h for the card.
//
// Moving the real window would have Windows draw it, its buttons and its list again with every step. Instead a window of
// the card's own is laid over the place at first, still showing what is there. Below it the real one goes to where it
// belongs and draws itself once, and that picture then slides in above the window. On the way out it is the same the other
// way around. Where there is no such card, the window itself moves as before.

static void PaintMain(HDC dc);         // see controls.h

static SIZE MainSize() {
    RECT rc;
    GetClientRect(g_main, &rc);
    SIZE s = { rc.right, rc.bottom };
    return s;
}

// What the main window shows there. The window of the card is not in it.
static HBITMAP CopyOfMain(const RECT& r) {
    HDC dc = GetDC(g_main), mem = CreateCompatibleDC(dc);
    HBITMAP b = MemoryPicture(dc, r.right - r.left, r.bottom - r.top);
    HGDIOBJ old = SelectObject(mem, b);
    GdiFlush();
    BitBlt(mem, 0, 0, r.right - r.left, r.bottom - r.top, dc, r.left, r.top, SRCCOPY);
    SelectObject(mem, old);
    DeleteDC(mem);
    ReleaseDC(g_main, dc);
    return b;
}

static HBITMAP BackOfMain(const RECT& r) {
    HDC dc = GetDC(g_main), mem = CreateCompatibleDC(dc);
    HBITMAP b = MemoryPicture(dc, r.right - r.left, r.bottom - r.top);
    ReleaseDC(g_main, dc);
    int state = SaveDC(mem);
    SelectObject(mem, b);
    SetWindowOrgEx(mem, r.left, r.top, NULL);
    PaintMain(mem);
    RestoreDC(mem, state);
    DeleteDC(mem);
    return b;
}

static bool ToCard(ID3D11Texture2D* to, HBITMAP from) {
    DIBSECTION d;
    bool ok = from && to && GetObjectW(from, sizeof d, &d) == sizeof d && d.dsBm.bmBits && d.dsBm.bmBitsPixel == 32;
    GdiFlush();
    if (ok) g_gpuDo->UpdateSubresource(to, 0, NULL, d.dsBm.bmBits, d.dsBm.bmWidthBytes, 0);
    if (from) DeleteObject(from);
    return ok;
}

// Without this, Windows would not draw what is below the window of the card.
static void UnderCard(HWND h, bool on) {
    LONG style = GetWindowLongW(h, GWL_STYLE);
    SetWindowLongW(h, GWL_STYLE, on ? style & ~WS_CLIPSIBLINGS : style | WS_CLIPSIBLINGS);
    SetWindowPos(h, NULL, 0, 0, 0, 0, SWP_FRAMECHANGED | SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE | SWP_NOREDRAW);
}

// For the lists, which draw everything again in another size anyway. Windows would first move what they show now, and
// then that is seen in the wrong place.
static void PlaceList(HWND h, int x, int y, int w, int high) {
    RECT r;
    GetWindowRect(h, &r);
    MapWindowPoints(NULL, GetParent(h), (POINT*)&r, 2);
    if (r.left == x && r.top == y && r.right - x == w && r.bottom - y == high) return;
    SetWindowPos(h, NULL, x, y, w, high, SWP_NOZORDER | SWP_NOACTIVATE | SWP_NOCOPYBITS | Still());
    if (g_movesLast != 2) InvalidateRect(h, NULL, FALSE);
}

// Not the player in the video's window: it is another program, and may take its time or be stuck.
static UINT ChildrenOf(HWND h) { return h == g_video ? RDW_NOCHILDREN : RDW_ALLCHILDREN; }

// Draws the main window again at once, and not one window after the other as messages come.
static void DrawAll() {
    RedrawWindow(g_main, NULL, NULL, RDW_INVALIDATE | RDW_ERASE | RDW_UPDATENOW | RDW_NOCHILDREN);
    for (HWND c = GetWindow(g_main, GW_CHILD); c; c = GetWindow(c, GW_HWNDNEXT))
        if (IsWindowVisible(c)) RedrawWindow(c, NULL, NULL, RDW_INVALIDATE | RDW_ERASE | RDW_FRAME | RDW_UPDATENOW | ChildrenOf(c));
}

// Lays everything out for when the slide is over. If something leaves, nothing of it is to be seen until the picture goes,
// see MoverEnd: with each window that moves, Windows would wipe out a part of what is still shown.
static void Layout();
static void MoverEnd(Mover* m, bool redraw = true);
static void LastLayout(Mover* m, bool leaves) {
    bool still = leaves && m->on;
    g_movesLast = still ? 2 : 1;
    Layout();
    g_movesLast = 0;
    if (still && !m->on) DrawAll();    // the card has failed meanwhile
    MoverEnd(m, leaves);
}

// Has everything in that part of the main window draw itself, also below the window of the card. The rest of those windows
// follows when that one is gone, so that all of it changes at once.
static void DrawBelow(const RECT& area, HWND card) {
    std::vector<HWND> all;
    RedrawWindow(g_main, NULL, NULL, RDW_VALIDATE | RDW_NOERASE | RDW_NOCHILDREN);      // later, see DrawAll
    for (HWND c = GetWindow(g_main, GW_CHILD); c; c = GetWindow(c, GW_HWNDNEXT)) {
        RECT r, both;
        GetWindowRect(c, &r);
        MapWindowPoints(NULL, g_main, (POINT*)&r, 2);
        if (c != card && IsWindowVisible(c) && (GetWindowLongW(c, GWL_STYLE) & WS_CLIPSIBLINGS) && IntersectRect(&both, &r, &area)) all.push_back(c);
    }
    for (size_t i = 0; i < all.size(); i++) UnderCard(all[i], true);
    for (size_t i = 0; i < all.size(); i++) {
        RECT r = area;
        MapWindowPoints(g_main, all[i], (POINT*)&r, 2);
        RedrawWindow(all[i], NULL, NULL, RDW_VALIDATE | ChildrenOf(all[i]));
        RedrawWindow(all[i], &r, NULL, RDW_INVALIDATE | RDW_ERASE | RDW_FRAME | RDW_UPDATENOW | ChildrenOf(all[i]));
    }
    for (size_t i = 0; i < all.size(); i++) UnderCard(all[i], false);
}

static void MoverEnd(Mover* m, bool redraw) {
    if (!m->on) return;
    m->on = false;
    m->v->on = m->v->due = m->v->shown = false;
    if (g_cardPace == m->v) g_cardPace = NULL;
    UnderCard(m->what, false);
    if (redraw) DrawBelow(m->area, m->v->h);
    WaitShown();
    SetWindowPos(m->v->h, NULL, 0, 0, 0, 0, SWP_HIDEWINDOW | SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE | SWP_NOREDRAW);
    if (redraw) DrawAll();
    if (!redraw) RedrawWindow(m->what, NULL, NULL, RDW_INVALIDATE | RDW_ALLCHILDREN);
    static DWORD said;
    if (said && GetTickCount() - said < 10000) return;
    said = GetTickCount();
    Log(Str(m == &g_movePane ? L"The pane" : L"The panel") + L" slid in " + Num(m->steps) + L" steps with the graphics card, at most " +
        Num(m->longest / 1000) + L" ms apart");
}

static void MoversEnd() { MoverEnd(&g_movePane); MoverEnd(&g_moveSide); }

// The window has another size, or something has stopped the slide.
static void CheckMovers() {
    if (g_movesLast) return;
    SIZE s = MainSize();
    if (g_movePane.on && (!g_paneSlide.on || s.cx != g_movePane.main.cx || s.cy != g_movePane.main.cy)) MoverEnd(&g_movePane);
    if (g_moveSide.on && (!g_panelSlide.on || s.cx != g_moveSide.main.cx || s.cy != g_moveSide.main.cy)) MoverEnd(&g_moveSide);
}

// Has the window draw itself in its place, below the one of the card, and keeps the picture. leaves: it does not draw
// itself any more, and what it shows is used.
static bool MoverPicture(Mover* m, bool leaves) {
    m->again = false;
    if (!leaves) {
        SetWindowPos(m->what, NULL, m->area.left, m->area.top, m->v->w, m->v->high, SWP_NOZORDER | SWP_NOACTIVATE);
        RedrawWindow(m->what, NULL, NULL, RDW_INVALIDATE | RDW_ERASE | RDW_FRAME | RDW_UPDATENOW | RDW_ALLCHILDREN);
    }
    if (ToCard(m->v->spare, CopyOfMain(m->area)) && ToCard(m->v->page, BackOfMain(m->area))) return true;
    MoverEnd(m);
    return false;
}

// Gets a slide ready whose first step is due. area: where the window belongs. True if the card does it from now on.
static bool MoverBegin(Mover* m, HWND what, const RECT& area, bool leaves) {
    int w = area.right - area.left, h = area.bottom - area.top;
    if (g_cardState != 2 || w < 8 || h < 8 || !IsWindowVisible(what) || IsIconic(g_main)) return false;
    HDC dc = GetDC(NULL);
    int bits = GetDeviceCaps(dc, BITSPIXEL);
    ReleaseDC(NULL, dc);
    // What is outside of the screen cannot be read.
    RECT at = area, screen = { GetSystemMetrics(SM_XVIRTUALSCREEN), GetSystemMetrics(SM_YVIRTUALSCREEN), 0, 0 }, both;
    screen.right = screen.left + GetSystemMetrics(SM_CXVIRTUALSCREEN);
    screen.bottom = screen.top + GetSystemMetrics(SM_CYVIRTUALSCREEN);
    MapWindowPoints(g_main, NULL, (POINT*)&at, 2);
    if (bits != 32 || !IntersectRect(&both, &at, &screen) || !EqualRect(&both, &at)) return false;
    CardView* v = &g_cards[CARD_LISTS + (m == &g_moveSide)];
    v->of = g_main;
    HRESULT hr = v->w == w && v->high == h ? S_OK : CardMake(v, w, h);
    if (FAILED(hr)) { CardFails(L"slide", hr); return false; }
    m->what = what;
    m->v = v;
    m->area = area;
    m->main = MainSize();
    m->steps = m->longest = 0;
    m->last = 0;
    if (!ToCard(v->now, CopyOfMain(area))) return false;
    SetWindowPos(v->h, HWND_TOP, area.left, area.top, 0, 0, SWP_NOSIZE | SWP_NOACTIVATE | SWP_NOREDRAW);
    m->on = v->on = v->due = true;
    v->shown = false;
    CardShow(NULL);
    if (!m->on) return false;          // the card has failed
    // It must be there before anything below it changes.
    WaitShown();
    UnderCard(what, true);
    if (!leaves) SetWindowPos(what, NULL, area.left, area.top, w, h, SWP_NOZORDER | SWP_NOACTIVATE);
    RECT free;
    HDC below = GetDC(what);
    bool draws = GetClipBox(below, &free) > NULLREGION;
    ReleaseDC(what, below);
    if (!draws) { Log(L"Nothing can be drawn below the window of the graphics card"); MoverEnd(m); return false; }
    return MoverPicture(m, leaves);
}

// A step. at: how much of the width w of the window is there, from its left edge if it comes from the right, or from its
// right edge.
static void MoverStep(Mover* m, int at, bool fromRight) {
    CardView* v = m->v;
    LONGLONG now = Micros();
    if (m->last && now - m->last > m->longest) m->longest = (int)(now - m->last);
    m->last = now;
    m->steps++;
    if (m->again && !MoverPicture(m, false)) return;
    g_gpuDo->CopyResource(v->now, v->page);
    at = at < 0 ? 0 : at > v->w ? v->w : at;
    D3D11_BOX box = { (UINT)(fromRight ? 0 : v->w - at), 0, 0, (UINT)(fromRight ? at : v->w), (UINT)v->high, 1 };
    if (at) g_gpuDo->CopySubresourceRegion(v->now, 0, fromRight ? v->w - at : 0, 0, 0, v->spare, 0, &box);
    v->due = true;
}
