// The lists are moved by the graphics card while they scroll smoothly. Included once, by main.cpp, before smooth.h.
//
// On some PCs Windows is slow to pass on what was drawn into a window in the usual way, and scrolling is uneven
// although each step is ready in time. Web browsers don't draw that way: they have the card put a picture together
// and hand it over whole. Here a window of its own, which lets the mouse through, lies over the list for as long as it
// scrolls. The list stays as it is: what WM_PAINT would copy to the window goes to a picture in the card's memory
// (CardPut), and what ScrollWindowEx would move there, the card moves (MoveRows). A moment after the last step the list
// draws itself as usual and the window over it goes away.
//
// The card has room for two pictures that wait for their turn, so a step that is late by less than that is not seen. While
// the lists move, it is the card that says when the next step is due, see FrameThread: each picture of the monitor gets
// exactly one step, and what changes in between is shown together with the next one.
//
// Since Windows 8, with more than two processors. Everywhere else, or if anything fails, all stays as it was.

#include <d3d11.h>
#include <dxgi1_3.h>

enum { CARD_REST = 400, CARD_LISTS = 4, CARD_MOST = 6, CARD_QUEUE = 2 };
struct CardView {
    HWND of, h;                        // the list, and the window over it
    int w, high;
    IDXGISwapChain1* chain;
    HANDLE ready;                      // counts how many pictures the card has room for. Each one needs a wait
    volatile LONG waited;              // FrameThread has done that for the next picture
    ID3D11Texture2D *now, *spare;      // what the list looks like, and room for moving it
    ID3D11Texture2D* page;             // for the last two only, see mover.h
    bool on, due, shown;               // due: there is something new to be seen
    UINT presents, refreshes;          // for the log, see CardShow
};
static CardView g_cards[CARD_MOST];   // those of the lists and the task pane, then those of what slides in and out

// The task pane or the panel next to the video while it slides in or out, see mover.h.
struct Mover {
    HWND what;                         // the window that it stands for
    CardView* v;
    RECT area;                         // its place when all of it is there, in the main window
    SIZE main;                         // size of the main window, for which that is right
    bool on, again;                    // again: what it shows is new
    int steps, longest;                // for the log, in microseconds
    LONGLONG last;
};
static Mover g_movePane, g_moveSide;

static ID3D11Device* g_gpu;
static ID3D11DeviceContext* g_gpuDo;
static volatile LONG g_cardState;      // 0 not asked for, 1 on its way, 2 ready, 3 not possible
static CardView* volatile g_cardPace;  // whose card says when the next step is due, NULL for none
static bool g_cardLeaves;              // WM_PAINT is for the window alone, nothing looks different
static wchar_t g_cardName[128];
static HRESULT g_cardWhy;
static struct { int pictures, held; } g_cardSeen;      // for the log: shown by the monitor, and for longer than they should

static int WindowsVersion();           // see ytdlp.h
static bool SideGoes();                // see side.h
static void MoversEnd();               // see mover.h
static bool OneProcessor();

template <class T> static void Drop(T*& p) { if (p) p->Release(); p = NULL; }

// Takes up to a few tenths of a second, so it is not done by the window.
static DWORD WINAPI CardThread(void*) {
    HMODULE dll = LoadLibraryW(L"d3d11.dll");
    PFN_D3D11_CREATE_DEVICE create = dll ? (PFN_D3D11_CREATE_DEVICE)(void*)GetProcAddress(dll, "D3D11CreateDevice") : NULL;
    D3D_FEATURE_LEVEL level;
    HRESULT hr = !create ? E_NOTIMPL : create(NULL, D3D_DRIVER_TYPE_HARDWARE, NULL, 0, NULL, 0, D3D11_SDK_VERSION, &g_gpu, &level, &g_gpuDo);
    IDXGIDevice1* dxgi = NULL;
    IDXGIAdapter* adapter = NULL;
    if (SUCCEEDED(hr)) hr = g_gpu->QueryInterface(__uuidof(IDXGIDevice1), (void**)&dxgi);
    if (SUCCEEDED(hr)) { dxgi->SetMaximumFrameLatency(CARD_QUEUE); hr = dxgi->GetAdapter(&adapter); }
    DXGI_ADAPTER_DESC d;
    if (SUCCEEDED(hr)) hr = adapter->GetDesc(&d);
    if (SUCCEEDED(hr)) {
        lstrcpynW(g_cardName, d.Description, 128);
        if (d.VendorId == 0x1414) hr = E_NOTIMPL;      // Windows' own stand-in for a card: the processor does it all
    }
    Drop(adapter);
    Drop(dxgi);
    g_cardWhy = hr;
    InterlockedExchange(&g_cardState, SUCCEEDED(hr) ? 2 : 3);
    return 0;
}

// wanted: the lists scroll smoothly, and the ini does not say otherwise.
static void CardStart(bool wanted) {
    if (!wanted || g_cardState || OneProcessor() || WindowsVersion() < 0x0602) return;
    g_cardState = 1;
    HANDLE th = CreateThread(NULL, 0, CardThread, NULL, 0, NULL);
    if (th) CloseHandle(th); else g_cardState = 3;
}

static CardView* CardOf(HWND list) {
    for (int i = 0; i < CARD_LISTS; i++) if (g_cards[i].on && g_cards[i].of == list) return &g_cards[i];
    return NULL;
}

// Waits until Windows has shown what was drawn so far. What is below a window of the card must be there before that window
// goes, or the old picture below it is seen for a moment.
static void WaitShown() {
    static HRESULT (WINAPI *flush)();
    static bool asked;
    if (!asked) {
        asked = true;
        if (HMODULE dwm = LoadLibraryW(L"dwmapi.dll")) flush = (HRESULT (WINAPI*)())(void*)GetProcAddress(dwm, "DwmFlush");
    }
    GdiFlush();
    if (flush) flush();
}

// The list draws itself again, and then the window over it goes away.
static void CardLeave(HWND list, bool draw = true) {
    CardView* v = CardOf(list);
    if (!v) return;
    if (draw) UpdateWindow(list);      // what is new since the last step
    bool seen = v->shown;
    v->on = v->due = v->shown = false;
    if (g_cardPace == v) g_cardPace = NULL;
    KillTimer(v->h, 1);
    InvalidateRect(list, NULL, FALSE);
    g_cardLeaves = true;
    if (draw) UpdateWindow(list);
    if (draw && seen) WaitShown(); else GdiFlush();
    SetWindowPos(v->h, NULL, 0, 0, 0, 0, SWP_HIDEWINDOW | SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE | SWP_NOREDRAW);
    // Once more, should the first time have been cut off where the window was.
    InvalidateRect(list, NULL, FALSE);
    if (draw) UpdateWindow(list);
    g_cardLeaves = false;
}

static void CardFails(const wchar_t* what, HRESULT hr) {
    if (g_cardState == 3) return;
    g_cardState = 3;
    wchar_t s[200];
    wsprintfW(s, L"The graphics card no longer moves the lists: %s, %08lX", what, hr);
    Log(s);
    for (int i = 0; i < CARD_LISTS; i++) CardLeave(g_cards[i].of);
    MoversEnd();
}

static LRESULT CALLBACK CardProc(HWND h, UINT m, WPARAM wp, LPARAM lp) {
    switch (m) {
    case WM_NCHITTEST: return HTTRANSPARENT;
    case WM_ERASEBKGND: return 1;
    case WM_PAINT: ValidateRect(h, NULL); return 0;
    case WM_TIMER:
        // A panel that is on its way out does not draw itself any more.
        if (GetParent(h) && !SideGoes()) CardLeave(GetParent(h));
        return 0;
    }
    return DefWindowProcW(h, m, wp, lp);
}

// Makes the window over a list and the pictures for it, in the list's size.
static HRESULT CardMake(CardView* v, int w, int high) {
    HRESULT hr = S_OK;
    if (!v->h) {
        static ATOM cls;
        WNDCLASSW wc;
        ZeroMemory(&wc, sizeof wc);
        wc.hInstance = g_inst;
        wc.lpfnWndProc = CardProc;
        wc.lpszClassName = L"TxpCard";
        if (!cls) cls = RegisterClassW(&wc);
        v->h = CreateWindowExW(WS_EX_NOPARENTNOTIFY, L"TxpCard", L"", WS_CHILD | WS_DISABLED, 0, 0, w, high, v->of, NULL, g_inst, NULL);
        if (!v->h) return E_FAIL;
    }
    SetWindowPos(v->h, NULL, 0, 0, w, high, SWP_NOZORDER | SWP_NOACTIVATE | SWP_NOREDRAW);
    Drop(v->now);
    Drop(v->spare);
    Drop(v->page);
    UINT flags = DXGI_SWAP_CHAIN_FLAG_FRAME_LATENCY_WAITABLE_OBJECT;
    if (v->chain) hr = v->chain->ResizeBuffers(0, w, high, DXGI_FORMAT_UNKNOWN, v->ready ? flags : 0);
    else {
        IDXGIDevice* dxgi = NULL;
        IDXGIAdapter* adapter = NULL;
        IDXGIFactory2* factory = NULL;
        hr = g_gpu->QueryInterface(__uuidof(IDXGIDevice), (void**)&dxgi);
        if (SUCCEEDED(hr)) hr = dxgi->GetAdapter(&adapter);
        if (SUCCEEDED(hr)) hr = adapter->GetParent(__uuidof(IDXGIFactory2), (void**)&factory);
        if (SUCCEEDED(hr)) {
            DXGI_SWAP_CHAIN_DESC1 d;
            ZeroMemory(&d, sizeof d);
            d.Width = w;
            d.Height = high;
            d.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
            d.SampleDesc.Count = 1;
            d.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
            d.BufferCount = 3;
            d.Scaling = DXGI_SCALING_NONE;
            d.SwapEffect = DXGI_SWAP_EFFECT_FLIP_SEQUENTIAL;
            d.AlphaMode = DXGI_ALPHA_MODE_IGNORE;
            d.Flags = flags;
            hr = factory->CreateSwapChainForHwnd(g_gpu, v->h, &d, NULL, NULL, &v->chain);
            IDXGISwapChain2* chain = NULL;
            if (SUCCEEDED(hr) && SUCCEEDED(v->chain->QueryInterface(__uuidof(IDXGISwapChain2), (void**)&chain))) {
                chain->SetMaximumFrameLatency(CARD_QUEUE);
                v->ready = chain->GetFrameLatencyWaitableObject();
                Drop(chain);
            } else if (FAILED(hr)) {                   // Windows 8 does not know that flag yet
                d.Flags = 0;
                hr = factory->CreateSwapChainForHwnd(g_gpu, v->h, &d, NULL, NULL, &v->chain);
            }
            if (SUCCEEDED(hr)) factory->MakeWindowAssociation(v->h, DXGI_MWA_NO_WINDOW_CHANGES | DXGI_MWA_NO_ALT_ENTER);
        }
        Drop(factory);
        Drop(adapter);
        Drop(dxgi);
    }
    D3D11_TEXTURE2D_DESC t;
    ZeroMemory(&t, sizeof t);
    t.Width = w;
    t.Height = high;
    t.MipLevels = t.ArraySize = t.SampleDesc.Count = 1;
    t.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
    t.BindFlags = D3D11_BIND_SHADER_RESOURCE;
    if (SUCCEEDED(hr)) hr = g_gpu->CreateTexture2D(&t, NULL, &v->now);
    if (SUCCEEDED(hr)) hr = g_gpu->CreateTexture2D(&t, NULL, &v->spare);
    if (SUCCEEDED(hr) && v >= g_cards + CARD_LISTS) hr = g_gpu->CreateTexture2D(&t, NULL, &v->page);
    v->w = SUCCEEDED(hr) ? w : 0;
    v->high = high;
    return hr;
}

// Instead of BitBlt to the window of a list, for the part r of it. x, y: where that is in the picture. False if the card
// does not show this list now.
static bool CardPut(HWND list, const RECT& r, HBITMAP from, int x, int y) {
    CardView* v = CardOf(list);
    if (!v) return false;
    DIBSECTION d;
    RECT all = { 0, 0, v->w, v->high }, c;
    if (!IntersectRect(&c, &r, &all)) return true;
    if (GetObjectW(from, sizeof d, &d) != sizeof d || !d.dsBm.bmBits || d.dsBm.bmBitsPixel != 32) {
        CardFails(L"picture", E_INVALIDARG);
        return false;
    }
    GdiFlush();
    const BYTE* bits = (const BYTE*)d.dsBm.bmBits + (y + c.top - r.top) * d.dsBm.bmWidthBytes + (x + c.left - r.left) * 4;
    D3D11_BOX box = { (UINT)c.left, (UINT)c.top, 0, (UINT)c.right, (UINT)c.bottom, 1 };
    g_gpuDo->UpdateSubresource(v->now, 0, &box, bits, d.dsBm.bmWidthBytes, 0);
    v->due = true;
    return true;
}

static HBITMAP MemoryPicture(HDC dc, int w, int h);

// While nothing moves: makes what the first step would have to wait for.
static void CardPrepare(HWND list) {
    RECT rc;
    GetClientRect(list, &rc);
    if (g_cardState != 2 || CardOf(list) || rc.right < 8 || rc.bottom < 8 || !IsWindowVisible(list)) return;
    for (int i = 0; i < CARD_LISTS; i++) {
        CardView* v = &g_cards[i];
        if (v->of && v->of != list) continue;
        v->of = list;
        HRESULT hr = v->w != rc.right || v->high != rc.bottom ? CardMake(v, rc.right, rc.bottom) : S_OK;
        if (FAILED(hr)) CardFails(L"window", hr);
        return;
    }
}

// Before the first step: takes over what the list looks like.
static void CardEnter(HWND list) {
    RECT rc, seen;
    GetClientRect(list, &rc);
    CardView* v = NULL;
    for (int i = 0; i < CARD_LISTS && !v; i++) if (!g_cards[i].of || g_cards[i].of == list) v = &g_cards[i];
    if (!v || rc.right < 8 || rc.bottom < 8 || !IsWindowVisible(list)) return;
    HDC dc = GetDC(list), mem = CreateCompatibleDC(dc);
    // What is outside of the screen cannot be read.
    bool whole = GetDeviceCaps(dc, BITSPIXEL) == 32 && GetClipBox(dc, &seen) == SIMPLEREGION && EqualRect(&rc, &seen);
    HRESULT hr = S_OK;
    v->of = list;
    if (whole && (v->w != rc.right || v->high != rc.bottom)) hr = CardMake(v, rc.right, rc.bottom);
    HBITMAP picture = whole && SUCCEEDED(hr) ? MemoryPicture(dc, rc.right, rc.bottom) : NULL;
    if (picture) {
        HGDIOBJ old = SelectObject(mem, picture);
        BitBlt(mem, 0, 0, rc.right, rc.bottom, dc, 0, 0, SRCCOPY);
        SelectObject(mem, old);
        v->on = true;
        v->presents = 0;
        CardPut(list, rc, picture, 0, 0);
        DeleteObject(picture);
    }
    DeleteDC(mem);
    ReleaseDC(list, dc);
    static bool said;
    if (FAILED(hr)) CardFails(L"window", hr);
    else if (!said && v->on) { said = true; Log(Str(L"The graphics card moves the lists: ") + g_cardName + (v->ready ? L"" : L", without a signal")); }
}

// Instead of ScrollWindowEx: moves what is in the list by d, and has the rest drawn with the next WM_PAINT.
static void MoveRows(HWND list, int d, bool gliding) {
    static bool said;
    if (g_cardState == 3 && !said && !g_gpuDo) {
        wchar_t s[100];
        wsprintfW(s, L"The graphics card cannot move the lists: %08lX", g_cardWhy);
        Log(s);
        said = true;
    }
    if (gliding && g_cardState == 2 && !CardOf(list)) CardEnter(list);
    CardView* v = CardOf(list);
    if (!v) { ScrollWindowEx(list, 0, d, NULL, NULL, NULL, NULL, SW_INVALIDATE); return; }
    int away = d < 0 ? -d : d;
    RECT r = { 0, 0, v->w, v->high };
    if (away < v->high) {
        D3D11_BOX box = { 0, (UINT)(d < 0 ? away : 0), 0, (UINT)v->w, (UINT)(d < 0 ? v->high : v->high - away), 1 };
        g_gpuDo->CopySubresourceRegion(v->spare, 0, 0, d < 0 ? 0 : away, 0, v->now, 0, &box);
        ID3D11Texture2D* was = v->now;
        v->now = v->spare;
        v->spare = was;
        if (d < 0) r.top = v->high - away; else r.bottom = away;
    }
    v->due = true;
    InvalidateRect(list, &r, FALSE);
}

// Hands over what is new, to be seen with the next picture of the monitor: after each step, and after a WM_PAINT if
// nothing moves. pace: what does, or NULL. had: that one has been shown in this step already.
static void CardShow(CardView* pace, bool had = false) {
    if (pace && !pace->ready) pace = NULL;
    if (pace && !had) pace->due = true;        // also if it did not get any further, or the steps would lose the beat
    for (int i = 0; i < CARD_MOST; i++) {
        CardView* v = &g_cards[i];
        if (!v->on || !v->due) continue;
        v->due = false;
        ID3D11Texture2D* back = NULL;
        HRESULT hr = v->chain->GetBuffer(0, __uuidof(ID3D11Texture2D), (void**)&back);
        if (SUCCEEDED(hr)) {
            if (v->ready && !InterlockedExchange(&v->waited, 0)) WaitForSingleObject(v->ready, 50);
            g_gpuDo->CopyResource(back, v->now);
            Drop(back);
            hr = v->chain->Present(1, 0);
        }
        if (FAILED(hr)) { CardFails(L"showing", hr); return; }
        if (!v->shown) {
            v->shown = true;
            SetWindowPos(v->h, HWND_TOP, 0, 0, 0, 0, SWP_SHOWWINDOW | SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_NOREDRAW);
        }
        // The card counts its pictures and those of the monitor. Both grow alike while every step is seen in its turn.
        DXGI_FRAME_STATISTICS s;
        if (SUCCEEDED(v->chain->GetFrameStatistics(&s)) && s.PresentCount != v->presents) {
            int presents = s.PresentCount - v->presents, refreshes = s.PresentRefreshCount - v->refreshes;
            if (v->presents && presents > 0 && presents < 30 && refreshes < 30) {
                g_cardSeen.pictures += presents;
                if (refreshes > presents) g_cardSeen.held += refreshes - presents;
            }
            v->presents = s.PresentCount;
            v->refreshes = s.PresentRefreshCount;
        }
        if (i < CARD_LISTS) SetTimer(v->h, 1, CARD_REST, NULL);
    }
    g_cardPace = pace && pace->on ? pace : NULL;
}
