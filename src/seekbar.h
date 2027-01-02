// The line under the video: green for what has been watched, pale for what is on this PC already, with a gap where a
// new chapter begins. Included once, by main.cpp.
//
// It is still Windows' own slider, which knows where its thumb is and moves it. Only the drawing is done here, for
// light and dark. That happens once a second at most, unless the mouse moves the thumb.

struct Chapter { double from; Str name; };

static std::vector<Chapter> g_chapters;        // of the video that is playing, in order. Empty if it has none
static double g_bufferFrom, g_bufferTo;        // the part of the video that has arrived, in seconds. The same if not known
static HWND g_seekTip;                         // the time and the chapter under the mouse
static bool g_seekHot;                         // the mouse is on the thumb

// ---------------------------------------------------------------- chapters

// yt-dlp's list of them, which it prints once for each video. The titles are the author's.
static void ReadChapters(const std::string& json) {
    g_chapters.clear();
    for (const char* p = JsonFirst(json.c_str()); p; p = JsonNext(p)) {
        const char* from = JsonGet(p, "start_time");
        Chapter c;
        c.from = from ? strtod(from, NULL) : -1;
        c.name = NoEmoji(Rich(FromUtf8(JsonString(JsonGet(p, "title")))));
        if (c.name.compare(0, 18, L"<Untitled Chapter ") == 0) c.name.clear();         // yt-dlp made it up
        if (c.from >= 0 && (g_chapters.empty() || c.from > g_chapters.back().from)) g_chapters.push_back(c);
    }
    if (g_chapters.size() < 2) g_chapters.clear();
    if (!g_chapters.empty()) Log(Num((int)g_chapters.size()) + L" chapters");
    InvalidateRect(g_seek, NULL, FALSE);
}

static Str ChapterAt(double at) {
    Str name;
    for (size_t i = 0; i < g_chapters.size() && g_chapters[i].from <= at; i++) name = g_chapters[i].name;
    return name;
}

// ---------------------------------------------------------------- drawing

struct SeekPlace { RECT line, thumb; int start, span; };       // start, span: where the middle of the thumb can be

static LRESULT Slider(HWND h, UINT m, WPARAM wp = 0, LPARAM lp = 0) { return CallWindowProcW(g_seekProc, h, m, wp, lp); }

static SeekPlace FindSeek(HWND h) {
    SeekPlace p;
    RECT c;
    Slider(h, TBM_GETCHANNELRECT, 0, (LPARAM)&c);
    Slider(h, TBM_GETTHUMBRECT, 0, (LPARAM)&p.thumb);
    int wide = p.thumb.right - p.thumb.left, y = (p.thumb.top + p.thumb.bottom) / 2, high = S(5);
    SetRect(&p.line, c.left, y - high / 2, c.right, y - high / 2 + high);
    p.start = c.left + wide / 2;
    p.span = c.right - c.left - wide;
    return p;
}

static int SeekX(const SeekPlace& p, double at) {
    if (g_length <= 0 || at <= 0 || p.span <= 0) return p.start;
    return p.start + (int)((at < g_length ? at : g_length) * p.span / g_length + 0.5);
}

// Up to where the line is grey, or 0 if it is not.
static int BufferX(const SeekPlace& p) {
    // The player begins a little before the place that it was sent to.
    if (g_live || g_length <= 0 || g_bufferTo <= g_bufferFrom || g_pos < g_bufferFrom - 2 || g_pos > g_bufferTo) return 0;
    return g_bufferTo >= g_length - 1 ? p.line.right : SeekX(p, g_bufferTo);
}

// The part of the line from one chapter to the next.
static void DrawSeekPart(HDC dc, RECT r, int red, int grey) {
    Plain(dc, r, Look().groove);
    RECT part = r;
    part.right = grey < r.right ? grey : r.right;
    if (part.right > part.left) Plain(dc, part, g_dark ? ColorOf(SHADE_BUFFERED) : Look().bar[0]);
    part.right = red < r.right ? red : r.right;
    if (part.right > part.left) Grade(dc, part, Look().lit[0], Look().lit[1]);
}

// Like a drop of silver, pointed at its lower end.
static void DrawThumb(HWND h, HDC dc, const RECT& t) {
    using namespace Gdiplus;
    using namespace Gdiplus::DllExports;
    bool off = !IsWindowEnabled(h), hot = h == g_seek && g_seekHot;
    GpGraphics* g = NULL;
    if (GdipCreateFromHDC(dc, &g) != Ok) return;
    GdipSetSmoothingMode(g, SmoothingModeAntiAlias);
    GdipSetPixelOffsetMode(g, PixelOffsetModeHalf);
    REAL u = S(100) / 100.0f, x = (t.left + t.right) / 2 + .5f, y = (t.top + t.bottom) / 2 + .5f, r = 4.5f * u;
    GpPath* path = NULL;
    GdipCreatePath(FillModeAlternate, &path);
    GdipAddPathArc(path, x - r, y - 8 * u, 2 * r, 6 * u, 180, 180);
    GdipAddPathLine(path, x + r, y - 5 * u, x + r, y + 3 * u);
    GdipAddPathLine(path, x + r, y + 3 * u, x, y + 9 * u);
    GdipAddPathLine(path, x, y + 9 * u, x - r, y + 3 * u);
    GdipClosePathFigure(path);
    GpLineGradient* grade = NULL;
    RectF all(x - r - 1, y - 9 * u, 2 * r + 2, 19 * u);
    Color from(255, 255, 255), to(hot ? 250 : 168, hot ? 200 : 176, hot ? 110 : 196);
    GdipCreateLineBrushFromRect(&all, from.GetValue(), to.GetValue(), LinearGradientModeHorizontal, WrapModeTileFlipXY, &grade);
    GpPen* pen = NULL;
    GdipCreatePen1(Color(off ? 90 : 255, 56, 64, 92).GetValue(), u, UnitPixel, &pen);
    if (!off) GdipFillPath(g, grade, path);
    GdipDrawPath(g, pen, path);
    GdipDeletePen(pen);
    GdipDeleteBrush(grade);
    GdipDeletePath(path);
    GdipDeleteGraphics(g);
}

static void PaintSeek(HWND h) {
    PAINTSTRUCT ps;
    HDC to = BeginPaint(h, &ps), dc = CreateCompatibleDC(to);
    RECT rc;
    GetClientRect(h, &rc);
    HBITMAP bmp = CreateCompatibleBitmap(to, rc.right, rc.bottom);
    int state = SaveDC(dc);
    SelectObject(dc, bmp);
    PaintBehind(dc, h, rc.right, rc.bottom);
    SeekPlace p = FindSeek(h);
    int red = g_live ? 0 : (p.thumb.left + p.thumb.right) / 2, grey = BufferX(p), gap = S(2);
    RECT part = p.line;
    for (size_t i = 1; i < g_chapters.size() && !g_live && g_length > 0; i++) {
        int x = SeekX(p, g_chapters[i].from) - gap / 2;
        // On a narrow line, short chapters would leave nothing but gaps.
        if (x - part.left < S(6) || p.line.right - x - gap < S(6)) continue;
        part.right = x;
        DrawSeekPart(dc, part, red, grey);
        part.left = x + gap;
    }
    part.right = p.line.right;
    DrawSeekPart(dc, part, red, grey);
    DrawThumb(h, dc, p.thumb);
    BitBlt(to, 0, 0, rc.right, rc.bottom, dc, 0, 0, SRCCOPY);
    RestoreDC(dc, state);
    DeleteObject(bmp);
    DeleteDC(dc);
    EndPaint(h, &ps);
}

// ---------------------------------------------------------------- what has arrived

static void SetBuffer(double from, double to) {
    SeekPlace p = FindSeek(g_seek);
    int was = BufferX(p);
    g_bufferFrom = from;
    g_bufferTo = to;
    if (BufferX(p) != was) InvalidateRect(g_seek, NULL, FALSE);
}

// mpv's answer. It has everything from where it is until there.
static bool BufferAnswered(const std::string& line) {
    static const char START[] = "ANS_buffer=";
    if (line.compare(0, sizeof START - 1, START)) return false;
    double to = strtod(line.c_str() + sizeof START - 1, NULL);
    SetBuffer(to > g_pos ? g_pos : to, to);
    return true;
}

static void HideSeekTip() {
    if (g_seekTip) DestroyWindow(g_seekTip);
    g_seekTip = NULL;
}

// Every second, also while the video is paused, because it goes on arriving then.
static void SeekBarTick() {
    if (!g_playerView) return;
    POINT p;
    GetCursorPos(&p);
    if (g_seekTip && !g_dragging && WindowFromPoint(p) != g_seek) HideSeekTip();
    if (!g_started || g_live || g_length <= 0) return;
    double from, to;
    if (g_mpv) PlayerCmd(L"buffer");
    else if (RelayArrived(g_length, &from, &to)) SetBuffer(from, to);
    else SetBuffer(0, 0);
}

// Another video, or another player for the same one.
static void SeekBarNewPlayer() { SetBuffer(0, 0); }
static void SeekBarNewVideo() {
    g_chapters.clear();
    HideSeekTip();
    SetBuffer(0, 0);
    InvalidateRect(g_seek, NULL, FALSE);
}

// ---------------------------------------------------------------- the mouse

// A small window of our own. A tooltip of Windows is suspected of crashing the first test build of 0.20 on XP.
static LRESULT CALLBACK SeekTipProc(HWND h, UINT m, WPARAM wp, LPARAM lp) {
    Sized as(WINDOW);
    if (m == WM_NCHITTEST) return HTTRANSPARENT;
    if (m == WM_MOUSEACTIVATE) return MA_NOACTIVATE;
    if (m == WM_ERASEBKGND) return 1;
    if (m == WM_SETTEXT) InvalidateRect(h, NULL, FALSE);
    if (m != WM_PAINT) return DefWindowProcW(h, m, wp, lp);
    PAINTSTRUCT ps;
    RECT rc;
    HDC dc = BeginPaint(h, &ps);
    GetClientRect(h, &rc);
    FillRect(dc, &rc, g_dark ? BrushOf(SHADE_FIELD) : GetSysColorBrush(COLOR_INFOBK));
    FrameRect(dc, &rc, BrushOf(SHADE_LINE));
    HGDIOBJ old = SelectObject(dc, g_font);
    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, g_dark ? ColorOf(SHADE_TEXT) : GetSysColor(COLOR_INFOTEXT));
    Str s = WindowText(h);
    DrawTextW(dc, s.c_str(), (int)s.size(), &rc, DT_SINGLELINE | DT_CENTER | DT_VCENTER | DT_NOPREFIX);
    SelectObject(dc, old);
    EndPaint(h, &ps);
    return 0;
}

// Shows what is under the mouse, above the line. While the thumb is being dragged, where that is.
static void ShowSeekTip(HWND h, int x) {
    SeekPlace p = FindSeek(h);
    if (g_length <= 0 || p.span <= 0) return;
    int off = x - p.start, at = g_dragging ? (int)Slider(h, TBM_GETPOS) : MulDiv(off < 0 ? 0 : off > p.span ? p.span : off, g_length, p.span);
    Str name = ChapterAt(at), text = Clock(at);
    if (name.size() > 80) name = name.substr(0, 78) + L"...";
    if (!name.empty()) text += L"  " + name;
    if (!g_seekTip) g_seekTip = CreateWindowExW(WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE, L"TxpSeekTip", L"", WS_POPUP, 0, 0, 1, 1, g_main, NULL, g_inst, NULL);
    if (!g_seekTip) return;
    if (WindowText(g_seekTip) != text) SetWindowTextW(g_seekTip, text.c_str());
    HDC dc = GetDC(g_seekTip);
    HGDIOBJ old = SelectObject(dc, g_font);
    SIZE size;
    GetTextExtentPoint32W(dc, text.c_str(), (int)text.size(), &size);
    SelectObject(dc, old);
    ReleaseDC(g_seekTip, dc);
    RECT w;
    GetWindowRect(h, &w);
    MONITORINFO mi;
    mi.cbSize = sizeof mi;
    GetMonitorInfoW(MonitorFromWindow(h, MONITOR_DEFAULTTONEAREST), &mi);
    int wide = size.cx + S(10), high = size.cy + S(6), left = w.left + (g_dragging ? (p.thumb.left + p.thumb.right) / 2 : x) - wide / 2;
    if (left > mi.rcMonitor.right - wide) left = mi.rcMonitor.right - wide;
    if (left < mi.rcMonitor.left) left = mi.rcMonitor.left;
    SetWindowPos(g_seekTip, HWND_TOPMOST, left, w.top - high - S(4), wide, high, SWP_NOACTIVATE | SWP_NOOWNERZORDER | SWP_SHOWWINDOW);
}

static void SeekHot(HWND h, bool on) {
    if (on != g_seekHot) InvalidateRect(h, NULL, FALSE);
    g_seekHot = on;
}

static LRESULT CALLBACK SeekProc(HWND h, UINT m, WPARAM wp, LPARAM lp) {
    Sized as(WINDOW);
    static int thumb;                  // where it was drawn
    if (m == WM_PAINT) { PaintSeek(h); return 0; }
    if (m == WM_ERASEBKGND) return 1;
    if (m == WM_LBUTTONDOWN) {         // jumps to that spot instead of paging
        SeekPlace p = FindSeek(h);
        int x = GET_X_LPARAM(lp), off = x - p.start;
        if ((x < p.thumb.left || x >= p.thumb.right) && p.span > 0) {
            off = off < 0 ? 0 : off > p.span ? p.span : off;
            SeekTo(MulDiv(off, g_length, p.span));
            SetFocus(g_video);
            return 0;
        }
    }
    LRESULT r = Slider(h, m, wp, lp);
    if (m == WM_MOUSEMOVE) {
        TRACKMOUSEEVENT t = { sizeof t, TME_LEAVE, h, 0 };
        TrackMouseEvent(&t);
        POINT p = { GET_X_LPARAM(lp), GET_Y_LPARAM(lp) };
        SeekPlace now = FindSeek(h);
        SeekHot(h, PtInRect(&now.thumb, p));
        ShowSeekTip(h, p.x);
    }
    if (m == WM_MOUSELEAVE || (m == WM_ENABLE && !wp) || (m == WM_SHOWWINDOW && !wp)) { SeekHot(h, false); HideSeekTip(); }
    // Windows only draws the thumb again when that moves, but the red line has to follow it.
    if (m == TBM_SETPOS || m == TBM_SETRANGEMAX || m == WM_MOUSEMOVE || m == WM_KEYDOWN || m == WM_LBUTTONUP || m == WM_ENABLE || m == WM_SIZE) {
        int now = FindSeek(h).thumb.left;
        if (now != thumb || m == WM_ENABLE || m == WM_SIZE) InvalidateRect(h, NULL, FALSE);
        thumb = now;
    }
    return r;
}
