// The looks: the three colors of Windows XP's own style, and a dark one after the theme that Microsoft made for the
// Zune. Included once, by theme.h.
//
// A skin colors what TubeXPerience draws itself: the toolbar, the task pane, the boxes of the video page, the bar with
// the player's buttons and all buttons. Plain colors, for texts and pages, come from SHADES in theme.h.
// Everything here is a gradient from top to bottom or from left to right, which GradientFill draws fast, also on XP.

enum SkinId { SKIN_BLUE, SKIN_OLIVE, SKIN_SILVER, SKIN_ZUNE, SKIN_COUNT };

struct Skin {
    const wchar_t* name;               // in the ini file
    COLORREF tool[2], toolLine;        // the toolbar, and the line below it
    COLORREF pane[2];                  // the task pane
    COLORREF head[2], headText;        // the title of a box
    COLORREF body, edge, item, itemHot, itemOn;      // what is in it. itemOn: behind the page that is open
    COLORREF box, boxEdge;             // the same on the white page below a video
    COLORREF bar[4], barLine;          // the colored part of the player's bar: its bright edge, and a gradient of three
    COLORREF frame[3];                 // the rest of it, like metal
    COLORREF lit[2], groove;           // what has been watched, and the time. groove: the rest of the line
    COLORREF glyph;                    // on the round buttons
    COLORREF key[2], keyEdge, keyText; // the small buttons in it
    COLORREF keyHot[2], keyOn[2];
    COLORREF round[3], roundEdge;      // the round ones
    COLORREF button[2], buttonEdge, buttonHot, buttonOn[2];    // all other buttons
    COLORREF pick, pickEdge;           // behind the selected video
    COLORREF arrows;                   // on the title of a box
};

static const Skin SKINS[SKIN_COUNT] = {
    { L"blue", { 0xF6FAFA, 0xCCDFE3 }, 0xA3B5B8, { 0xE7A27B, 0xD67563 },
      { 0xFFFFFF, 0xF7D3C6 }, 0xC65D21, 0xF7DFD6, 0xFFFFFF, 0xC65D21, 0xFF8E42, 0xFFFFFF, 0xFEF8F5, 0xF7D3C6,
      { 0xFFB289, 0xD08A69, 0xB77B5E, 0x974B45 }, 0x8F3F1E, { 0xE6DEDE, 0xBDB4B4, 0xE8E2E2 }, { 0x6CF06C, 0x28B02C }, 0x6F3016, 0x8C360B,
      { 0xFFFFFF, 0xDED4D0 }, 0x94807A, 0x662A0C, { 0xFFFFFF, 0xFFE2D2 }, { 0xE0A27C, 0xF7D3BC },
      { 0xFFFFFF, 0xFAECE4, 0xD2B4A0 }, 0x7A4032,
      { 0xFFFFFF, 0xDBE8E9 }, 0x743C00, 0x4BB4F8, { 0xC6D4D6, 0xE4EDEE }, 0xFCE9DF, 0xC56A31, 0xA53C00 },
    { L"olive", { 0xF4FAFA, 0xC9DDDF }, 0x9AB0B0, { 0xADD9CC, 0x84BDA5 },
      { 0xECFCFF, 0xB8E7E0 }, 0x2D6656, 0xECF6F6, 0xFFFFFF, 0x2D6656, 0x1D9272, 0xFFFFFF, 0xF4FBFA, 0xB8D8CC,
      { 0xB0E4D2, 0x7EB39C, 0x679A83, 0x3F6A55 }, 0x3A6450, { 0xE6DEDE, 0xBDB4B4, 0xE8E2E2 }, { 0x6CF06C, 0x28B02C }, 0x1E3C2C, 0x184A2C,
      { 0xFFFFFF, 0xD2DEDA }, 0x7A8A82, 0x1E4030, { 0xFFFFFF, 0xDCF2EA }, { 0x8ABFA8, 0xC8E4D8 },
      { 0xFFFFFF, 0xEAF8F4, 0xA0C8B8 }, 0x304E3E,
      { 0xFFFFFF, 0xDBE8E9 }, 0x066237, 0x4B9DEC, { 0xC6D4D6, 0xE4EDEE }, 0xE0F2EC, 0x70A093, 0x123F2A },
    { L"silver", { 0xFFFCFB, 0xDCD4D2 }, 0xB0A3A0, { 0xD4C8C4, 0xC8B3B1 },
      { 0xFFFFFF, 0xE0D7D6 }, 0x3D3D3F, 0xF5F1F0, 0xFFFFFF, 0x3D3D3F, 0x7C7C7E, 0xFFFFFF, 0xFCFAFA, 0xD8CDCB,
      { 0xF0E2DE, 0xB4A29C, 0x9A8680, 0x6C5854 }, 0x7C6A66, { 0xE6DEDE, 0xBDB4B4, 0xE8E2E2 }, { 0x6CF06C, 0x28B02C }, 0x463832, 0x553A3A,
      { 0xFFFFFF, 0xDED4D2 }, 0x8A7873, 0x38302E, { 0xFFFFFF, 0xF4EFEE }, { 0xBFAFAA, 0xDDD3D0 },
      { 0xFFFFFF, 0xF6F0F0, 0xC4B4B4 }, 0x6A5858,
      { 0xFFFFFF, 0xE3DCDB }, 0x743C00, 0x4BB4F8, { 0xD0C8C6, 0xECE6E5 }, 0xF2ECEA, 0xA6928C, 0x3A3232 },
    { L"zune", { 0x484848, 0x262626 }, 0x101010, { 0x303030, 0x181818 },
      { 0x565656, 0x363636 }, 0xF1F1F1, 0x242424, 0x464646, 0xD8D8D8, 0x4CA6FF, 0x3C3C3C, 0x202020, 0x404040,
      { 0x787878, 0x4A4A4A, 0x363636, 0x1E1E1E }, 0x000000, { 0x3E3E3E, 0x282828, 0x343434 }, { 0x4CA6FF, 0x1068E0 }, 0x080808, 0xFFFFFF,
      { 0x5C5C5C, 0x343434 }, 0x101010, 0xF1F1F1, { 0x747474, 0x484848 }, { 0x1048A8, 0x2070D8 },
      { 0x9A9A9A, 0x646464, 0x303030 }, 0x080808,
      { 0x4C4C4C, 0x323232 }, 0x646464, 0x3C90F4, { 0x103C88, 0x1858B0 }, 0x303438, 0x2078F0, 0xFFFFFF },
};

static int g_skin = SKIN_BLUE;
static const Skin& Look() { return SKINS[g_skin]; }

static void Grade(HDC dc, const RECT& r, COLORREF from, COLORREF to, bool sideways = false) {
    TRIVERTEX v[2] = {
        { r.left, r.top, (COLOR16)(GetRValue(from) << 8), (COLOR16)(GetGValue(from) << 8), (COLOR16)(GetBValue(from) << 8), 0 },
        { r.right, r.bottom, (COLOR16)(GetRValue(to) << 8), (COLOR16)(GetGValue(to) << 8), (COLOR16)(GetBValue(to) << 8), 0 } };
    GRADIENT_RECT g = { 0, 1 };
    GradientFill(dc, v, 2, &g, 1, sideways ? GRADIENT_FILL_RECT_H : GRADIENT_FILL_RECT_V);
}

static void Plain(HDC dc, const RECT& r, COLORREF c) {
    SetDCBrushColor(dc, c);
    FillRect(dc, &r, (HBRUSH)GetStockObject(DC_BRUSH));
}

static void PlainFrame(HDC dc, const RECT& r, COLORREF c) {
    SetDCBrushColor(dc, c);
    FrameRect(dc, &r, (HBRUSH)GetStockObject(DC_BRUSH));
}

// The title of a box: as in Windows XP, the left half has one color, and the gradient only begins there.
static void TitleGrade(HDC dc, const RECT& r) {
    RECT a = r, b = r;
    a.right = b.left = r.left + (r.right - r.left) * 45 / 100;
    Plain(dc, a, Look().head[0]);
    Grade(dc, b, Look().head[0], Look().head[1], true);
}

// A rectangle with round corners, filled with a gradient. What is behind the corners stays.
static void RoundGrade(HDC dc, const RECT& r, int round, COLORREF from, COLORREF to, COLORREF edge) {
    int state = SaveDC(dc);
    HRGN shape = CreateRoundRectRgn(r.left, r.top, r.right + 1, r.bottom + 1, round, round);
    ExtSelectClipRgn(dc, shape, RGN_AND);
    Grade(dc, r, from, to);
    RestoreDC(dc, state);
    DeleteObject(shape);
    HPEN pen = CreatePen(PS_SOLID, 1, edge);
    HGDIOBJ p = SelectObject(dc, pen), b = SelectObject(dc, GetStockObject(NULL_BRUSH));
    RoundRect(dc, r.left, r.top, r.right, r.bottom, round, round);
    SelectObject(dc, p);
    SelectObject(dc, b);
    DeleteObject(pen);
}

static const Px TOOL_HEIGHT = { 42 }, BAR_HEIGHT = { 74 };

// The background of the toolbar and of the player's bar, for a part of them whose top left corner is at x, y there.
static void ToolBack(HDC dc, int y, int w) {
    RECT r = { 0, -y, w, TOOL_HEIGHT - 1 - y }, line = { 0, r.bottom, w, r.bottom + 1 };
    Grade(dc, r, Look().tool[0], Look().tool[1]);
    Plain(dc, line, Look().toolLine);
}

// The player's bar, after Windows Media Player 9: metal, and in it a colored part with round edges that holds the line
// and the round buttons. left, right: where that part begins and ends at the bottom. LayoutBar sets it.
enum { BAR_BAND = 28 };                // so high is the colored part where the line is
static struct BarShape { int w, left, right; } g_barShape;

static HBITMAP BarPicture() {
    using namespace Gdiplus;
    using namespace Gdiplus::DllExports;
    static HBITMAP kept;
    static struct { BarShape shape; int skin, high; } now, made;
    now.shape = g_barShape;
    now.skin = g_skin;
    now.high = BAR_HEIGHT;
    if (kept && !memcmp(&now, &made, sizeof now)) return kept;
    if (kept) DeleteObject(kept);
    made = now;
    HDC screen = GetDC(NULL), dc = CreateCompatibleDC(screen);
    int w = now.shape.w < 1 ? 1 : now.shape.w, h = now.high, band = S(BAR_BAND), mid = band + (h - band) / 2;
    kept = CreateCompatibleBitmap(screen, w, h);
    ReleaseDC(NULL, screen);
    HGDIOBJ old = SelectObject(dc, kept);
    const Skin& s = Look();
    RECT a = { 0, 0, w, mid }, b = { 0, mid, w, h };
    Grade(dc, a, s.frame[0], s.frame[1]);
    Grade(dc, b, s.frame[1], s.frame[2]);
    GpGraphics* g = NULL;
    if (GdipCreateFromHDC(dc, &g) == Ok) {
        GdipSetSmoothingMode(g, SmoothingModeAntiAlias);
        GdipSetPixelOffsetMode(g, PixelOffsetModeHalf);
        auto color = [](COLORREF c, int a = 255) { return Color::MakeARGB((BYTE)a, GetRValue(c), GetGValue(c), GetBValue(c)); };
        REAL u = S(100) / 100.0f, l = (REAL)now.shape.left, r = (REAL)now.shape.right, e = (REAL)band, f = (REAL)h;
        GpPath* path = NULL;
        GdipCreatePath(FillModeAlternate, &path);
        // Around it, from the upper left corner
        GdipAddPathLine(path, l ? l - 14 * u : -9 * u, -9 * u, w + 9 * u, -9 * u);
        GdipAddPathLine(path, w + 9 * u, -9 * u, w + 9 * u, e);
        GdipAddPathLine(path, w + 9 * u, e, r + 34 * u, e);
        GdipAddPathBezier(path, r + 34 * u, e, r + 12 * u, e, r + 16 * u, f - 3 * u, r - 10 * u, f - 1 * u);
        GdipAddPathLine(path, r - 10 * u, f - 1 * u, l + 32 * u, f - 1 * u);
        if (l) GdipAddPathBezier(path, l + 32 * u, f - 1 * u, l + 2 * u, f - 3 * u, l + 8 * u, 12 * u, l - 14 * u, -9 * u);
        else GdipAddPathBezier(path, 32 * u, f - 1 * u, 12 * u, f - 3 * u, 3 * u, f - 18 * u, -9 * u, f - 36 * u);
        GdipClosePathFigure(path);
        GpPen* pen = NULL;
        GdipCreatePen1(color(0, g_skin == SKIN_ZUNE ? 90 : 60), 4 * u, UnitPixel, &pen);
        GdipDrawPath(g, pen, path);
        RectF all(0, -1, (REAL)w, f + 2);
        GpLineGradient* grade = NULL;
        GdipCreateLineBrushFromRect(&all, color(s.bar[1]), color(s.bar[3]), LinearGradientModeVertical, WrapModeTileFlipXY, &grade);
        ARGB colors[3] = { color(s.bar[1]), color(s.bar[2]), color(s.bar[3]) };
        REAL places[3] = { 0, .45f, 1 };
        GdipSetLinePresetBlend(grade, colors, places, 3);
        GdipFillPath(g, grade, path);
        GdipDeleteBrush(grade);
        GdipSetPenColor(pen, color(s.bar[0]));
        GdipSetPenWidth(pen, 1.7f * u);
        GdipDrawPath(g, pen, path);
        GdipDeletePen(pen);
        GdipDeletePath(path);
        GdipDeleteGraphics(g);
    }
    RECT line = { 0, 0, w, 1 }, light = { 0, 1, w, 1 + S(1) };
    Plain(dc, line, s.barLine);
    Plain(dc, light, s.bar[0]);
    SelectObject(dc, old);
    DeleteDC(dc);
    return kept;
}

static void BarBack(HDC dc, int x, int y, int w) {
    HDC mem = CreateCompatibleDC(dc);
    HGDIOBJ old = SelectObject(mem, BarPicture());
    BitBlt(dc, 0, 0, w, BAR_HEIGHT - y, mem, x, y, SRCCOPY);
    SelectObject(mem, old);
    DeleteDC(mem);
}

// The small round button at the right end of a title, with a soft shadow that falls to the lower right.
static void TitleButton(HDC dc, int x, int y, int d) {
    using namespace Gdiplus;
    using namespace Gdiplus::DllExports;
    GpGraphics* g = NULL;
    if (GdipCreateFromHDC(dc, &g) != Ok) return;
    GdipSetSmoothingMode(g, SmoothingModeAntiAlias);
    GdipSetPixelOffsetMode(g, PixelOffsetModeHalf);
    static const DWORD SHADOW[SKIN_COUNT] = { 0x8E9AC4, 0x9AA888, 0x9A9AAC, 0x101010 }, EDGE[SKIN_COUNT] = { 0xB1B9D8, 0xB9C4A8, 0xB4B4C4, 0x202020 };
    bool dark = g_skin == SKIN_ZUNE;
    REAL e = d / 16.0f, left = x + 0.5f - d / 2.0f, top = y - d / 2.0f;
    GpSolidFill* fill = NULL;
    GdipCreateSolidFill((70u << 24) | SHADOW[g_skin], &fill);
    for (int i = 0; i < 3; i++) GdipFillEllipse(g, fill, left - (1 - i * 0.6f) * e, top - (1 - i * 0.8f) * e, d + (2.2f - i * 0.5f) * e, d + (2.6f - i * 0.5f) * e);
    GdipSetSolidFillColor(fill, 0xFF000000u | EDGE[g_skin]);
    GdipFillEllipse(g, fill, left, top, (REAL)d, (REAL)d);
    GdipSetSolidFillColor(fill, dark ? 0xFF404040u : 0xFFF1F5FAu);
    GdipFillEllipse(g, fill, left + e, top + e, d - 2 * e, d - 2 * e);
    GdipSetSolidFillColor(fill, dark ? 0xFF585858u : 0xFFFFFFFFu);
    GdipFillEllipse(g, fill, left + e, top + e, d - 3 * e, d - 3.2f * e);
    GdipDeleteBrush(fill);
    GdipDeleteGraphics(g);
}

// The picture of a round button in the player's bar. The one for play and pause is a ball, the others are flatter.
enum { ROUND_PLAY, ROUND_PAUSE, ROUND_NEXT, ROUND_PREVIOUS, ROUND_AGAIN, ROUND_SOUND, ROUND_SILENT, ROUND_BACK, ROUND_ON };
static void RoundButton(HDC dc, int w, int h, int kind, bool off, bool hot, bool down) {
    using namespace Gdiplus;
    using namespace Gdiplus::DllExports;
    GpGraphics* g = NULL;
    if (GdipCreateFromHDC(dc, &g) != Ok) return;
    GdipSetSmoothingMode(g, SmoothingModeAntiAlias);
    GdipSetPixelOffsetMode(g, PixelOffsetModeHalf);
    auto color = [](COLORREF c, int a = 255) { return Color::MakeARGB((BYTE)a, GetRValue(c), GetGValue(c), GetBValue(c)); };
    const Skin& s = Look();
    REAL x = w / 2.0f, y = h / 2.0f, u = (kind == ROUND_PLAY || kind == ROUND_PAUSE || kind == ROUND_AGAIN ? h / 50.0f * 2.6f : h / 20.0f);
    GpSolidFill* fill = NULL;
    GdipCreateSolidFill(color(s.glyph, off ? 90 : 255), &fill);
    // A rectangle whose ends are half circles, or a circle
    auto pill = [&](GpBrush* brush, REAL in, REAL top, REAL low) {
        REAL l = in, t = top, wide = w - 2 * in, high = h - top - low, d = high < wide ? high : wide;
        GpPath* path = NULL;
        GdipCreatePath(FillModeAlternate, &path);
        GdipAddPathArc(path, l, t, d, high, 90, 180);
        GdipAddPathArc(path, l + wide - d, t, d, high, 270, 180);
        GdipClosePathFigure(path);
        GdipFillPath(g, brush, path);
        GdipDeletePath(path);
    };
    auto triangle = [&](REAL at, REAL wide, REAL high) {
        PointF p[3] = { PointF(at, y - high), PointF(at + wide, y), PointF(at, y + high) };
        GdipFillPolygon(g, fill, p, 3, FillModeAlternate);
    };
    if (kind == ROUND_BACK || kind == ROUND_ON) {      // only two faint arrows
        int way = kind == ROUND_ON ? 1 : -1;
        GdipSetSolidFillColor(fill, color(hot ? RGB(255, 255, 255) : s.bar[0], off ? 90 : down || hot ? 255 : 220));
        triangle(x - way * 6.5f * u, way * 6.5f * u, 4 * u);
        triangle(x, way * 6.5f * u, 4 * u);
        GdipDeleteBrush(fill);
        GdipDeleteGraphics(g);
        return;
    }
    GpSolidFill* edge = NULL;
    REAL e = S(100) / 100.0f;
    GdipCreateSolidFill(color(0, 50), &edge);                  // its shadow
    pill(edge, 0, .8f * e, 0);
    GdipSetSolidFillColor(edge, color(s.roundEdge, 200));
    pill(edge, .4f * e, 0, .9f * e);
    GpLineGradient* grade = NULL;
    RectF all(0, -1, (REAL)w, h + 2.0f);
    ARGB colors[3] = { color(s.round[down ? 2 : 0]), color(s.round[1]), color(s.round[down || (hot && !off) ? 1 : 2]) };
    REAL places[3] = { 0, .5f, 1 };
    GdipCreateLineBrushFromRect(&all, colors[0], colors[2], LinearGradientModeVertical, WrapModeTileFlipXY, &grade);
    GdipSetLinePresetBlend(grade, colors, places, 3);
    pill(grade, 1.4f * e, 1 * e, 1.9f * e);
    GdipDeleteBrush(grade);
    if (h > S(36)) {                   // the ball has a bright rim at its lower edge, and a shine
        RectF shine(w * .16f, 2.5f * e, w * .68f, h * .42f);
        GdipCreateLineBrushFromRect(&shine, color(s.round[0], down ? 60 : g_skin == SKIN_ZUNE ? 110 : 255), color(s.round[0], 0), LinearGradientModeVertical, WrapModeTileFlipXY, &grade);
        GdipFillEllipse(g, grade, shine.X, shine.Y, shine.Width, shine.Height);
        GdipDeleteBrush(grade);
    }
    if (kind == ROUND_PLAY) triangle(x - 2.3f * u, 6 * u, 3.8f * u);
    else if (kind == ROUND_PAUSE) { GdipFillRectangle(g, fill, x - 2.6f * u, y - 3.1f * u, 1.8f * u, 6.2f * u); GdipFillRectangle(g, fill, x + .8f * u, y - 3.1f * u, 1.8f * u, 6.2f * u); }
    else if (kind == ROUND_NEXT || kind == ROUND_PREVIOUS) {
        int way = kind == ROUND_NEXT ? 1 : -1;
        y -= .4f * e;
        triangle(x - way * 5 * u, way * 7 * u, 4 * u);
        GdipFillRectangle(g, fill, way > 0 ? x + 2.6f * u : x - 4.6f * u, y - 4 * u, 2 * u, 8 * u);
    } else if (kind == ROUND_AGAIN) {
        GpPen* pen = NULL;
        GdipCreatePen1(color(s.glyph, off ? 90 : 255), 1.4f * u, UnitPixel, &pen);
        GdipDrawArc(g, pen, x - 3 * u, y - 3 * u, 6 * u, 6 * u, -60, 290);
        PointF p[3] = { PointF(x + .2f * u, y - 5.2f * u), PointF(x + 3.4f * u, y - 2.6f * u), PointF(x - .2f * u, y - .8f * u) };
        GdipFillPolygon(g, fill, p, 3, FillModeAlternate);
        GdipDeletePen(pen);
    } else {                           // a speaker
        y -= .4f * e;
        PointF p[6] = { PointF(x - 7 * u, y - 2 * u), PointF(x - 4.6f * u, y - 2 * u), PointF(x - .8f * u, y - 5 * u), PointF(x - .8f * u, y + 5 * u), PointF(x - 4.6f * u, y + 2 * u), PointF(x - 7 * u, y + 2 * u) };
        GdipFillPolygon(g, fill, p, 6, FillModeAlternate);
        GpPen* pen = NULL;
        GdipCreatePen1(color(kind == ROUND_SILENT ? RGB(208, 32, 16) : s.glyph, off ? 90 : 255), 1.5f * u, UnitPixel, &pen);
        if (kind == ROUND_SILENT) {
            GdipDrawLine(g, pen, x + 1.6f * u, y - 2.6f * u, x + 6.8f * u, y + 2.6f * u);
            GdipDrawLine(g, pen, x + 1.6f * u, y + 2.6f * u, x + 6.8f * u, y - 2.6f * u);
        } else for (int i = -1; i < 2; i++) GdipDrawLine(g, pen, x + 1.4f * u, y + i * 2 * u, x + 6.6f * u, y + i * 3.6f * u);
        GdipDeletePen(pen);
    }
    GdipDeleteBrush(edge);
    GdipDeleteBrush(fill);
    GdipDeleteGraphics(g);
}

// Which of its colors Windows XP is using, or blue if it has another style. The Zune style goes by several names, such as
// "Zune Final v1.0" in Windows XP Integral Edition, so its file or a folder above that only has to begin like this.
static int WindowsSkin() {
    HRESULT (WINAPI *name)(LPWSTR, int, LPWSTR, int, LPWSTR, int) =
        Newer<HRESULT (WINAPI*)(LPWSTR, int, LPWSTR, int, LPWSTR, int)>(L"uxtheme.dll", "GetCurrentThemeName");
    wchar_t file[MAX_PATH] = L"", color[64] = L"";
    if (!name || name(file, MAX_PATH, color, 64, NULL, 0) != S_OK) return SKIN_BLUE;
    const wchar_t* slash = wcsrchr(file, L'\\');
    const wchar_t* style = slash ? slash + 1 : file;
    static wchar_t said[MAX_PATH];
    if (lstrcmpW(said, file)) { lstrcpynW(said, file, MAX_PATH); Log(Str(L"Style of Windows: ") + file + L", " + color); }
    for (const wchar_t* p = file; *p; p++)
        if ((p == file || p[-1] == L'\\') && CompareStringW(LOCALE_INVARIANT, NORM_IGNORECASE, p, lstrlenW(p) < 4 ? lstrlenW(p) : 4, L"zune", 4) == CSTR_EQUAL) return SKIN_ZUNE;
    if (lstrcmpiW(style, L"luna.msstyles")) return SKIN_BLUE;
    return !lstrcmpiW(color, L"HomeStead") ? SKIN_OLIVE : !lstrcmpiW(color, L"Metallic") ? SKIN_SILVER : SKIN_BLUE;
}
