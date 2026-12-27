// The filters above the results of a search, and the suggestions below the search box. Part of the window,
// included once, by main.cpp, after pages.h.

// ---------------------------------------------------------------- filters

// What YouTube's website offers since January 2026. Older kinds, such as sorting by date, are accepted but do nothing.
// A live video has no length, so it is with the lengths here.
enum { LENGTH_LIVE = 8 };              // ours, all other numbers are YouTube's
struct FilterChoice { const wchar_t* text; int code; };
static const FilterChoice FILTERS[FILTER_COUNT][5] = {
    { { L"Any date", 0 }, { L"Today", 2 }, { L"This week", 3 }, { L"This month", 4 }, { L"This year", 5 } },
    { { L"Any length", 0 }, { L"Under 3 minutes", 4 }, { L"3 to 20 minutes", 5 }, { L"Over 20 minutes", 2 }, { L"Live now", LENGTH_LIVE } },
    { { L"Most relevant", 0 }, { L"Most popular", 3 }, { NULL, 0 }, { NULL, 0 }, { NULL, 0 } },
};
enum { IDC_FILTER = 240 };             // and the numbers after it
enum { TIMER_FILTER = 70, TIMER_SUGGEST };         // of the main window
enum { FILTER_WAIT_MS = 600, SUGGEST_WAIT_MS = 200, SUGGEST_PAUSE_MS = 30000, MOST_SUGGESTED = 10, MOST_KEPT = 30 };
static HWND g_filter[FILTER_COUNT];
static bool g_filtersShown;

// The filters the way YouTube wants them in its addresses, together with "videos only".
static std::string FilterParams() {
    int date = FILTERS[FILTER_DATE][g_filters.pick[FILTER_DATE]].code, length = FILTERS[FILTER_LENGTH][g_filters.pick[FILTER_LENGTH]].code;
    int order = FILTERS[FILTER_ORDER][g_filters.pick[FILTER_ORDER]].code;
    std::string in, all;
    if (date) { in += '\x08'; in += (char)date; }
    in += "\x10\x01";
    if (length == LENGTH_LIVE) in += "\x40\x01";
    else if (length) { in += '\x18'; in += (char)length; }
    if (order) { all += '\x08'; all += (char)order; }
    all += '\x12';
    all += (char)in.size();
    return Base64(all + in + "\xF0\x01\x01");
}

static bool Filtered() {
    for (int i = 0; i < FILTER_COUNT; i++) if (g_filters.pick[i]) return true;
    return false;
}

static bool FiltersWanted() { return g_searched && g_forVideos && !g_channelOpen && !g_playerView && !g_signing; }

static void CreateFilters() {
    for (int i = 0; i < FILTER_COUNT; i++) {
        g_filter[i] = Child(L"COMBOBOX", L"", CBS_DROPDOWNLIST | WS_VSCROLL | WS_TABSTOP, IDC_FILTER + i);
        for (int k = 0; k < 5 && FILTERS[i][k].text; k++) SendMessageW(g_filter[i], CB_ADDSTRING, 0, (LPARAM)FILTERS[i][k].text);
        SendMessageW(g_filter[i], CB_SETCURSEL, 0, 0);
    }
}

// Returns how much of the height it takes, starting at y. pages: what the row of pages above it takes. If there is
// room at the end of that row, the filters go there.
static int LayoutFilters(int y, int width, int pages) {
    g_filtersShown = FiltersWanted();
    int wide[FILTER_COUNT], all = 0, x = S(8);
    HDC dc = GetDC(g_main);
    HGDIOBJ old = SelectObject(dc, g_font);
    for (int i = 0; i < FILTER_COUNT; i++) {
        wide[i] = 0;
        for (int k = 0; k < 5 && FILTERS[i][k].text; k++) {
            SIZE s;
            GetTextExtentPoint32W(dc, FILTERS[i][k].text, lstrlenW(FILTERS[i][k].text), &s);
            if (s.cx > wide[i]) wide[i] = s.cx;
        }
        wide[i] += GetSystemMetrics(SM_CXVSCROLL) + S(16);
        all += wide[i] + S(6);
    }
    SelectObject(dc, old);
    ReleaseDC(g_main, dc);
    bool beside = pages && PagesRight() + S(8) + all <= width;
    if (beside) { x = PagesRight() + S(8); y -= pages; }
    for (int i = 0; i < FILTER_COUNT; i++) {
        MoveWindow(g_filter[i], x, y + S(1), wide[i], S(220), TRUE);       // the height is for the open list
        x += wide[i] + S(6);
        ShowWindow(g_filter[i], g_filtersShown ? SW_SHOW : SW_HIDE);
    }
    return g_filtersShown && !beside ? PAGE_ROW : 0;
}

// Call it when g_filters has changed, or what the list is.
static void ShowFilters() {
    KillTimer(g_main, TIMER_FILTER);
    for (int i = 0; i < FILTER_COUNT; i++)
        if (SendMessageW(g_filter[i], CB_GETCURSEL, 0, 0) != g_filters.pick[i]) SendMessageW(g_filter[i], CB_SETCURSEL, g_filters.pick[i], 0);
    if (FiltersWanted() != g_filtersShown) Layout();
}

static bool IsFilter(HWND h) {
    for (int i = 0; i < FILTER_COUNT; i++) if (h == g_filter[i]) return true;
    return false;
}

static bool FilterOpen() {
    for (int i = 0; i < FILTER_COUNT; i++) if (SendMessageW(g_filter[i], CB_GETDROPPEDSTATE, 0, 0)) return true;
    return false;
}

// Searches again if the filters are not those of the list any more.
static void ApplyFilters() {
    KillTimer(g_main, TIMER_FILTER);
    if (!FiltersWanted()) return;
    Filters f;
    for (int i = 0; i < FILTER_COUNT; i++) {
        int at = (int)SendMessageW(g_filter[i], CB_GETCURSEL, 0, 0);
        f.pick[i] = at < 0 ? 0 : at;
    }
    if (!memcmp(&f, &g_filters, sizeof f)) return;
    g_filters = f;
    SearchAgain();
}

// ---------------------------------------------------------------- suggestions

// A thread of its own fetches them: it does not wait behind pictures, keeps its connection, and gives way to the
// typing. Only the newest text counts, what was typed before that is never asked for.
struct Suggested { std::string text; bool ok = false; std::vector<Str> list; Str error; };
static CRITICAL_SECTION g_suggestLock;
static HANDLE g_suggestDue;            // an event. NULL until something is typed for the first time
static std::string g_suggestWant;
static std::vector<Suggested> g_suggestKept;       // the last answers, the newest at the end
static DWORD g_suggestFailed;          // when it did not work, 0 if it did
static HWND g_suggestList;
static std::vector<Str> g_suggested;   // what is in the list
static int g_suggestAt = -1;           // the marked line
static Str g_suggestTyped;             // what the user typed, to go back to with the arrow keys
static bool g_suggestFilling;          // the text comes from us
static POINT g_suggestMouse;

static std::string Percent(const std::string& s) {
    static const char hex[] = "0123456789ABCDEF";
    std::string r;
    for (size_t i = 0; i < s.size(); i++) { r += '%'; r += hex[(BYTE)s[i] >> 4]; r += hex[s[i] & 15]; }
    return r;
}

// The answer is ["text",[["first",0,[...]],["second",0,[...]],...],...]. Plain texts instead of the inner arrays are read too.
static void ReadSuggestions(const std::string& json, Suggested* s) {
    const char* p = JsonFirst(json.c_str());
    p = p ? JsonNext(p) : NULL;
    if (!p || *p != '[') { s->ok = false; s->error = L"the answer made no sense"; return; }
    for (p = JsonFirst(p); p && s->list.size() < MOST_SUGGESTED; p = JsonNext(p)) {
        Str t = FromUtf8(JsonString(*p == '[' ? JsonFirst(p) : p));
        if (!t.empty()) s->list.push_back(t);
    }
}

static DWORD WINAPI SuggestThread(void*) {
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL);
    Net* net = NetOpen();
    wchar_t language[9] = L"en";
    GetLocaleInfoW(LOCALE_USER_DEFAULT, LOCALE_SISO639LANGNAME, language, 9);
    std::string rest = "&hl=" + ToUtf8(language) + "&gl=" + Country() + "&q=";
    for (;;) {
        WaitForSingleObject(g_suggestDue, INFINITE);
        Suggested* s = new Suggested;
        EnterCriticalSection(&g_suggestLock);
        s->text = g_suggestWant;
        LeaveCriticalSection(&g_suggestLock);
        std::string body, error = "Windows has no network";
        // The one that YouTube's website asks. It does not hear who is asking.
        s->ok = net && NetGet(net, "suggestqueries-clients6.youtube.com",
                              "/complete/search?client=youtube&ds=yt&xhr=t&ie=utf-8&oe=utf-8" + rest + Percent(s->text), "", "", &body, &error);
        if (s->ok) ReadSuggestions(body, s); else s->error = FromUtf8(error);
        if (!PostMessageW(g_main, WM_SUGGESTED, 0, (LPARAM)s)) delete s;
    }
}

static void HideSuggestions() {
    KillTimer(g_main, TIMER_SUGGEST);
    if (g_suggestList) ShowWindow(g_suggestList, SW_HIDE);
    g_suggestAt = -1;
}

static bool SuggestionsOpen() { return g_suggestList && IsWindowVisible(g_suggestList); }

static int SuggestRow() { return High(16) + S(4); }

static void ShowSuggestions(const std::vector<Str>& list) {
    if (list.empty() || GetFocus() != g_query || !IsWindowVisible(g_query)) { HideSuggestions(); return; }
    g_suggested = list;
    g_suggestAt = -1;
    g_suggestTyped = WindowText(g_query);
    GetCursorPos(&g_suggestMouse);
    if (!g_suggestList)
        g_suggestList = CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE, L"TxpSuggest", L"", WS_POPUP, 0, 0, 10, 10, g_main, NULL, g_inst, NULL);
    RECT r;
    GetWindowRect(g_query, &r);
    int wide = r.right - r.left < S(300) ? S(300) : r.right - r.left;      // the box is short in a small window
    SetWindowPos(g_suggestList, HWND_TOP, r.left, r.bottom, wide, (int)list.size() * SuggestRow() + 2, SWP_NOACTIVATE | SWP_SHOWWINDOW);
    InvalidateRect(g_suggestList, NULL, FALSE);
}

// What the box says, without what makes no difference.
static std::string SuggestText() {
    Str s = WindowText(g_query);
    size_t a = s.find_first_not_of(L" \t");
    s = a == Str::npos ? Str() : s.substr(a);
    // Not for links, and not for whole texts that were pasted
    return s.size() > 100 || s.find(L"://") != Str::npos || !VideoIdFromLink(s).empty() ? std::string() : ToUtf8(s);
}

static void AskSuggestions() {
    KillTimer(g_main, TIMER_SUGGEST);
    std::string text = SuggestText();
    if (text.empty()) { HideSuggestions(); return; }
    for (size_t i = 0; i < g_suggestKept.size(); i++) if (g_suggestKept[i].text == text) { ShowSuggestions(g_suggestKept[i].list); return; }
    if (g_suggestFailed && GetTickCount() - g_suggestFailed < SUGGEST_PAUSE_MS) return;
    if (!g_suggestDue) {
        InitializeCriticalSection(&g_suggestLock);
        g_suggestDue = CreateEventW(NULL, FALSE, FALSE, NULL);
        HANDLE th = CreateThread(NULL, 0, SuggestThread, NULL, 0, NULL);
        if (th) CloseHandle(th);
    }
    EnterCriticalSection(&g_suggestLock);
    g_suggestWant = text;
    LeaveCriticalSection(&g_suggestLock);
    SetEvent(g_suggestDue);
}

static void OnSuggested(Suggested* s) {
    static bool worked;
    if (s->ok) {
        if (!worked) { worked = true; Log(L"Suggestions work"); }
        g_suggestFailed = 0;
        if (g_suggestKept.size() >= MOST_KEPT) g_suggestKept.erase(g_suggestKept.begin());
        g_suggestKept.push_back(*s);
        // Not if the user has typed on, or has picked one or searched in the meantime
        if (g_typing && g_suggestAt < 0 && s->text == SuggestText()) ShowSuggestions(s->list);
    } else {
        Log(L"No suggestions: " + s->error);
        g_suggestFailed = GetTickCount() | 1;
        HideSuggestions();
    }
    delete s;
}

// The text in the search box has changed.
static void QueryChanged() {
    if (g_suggestFilling) return;
    g_typing = true;
    g_suggestAt = -1;
    if (!g_suggest) return;
    if (GetWindowTextLengthW(g_query)) SetTimer(g_main, TIMER_SUGGEST, SUGGEST_WAIT_MS, NULL); else HideSuggestions();
}

static void FillQuery(const Str& s) {
    g_suggestFilling = true;
    SetWindowTextW(g_query, s.c_str());
    SendMessageW(g_query, EM_SETSEL, s.size(), s.size());
    g_suggestFilling = false;
}

static void MarkSuggestion(int at) {
    int row = SuggestRow(), both[] = { g_suggestAt, at };
    g_suggestAt = at;
    for (int i = 0; i < 2; i++) if (both[i] >= 0) {
        RECT r = { 0, 1 + both[i] * row, 32000, 1 + (both[i] + 1) * row };
        InvalidateRect(g_suggestList, &r, FALSE);
    }
}

static void PaintSuggestions(HWND h) {
    PAINTSTRUCT ps;
    HDC to = BeginPaint(h, &ps), dc = CreateCompatibleDC(to);
    RECT rc;
    GetClientRect(h, &rc);
    int row = SuggestRow();
    HBITMAP bmp = CreateCompatibleBitmap(to, rc.right, row);
    int state = SaveDC(dc);
    SelectObject(dc, bmp);
    SelectObject(dc, g_font);
    SetBkMode(dc, TRANSPARENT);
    for (int i = 0; i < (int)g_suggested.size(); i++) {
        RECT line = { 1, 1 + i * row, rc.right - 1, 1 + (i + 1) * row }, r = { 0, 0, rc.right, row };
        if (!RectVisible(to, &line)) continue;
        bool marked = i == g_suggestAt;
        FillRect(dc, &r, BrushOf(marked ? SHADE_DOWN : SHADE_FIELD));
        SetTextColor(dc, marked && !g_dark ? GetSysColor(COLOR_HIGHLIGHTTEXT) : g_dark ? ColorOf(SHADE_TEXT) : GetSysColor(COLOR_WINDOWTEXT));
        Text(dc, Rich(g_suggested[i]), S(5), (row - TextHeight(dc)) / 2, rc.right - S(10), row, DT_SINGLELINE);
        BitBlt(to, line.left, line.top, line.right - line.left, row, dc, 0, 0, SRCCOPY);
    }
    RestoreDC(dc, state);
    DeleteObject(bmp);
    DeleteDC(dc);
    FrameRect(to, &rc, BrushOf(SHADE_LINE));
    EndPaint(h, &ps);
}

static LRESULT CALLBACK SuggestProc(HWND h, UINT m, WPARAM wp, LPARAM lp) {
    int at = (GET_Y_LPARAM(lp) - 1) / SuggestRow();
    switch (m) {
    case WM_PAINT: PaintSuggestions(h); return 0;
    case WM_ERASEBKGND: return 1;
    case WM_MOUSEACTIVATE: return MA_NOACTIVATE;       // the typing goes on in the box
    case WM_MOUSEMOVE: {
        // Windows also sends this when the list opens below a mouse that rests.
        POINT p;
        GetCursorPos(&p);
        if (p.x == g_suggestMouse.x && p.y == g_suggestMouse.y) return 0;
        g_suggestMouse = p;
        if (at != g_suggestAt && at >= 0 && at < (int)g_suggested.size()) MarkSuggestion(at);
        return 0;
    }
    case WM_LBUTTONUP:
        if (GET_Y_LPARAM(lp) < 1 || at >= (int)g_suggested.size()) return 0;
        FillQuery(g_suggested[at]);
        Search();
        return 0;
    }
    return DefWindowProcW(h, m, wp, lp);
}

static void RegisterSuggest() {
    WNDCLASSW wc;
    ZeroMemory(&wc, sizeof wc);
    wc.hInstance = g_inst;
    wc.hCursor = LoadCursorW(NULL, (LPCWSTR)IDC_ARROW);
    wc.lpfnWndProc = SuggestProc;
    wc.lpszClassName = L"TxpSuggest";
    RegisterClassW(&wc);
}

// ---------------------------------------------------------------- what the window passes on

static bool SearchCommand(int id, int code) {
    if (id == IDC_QUERY) {
        if (code == EN_CHANGE) QueryChanged();
        if (code == EN_KILLFOCUS) HideSuggestions();
        return true;
    }
    if (id < IDC_FILTER || id >= IDC_FILTER + FILTER_COUNT) return false;
    // With the arrow keys, several can be passed on the way to the one that is meant.
    if (code == CBN_SELCHANGE && !SendMessageW(g_filter[id - IDC_FILTER], CB_GETDROPPEDSTATE, 0, 0)) SetTimer(g_main, TIMER_FILTER, FILTER_WAIT_MS, NULL);
    if (code == CBN_CLOSEUP) {
        SetTimer(g_main, TIMER_FILTER, 10, NULL);      // the pick is only there after this
        SetFocus(g_list);
    }
    return true;
}

static bool SearchTimer(WPARAM id) {
    if (id == TIMER_FILTER) { ApplyFilters(); return true; }
    if (id == TIMER_SUGGEST) { AskSuggestions(); return true; }
    return false;
}

// Keys in the search box and the filters. True if it was meant for something here.
static bool SearchKey(WPARAM key, HWND focus) {
    if (key == VK_RETURN && IsFilter(focus)) { ApplyFilters(); return true; }
    if (focus != g_query) return false;
    if (!SuggestionsOpen()) {
        if (key == VK_DOWN && g_suggest) { g_typing = true; AskSuggestions(); }
        return key == VK_DOWN;
    }
    if (key == VK_ESCAPE) {
        FillQuery(g_suggestTyped);
        HideSuggestions();
        return true;
    }
    if (key != VK_DOWN && key != VK_UP) return false;
    int n = (int)g_suggested.size(), at = g_suggestAt + (key == VK_DOWN ? 1 : -1);
    if (at < -1) at = n - 1;
    if (at >= n) at = -1;              // back to what was typed
    MarkSuggestion(at);
    FillQuery(at < 0 ? g_suggestTyped : g_suggested[at]);
    return true;
}
