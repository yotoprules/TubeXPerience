// The window for the sign-in of YouTube's website, see website.h. Part of the window, included once, by main.cpp.

enum { IDC_COOKIES = 980, IDC_COOKIES_FILE, IDC_COOKIES_REMOVE, IDC_COOKIES_BROWSER };

// What the window says that the cookies are for.
#define WEBSITE_USES L"such as live chat messages, the whole watch history and videos for which it takes TubeXPerience for a robot"

static void CheckWebsite() {
    Status(L"Checking the website sign-in...");
    AskAccount(FETCH_WEBSITE, WebsiteCheckRequest(Country()));
}

static void OnWebsiteChecked(Fetch* f) {
    if (!WebsiteSignedIn()) return;
    bool out = f->status == 401 || f->status == 403 || (f->ok && WebsiteLoggedOut(f->body));
    Log(L"Website sign-in: " + Str(out ? L"not accepted" : f->ok ? L"works" : L"no answer") + L" (" + Num(f->status) + L")");
    if (out) {
        WebsiteForget();
        WebsiteChanged();
        Status(L"YouTube does not accept these cookies.");
        MessageBoxW(g_main, L"YouTube does not accept these cookies, so they were not kept.\n\nThey may be too old, or from another "
            L"Google account than the one that you use here. Please sign in again in a new private window and copy them once more.",
            L"TubeXPerience", MB_OK | MB_ICONWARNING);
        return;
    }
    Str name = Plain(FromUtf8(ReadWebsiteName(f->body)));
    Status(!f->ok ? Str(L"The cookies are saved, but YouTube did not answer when they were checked.") :
           L"The website sign-in works" + (name.empty() ? Str(L".") : L", as " + name + L"."));
    if (f->ok && g_page == PAGE_HISTORY && !g_channelOpen && !g_playerView && !OwnPage()) OpenPage(PAGE_HISTORY);      // now with all of it
}

static bool TakeCookies(HWND d, const std::string& text) {
    std::string why;
    if (WebsiteKeep(text, &why)) return true;
    MessageBoxW(d, FromUtf8(why).c_str(), L"TubeXPerience", MB_OK | MB_ICONWARNING);
    return false;
}

static bool TakeCookieFile(HWND d) {
    wchar_t name[MAX_PATH] = L"";
    OPENFILENAMEW of;
    ZeroMemory(&of, sizeof of);
    of.lStructSize = sizeof of;
    of.hwndOwner = d;
    of.lpstrFilter = L"Cookies (*.txt)\0*.txt\0All files\0*.*\0";
    of.lpstrFile = name;
    of.nMaxFile = MAX_PATH;
    of.Flags = OFN_FILEMUSTEXIST | OFN_HIDEREADONLY | OFN_NOCHANGEDIR | OFN_DONTADDTORECENT;
    if (!GetOpenFileNameW(&of)) return false;
    std::string text;
    HANDLE f = CreateFileW(name, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
    DWORD size = f == INVALID_HANDLE_VALUE ? 0 : GetFileSize(f, NULL), n = 0;
    bool ok = size && size < 8 << 20;
    if (ok) {
        text.resize(size);
        ok = ReadFile(f, &text[0], size, &n, NULL) && n == size;
    }
    if (f != INVALID_HANDLE_VALUE) CloseHandle(f);
    if (!ok) { MessageBoxW(d, L"This file could not be read.", L"TubeXPerience", MB_OK | MB_ICONWARNING); return false; }
    return TakeCookies(d, text);
}

static void CreateCookieControls(HWND d) {
    static const wchar_t steps[] =
        L"YouTube allows some things, " WEBSITE_USES L", only with the sign-in of its website. "
        L"TubeXPerience can use that one if you copy its cookies here once:\n\n"
        L"1. In a browser, on any PC, open a private window and sign in at youtube.com with the account that you use here.\n"
        L"2. Save the cookies of that page as a cookies.txt file with a browser add-on.\n"
        L"3. Close the private window without signing out, and open the file here or paste its text.\n\n"
        L"Cookies are as good as your password: give them to nobody, and delete the file afterwards. TubeXPerience keeps "
        L"them encrypted for your Windows user, and sends them only to YouTube.";
    const int edge = S(12), w = T(530);
    RECT r = { 0, 0, w, 0 };
    HDC dc = GetDC(d);
    HGDIOBJ old = SelectObject(dc, g_font);
    DrawTextW(dc, steps, -1, &r, DT_CALCRECT | DT_WORDBREAK | DT_NOPREFIX);
    SelectObject(dc, old);
    ReleaseDC(d, dc);
    int y = edge;
    OptionControl(d, L"STATIC", steps, SS_NOPREFIX, edge, y, w, r.bottom + S(4), -1);
    y += r.bottom + S(14);
    HWND box = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", L"", WS_CHILD | WS_VISIBLE | WS_TABSTOP | WS_VSCROLL | ES_MULTILINE | ES_WANTRETURN,
                               edge, y, w, S(80), d, (HMENU)(INT_PTR)IDC_COOKIES, g_inst, NULL);
    SendMessageW(box, WM_SETFONT, (WPARAM)g_font, FALSE);
    SendMessageW(box, EM_SETLIMITTEXT, 0, 0);
    y += S(92);
    OptionControl(d, L"BUTTON", L"Open file...", BS_PUSHBUTTON | WS_TABSTOP, edge, y, T(100), S(25), IDC_COOKIES_FILE);
    HWND remove = OptionControl(d, L"BUTTON", L"Remove", BS_PUSHBUTTON | WS_TABSTOP, edge + T(108), y, T(90), S(25), IDC_COOKIES_REMOVE);
    EnableWindow(remove, WebsiteSignedIn());
    // For those who would rather not hand over cookies.
    if (ChatHasPage()) OptionControl(d, L"BUTTON", L"Chat in browser", BS_PUSHBUTTON | WS_TABSTOP, edge + T(206), y, T(132), S(25), IDC_COOKIES_BROWSER);
    OptionControl(d, L"BUTTON", L"Save", BS_DEFPUSHBUTTON | WS_TABSTOP, edge + w - T(176), y, T(84), S(25), IDOK);
    OptionControl(d, L"BUTTON", L"Cancel", BS_PUSHBUTTON | WS_TABSTOP, edge + w - T(84), y, T(84), S(25), IDCANCEL);
    DressButtons(d);
    PlaceDialog(d, w + 2 * edge, y + S(25) + edge);
}

static INT_PTR CALLBACK CookiesProc(HWND d, UINT m, WPARAM wp, LPARAM lp) {
    Sized as(WINDOW);
    if (LRESULT brush = ControlColor(m, wp, SHADE_FACE)) return brush;
    switch (m) {
    case WM_INITDIALOG:
        SetWindowTextW(d, WebsiteSignedIn() ? L"Website sign-in (saved)" : L"Website sign-in");
        CreateCookieControls(d);
        SendMessageW(d, DM_SETDEFID, IDOK, 0);
        SetFocus(GetDlgItem(d, IDC_COOKIES));
        return FALSE;
    case WM_DRAWITEM: return DrawButton((const DRAWITEMSTRUCT*)lp);
    case WM_COMMAND:
        switch (LOWORD(wp)) {
        case IDCANCEL: EndDialog(d, 0); return TRUE;
        case IDC_COOKIES_FILE: if (TakeCookieFile(d)) EndDialog(d, IDOK); return TRUE;
        case IDC_COOKIES_REMOVE: case IDC_COOKIES_BROWSER: EndDialog(d, LOWORD(wp)); return TRUE;
        case IDOK: if (TakeCookies(d, ToUtf8(WindowText(GetDlgItem(d, IDC_COOKIES))))) EndDialog(d, IDOK); return TRUE;
        }
    }
    return FALSE;
}

static void OpenCookies() {
    struct { DLGTEMPLATE t; WORD menu, cls, title; } empty;
    ZeroMemory(&empty, sizeof empty);
    empty.t.style = WS_POPUP | WS_CAPTION | WS_SYSMENU | DS_MODALFRAME;
    INT_PTR pressed = DialogBoxIndirectParamW(g_inst, &empty.t, g_main, CookiesProc, 0);
    if (pressed == IDC_COOKIES_REMOVE) {
        WebsiteForget();
        Log(L"Website sign-in removed");
        Status(L"The website sign-in was removed from this PC.");
    }
    if (pressed == IDC_COOKIES_BROWSER) ChatInBrowser();
    if (pressed == IDOK) CheckWebsite();
    if (pressed == IDOK || pressed == IDC_COOKIES_REMOVE) WebsiteChanged();
}
