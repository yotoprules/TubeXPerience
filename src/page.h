// The video page, as YouTube's website had it in the early 2010s: whose video it is above the video, and below it the
// description and the comments, which scroll by themselves while the video stays in its place. Included once, by side.h.
//
// The other way to watch is the large video, where all of that is in the panel at the side. Both use the same
// comments and the same description, so what belongs to those is in side.h and info.h. PageOn() says which one it is.

static int g_pageAll, g_pageWheel;
static bool g_smallVideo;              // more room for the texts
static RECT g_pageMore, g_pageCopy, g_pageSave, g_pageSize, g_pageSort, g_pageWrite, g_pageSign;
static int g_pageInfoY, g_pageInfoH;   // the part of the description that is shown


static int PageHead() { return High(16) + S(8); }
static int PageWidth() { RECT rc; GetClientRect(g_pageList, &rc); return rc.right - S(10); }
static int PageRoom() { return S(44); }

// A link at the right end of a title. Returns where the next one may end. With a large zoom not all of them have room;
// the task pane has the same.
static int PageLink(HDC dc, RECT* r, const wchar_t* text, int right, int y) {
    SIZE s;
    GetTextExtentPoint32W(dc, text, lstrlenW(text), &s);
    SetRect(r, right - s.cx, y, right, y + PageHead());
    if (r->left < S(95)) SetRectEmpty(r); else right = r->left - S(16);
    return right;
}

static const wchar_t* CopyWord() { return WindowText(g_infoTools[1]) == L"Copied" ? L"Copied" : L"Copy link"; }

static void MeasurePage() {
    Sized as(CONTENT);
    int w = PageWidth();
    RECT* all[] = { &g_pageMore, &g_pageCopy, &g_pageSave, &g_pageSize, &g_pageSort, &g_pageWrite, &g_pageSign };
    for (int i = 0; i < 7; i++) SetRectEmpty(all[i]);
    if (w < S(100)) { g_pageAll = 0; return; }
    HDC dc = GetDC(g_pageList);
    int state = SaveDC(dc), y = PageHead();
    SelectObject(dc, g_font);
    int right = PageLink(dc, &g_pageSize, g_smallVideo ? L"Larger video" : L"Smaller video", w - S(10), 0);
    right = PageLink(dc, &g_pageSave, L"Add to playlist", right, 0);
    PageLink(dc, &g_pageCopy, CopyWord(), right, 0);
    int full = MeasureInfo(w), most = S(6) + g_infoLineH + S(6) + 3 * (g_textHigh + 1);
    g_pageInfoY = y;
    bool cut = full > most + 2 * g_textHigh;
    g_pageInfoH = !g_watchHere ? S(6) + g_textHigh : cut && !g_pageWhole ? most : full;
    y += g_pageInfoH + S(3);
    if (cut) { SetRect(&g_pageMore, S(12), y, S(12) + T(80), y + g_textHigh + S(3)); y += g_textHigh + S(3); }
    y += S(5) + S(10);
    right = w - S(10);
    if (!g_watch.newest.empty()) right = PageLink(dc, &g_pageSort, g_newest ? L"Top first" : L"Newest first", right, y);
    if (!g_writeOpen && g_commentsHere) PageLink(dc, AccountSignedIn() ? &g_pageWrite : &g_pageSign, AccountSignedIn() ? L"Write a comment" : L"Sign in to write", right, y);
    g_pageComments = y + PageHead();
    RestoreDC(dc, state);
    ReleaseDC(g_pageList, dc);
    g_pageAll = g_pageComments + MeasureComments(g_pageList, w);
}

// right: where the links begin.
static void DrawPageTitle(HDC dc, const Str& s, int y, int w, int right) {
    RECT r = { 0, y, w, y + PageHead() };
    int keep = SaveDC(dc);
    HRGN shape = CreateRoundRectRgn(0, 0, w + 1, PageHead() + S(8), S(6), S(6));
    POINT at;
    GetWindowOrgEx(dc, &at);
    OffsetRgn(shape, -at.x, y - at.y);             // a region does not follow the origin
    ExtSelectClipRgn(dc, shape, RGN_AND);
    IntersectClipRect(dc, r.left, r.top, r.right, r.bottom);
    TitleGrade(dc, r);
    RestoreDC(dc, keep);
    DeleteObject(shape);
    SelectObject(dc, g_bold);
    SetTextColor(dc, Look().headText);
    Text(dc, s, S(10), y + (PageHead() - TextHeight(dc)) / 2, right - S(18), PageHead(), DT_SINGLELINE);
}

static int LinksFrom(const RECT* a, const RECT* b, const RECT* c, int w) {
    const RECT* all[] = { a, b, c };
    for (int i = 0; i < 3; i++) if (!IsRectEmpty(all[i]) && all[i]->left < w) w = all[i]->left;
    return w;
}

static void DrawPageLink(HDC dc, RECT r, const wchar_t* text, int up) {
    if (IsRectEmpty(&r)) return;
    OffsetRect(&r, 0, -up);
    SelectObject(dc, g_font);
    SetTextColor(dc, Look().headText);
    DrawTextW(dc, text, -1, &r, DT_SINGLELINE | DT_VCENTER | DT_NOPREFIX);
}

static void DrawPage(HDC dc, HDC mem, const RECT& c) {
    int w = PageWidth(), up = g_pageScroll;
    if (w < S(100)) return;
    RECT about = { 0, PageHead() - up, w, g_pageComments - PageHead() - S(10) - up };
    if (c.top < about.bottom) {
        PlainFrame(dc, about, Look().boxEdge);
        DrawPageTitle(dc, L"Description", -up, w, LinksFrom(&g_pageSize, &g_pageSave, &g_pageCopy, w));
        DrawPageLink(dc, g_pageSize, g_smallVideo ? L"Larger video" : L"Smaller video", up);
        DrawPageLink(dc, g_pageSave, L"Add to playlist", up);
        DrawPageLink(dc, g_pageCopy, CopyWord(), up);
        int keep = SaveDC(dc);
        IntersectClipRect(dc, 1, g_pageInfoY - up, w - 1, g_pageInfoY + g_pageInfoH - up);
        if (g_watchHere) DrawInfo(dc, mem, w, c, g_pageInfoY - up);
        SelectObject(dc, g_font);
        SetTextColor(dc, ColorOf(SHADE_GREY));
        if (!g_watchHere) Text(dc, g_sideError.empty() ? L"Loading..." : L"Nothing came from YouTube.", INFO_LEFT, g_pageInfoY + S(6) - up, w - S(24), g_textHigh, DT_SINGLELINE);
        RestoreDC(dc, keep);
        if (!IsRectEmpty(&g_pageMore)) {
            RECT r = g_pageMore;
            OffsetRect(&r, 0, -up);
            SelectObject(dc, g_font);
            SetTextColor(dc, ColorOf(SHADE_LINK));
            DrawTextW(dc, g_pageWhole ? L"Show less" : L"Show more", -1, &r, DT_SINGLELINE | DT_NOPREFIX);
        }
    }
    int y = g_pageComments - up;
    if (c.bottom > y - PageHead()) {
        RECT box = { 0, y, w, g_pageAll + PageRoom() - S(6) - up };
        PlainFrame(dc, box, Look().boxEdge);
        if (c.top < y) {
            DrawPageTitle(dc, L"Comments" + (g_watch.count.empty() ? Str() : L" (" + FromUtf8(g_watch.count) + L")"), y - PageHead(), w,
                          LinksFrom(&g_pageSort, &g_pageWrite, &g_pageSign, w));
            DrawPageLink(dc, g_pageSort, g_newest ? L"Top first" : L"Newest first", up);
            DrawPageLink(dc, g_pageWrite, L"Write a comment", up);
            DrawPageLink(dc, g_pageSign, L"Sign in to write", up);
        }
        for (size_t i = 0; i < g_comments.size(); i++) {
            Comment& k = g_comments[i];
            int at = y + k.y;
            if (at < c.bottom && at + k.h > c.top) DrawComment(dc, mem, k, at, w);
        }
        SelectObject(dc, g_font);
        SetTextColor(dc, ColorOf(SHADE_GREY));
        Text(dc, CommentsNote(), S(12), g_pageAll - up + S(6), w - S(24), PageRoom() - S(12), DT_WORDBREAK);
    }
}

// Fetches what is on screen or just below.
static void WantPagePictures() {
    Sized as(CONTENT);
    if (!PageOn()) return;
    RECT rc;
    GetClientRect(g_pageList, &rc);
    if (g_smooth) SetTimer(g_pageList, TIMER_AHEAD, 30, NULL);
    for (size_t i = 0; g_watchHere && i < g_infoOwners.size() && i < 1; i++) WantSidePicture(&g_infoOwners[i].photo);
    if (g_watchHere && g_watch.description.empty() && !g_aboutAsked && g_sideError.empty()) {
        g_aboutAsked = true;
        QueueSide(NewSide(FETCH_DESCRIPTION, DescriptionAsk(ToUtf8(g_sideVideo))));
    }
    WantComments(g_pageScroll - g_pageComments, rc.bottom, g_pageAll - g_pageComments);
}

static int PageLast() {
    Sized as(CONTENT);
    RECT rc;
    GetClientRect(g_pageList, &rc);
    return g_pageAll + PageRoom() - rc.bottom;
}

static void ScrollPage(int y) {
    Sized as(CONTENT);
    RECT rc;
    GetClientRect(g_pageList, &rc);
    if (y > PageLast()) y = PageLast();
    if (y < 0) y = 0;
    SCROLLINFO si;
    ZeroMemory(&si, sizeof si);
    si.cbSize = sizeof si;
    si.fMask = SIF_RANGE | SIF_PAGE | SIF_POS | SIF_DISABLENOSCROLL;
    si.nMax = g_pageAll + PageRoom() - 1;
    si.nPage = rc.bottom;
    si.nPos = y;
    SetBar(&g_pageGlide, g_pageList, si);
    int d = g_pageScroll - y;
    if (d) UpdateWindow(g_pageList);      // what is still to be drawn would not move along
    DrawAhead(g_pageList, &g_pageGlide, y, BrushOf(SHADE_PAGE), DrawPage);
    g_pageScroll = y;
    if (d) MoveRows(g_pageList, d, g_pageGlide.on);
    if (!g_pageGlide.on || y / S(60) != (y + d) / S(60)) WantSide();
    if (d) UpdateWindow(g_pageList);
}

static void PageBy(int d) { GlideTo(&g_pageGlide, GlideEnd(g_pageGlide) + d, PageLast()); }

// Something on the page is new, or its width.
static void PageChanged() {
    Sized as(CONTENT);
    if (!g_pageList || !PageOn()) return;
    ShowInfoButtons();
    if (g_writeOpen) ShowWriting();
    MeasurePage();
    ScrollPage(g_pageScroll);
    DrawAgain(&g_pageGlide, g_pageList, NULL);
    InvalidateRect(g_watchHead, NULL, FALSE);
}

static void OpenWriting(bool on) {
    Sized as(CONTENT);
    if (g_writeOpen == on) return;
    int top = g_pageWrite.top;
    g_writeOpen = on;
    if (on) g_writeNote.clear();
    Layout();
    if (on) {              // what it is about has to stay in view
        RECT rc;
        POINT at;
        GetClientRect(g_pageList, &rc);
        GetCursorPos(&at);
        ScreenToClient(g_pageList, &at);
        int low = rc.bottom - S(16);
        g_pageGlide.on = false;
        if (g_replyTo.empty()) g_pageScroll = top - S(6);
        else if (at.y > low && at.y < low + S(300)) g_pageScroll += at.y - low;
        if (g_pageScroll < 0) g_pageScroll = 0;
    }
    PageChanged();
    SetFocus(on && IsWindowEnabled(g_write) ? g_write : g_video);
}

static bool PageAt(int x, int y, bool press) {
    Sized as(CONTENT);
    POINT p = { x, y + g_pageScroll };
    const RECT* all[] = { &g_pageMore, &g_pageCopy, &g_pageSave, &g_pageSize, &g_pageSort, &g_pageWrite, &g_pageSign };
    int hit = -1;
    for (int i = 0; i < 7; i++) if (PtInRect(all[i], p)) hit = i;
    if (hit >= 0 && !press) return true;
    switch (hit) {
    case 0: g_pageWhole = !g_pageWhole; if (!g_pageWhole) g_pageScroll = 0; PageChanged(); return true;
    case 1: CopyInfoLink(); PageChanged(); return true;
    case 2: SaveInfoVideo(); return true;
    case 3:
        g_smallVideo = !g_smallVideo;
        WritePrivateProfileStringW(L"Window", L"SmallVideo", g_smallVideo ? L"1" : L"0", g_ini.c_str());
        Layout();
        PageChanged();
        SetTimer(g_main, TIMER_REDRAW, 700, NULL);
        return true;
    case 4: PressSort(); return true;
    case 5: OpenWriting(true); return true;
    case 6: SendMessageW(g_main, WM_COMMAND, IDC_SIGNIN, 0); return true;
    }
    if (p.x < 0 || p.x >= PageWidth()) return false;
    if (p.y >= g_pageInfoY && p.y < g_pageInfoY + g_pageInfoH) return InfoAt(p.x, p.y - g_pageInfoY, press);
    if (p.y >= g_pageAll) {
        if (g_sideError.empty()) return false;
        if (press) { g_sideError.clear(); FillSide(); PageChanged(); }
        return true;
    }
    return p.y >= g_pageComments && CommentsAt(g_pageList, p.x, p.y - g_pageComments, PageWidth(), press);
}

static LRESULT CALLBACK PageProc(HWND h, UINT m, WPARAM wp, LPARAM lp) {
    Sized as(CONTENT);
    if (!g_pageList) return DefWindowProcW(h, m, wp, lp);
    RECT rc;
    GetClientRect(h, &rc);
    switch (m) {
    case WM_PAINT: PaintList(h, &g_pageGlide, BrushOf(SHADE_PAGE), DrawPage); return 0;
    case WM_ERASEBKGND: return 1;
    case WM_SIZE: CardLeave(h, false); PageChanged(); return 0;
    case WM_TIMER: if (wp == TIMER_AHEAD) { CardPrepare(h); PageAhead(); } return 0;
    case WM_VSCROLL:
        switch (LOWORD(wp)) {
        case SB_LINEUP: PageBy(-S(40)); break;
        case SB_LINEDOWN: PageBy(S(40)); break;
        case SB_PAGEUP: PageBy(S(40) - rc.bottom); break;
        case SB_PAGEDOWN: PageBy(rc.bottom - S(40)); break;
        case SB_THUMBTRACK: case SB_THUMBPOSITION: ScrollPage(BarTrack(h)); break;
        }
        return 0;
    case WM_MOUSEWHEEL: PageBy(WheelWay(&g_pageWheel, wp, S(90))); return 0;
    case WM_SETCURSOR:
        if (LOWORD(lp) != HTCLIENT) break;
        {
            POINT p;
            GetCursorPos(&p);
            ScreenToClient(h, &p);
            if (GetFocus() == g_video || GetFocus() == g_sideList) SetFocus(h);        // see SideListProc
            SetCursor(LoadCursorW(NULL, (LPCWSTR)(PageAt(p.x, p.y, false) ? IDC_HAND : IDC_ARROW)));
        }
        return TRUE;
    case WM_LBUTTONDOWN:
        SetFocus(g_video);
        PageAt(GET_X_LPARAM(lp), GET_Y_LPARAM(lp), true);
        return 0;
    }
    return DefWindowProcW(h, m, wp, lp);
}

// ---------------------------------------------------------------- above the video

static RECT g_headName;                // the channel, which is a link

static void PaintWatchHead() {
    PAINTSTRUCT ps;
    HDC to = BeginPaint(g_watchHead, &ps), dc = CreateCompatibleDC(to), mem = CreateCompatibleDC(to);
    RECT rc;
    GetClientRect(g_watchHead, &rc);
    HBITMAP bmp = CreateCompatibleBitmap(to, rc.right, rc.bottom);
    int state = SaveDC(dc), x = INFO_PHOTO + S(8), w = rc.right - x;
    SelectObject(dc, bmp);
    FillRect(dc, &rc, BrushOf(SHADE_PAGE));
    SetBkMode(dc, TRANSPARENT);
    Picture none = NewPicture("");
    bool owner = g_watchHere && !g_infoOwners.empty();
    if (owner) FitUnpacked(&g_infoOwners[0].photo, INFO_PHOTO);
    DrawPicture(dc, mem, owner ? &g_infoOwners[0].photo : &none, 0, (rc.bottom - INFO_PHOTO) / 2, INFO_PHOTO, INFO_PHOTO, INFO_PHOTO / 2);
    SelectObject(dc, g_large);
    int high = TextHeight(dc), line = g_textHigh + 1, y = (rc.bottom - high - line) / 2;
    SetTextColor(dc, ColorOf(SHADE_TEXT));
    Text(dc, g_infoTitle.empty() ? g_playTitle : g_infoTitle, x, y, w, high, DT_SINGLELINE);
    y += high;
    SelectObject(dc, g_font);
    Str name = owner ? g_infoOwners[0].name : g_playChannel.empty() ? g_now.channel : g_playChannel, rest;
    for (size_t i = 1; owner && i < g_infoOwners.size(); i++) name += L", " + g_infoOwners[i].name;
    SIZE size = { 0, 0 };
    if (HasEmoji(name)) size.cx = PieceWidth(dc, name); else GetTextExtentPoint32W(dc, name.c_str(), (int)name.size(), &size);
    if (size.cx > w) size.cx = w;
    SetRect(&g_headName, x, y, x + size.cx, y + line);
    SetTextColor(dc, ColorOf(SHADE_LINK));
    Text(dc, name, x, y, size.cx + 1, line, DT_SINGLELINE);
    if (owner && g_infoOwners.size() == 1) rest = g_infoOwners[0].subs;
    Str views = !g_views.empty() ? g_views : g_now.views;
    if (!views.empty()) rest += (rest.empty() ? L"" : L"  \x2022  ") + views;
    if (!g_now.age.empty()) rest += (rest.empty() ? L"" : L"  \x2022  ") + g_now.age;
    SetTextColor(dc, ColorOf(SHADE_GREY));
    if (!name.empty() && !rest.empty()) rest = L"  \x2022  " + rest;
    if (w - size.cx > S(20)) Text(dc, rest, x + size.cx, y, w - size.cx, line, DT_SINGLELINE);
    BitBlt(to, 0, 0, rc.right, rc.bottom, dc, 0, 0, SRCCOPY);
    RestoreDC(dc, state);
    DeleteObject(bmp);
    DeleteDC(mem);
    DeleteDC(dc);
    EndPaint(g_watchHead, &ps);
}

static LRESULT CALLBACK WatchHeadProc(HWND h, UINT m, WPARAM wp, LPARAM lp) {
    Sized as(WINDOW);
    if (!g_watchHead) return DefWindowProcW(h, m, wp, lp);
    if (m == WM_PAINT) { PaintWatchHead(); return 0; }
    if (m == WM_ERASEBKGND) return 1;
    if (m == WM_SETCURSOR || m == WM_LBUTTONDOWN) {
        POINT p;
        GetCursorPos(&p);
        ScreenToClient(h, &p);
        bool link = PtInRect(&g_headName, p) || (p.x < INFO_PHOTO && g_watchHere);
        if (m == WM_SETCURSOR) { SetCursor(LoadCursorW(NULL, (LPCWSTR)(link ? IDC_HAND : IDC_ARROW))); return TRUE; }
        SetFocus(g_video);
        if (link && !g_infoOwners.empty() && !g_infoOwners[0].id.empty()) {
            InfoOwner o = g_infoOwners[0];
            OpenChannelById(FromUtf8(o.id), o.name);
        } else if (link && !g_now.channelId.empty()) OpenChannelById(FromUtf8(g_now.channelId), Str(g_now.channel));
        else if (link) OpenChannelByVideo(g_playId, g_now.channel);
        return 0;
    }
    return DefWindowProcW(h, m, wp, lp);
}

static void CreatePage() {
    WNDCLASSW wc;
    ZeroMemory(&wc, sizeof wc);
    wc.hInstance = g_inst;
    wc.lpfnWndProc = PageProc;
    wc.lpszClassName = L"TxpPageList";
    RegisterClassW(&wc);
    wc.lpfnWndProc = WatchHeadProc;
    wc.lpszClassName = L"TxpWatchHead";
    RegisterClassW(&wc);
    g_bigVideo = Ini(L"Window", L"LargeVideo", L"0") != L"0";
    g_smallVideo = Ini(L"Window", L"SmallVideo", L"0") != L"0";
    g_pageNext = Ini(L"Window", L"UpNext", L"1") != L"0";
    g_watchHead = Child(L"TxpWatchHead", L"", 0, 0);
    g_headSubscribe = Child(L"BUTTON", L"Subscribe", WS_TABSTOP, IDC_INFO_SUBSCRIBE);
    g_pageList = Child(L"TxpPageList", L"", WS_VSCROLL, 0);
}

// Puts the box for a comment in the panel or below the page.
static void HoldWriting(HWND parent) {
    HWND c[] = { g_writeText, g_write, g_noReply, g_send };
    if (GetParent(c[0]) == parent) return;
    for (int i = 0; i < 4; i++) SetParent(c[i], parent);
}
