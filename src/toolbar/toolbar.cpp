// The toolbar in the taskbar, for Windows XP to 10: open TubeXPerience, stop, previous, play or pause, next. Resting
// the pointer on it opens a small panel with the title, the position and the volume. ../taskbar.h puts it there.
//
// This DLL runs inside Windows Explorer, and a fault here takes the whole taskbar down. So it does as little as it can:
// it only shows what TubeXPerience has told it and passes clicks on. It never waits for TubeXPerience, reads no files,
// uses no C++ library, and checks whatever comes from outside. build.sh makes it for 32-bit and 64-bit Explorers.
#include <windows.h>
#include <windowsx.h>
#include <shlobj.h>
#include <shellapi.h>
#include <uxtheme.h>
#include "link.h"

static const CLSID CLSID_Toolbar = { 0x6E0D3C1B, 0x52A7, 0x4F0E, { 0x9B, 0x1D, 0x7C, 0x35, 0xA8, 0xE4, 0xF2, 0x16 } };
static const IID IID_OurDeskBand2 = { 0x79D16DE4, 0xABEE, 0x4021, { 0x8D, 0x9D, 0x91, 0x69, 0xB2, 0x61, 0xD6, 0x57 } };
// IDeskBand2, which came with Vista. The headers leave it out in a program for XP.
struct GlassBand : public IDeskBand {
    virtual HRESULT STDMETHODCALLTYPE CanRenderComposited(BOOL*) = 0;
    virtual HRESULT STDMETHODCALLTYPE SetCompositionState(BOOL) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetCompositionState(BOOL*) = 0;
};

static const wchar_t PANEL_CLASS[] = L"TxpToolbarPanel";

static HINSTANCE g_inst;
static LONG g_objects;                 // as long as there are any, the DLL has to stay
static UINT g_message;

enum Button { OPEN, STOP, PREVIOUS, TOGGLE, NEXT, BUTTONS, NONE = -1 };
enum { TIMER_HOVER = 1, TIMER_ALIVE, HOVER_MS = 100, ALIVE_MS = 2000, REST_MS = 450, GONE_MS = 350 };
enum { WM_BAND_CHANGED = WM_APP + 1 };
enum Drag { DRAG_NONE, DRAG_SEEK, DRAG_VOLUME };

// ---------------------------------------------------------------- helpers

static int DpiOf(HWND h) {
    typedef UINT (WINAPI *Get)(HWND);
    Get get = (Get)(void*)GetProcAddress(GetModuleHandleW(L"user32.dll"), "GetDpiForWindow");      // Windows 10
    int dpi = get ? (int)get(h) : 0;
    if (dpi > 0) return dpi;
    HDC dc = GetDC(NULL);
    dpi = GetDeviceCaps(dc, LOGPIXELSX);
    ReleaseDC(NULL, dc);
    return dpi > 0 ? dpi : 96;
}

static int SystemDpi() {
    HDC dc = GetDC(NULL);
    int dpi = GetDeviceCaps(dc, LOGPIXELSX);
    ReleaseDC(NULL, dc);
    return dpi > 0 ? dpi : 96;
}

// Whether the taskbar of Windows 10 is a light one.
static bool LightTaskbar() {
    DWORD on = 0, n = sizeof on, type = 0;
    HKEY k;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize", 0, KEY_READ, &k)) return false;
    LONG e = RegQueryValueExW(k, L"SystemUsesLightTheme", NULL, &type, (BYTE*)&on, &n);
    RegCloseKey(k);
    return !e && type == REG_DWORD && on;
}

// A picture in memory with 32 bits a pixel, to draw into.
struct Canvas {
    HDC dc;
    HBITMAP bitmap;
    HGDIOBJ was;
    DWORD* bits;
    int w, h;

    Canvas(HDC like, int width, int height) : bitmap(NULL), was(NULL), bits(NULL), w(width), h(height) {
        BITMAPINFO bi;
        ZeroMemory(&bi, sizeof bi);
        bi.bmiHeader.biSize = sizeof bi.bmiHeader;
        bi.bmiHeader.biWidth = w;
        bi.bmiHeader.biHeight = -h;
        bi.bmiHeader.biPlanes = 1;
        bi.bmiHeader.biBitCount = 32;
        dc = CreateCompatibleDC(like);
        if (dc && w > 0 && h > 0) bitmap = CreateDIBSection(dc, &bi, DIB_RGB_COLORS, (void**)&bits, NULL, 0);
        if (bitmap) was = SelectObject(dc, bitmap);
    }
    ~Canvas() {
        if (was) SelectObject(dc, was);
        if (bitmap) DeleteObject(bitmap);
        if (dc) DeleteDC(dc);
    }
    bool ok() const { return bits != NULL; }

    // color is 0xRRGGBB, alpha up to 255. Also right where the picture itself is transparent, as on Aero's glass.
    void blend(int x, int y, DWORD color, int alpha) {
        if (x < 0 || y < 0 || x >= w || y >= h || alpha <= 0) return;
        DWORD& p = bits[y * w + x];
        DWORD from = color | 0xFF000000, to = 0;
        for (int i = 0; i < 32; i += 8) {
            int s = from >> i & 255, d = p >> i & 255;
            to |= (DWORD)((s * alpha + d * (255 - alpha)) / 255) << i;
        }
        p = to;
    }
};

// Whether the point is part of the picture on the button. All go from 0 to 1.
static bool Inside(Button what, bool pause, double x, double y) {
    double off = y > 0.5 ? y - 0.5 : 0.5 - y;
    switch (what) {
    case STOP: return x > 0.08 && x < 0.92 && y > 0.08 && y < 0.92;
    case TOGGLE:
        if (pause) return (x > 0.12 && x < 0.4) || (x > 0.6 && x < 0.88);
        return x > 0.12 && off < 0.5 * (1 - x) / 0.88;
    case PREVIOUS: x = 1 - x;          // the same the other way around
        // fall through
    case NEXT: return (x > 0.8 && x < 0.96) || (x > 0.04 && x < 0.8 && off < 0.5 * (0.8 - x) / 0.76);
    default: return false;
    }
}

static void DrawSign(Canvas& c, Button what, bool pause, int left, int top, int size, DWORD color, int alpha) {
    for (int y = 0; y < size; y++) for (int x = 0; x < size; x++) {
        int hits = 0;                  // 16 points in each pixel make the edges smooth
        for (int i = 0; i < 16; i++) hits += Inside(what, pause, (x + (i % 4 + 0.5) / 4) / size, (y + (i / 4 + 0.5) / 4) / size);
        c.blend(left + x, top + y, color, hits * alpha / 16);
    }
}

// Starting a program can take long, above all one on another PC, and Explorer must not wait for it.
static DWORD WINAPI StartThread(void*) {
    HKEY k;
    wchar_t path[MAX_PATH + 1], folder[MAX_PATH + 1];
    DWORD n = MAX_PATH * sizeof *path, type = 0;
    ZeroMemory(path, sizeof path);
    HRESULT com = CoInitializeEx(NULL, COINIT_APARTMENTTHREADED);
    if (!RegOpenKeyExW(HKEY_CURRENT_USER, L"Software\\Classes\\CLSID\\" TOOLBAR_CLSID, 0, KEY_READ, &k)) {
        LONG e = RegQueryValueExW(k, TOOLBAR_PROGRAM, NULL, &type, (BYTE*)path, &n);
        RegCloseKey(k);
        if (!e && type == REG_SZ && path[0]) {
            lstrcpyW(folder, path);
            int i = lstrlenW(folder);
            while (i > 0 && folder[i] != L'\\') i--;
            folder[i] = 0;
            ShellExecuteW(NULL, NULL, path, NULL, folder, SW_SHOWNORMAL);
        }
    }
    if (SUCCEEDED(com)) CoUninitialize();
    FreeLibraryAndExitThread(g_inst, 0);
}

static void StartProgram() {
    HMODULE stay;                      // the thread runs in this DLL
    if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS, (LPCWSTR)(void*)StartThread, &stay)) return;
    HANDLE t = CreateThread(NULL, 0, StartThread, NULL, 0, NULL);
    if (t) CloseHandle(t); else FreeLibrary(stay);
}

static void Clock(int s, wchar_t* b) {
    if (s < 0) s = 0;
    if (s >= 3600) wsprintfW(b, L"%d:%02d:%02d", s / 3600, s / 60 % 60, s % 60);
    else wsprintfW(b, L"%d:%02d", s / 60, s % 60);
}

// ---------------------------------------------------------------- the toolbar

static LRESULT CALLBACK BandProc(HWND h, UINT m, WPARAM wp, LPARAM lp);
static LRESULT CALLBACK PanelProc(HWND h, UINT m, WPARAM wp, LPARAM lp);

static bool RegisterClasses() {
    WNDCLASSW wc;
    ZeroMemory(&wc, sizeof wc);
    wc.hInstance = g_inst;
    wc.hCursor = LoadCursorW(NULL, (LPCWSTR)IDC_ARROW);
    wc.lpfnWndProc = BandProc;
    wc.lpszClassName = TOOLBAR_CLASS;
    if (!RegisterClassW(&wc) && GetLastError() != ERROR_CLASS_ALREADY_EXISTS) return false;
    wc.lpfnWndProc = PanelProc;
    wc.lpszClassName = PANEL_CLASS;
    return RegisterClassW(&wc) || GetLastError() == ERROR_CLASS_ALREADY_EXISTS;
}

class Band final : public GlassBand, public IObjectWithSite, public IPersistStream, public IInputObject {
    LONG refs;
    IUnknown* site;
    HWND window, panel, app;
    DWORD id;                          // what the taskbar calls us
    bool vertical, glass;
    int dpi, rows;
    ToolbarState state;
    Button hot, held;
    DWORD came, left;                  // when the pointer came to rest here, and when it went away, or 0
    Drag drag;
    int dragTo;
    HFONT font, bold;
    HICON icon;
    int titleH, lineH, panelW, panelH;

public:
    Band() : refs(1), site(NULL), window(NULL), panel(NULL), app(NULL), id(0), vertical(false), glass(false), dpi(96), rows(1),
             hot(NONE), held(NONE), came(0), left(0), drag(DRAG_NONE), dragTo(0), font(NULL), bold(NULL), icon(NULL),
             titleH(0), lineH(0), panelW(0), panelH(0) {
        ZeroMemory(&state, sizeof state);
        InterlockedIncrement(&g_objects);
    }
    ~Band() {
        refs = 1 << 20;                // the window is still told things, and that must not end us twice
        if (window) DestroyWindow(window);
        if (site) site->Release();
        FreeLook();
        InterlockedDecrement(&g_objects);
    }
    // There is no C++ library that could do this.
    static void* operator new(size_t n) noexcept { return HeapAlloc(GetProcessHeap(), HEAP_ZERO_MEMORY, n); }
    static void operator delete(void* p) { if (p) HeapFree(GetProcessHeap(), 0, p); }

    // ---- IUnknown

    STDMETHODIMP QueryInterface(REFIID iid, void** out) {
        if (!out) return E_POINTER;
        if (iid == IID_IUnknown || iid == IID_IOleWindow || iid == IID_IDockingWindow || iid == IID_IDeskBand || iid == IID_OurDeskBand2)
            *out = static_cast<GlassBand*>(this);
        else if (iid == IID_IObjectWithSite) *out = static_cast<IObjectWithSite*>(this);
        else if (iid == IID_IPersist || iid == IID_IPersistStream) *out = static_cast<IPersistStream*>(this);
        else if (iid == IID_IInputObject) *out = static_cast<IInputObject*>(this);
        else { *out = NULL; return E_NOINTERFACE; }
        AddRef();
        return S_OK;
    }
    STDMETHODIMP_(ULONG) AddRef() { return InterlockedIncrement(&refs); }
    STDMETHODIMP_(ULONG) Release() {
        LONG n = InterlockedDecrement(&refs);
        if (!n) delete this;
        return n;
    }

    // ---- IOleWindow, IDockingWindow

    STDMETHODIMP GetWindow(HWND* out) {
        if (!out) return E_POINTER;
        *out = window;
        return window ? S_OK : E_FAIL;
    }
    STDMETHODIMP ContextSensitiveHelp(BOOL) { return E_NOTIMPL; }
    STDMETHODIMP ShowDW(BOOL show) {
        if (!show) HidePanel();
        if (window) ShowWindow(window, show ? SW_SHOW : SW_HIDE);
        return S_OK;
    }
    STDMETHODIMP CloseDW(DWORD) {
        if (window) DestroyWindow(window);     // WM_DESTROY clears it
        return S_OK;
    }
    STDMETHODIMP ResizeBorderDW(LPCRECT, IUnknown*, BOOL) { return E_NOTIMPL; }

    // ---- IDeskBand, IDeskBand2

    STDMETHODIMP GetBandInfo(DWORD bandId, DWORD mode, DESKBANDINFO* d) {
        if (!d) return E_POINTER;
        id = bandId;
        vertical = (mode & (DBIF_VIEWMODE_VERTICAL | DBIF_VIEWMODE_FLOATING)) == DBIF_VIEWMODE_VERTICAL;
        rows = Rows();
        // x is along the taskbar and y across it, also when it stands at the side.
        int along = vertical ? rows * S(24) : BUTTONS * S(24) + S(4), across = vertical ? S(24) : S(22);
        if (d->dwMask & DBIM_MINSIZE) { d->ptMinSize.x = along; d->ptMinSize.y = across; }
        if (d->dwMask & DBIM_MAXSIZE) { d->ptMaxSize.x = -1; d->ptMaxSize.y = -1; }
        if (d->dwMask & DBIM_INTEGRAL) { d->ptIntegral.x = 1; d->ptIntegral.y = 1; }
        if (d->dwMask & DBIM_ACTUAL) { d->ptActual.x = along; d->ptActual.y = across; }
        if (d->dwMask & DBIM_MODEFLAGS) d->dwModeFlags = DBIMF_NORMAL | DBIMF_VARIABLEHEIGHT;
        d->dwMask &= ~(DBIM_TITLE | DBIM_BKCOLOR);     // neither a name in front of it nor a color of its own
        return S_OK;
    }
    STDMETHODIMP CanRenderComposited(BOOL* can) { if (!can) return E_POINTER; *can = TRUE; return S_OK; }
    STDMETHODIMP SetCompositionState(BOOL on) { glass = on != FALSE; Redraw(); return S_OK; }
    STDMETHODIMP GetCompositionState(BOOL* on) { if (!on) return E_POINTER; *on = glass; return S_OK; }

    // ---- IObjectWithSite

    STDMETHODIMP SetSite(IUnknown* to) {
        if (site) { site->Release(); site = NULL; }
        if (!to) return S_OK;
        IOleWindow* w = NULL;
        HWND parent = NULL;
        if (SUCCEEDED(to->QueryInterface(IID_IOleWindow, (void**)&w)) && w) { w->GetWindow(&parent); w->Release(); }
        if (!parent) return E_FAIL;
        if (!window) {
            if (!RegisterClasses()) return E_FAIL;
            // BandProc sets window.
            if (!CreateWindowExW(0, TOOLBAR_CLASS, L"TubeXPerience", WS_CHILD | WS_CLIPSIBLINGS, 0, 0, 10, 10, parent, NULL, g_inst, this)) return E_FAIL;
        } else if (GetParent(window) != parent) SetParent(window, parent);
        site = to;
        site->AddRef();
        return S_OK;
    }
    STDMETHODIMP GetSite(REFIID iid, void** out) {
        if (!out) return E_POINTER;
        *out = NULL;
        return site ? site->QueryInterface(iid, out) : E_FAIL;
    }

    // ---- IPersistStream. Without it the taskbar does not keep us until the next start.

    STDMETHODIMP GetClassID(CLSID* out) { if (!out) return E_POINTER; *out = CLSID_Toolbar; return S_OK; }
    STDMETHODIMP IsDirty() { return S_FALSE; }
    STDMETHODIMP Load(IStream*) { return S_OK; }
    STDMETHODIMP Save(IStream*, BOOL) { return S_OK; }
    STDMETHODIMP GetSizeMax(ULARGE_INTEGER* n) { if (!n) return E_POINTER; n->QuadPart = 0; return S_OK; }

    // ---- IInputObject: the keyboard is not for us

    STDMETHODIMP UIActivateIO(BOOL, MSG*) { return S_FALSE; }
    STDMETHODIMP HasFocusIO() { return S_FALSE; }
    STDMETHODIMP TranslateAcceleratorIO(MSG*) { return S_FALSE; }

private:
    int S(int n) const { return MulDiv(n, dpi, 96); }
    bool Has(int flag) const { return (state.flags & flag) != 0; }

    int Columns() const {
        RECT rc = { 0, 0, 0, 0 };
        if (window) GetClientRect(window, &rc);
        int n = vertical ? rc.right / S(24) : (int)BUTTONS;
        return n < 1 ? 1 : n > BUTTONS ? (int)BUTTONS : n;
    }
    int Rows() const { return (BUTTONS + Columns() - 1) / Columns(); }

    RECT Place(int button) const {
        RECT rc = { 0, 0, 0, 0 };
        GetClientRect(window, &rc);
        int columns = Columns(), w = S(24), h = vertical ? S(24) : rc.bottom;
        int x = (vertical ? (rc.right - columns * w) / 2 : S(2)) + button % columns * w, y = button / columns * h;
        RECT r = { x, y, x + w, y + h };
        return r;
    }

    Button At(LPARAM lp) const {
        POINT p = { GET_X_LPARAM(lp), GET_Y_LPARAM(lp) };
        for (int i = 0; i < BUTTONS; i++) { RECT r = Place(i); if (PtInRect(&r, p)) return (Button)i; }
        return NONE;
    }

    bool Works(int button) const {
        switch (button) {
        case OPEN: return true;
        case STOP: case PREVIOUS: return Has(TOOLBAR_VIDEO);
        case TOGGLE: return Has(TOOLBAR_CAN_TOGGLE);
        case NEXT: return Has(TOOLBAR_HAS_NEXT);
        }
        return false;
    }

    void Redraw() { if (window) InvalidateRect(window, NULL, FALSE); }

    void FreeLook() {
        if (font) DeleteObject(font);
        if (bold) DeleteObject(bold);
        if (icon) DestroyIcon(icon);
        font = bold = NULL;
        icon = NULL;
    }

    void MakeLook() {
        FreeLook();
        dpi = DpiOf(window);
        NONCLIENTMETRICSW nm;
        ZeroMemory(&nm, sizeof nm);
        nm.cbSize = sizeof nm;
        if (SystemParametersInfoW(SPI_GETNONCLIENTMETRICS, sizeof nm, &nm, 0)) {
            nm.lfMessageFont.lfHeight = MulDiv(nm.lfMessageFont.lfHeight, dpi, SystemDpi());
            font = CreateFontIndirectW(&nm.lfMessageFont);
            nm.lfMessageFont.lfWeight = FW_BOLD;
            bold = CreateFontIndirectW(&nm.lfMessageFont);
        }
        icon = (HICON)LoadImageW(g_inst, MAKEINTRESOURCEW(1), IMAGE_ICON, S(16), S(16), 0);
    }

    // Asks the taskbar to call GetBandInfo again.
    void SizeChanged() {
        IOleCommandTarget* t = NULL;
        if (!site || FAILED(site->QueryInterface(IID_IOleCommandTarget, (void**)&t)) || !t) return;
        VARIANTARG v;
        VariantInitLong(&v, (LONG)id);
        t->Exec(&IID_IDeskBand /* also CGID_DeskBand */, DBID_BANDINFOCHANGED, 0, &v, NULL);
        t->Release();
    }
    static void VariantInitLong(VARIANTARG* v, LONG n) { ZeroMemory(v, sizeof *v); v->vt = VT_I4; v->lVal = n; }

    // Out of the taskbar, as if the user had taken the check mark off in its menu.
    void Leave() {
        IBandSite* s = NULL;
        IServiceProvider* p = NULL;
        if (!site) return;
        if (FAILED(site->QueryInterface(IID_IBandSite, (void**)&s))) s = NULL;
        if (!s && SUCCEEDED(site->QueryInterface(IID_IServiceProvider, (void**)&p)) && p) {
            if (FAILED(p->QueryService(IID_IBandSite, IID_IBandSite, (void**)&s))) s = NULL;
            p->Release();
        }
        if (!s) return;
        s->RemoveBand(id);
        s->Release();
    }

    // ---- what TubeXPerience says

    static bool IsApp(HWND h) {
        wchar_t b[40];
        return h && IsWindow(h) && GetClassNameW(h, b, 40) && !lstrcmpW(b, TOOLBAR_APP);
    }

    void Tell(int what, LPARAM number = 0) { if (IsApp(app)) PostMessageW(app, g_message, what, number); }

    void Greet() {
        HWND h = NULL;
        while ((h = FindWindowExW(NULL, h, TOOLBAR_APP, NULL)) != NULL) PostMessageW(h, g_message, TOOLBAR_HELLO, (LPARAM)window);
    }

    void Heard(HWND from, const COPYDATASTRUCT* c) {
        ToolbarState s;
        // A newer TubeXPerience may say more than we know.
        if (!c || c->dwData != TOOLBAR_STATE || c->cbData < sizeof s || !c->lpData || !IsApp(from)) return;
        CopyMemory(&s, c->lpData, sizeof s);
        s.title[sizeof s.title / sizeof *s.title - 1] = 0;
        s.channel[sizeof s.channel / sizeof *s.channel - 1] = 0;
        // With two of them open, the one that plays something counts.
        if (from != app && IsApp(app) && (Has(TOOLBAR_VIDEO) || !(s.flags & TOOLBAR_VIDEO))) return;
        app = from;
        if (!(s.flags & TOOLBAR_RUNS)) { Forget(); Greet(); return; }
        int before = state.flags;
        bool panelNew = (before ^ s.flags) & TOOLBAR_VIDEO || lstrcmpW(s.title, state.title) || lstrcmpW(s.channel, state.channel);
        state = s;
        SetTimer(window, TIMER_ALIVE, ALIVE_MS, NULL);
        if (before != s.flags) Redraw();
        if (!panel) return;
        if (panelNew && !drag) PlacePanel();
        InvalidateRect(panel, NULL, FALSE);
    }

    void Forget() {
        app = NULL;
        ZeroMemory(&state, sizeof state);
        KillTimer(window, TIMER_ALIVE);
        HidePanel();
        Redraw();
    }

    void Press(Button b) {
        if (!Works(b)) return;
        if (b == OPEN && !IsApp(app)) {
            app = NULL;
            StartProgram();
            return;
        }
        if (b == OPEN) {
            DWORD process = 0;         // Windows only lets the one that was clicked bring a window to the front
            GetWindowThreadProcessId(app, &process);
            AllowSetForegroundWindow(process);
            HidePanel();
        }
        static const int SAYS[BUTTONS] = { TOOLBAR_OPEN, TOOLBAR_STOP, TOOLBAR_PREVIOUS, TOOLBAR_TOGGLE, TOOLBAR_NEXT };
        Tell(SAYS[b]);
    }

    void Paint(HDC to) {
        RECT rc;
        GetClientRect(window, &rc);
        Canvas c(to, rc.right, rc.bottom);
        if (!c.ok()) return;
        bool light;                    // what is behind the buttons
        if (glass) {                   // nothing at all lets the taskbar show through
            ZeroMemory(c.bits, c.w * c.h * 4);
            light = LightTaskbar();
        } else {
            FillRect(c.dc, &rc, GetSysColorBrush(COLOR_BTNFACE));
            DrawThemeParentBackground(window, c.dc, &rc);
            GdiFlush();
            int sum = 0, n = 0;
            for (int x = 0; x < c.w; x += 4, n++) {
                DWORD p = c.bits[c.h / 2 * c.w + x];
                sum += ((p >> 16 & 255) * 77 + (p >> 8 & 255) * 150 + (p & 255) * 29) >> 8;
            }
            light = n && sum / n > 150;
        }
        DWORD ink = light ? 0x000000 : 0xFFFFFF;
        for (int i = 0; i < BUTTONS; i++) {
            RECT r = Place(i);
            bool works = Works(i);
            if (works && hot == i && (held == NONE || held == i)) {
                RECT b = r;
                InflateRect(&b, -S(1), vertical ? -S(1) : -S(2));
                for (int y = b.top; y < b.bottom; y++) for (int x = b.left; x < b.right; x++) c.blend(x, y, ink, held == i ? 90 : 45);
            }
            int size = i == OPEN ? S(16) : i == TOGGLE ? S(14) : S(11);
            int x = (r.left + r.right - size) / 2, y = (r.top + r.bottom - size) / 2;
            if (i == OPEN) {
                if (icon) DrawIconEx(c.dc, x, y, icon, size, size, 0, NULL, DI_NORMAL);
                GdiFlush();
                continue;
            }
            bool pause = Has(TOOLBAR_PLAYING);
            if (!light) DrawSign(c, (Button)i, pause, x + 1, y + 1, size, 0x000000, works ? 110 : 40);     // a shadow, for light glass
            DrawSign(c, (Button)i, pause, x, y, size, ink, works ? 255 : 90);
        }
        BitBlt(to, 0, 0, c.w, c.h, c.dc, 0, 0, SRCCOPY);
    }

    // ---- the panel

    void HidePanel() {
        if (panel) DestroyWindow(panel);       // PanelProc clears it
        came = left = 0;
        drag = DRAG_NONE;
    }

    const wchar_t* PanelTitle() const {
        return Has(TOOLBAR_VIDEO) ? state.title : Has(TOOLBAR_RUNS) ? L"No video is playing" : L"Click the television to start TubeXPerience";
    }

    void Measure() {
        HDC dc = GetDC(window);
        HGDIOBJ was = SelectObject(dc, font ? font : (HFONT)GetStockObject(DEFAULT_GUI_FONT));
        TEXTMETRICW tm;
        GetTextMetricsW(dc, &tm);
        lineH = tm.tmHeight;
        if (bold) SelectObject(dc, bold);
        panelW = S(300);
        RECT r = { 0, 0, panelW - 2 * S(10), 0 };
        DrawTextW(dc, PanelTitle(), -1, &r, DT_CALCRECT | DT_WORDBREAK | DT_NOPREFIX | DT_EDITCONTROL);
        titleH = r.bottom > 2 * lineH + S(2) ? 2 * lineH + S(2) : r.bottom;
        SelectObject(dc, was);
        ReleaseDC(window, dc);
        panelH = S(8) + titleH + S(8);
        if (Has(TOOLBAR_VIDEO)) panelH += (state.channel[0] ? lineH + S(2) : 0) + S(8) + 2 * (lineH + S(8));
    }

    // The room for the line with the position or the volume.
    RECT Track(Drag what) const {
        int row = lineH + S(8), y = panelH - S(8) - (what == DRAG_SEEK ? 2 : 1) * row;
        RECT r = { S(10), y, panelW - S(10), y + row };
        InflateRect(&r, -S(52), 0);
        return r;
    }

    void PlacePanel() {
        Measure();
        RECT b, t;
        GetWindowRect(window, &b);
        GetWindowRect(GetAncestor(window, GA_ROOT), &t);
        MONITORINFO mi;
        ZeroMemory(&mi, sizeof mi);
        mi.cbSize = sizeof mi;
        if (!GetMonitorInfoW(MonitorFromWindow(window, MONITOR_DEFAULTTONEAREST), &mi)) return;
        const RECT& m = mi.rcMonitor;
        int x, y;
        if (t.right - t.left >= t.bottom - t.top) {
            x = (b.left + b.right - panelW) / 2;
            y = (t.top + t.bottom) / 2 < (m.top + m.bottom) / 2 ? t.bottom + S(2) : t.top - panelH - S(2);
        } else {
            x = (t.left + t.right) / 2 < (m.left + m.right) / 2 ? t.right + S(2) : t.left - panelW - S(2);
            y = (b.top + b.bottom - panelH) / 2;
        }
        if (x + panelW > m.right) x = m.right - panelW;
        if (y + panelH > m.bottom) y = m.bottom - panelH;
        if (x < m.left) x = m.left;
        if (y < m.top) y = m.top;
        if (!panel) CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_TOPMOST | WS_EX_NOACTIVATE, PANEL_CLASS, L"", WS_POPUP, x, y, panelW, panelH, window, NULL, g_inst, this);
        if (panel) SetWindowPos(panel, HWND_TOPMOST, x, y, panelW, panelH, SWP_NOACTIVATE | SWP_SHOWWINDOW);
    }

    static void Fill(HDC dc, int l, int t, int r, int b, COLORREF color) {
        RECT rc = { l, t, r, b };
        SetBkColor(dc, color);
        if (r > l && b > t) ExtTextOutW(dc, 0, 0, ETO_OPAQUE, &rc, L"", 0, NULL);
    }

    void DrawTrack(HDC dc, Drag what, int at, int most, COLORREF line, COLORREF ink) {
        RECT r = Track(what);
        int y = (r.top + r.bottom) / 2, x = r.left + (most > 0 ? MulDiv(r.right - r.left, at < 0 ? 0 : at > most ? most : at, most) : 0);
        Fill(dc, r.left, y - S(2), r.right, y + S(2), line);
        Fill(dc, r.left, y - S(2), x, y + S(2), what == DRAG_SEEK ? RGB(214, 32, 32) : ink);
        if (most > 0) Fill(dc, x - S(3), y - S(7), x + S(3), y + S(7), ink);
    }

    void PaintPanel(HDC to) {
        Canvas c(to, panelW, panelH);
        if (!c.ok()) return;
        bool dark = Has(TOOLBAR_DARK);
        COLORREF back = dark ? RGB(43, 43, 43) : GetSysColor(COLOR_WINDOW), ink = dark ? RGB(240, 240, 240) : GetSysColor(COLOR_WINDOWTEXT);
        COLORREF faint = RGB((GetRValue(ink) * 2 + GetRValue(back)) / 3, (GetGValue(ink) * 2 + GetGValue(back)) / 3, (GetBValue(ink) * 2 + GetBValue(back)) / 3);
        COLORREF line = dark ? RGB(90, 90, 90) : GetSysColor(COLOR_BTNSHADOW);
        Fill(c.dc, 0, 0, panelW, panelH, line);
        Fill(c.dc, 1, 1, panelW - 1, panelH - 1, back);
        SetBkMode(c.dc, TRANSPARENT);
        SetTextColor(c.dc, ink);
        HGDIOBJ was = SelectObject(c.dc, bold ? bold : (HFONT)GetStockObject(DEFAULT_GUI_FONT));
        int y = S(8);
        RECT r = { S(10), y, panelW - S(10), y + titleH };
        DrawTextW(c.dc, PanelTitle(), -1, &r, DT_WORDBREAK | DT_NOPREFIX | DT_END_ELLIPSIS | DT_EDITCONTROL);
        if (font) SelectObject(c.dc, font);
        if (Has(TOOLBAR_VIDEO)) {
            SetTextColor(c.dc, faint);
            SetRect(&r, S(10), y + titleH + S(2), panelW - S(10), y + titleH + S(2) + lineH);
            DrawTextW(c.dc, state.channel, -1, &r, DT_SINGLELINE | DT_NOPREFIX | DT_END_ELLIPSIS);
            int pos = drag == DRAG_SEEK ? dragTo : state.pos, volume = drag == DRAG_VOLUME ? dragTo : state.volume;
            wchar_t b[32];
            RECT t = Track(DRAG_SEEK);
            DrawTrack(c.dc, DRAG_SEEK, pos, Has(TOOLBAR_CAN_SEEK) ? state.length : 0, line, ink);
            SetBkMode(c.dc, TRANSPARENT);
            Clock(pos, b);
            SetRect(&r, S(10), t.top, t.left, t.bottom);
            DrawTextW(c.dc, Has(TOOLBAR_LIVE) ? L"Live" : b, -1, &r, DT_SINGLELINE | DT_VCENTER);
            if (!Has(TOOLBAR_LIVE) && state.length > 0) {
                Clock(state.length, b);
                SetRect(&r, t.right, t.top, panelW - S(10), t.bottom);
                DrawTextW(c.dc, b, -1, &r, DT_SINGLELINE | DT_VCENTER | DT_RIGHT);
            }
            t = Track(DRAG_VOLUME);
            DrawTrack(c.dc, DRAG_VOLUME, volume, 100, line, ink);
            SetBkMode(c.dc, TRANSPARENT);
            SetRect(&r, S(10), t.top, t.left, t.bottom);
            DrawTextW(c.dc, L"Volume", -1, &r, DT_SINGLELINE | DT_VCENTER);
            wsprintfW(b, L"%d%%", volume);
            SetRect(&r, t.right, t.top, panelW - S(10), t.bottom);
            DrawTextW(c.dc, b, -1, &r, DT_SINGLELINE | DT_VCENTER | DT_RIGHT);
        }
        SelectObject(c.dc, was);
        BitBlt(to, 0, 0, panelW, panelH, c.dc, 0, 0, SRCCOPY);
    }

    void DragTo(int x) {
        RECT r = Track(drag);
        int most = drag == DRAG_SEEK ? state.length : 100, w = r.right - r.left;
        int to = w > 0 ? MulDiv(x - r.left, most, w) : 0;
        dragTo = to < 0 ? 0 : to > most ? most : to;
        if (drag == DRAG_VOLUME) Tell(TOOLBAR_VOLUME, dragTo);
        InvalidateRect(panel, NULL, FALSE);
    }

    // Runs while the pointer is on the toolbar or the panel is open.
    void Hover() {
        POINT p;
        GetCursorPos(&p);
        HWND at = WindowFromPoint(p);
        DWORD now = GetTickCount();
        if (at != window && hot != NONE) { hot = NONE; Redraw(); }
        if (at == window || (panel && at == panel) || drag) {
            left = 0;
            if (!came) came = now;
            if (!panel && held == NONE && now - came >= REST_MS) PlacePanel();
            return;
        }
        if (!left) left = now;
        if (panel && now - left < GONE_MS) return;
        HidePanel();
        KillTimer(window, TIMER_HOVER);
    }

public:
    LRESULT OnBand(HWND h, UINT m, WPARAM wp, LPARAM lp) {
        if (m == g_message && g_message) {
            if (wp == TOOLBAR_LEAVE) Leave();
            return 0;
        }
        switch (m) {
        case WM_NCCREATE: window = h; break;
        case WM_CREATE:
            MakeLook();
            Greet();
            return 0;
        case WM_DESTROY:
            HidePanel();
            KillTimer(h, TIMER_HOVER);
            KillTimer(h, TIMER_ALIVE);
            return 0;
        case WM_COPYDATA:
            Heard((HWND)wp, (const COPYDATASTRUCT*)lp);
            return TRUE;
        case WM_ERASEBKGND: return 1;
        case WM_PAINT: {
            PAINTSTRUCT ps;
            HDC dc = BeginPaint(h, &ps);
            if (dc) Paint(dc);
            EndPaint(h, &ps);
            return 0;
        }
        case WM_PRINTCLIENT: Paint((HDC)wp); return 0;
        case WM_SIZE:
            Redraw();
            if (vertical && Rows() != rows) PostMessageW(h, WM_BAND_CHANGED, 0, 0);
            return 0;
        case WM_BAND_CHANGED: SizeChanged(); return 0;
        case WM_THEMECHANGED: case WM_SYSCOLORCHANGE: case WM_MOVE:
            Redraw();
            break;
        case WM_SETTINGCHANGE: case 0x02E3:    // WM_DPICHANGED_AFTERPARENT
            HidePanel();
            MakeLook();
            Redraw();
            PostMessageW(h, WM_BAND_CHANGED, 0, 0);
            break;
        case WM_MOUSEACTIVATE: return MA_NOACTIVATE;   // the window that is being used stays the active one
        case WM_MOUSEMOVE: {
            Button b = At(lp);
            if (b != hot) { hot = b; Redraw(); }
            SetTimer(h, TIMER_HOVER, HOVER_MS, NULL);
            return 0;
        }
        case WM_LBUTTONDOWN: case WM_LBUTTONDBLCLK:
            held = At(lp);
            if (held != NONE) { SetCapture(h); Redraw(); }
            return 0;
        case WM_LBUTTONUP: {
            Button b = held;
            held = NONE;
            if (b == NONE) return 0;
            ReleaseCapture();
            Redraw();
            if (At(lp) == b) Press(b);
            return 0;
        }
        case WM_RBUTTONDOWN:           // the menu of the taskbar follows
            HidePanel();
            KillTimer(h, TIMER_HOVER);
            break;
        case WM_CAPTURECHANGED: held = NONE; Redraw(); return 0;
        case WM_TIMER:
            if (wp == TIMER_HOVER) Hover();
            if (wp == TIMER_ALIVE && !IsApp(app)) { Forget(); Greet(); }       // it has crashed, or was ended
            return 0;
        }
        return DefWindowProcW(h, m, wp, lp);
    }

    LRESULT OnPanel(HWND h, UINT m, WPARAM wp, LPARAM lp) {
        switch (m) {
        case WM_NCCREATE: panel = h; break;
        case WM_ERASEBKGND: return 1;
        case WM_PAINT: {
            PAINTSTRUCT ps;
            HDC dc = BeginPaint(h, &ps);
            if (dc) PaintPanel(dc);
            EndPaint(h, &ps);
            return 0;
        }
        case WM_MOUSEACTIVATE: return MA_NOACTIVATE;
        case WM_LBUTTONDOWN: {
            POINT p = { GET_X_LPARAM(lp), GET_Y_LPARAM(lp) };
            RECT seek = Track(DRAG_SEEK), volume = Track(DRAG_VOLUME);
            InflateRect(&seek, S(4), 0);
            InflateRect(&volume, S(4), 0);
            Drag d = !Has(TOOLBAR_VIDEO) ? DRAG_NONE : PtInRect(&volume, p) ? DRAG_VOLUME :
                     PtInRect(&seek, p) && Has(TOOLBAR_CAN_SEEK) && state.length > 0 ? DRAG_SEEK : DRAG_NONE;
            if (!d) return 0;
            SetCapture(h);
            drag = d;
            DragTo(p.x);
            return 0;
        }
        case WM_MOUSEMOVE: if (drag) DragTo(GET_X_LPARAM(lp)); return 0;
        case WM_LBUTTONUP:
            if (!drag) return 0;
            DragTo(GET_X_LPARAM(lp));
            if (drag == DRAG_SEEK) { Tell(TOOLBAR_SEEK, dragTo); state.pos = dragTo; }
            else state.volume = dragTo;        // so that the line does not jump back until TubeXPerience answers
            drag = DRAG_NONE;
            ReleaseCapture();
            return 0;
        case WM_CAPTURECHANGED:
            if (drag) { drag = DRAG_NONE; InvalidateRect(h, NULL, FALSE); }
            return 0;
        }
        return DefWindowProcW(h, m, wp, lp);
    }

    void BandGone() { window = NULL; }
    void PanelGone() { panel = NULL; }
};

// The object has to outlive whatever its window is doing: Leave() makes the taskbar let go of it.
static LRESULT CALLBACK BandProc(HWND h, UINT m, WPARAM wp, LPARAM lp) {
    if (m == WM_NCCREATE) SetWindowLongPtrW(h, GWLP_USERDATA, (LONG_PTR)((CREATESTRUCTW*)lp)->lpCreateParams);
    Band* b = (Band*)GetWindowLongPtrW(h, GWLP_USERDATA);
    if (!b) return DefWindowProcW(h, m, wp, lp);
    if (m == WM_NCDESTROY) {
        SetWindowLongPtrW(h, GWLP_USERDATA, 0);
        b->BandGone();
        return DefWindowProcW(h, m, wp, lp);
    }
    b->AddRef();
    LRESULT r = b->OnBand(h, m, wp, lp);
    b->Release();
    return r;
}

static LRESULT CALLBACK PanelProc(HWND h, UINT m, WPARAM wp, LPARAM lp) {
    if (m == WM_NCCREATE) SetWindowLongPtrW(h, GWLP_USERDATA, (LONG_PTR)((CREATESTRUCTW*)lp)->lpCreateParams);
    Band* b = (Band*)GetWindowLongPtrW(h, GWLP_USERDATA);
    if (!b) return DefWindowProcW(h, m, wp, lp);
    if (m == WM_NCDESTROY) {
        SetWindowLongPtrW(h, GWLP_USERDATA, 0);
        b->PanelGone();
        return DefWindowProcW(h, m, wp, lp);
    }
    return b->OnPanel(h, m, wp, lp);
}

// ---------------------------------------------------------------- the DLL

class Factory : public IClassFactory {
public:
    STDMETHODIMP QueryInterface(REFIID iid, void** out) {
        if (!out) return E_POINTER;
        *out = iid == IID_IUnknown || iid == IID_IClassFactory ? this : NULL;
        return *out ? S_OK : E_NOINTERFACE;
    }
    STDMETHODIMP_(ULONG) AddRef() { return 2; }        // there is only this one, and it is never freed
    STDMETHODIMP_(ULONG) Release() { return 1; }
    STDMETHODIMP CreateInstance(IUnknown* outer, REFIID iid, void** out) {
        if (!out) return E_POINTER;
        *out = NULL;
        if (outer) return CLASS_E_NOAGGREGATION;
        Band* b = new Band;
        if (!b) return E_OUTOFMEMORY;
        HRESULT hr = b->QueryInterface(iid, out);
        b->Release();
        return hr;
    }
    STDMETHODIMP LockServer(BOOL lock) {
        if (lock) InterlockedIncrement(&g_objects); else InterlockedDecrement(&g_objects);
        return S_OK;
    }
};
static Factory g_factory;

extern "C" HRESULT WINAPI DllGetClassObject(REFCLSID clsid, REFIID iid, void** out) {
    if (!out) return E_POINTER;
    *out = NULL;
    return clsid == CLSID_Toolbar ? g_factory.QueryInterface(iid, out) : CLASS_E_CLASSNOTAVAILABLE;
}

extern "C" HRESULT WINAPI DllCanUnloadNow() { return g_objects ? S_FALSE : S_OK; }

extern "C" BOOL WINAPI DllMain(HINSTANCE inst, DWORD why, void* ending) {
    if (why == DLL_PROCESS_ATTACH) {
        g_inst = inst;
        DisableThreadLibraryCalls(inst);
        g_message = RegisterWindowMessageW(TOOLBAR_MESSAGE);
    }
    if (why == DLL_PROCESS_DETACH && !ending) {        // or the next copy would find classes whose code is gone
        UnregisterClassW(TOOLBAR_CLASS, inst);
        UnregisterClassW(PANEL_CLASS, inst);
    }
    return TRUE;
}

// What the compiler asks for in place of a C++ library.
extern "C" void __cxa_pure_virtual() { ExitThread(3); }
