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
    COLORREF bar[4], barLine;          // the player's bar: two gradients, one below the other
    COLORREF barText, groove;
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
      { 0xEEB28F, 0xCB6B3F, 0xB0532B, 0xC9693C }, 0x8F3F1E, 0xFFFFFF, 0x6F3016,
      { 0xFFFBF9, 0xF3C9B3 }, 0x9F4A23, 0x662A0C, { 0xFFFFFF, 0xFFE2D2 }, { 0xE0A27C, 0xF7D3BC },
      { 0xFFF2EA, 0xEA7B3F, 0xB4491A }, 0x6F3016,
      { 0xFFFFFF, 0xDBE8E9 }, 0x743C00, 0x4BB4F8, { 0xC6D4D6, 0xE4EDEE }, 0xFCE9DF, 0xC56A31, 0x6B2A00 },
    { L"olive", { 0xF4FAFA, 0xC9DDDF }, 0x9AB0B0, { 0xADD9CC, 0x84BDA5 },
      { 0xECFCFF, 0xB8E7E0 }, 0x2D6656, 0xECF6F6, 0xFFFFFF, 0x2D6656, 0x1D9272, 0xFFFFFF, 0xF4FBFA, 0xB8D8CC,
      { 0xBBE0D2, 0x74A98F, 0x5B9277, 0x72A98E }, 0x3A6450, 0xFFFFFF, 0x2A4A3A,
      { 0xFAFFFD, 0xC0E0D3 }, 0x44705A, 0x1E4030, { 0xFFFFFF, 0xDCF2EA }, { 0x8ABFA8, 0xC8E4D8 },
      { 0xF0FFF8, 0x5FAE8C, 0x357A56 }, 0x2A4A3A,
      { 0xFFFFFF, 0xDBE8E9 }, 0x066237, 0x4B9DEC, { 0xC6D4D6, 0xE4EDEE }, 0xE0F2EC, 0x70A093, 0x123F2A },
    { L"silver", { 0xFFFCFB, 0xDCD4D2 }, 0xB0A3A0, { 0xD4C8C4, 0xC8B3B1 },
      { 0xFFFFFF, 0xE0D7D6 }, 0x3D3D3F, 0xF5F1F0, 0xFFFFFF, 0x3D3D3F, 0x7C7C7E, 0xFFFFFF, 0xFCFAFA, 0xD8CDCB,
      { 0xF2ECEA, 0xC4B4B0, 0xAC9A95, 0xC6B7B3 }, 0x7C6A66, 0x38302E, 0x6E5E5A,
      { 0xFFFFFF, 0xE2D9D6 }, 0x8A7873, 0x38302E, { 0xFFFFFF, 0xF4EFEE }, { 0xBFAFAA, 0xDDD3D0 },
      { 0xFFFFFF, 0xC2AFA9, 0x8A746D }, 0x6E5E5A,
      { 0xFFFFFF, 0xE3DCDB }, 0x743C00, 0x4BB4F8, { 0xD0C8C6, 0xECE6E5 }, 0xF2ECEA, 0xA6928C, 0x3A3232 },
    { L"zune", { 0x484848, 0x262626 }, 0x101010, { 0x303030, 0x181818 },
      { 0x565656, 0x363636 }, 0xF1F1F1, 0x242424, 0x464646, 0xD8D8D8, 0x4CA6FF, 0x3C3C3C, 0x202020, 0x404040,
      { 0x5A5A5A, 0x303030, 0x1C1C1C, 0x282828 }, 0x000000, 0xF1F1F1, 0x080808,
      { 0x5C5C5C, 0x343434 }, 0x101010, 0xF1F1F1, { 0x747474, 0x484848 }, { 0x1048A8, 0x2070D8 },
      { 0x8CC8FF, 0x2078F0, 0x0C40A0 }, 0x080808,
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
    a.right = b.left = (r.left + r.right) / 2;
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

static void BarBack(HDC dc, int y, int w) {
    int half = BAR_HEIGHT / 2;
    RECT a = { 0, -y, w, half - y }, b = { 0, half - y, w, BAR_HEIGHT - y }, line = { 0, -y, w, 1 - y };
    Grade(dc, a, Look().bar[0], Look().bar[1]);
    Grade(dc, b, Look().bar[2], Look().bar[3]);
    Plain(dc, line, Look().barLine);
}

// The small round button at the right end of a title, with a soft shadow.
static void TitleButton(HDC dc, int x, int y, int d) {
    using namespace Gdiplus;
    using namespace Gdiplus::DllExports;
    GpGraphics* g = NULL;
    if (GdipCreateFromHDC(dc, &g) != Ok) return;
    GdipSetSmoothingMode(g, SmoothingModeAntiAlias);
    GdipSetPixelOffsetMode(g, PixelOffsetModeHalf);
    bool dark = g_skin == SKIN_ZUNE;
    COLORREF c = dark ? RGB(0, 0, 0) : Look().headText, in = dark ? RGB(0x50, 0x50, 0x50) : RGB(255, 255, 255);
    REAL r = d / 2.0f, e = d / 17.0f;
    GpSolidFill* fill = NULL;
    GdipCreateSolidFill(Color::MakeARGB(26, GetRValue(c), GetGValue(c), GetBValue(c)), &fill);
    GdipFillEllipse(g, fill, x - r - e, y - r, d + 2 * e, d + 2 * e);
    GdipSetSolidFillColor(fill, Color::MakeARGB(70, GetRValue(c), GetGValue(c), GetBValue(c)));
    GdipFillEllipse(g, fill, x - r - 0.3f * e, y - r, d + 0.6f * e, d + 1.1f * e);
    GdipSetSolidFillColor(fill, Color::MakeARGB(255, GetRValue(in), GetGValue(in), GetBValue(in)));
    GdipFillEllipse(g, fill, x - r + 0.5f * e, y - r + 0.3f * e, d - e, d - e);
    GdipDeleteBrush(fill);
    GdipDeleteGraphics(g);
}

// The picture of a round button. kind: 0 play, 1 pause, 2 next, 3 previous, 4 once more.
static void RoundButton(HDC dc, int w, int h, int kind, bool off, bool hot, bool down) {
    using namespace Gdiplus;
    using namespace Gdiplus::DllExports;
    GpGraphics* g = NULL;
    if (GdipCreateFromHDC(dc, &g) != Ok) return;
    GdipSetSmoothingMode(g, SmoothingModeAntiAlias);
    GdipSetPixelOffsetMode(g, PixelOffsetModeHalf);
    auto color = [](COLORREF c, int a = 255) { return Color::MakeARGB((BYTE)a, GetRValue(c), GetGValue(c), GetBValue(c)); };
    const Skin& s = Look();
    REAL d = (REAL)(w < h ? w : h), e = d / 28;
    GpSolidFill* fill = NULL;
    GpLineGradient* grade = NULL;
    GdipCreateSolidFill(color(RGB(255, 255, 255), g_skin == SKIN_ZUNE ? 40 : 90), &fill);
    GdipFillEllipse(g, fill, 0, 0, d, d);
    GdipSetSolidFillColor(fill, color(s.roundEdge));
    GdipFillEllipse(g, fill, 1.5f * e, 1.5f * e, d - 3 * e, d - 3 * e);
    RectF top(0, 2.5f * e, d, d / 2), low(0, d / 2, d, d / 2);
    COLORREF one = s.round[hot || down ? 1 : 2], two = s.round[1];
    RectF all(0, 2 * e, d, d - 4 * e);
    GdipCreateLineBrushFromRect(&all, color(down ? s.round[2] : one), color(two), LinearGradientModeVertical, WrapModeTileFlipXY, &grade);
    GdipFillEllipse(g, grade, 2.5f * e, 2.5f * e, d - 5 * e, d - 5 * e);
    GdipDeleteBrush(grade);
    // The shine on its upper half
    RectF shine(d * .17f, 3 * e, d * .66f, d * .45f);
    GdipCreateLineBrushFromRect(&shine, color(s.round[0], down ? 120 : hot ? 255 : 225), color(s.round[0], 30), LinearGradientModeVertical, WrapModeTileFlipXY, &grade);
    GdipFillEllipse(g, grade, shine.X, shine.Y, shine.Width, shine.Height);
    GdipDeleteBrush(grade);
    GdipSetSolidFillColor(fill, color(RGB(255, 255, 255), off ? 120 : 255));
    REAL c = d / 2, u = d / 16;
    auto triangle = [&](REAL x, REAL wide) {
        PointF p[3] = { PointF(x, c - 3.4f * u), PointF(x + wide, c), PointF(x, c + 3.4f * u) };
        GdipFillPolygon(g, fill, p, 3, FillModeAlternate);
    };
    if (kind == 0) triangle(c - 2.1f * u, 5.4f * u);
    else if (kind == 1) { GdipFillRectangle(g, fill, c - 3 * u, c - 3.2f * u, 2.1f * u, 6.4f * u); GdipFillRectangle(g, fill, c + .9f * u, c - 3.2f * u, 2.1f * u, 6.4f * u); }
    else if (kind == 2) { triangle(c - 3 * u, 4.4f * u); GdipFillRectangle(g, fill, c + 1.5f * u, c - 3.2f * u, 1.4f * u, 6.4f * u); }
    else if (kind == 3) { triangle(c + 3 * u, -4.4f * u); GdipFillRectangle(g, fill, c - 2.9f * u, c - 3.2f * u, 1.4f * u, 6.4f * u); }
    else {
        GpPen* pen = NULL;
        GdipCreatePen1(color(RGB(255, 255, 255)), 1.5f * u, UnitPixel, &pen);
        GdipDrawArc(g, pen, c - 3 * u, c - 3 * u, 6 * u, 6 * u, -60, 290);
        PointF p[3] = { PointF(c + .2f * u, c - 5.2f * u), PointF(c + 3.4f * u, c - 2.6f * u), PointF(c - .2f * u, c - .8f * u) };
        GdipFillPolygon(g, fill, p, 3, FillModeAlternate);
        GdipDeletePen(pen);
    }
    GdipDeleteBrush(fill);
    GdipDeleteGraphics(g);
}

// Which of its colors Windows XP is using, or blue if it has another style.
static int WindowsSkin() {
    HRESULT (WINAPI *name)(LPWSTR, int, LPWSTR, int, LPWSTR, int) =
        Newer<HRESULT (WINAPI*)(LPWSTR, int, LPWSTR, int, LPWSTR, int)>(L"uxtheme.dll", "GetCurrentThemeName");
    wchar_t file[MAX_PATH] = L"", color[64] = L"";
    if (!name || name(file, MAX_PATH, color, 64, NULL, 0) != S_OK) return SKIN_BLUE;
    const wchar_t* slash = wcsrchr(file, L'\\');
    const wchar_t* style = slash ? slash + 1 : file;
    if (!lstrcmpiW(style, L"zune.msstyles")) return SKIN_ZUNE;
    if (lstrcmpiW(style, L"luna.msstyles")) return SKIN_BLUE;
    return !lstrcmpiW(color, L"HomeStead") ? SKIN_OLIVE : !lstrcmpiW(color, L"Metallic") ? SKIN_SILVER : SKIN_BLUE;
}
