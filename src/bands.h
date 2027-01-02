// The rows of the grid of videos, drawn in advance while it scrolls smoothly. Included once, by main.cpp. Only on
// PCs with more than two processors: the others draw as little as they can, see PaintList in smooth.h.
//
// In a large window a row has six videos or more, and drawing half a window of them at once takes several pictures
// of the monitor. So each row is a picture of its own, a band, and is drawn one video at a time: a few with each
// step of scrolling, and the rest when nothing moves. A step then only copies what is ready.
// Whatever changes in the list goes through DrawAgain, RedrawPicture or GridGrows, which tell the bands.

enum { TIMER_BANDS = 52, BANDS_MOST = 40 };
struct Band { int row; HBITMAP picture; DWORD ready; };        // ready: a bit for each column
static std::vector<Band> g_bands;
static struct { int w, h, columns, head; COLORREF page; } g_bandsFor;       // what they were drawn for
static bool g_drawingAhead;            // pictures that are not unpacked yet can wait
static SCROLLINFO g_barNext;           // what the scroll bar is to show after this step
static bool g_barDue;
static bool g_stepping;                // what WM_PAINT is asked for has come into view, and has not changed

static bool UseBands() { return g_smooth && !OneProcessor() && g_itemH > 0 && g_columns < 32; }

static void DropBands() {
    for (size_t i = 0; i < g_bands.size(); i++) DeleteObject(g_bands[i].picture);
    g_bands.clear();
}

// Where a band begins in the list. The frame around the selected video starts a little above it.
static int BandTop(int row) { return g_headH + GAP - S(4) + row * g_itemH; }

// Those with a number below 0 are what stands above the videos.
static int BandAt(int y) {
    y -= BandTop(0);
    return y >= 0 ? y / g_itemH : -((g_itemH - 1 - y) / g_itemH);
}

static int BandColumn(int c, int w) {  // its left edge, in the middle between two videos
    if (c <= 0) return 0;
    if (c >= g_columns) return w;
    int gap = (w - g_columns * g_thumbW) / (g_columns + 1);
    return gap + c * (g_thumbW + gap) - gap / 2;
}

static void CheckBands(int w) {
    COLORREF page = ColorOf(SHADE_PAGE);
    if (g_bandsFor.w == w && g_bandsFor.h == g_itemH && g_bandsFor.columns == g_columns && g_bandsFor.head == g_headH &&
        g_bandsFor.page == page) return;
    DropBands();
    g_bandsFor = { w, g_itemH, g_columns, g_headH, page };
}

// The place is used again that is farthest from this row, if there are enough.
static Band* BandFor(int row, size_t most) {
    size_t spare = 0;
    for (size_t i = 0; i < g_bands.size(); i++) {
        if (g_bands[i].row == row) return &g_bands[i];
        if (abs(g_bands[i].row - row) > abs(g_bands[spare].row - row)) spare = i;
    }
    if (g_bands.size() < most) {
        HDC dc = GetDC(g_list);
        Band b = { row, MemoryPicture(dc, g_bandsFor.w, g_itemH), 0 };
        ReleaseDC(g_list, dc);
        if (!b.picture) return NULL;
        g_bands.push_back(b);
        return &g_bands.back();
    }
    g_bands[spare].row = row;
    g_bands[spare].ready = 0;
    return &g_bands[spare];
}

// Draws one column of a band, or a part of it. The parts are given as seen in the window.
static void DrawBand(const Band& b, int column, const RECT* only = NULL) {
    int w = g_bandsFor.w, top = BandTop(b.row) - g_scroll;
    RECT r = { BandColumn(column, w), top, BandColumn(column + 1, w), top + g_itemH }, x = r;
    if (only && !IntersectRect(&x, &r, only)) return;
    HDC dc = CreateCompatibleDC(NULL), mem = CreateCompatibleDC(NULL);
    int state = SaveDC(dc);
    SelectObject(dc, b.picture);
    SetWindowOrgEx(dc, 0, top, NULL);
    IntersectClipRect(dc, x.left, x.top, x.right, x.bottom);
    FillRect(dc, &x, BrushOf(SHADE_PAGE));
    SetBkMode(dc, TRANSPARENT);
    // Without this, the videos above would be drawn too, for the frame that one of them could have.
    if (b.row >= 0 && x.top < top + 2 * S(4)) x.top = top + 2 * S(4);
    if (x.top < x.bottom) DrawGrid(dc, mem, x);
    RestoreDC(dc, state);
    DeleteDC(mem);
    DeleteDC(dc);
}

static size_t BandsMost(int height) {
    int seen = height / g_itemH + 2, most = seen * 5 / 2 + 2;
    return most > BANDS_MOST && seen + 2 < BANDS_MOST ? BANDS_MOST : most;
}

// Draws what is missing between two rows of pixels of the list.
static void FinishBands(int from, int to, int height) {
    LONGLONG start = Micros();
    for (int row = BandAt(from); row <= BandAt(to - 1); row++) {
        Band* b = BandFor(row, BandsMost(height));
        for (int c = 0; b && c < g_columns; c++) if (!(b->ready >> c & 1)) {
            DrawBand(*b, c);
            b->ready |= 1u << c;
            if (g_stepping) g_spent.parts++;
        }
    }
    g_spent.draw += (int)(Micros() - start);
}

// Something looks different now: a part of the window, also above or below what is visible, or all of the list.
static void BandsChanged(const RECT* r) {
    Sized as(CONTENT);
    for (size_t i = 0; i < g_bands.size(); i++) {
        int top = BandTop(g_bands[i].row) - g_scroll;
        if (!r) { g_bands[i].ready = 0; continue; }
        if (r->bottom <= top || r->top >= top + g_itemH) continue;
        for (int c = 0; c < g_columns; c++)
            if (r->left < BandColumn(c + 1, g_bandsFor.w) && r->right > BandColumn(c, g_bandsFor.w)) g_bands[i].ready &= ~(1u << c);
    }
}

// A picture has come. What is drawn already gets it, without drawing the texts again.
static void BandsPicture(const RECT& r) {
    Sized as(CONTENT);
    RECT rc;
    GetClientRect(g_list, &rc);
    CheckBands(rc.right);
    for (size_t i = 0; i < g_bands.size(); i++) {
        int top = BandTop(g_bands[i].row) - g_scroll;
        if (r.bottom <= top || r.top >= top + g_itemH) continue;
        for (int c = 0; c < g_columns; c++) if (g_bands[i].ready >> c & 1) DrawBand(g_bands[i], c, &r);
    }
    if (r.bottom <= 0 || r.top >= rc.bottom) return;
    g_stepping = true;
    InvalidateRect(g_list, &r, FALSE);
    UpdateWindow(g_list);
    g_stepping = false;
}

static void PaintBands() {
    PAINTSTRUCT ps;
    HDC dc = BeginPaint(g_list, &ps);
    RECT c = ps.rcPaint, rc;
    GetClientRect(g_list, &rc);
    if (c.right > c.left && c.bottom > c.top) {
        CheckBands(rc.right);
        if (!g_stepping && !g_cardLeaves && !g_glide.on) BandsChanged(&c);
        FinishBands(c.top + g_scroll, c.bottom + g_scroll, rc.bottom);
        LONGLONG start = Micros();
        HDC back = CreateCompatibleDC(dc);
        int state = SaveDC(back);
        for (int row = BandAt(c.top + g_scroll); row <= BandAt(c.bottom - 1 + g_scroll); row++) {
            Band* b = BandFor(row, BandsMost(rc.bottom));
            if (!b) continue;
            int top = BandTop(row) - g_scroll, from = top > c.top ? top : c.top, to = top + g_itemH < c.bottom ? top + g_itemH : c.bottom;
            SelectObject(back, b->picture);
            RECT part = { c.left, from, c.right, to };
            if (!CardPut(g_list, part, b->picture, c.left, from - top))
                BitBlt(dc, c.left, from, c.right - c.left, to - from, back, c.left, from - top, SRCCOPY);
        }
        RestoreDC(back, state);
        DeleteDC(back);
        g_spent.copy += (int)(Micros() - start);
    }
    EndPaint(g_list, &ps);
    if (!g_inStep && !ListsMove()) CardShow(NULL);
    if (!g_glide.on) SetTimer(g_list, TIMER_BANDS, 15, NULL);
}

// Before a step to y: finishes what will come into view.
static void BandsBefore(int y, const RECT& rc) {
    Sized as(CONTENT);
    int d = y - g_scroll;
    CheckBands(rc.right);
    g_stepping = true;
    if (d >= rc.bottom || -d >= rc.bottom) FinishBands(y, y + rc.bottom, rc.bottom);
    else if (d > 0) FinishBands(g_scroll + rc.bottom, y + rc.bottom, rc.bottom);
    else FinishBands(y, g_scroll, rc.bottom);
    g_stepping = false;
}

// Draws more of what is around the window, for so many microseconds, first of all where the list is going.
static void BandsAhead(int time) {
    Sized as(CONTENT);
    KillTimer(g_list, TIMER_BANDS);
    if (!UseBands() || !IsWindowVisible(g_list) || g_videos.empty()) { DropBands(); return; }
    LONGLONG start = Micros();
    RECT rc;
    GetClientRect(g_list, &rc);
    if (rc.right <= 0 || rc.bottom <= 0) return;
    CheckBands(rc.right);
    static bool up;
    if (g_glide.on && g_glide.to != g_scroll) up = g_glide.to < g_scroll;
    int first = BandAt(g_scroll), last = BandAt(g_scroll + rc.bottom - 1), least = BandAt(0), end = Rows() - 1, ahead = last - first + 1;
    g_drawingAhead = true;
    for (int k = 0; k < ahead + 2; k++) {
        bool turned = k >= ahead;      // two rows on the other side
        int n = turned ? k - ahead + 1 : k + 1, row = up != turned ? first - n : last + n;
        if (row < least || row > end) continue;
        Band* b = BandFor(row, BandsMost(rc.bottom));
        for (int c = 0; b && c < g_columns; c++) if (!(b->ready >> c & 1)) {
            if (Micros() - start >= time) { k = 1 << 20; SetTimer(g_list, TIMER_BANDS, 15, NULL); break; }
            DrawBand(*b, c);
            b->ready |= 1u << c;
        }
    }
    g_drawingAhead = false;
}

// After a step, when the monitor has what it needs, there is time for the rest until the next one: the scroll bar,
// which takes Windows longer than the step itself, or else the bands.
static void AfterStep() {
    Sized as(CONTENT);
    LONGLONG start = Micros();
    if (g_barDue) SetBar(&g_glide, g_list, g_barNext, true);
    g_barDue = false;
    int left = g_frameLong / 3 - (int)(Micros() - start);
    if (left <= 0) return;
    start = Micros();
    BandsAhead(left);
    g_spent.ahead += (int)(Micros() - start);
}
