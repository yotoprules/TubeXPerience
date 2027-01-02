// The scaling that the user has set in Windows, such as 125% or 150%. Included once, by main.cpp.
//
// Every length in the source is for 100%, which is 96 dots per inch and what Windows XP normally has. S()
// turns it into pixels, and a Px does that by itself wherever it is used. app.manifest tells Windows 10 and
// newer that the window follows the screen that it is on, and Vista to 8.1 that it uses the one scaling
// that they have. So Windows never stretches it, which is what made it blurry.

//
// Two sizes are in use at the same time: that of the window, and that of what the zoom makes larger, which are the
// videos, the comments, Up next and the live chat. S() and the fonts are those of the window unless a Sized says
// otherwise. Whatever measures, draws or finds something in one of those lists begins with "Sized as(CONTENT);",
// and what belongs to the window and can be called from there with "Sized as(WINDOW);".

static int g_dpi = 96;                 // of the size that is in use
static int g_screenDpi = 96;           // of the screen that the window is on
static int g_zoom = 100;               // in percent, see zoom.h
static int g_uiSize = 100;             // the size of the window's own parts, from the options
static int g_systemDpi = 96;           // what Windows' own fonts and sizes are given for

static int S(int n) { return MulDiv(n, g_dpi, 96); }

// The same for what has text in it. Newer versions of Windows have a larger font than XP, and a setting that
// makes only texts larger. See MeasureText.
enum { XP_SAMPLE = 231 };              // how wide the sample is on XP
static int g_textWide = 1000, g_textHigh;

static int T(int n) { return MulDiv(S(n), g_textWide, 1000); }
static int High(int n) { return S(n) > g_textHigh ? S(n) : g_textHigh; }

static HFONT g_font, g_bold, g_large, g_huge;

enum SizeOf { WINDOW, CONTENT };
struct SizeSet { int dpi, wide, high; HFONT font, bold, large, huge; };
static SizeSet g_sizes[2] = { { 96, 1000, 0, NULL, NULL, NULL, NULL }, { 96, 1000, 0, NULL, NULL, NULL, NULL } };
static int g_sizeNow = WINDOW;

static void UseSize(int which) {
    const SizeSet& s = g_sizes[which];
    g_sizeNow = which;
    g_dpi = s.dpi;
    g_textWide = s.wide;
    g_textHigh = s.high;
    g_font = s.font;
    g_bold = s.bold;
    g_large = s.large;
    g_huge = s.huge;
}

struct Sized {
    int was;
    Sized(int which) : was(g_sizeNow) { if (was != which) UseSize(which); }
    ~Sized() { if (was != g_sizeNow) UseSize(was); }
};

// A picture that is drawn in both sizes is fetched for the larger one.
static int Larger(int normal) { return MulDiv(normal, g_sizes[0].dpi > g_sizes[1].dpi ? g_sizes[0].dpi : g_sizes[1].dpi, 96); }

struct Px { int normal; operator int() const { return S(normal); } };

// Functions that only newer versions of Windows have.
template <class T> static T Newer(const wchar_t* dll, const char* name) {
    HMODULE m = GetModuleHandleW(dll);
    return m ? (T)(void*)GetProcAddress(m, name) : NULL;
}

// A large size that this screen has no room for is made smaller: the window needs LEAST_WIDE.
enum { LEAST_WIDE = 640 };
static void SetSizes() {
    int ui = g_uiSize, room = GetSystemMetrics(SM_CXSCREEN);
    while (ui > 100 && MulDiv(LEAST_WIDE, MulDiv(g_screenDpi, ui, 100), 96) > room) ui -= 5;
    g_sizes[WINDOW].dpi = MulDiv(g_screenDpi, ui, 100);
    g_sizes[CONTENT].dpi = MulDiv(g_sizes[WINDOW].dpi, g_zoom, 100);
    g_dpi = g_sizes[g_sizeNow].dpi;
}

static void ReadScale(HWND h) {
    HDC dc = GetDC(NULL);
    g_systemDpi = GetDeviceCaps(dc, LOGPIXELSY);
    ReleaseDC(NULL, dc);
    UINT (WINAPI *ofWindow)(HWND) = Newer<UINT (WINAPI*)(HWND)>(L"user32.dll", "GetDpiForWindow");     // Windows 10
    int dpi = ofWindow ? (int)ofWindow(h) : 0;
    g_screenDpi = dpi ? dpi : g_systemDpi;
    SetSizes();
}

// One of Windows' own sizes, which it gives for the main screen.
static int SystemSize(int what) { return MulDiv(GetSystemMetrics(what), g_screenDpi, g_systemDpi); }

// How large a window must be for its contents to have the size in r.
static void AddFrame(RECT* r, DWORD style, DWORD ex) {
    BOOL (WINAPI *forDpi)(RECT*, DWORD, BOOL, DWORD, UINT) =
        Newer<BOOL (WINAPI*)(RECT*, DWORD, BOOL, DWORD, UINT)>(L"user32.dll", "AdjustWindowRectExForDpi");
    if (!forDpi || !forDpi(r, style, FALSE, ex, g_screenDpi)) AdjustWindowRectEx(r, style, FALSE, ex);
}

// Makes a square picture larger or smaller, each new dot being the average of what it covers.
// The colors must be multiplied by their opacity already.
static void Resample(const DWORD* from, int size, DWORD* to, int want) {
    if (size == want) { memcpy(to, from, size * size * 4); return; }
    for (int y = 0; y < want; y++) for (int x = 0; x < want; x++) {
        // One dot of the old picture is want units wide here, and one of the new picture size units.
        unsigned sum[4] = { 0, 0, 0, 0 };
        int top = y * size, left = x * size;
        for (int v = top / want; v * want < top + size; v++) {
            int a = v * want > top ? v * want : top, b = (v + 1) * want < top + size ? (v + 1) * want : top + size;
            for (int u = left / want; u * want < left + size; u++) {
                int c = u * want > left ? u * want : left, d = (u + 1) * want < left + size ? (u + 1) * want : left + size;
                const BYTE* p = (const BYTE*)&from[v * size + u];
                for (int i = 0; i < 4; i++) sum[i] += p[i] * (unsigned)((b - a) * (d - c));
            }
        }
        BYTE* p = (BYTE*)&to[y * want + x];
        for (int i = 0; i < 4; i++) p[i] = (BYTE)((sum[i] + size * size / 2) / (size * size));
    }
}

// A picture with an address that YouTube gives in several sizes: a thumbnail, or the photo of a channel.
// Returns the address of the one that is right for so many pixels in width.
static std::string SizedUrl(const std::string& url, int px) {
    static const char* const THUMBS[] = { "/mqdefault.jpg", "/hqdefault.jpg", "/hq720.jpg" };      // 320, 480 and 1280 wide
    if (url.compare(0, 20, "https://i.ytimg.com/") == 0) {
        // Playlists come with a small one that was cut to size, as the part after the question mark says.
        size_t end = px > 320 ? url.find('?') : std::string::npos;
        std::string plain = url.substr(0, end);
        for (int i = 0; i < 3; i++) {
            size_t p = plain.rfind('/');
            if (plain.compare(p, std::string::npos, THUMBS[i]) != 0) continue;
            return plain.substr(0, p) + THUMBS[px <= 320 ? 0 : px <= 480 ? 1 : 2];
        }
        return url;
    }
    size_t s = url.find("=s");
    if (s == std::string::npos) return url;
    char b[16];
    wsprintfA(b, "%d", px);
    return url.substr(0, s) + "=s" + b + "-c-k-c0x00ffffff-no-rj";
}

// How wide a picture is, as far as its address says. 0 if it does not.
static int PictureSize(const std::string& url) {
    static const struct { const char* name; int wide; } THUMBS[] = { { "/mqdefault.jpg", 320 }, { "/hqdefault.jpg", 480 }, { "/hq720.jpg", 1280 } };
    for (int i = 0; i < 3; i++) if (url.find(THUMBS[i].name) != std::string::npos) return THUMBS[i].wide;
    size_t s = url.find("=s");
    return s == std::string::npos ? 0 : atoi(url.c_str() + s + 2);
}

// The wide picture of a channel, which says how wide it is in its address: "...=w1060-fcrop64=..."
static std::string WideUrl(const std::string& url, int normal) {
    char b[24];
    int n = wsprintfA(b, "=w%d-", normal);
    size_t p = url.find(b);
    if (p == std::string::npos) return url;
    std::string rest = url.substr(p + n);
    wsprintfA(b, "=w%d-", S(normal) < 2560 ? S(normal) : 2560);
    return url.substr(0, p) + b + rest;
}

// Not every video has the largest thumbnail. True if there is a smaller one to try instead.
static bool NextUrl(std::string* url) {
    size_t p = url->rfind("/hq720.jpg");
    if (p == std::string::npos || p + 10 != url->size()) return false;
    *url = url->substr(0, p) + "/hqdefault.jpg";
    return true;
}
