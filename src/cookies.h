// The window for the sign-in of YouTube's website, see website.h. Part of the window, included once, by main.cpp.

enum { IDC_COOKIES = 980, IDC_COOKIES_FILE, IDC_COOKIES_REMOVE, IDC_COOKIES_BROWSER, IDC_COOKIES_FIREFOX };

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
            L"Google account than the one that you use here. Please sign in at youtube.com again and take the new ones.",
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

// all: of a browser. If there are several, the user picks one in a menu below the button.
static bool TakeSignIn(HWND d, const std::vector<BrowserSignIn>& all, int button, const wchar_t* none) {
    if (all.empty()) { MessageBoxW(d, none, L"TubeXPerience", MB_OK | MB_ICONINFORMATION); return false; }
    size_t pick = 1;
    if (all.size() > 1) {
        HMENU menu = CreatePopupMenu();
        for (size_t i = 0; i < all.size(); i++) {
            Str name = all[i].browser, safe;
            if (!all[i].profile.empty()) name += (name.empty() ? L"" : L", ") + all[i].profile;
            if (name.empty()) name = L"without a container";
            for (size_t k = 0; k < name.size(); k++) { if (name[k] == L'&') safe += L'&'; safe += name[k]; }
            AppendMenuW(menu, MF_STRING, i + 1, safe.c_str());
        }
        RECT rc;
        GetWindowRect(GetDlgItem(d, button), &rc);
        pick = TrackPopupMenu(menu, TPM_RETURNCMD | TPM_NONOTIFY, rc.left, rc.bottom, 0, d, NULL);
        DestroyMenu(menu);
    }
    return pick && TakeCookies(d, all[pick - 1].cookies);
}

static bool TakeCookieFile(HWND d) {
    wchar_t name[MAX_PATH] = L"";
    OPENFILENAMEW of;
    ZeroMemory(&of, sizeof of);
    of.lStructSize = sizeof of;
    of.hwndOwner = d;
    of.lpstrFilter = L"Cookies (*.txt, cookies.sqlite)\0*.txt;cookies.sqlite\0All files\0*.*\0";
    of.lpstrFile = name;
    of.nMaxFile = MAX_PATH;
    of.Flags = OFN_FILEMUSTEXIST | OFN_HIDEREADONLY | OFN_NOCHANGEDIR | OFN_DONTADDTORECENT;
    if (!GetOpenFileNameW(&of)) return false;
    std::string text;
    HANDLE f = CreateFileW(name, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
    DWORD size = f == INVALID_HANDLE_VALUE ? 0 : GetFileSize(f, NULL), n = 0;
    bool ok = size && size < 64 << 20;
    if (ok) {
        text.resize(size);
        ok = ReadFile(f, &text[0], size, &n, NULL) && n == size;
    }
    if (f != INVALID_HANDLE_VALUE) CloseHandle(f);
    if (!ok) { MessageBoxW(d, L"This file could not be read.", L"TubeXPerience", MB_OK | MB_ICONWARNING); return false; }
    if (!IsCookieBase(text)) return TakeCookies(d, text);
    std::vector<BrowserSignIn> all;
    if (!ReadCookieBase(name, &all)) { MessageBoxW(d, L"This file could not be read.", L"TubeXPerience", MB_OK | MB_ICONWARNING); return false; }
    return TakeSignIn(d, all, IDC_COOKIES_FILE, L"The browser that this file is from is not signed in at youtube.com.");
}

static bool TakeFromFirefox(HWND d) {
    std::vector<BrowserSignIn> all;
    SetCursor(LoadCursorW(NULL, (LPCWSTR)IDC_WAIT));
    int profiles = FindBrowserSignIns(&all);
    SetCursor(LoadCursorW(NULL, (LPCWSTR)IDC_ARROW));
    Log(L"Cookies from a browser: " + Num(profiles) + L" profiles, " + Num((int)all.size()) + L" signed in at YouTube");
    return TakeSignIn(d, all, IDC_COOKIES_FIREFOX, profiles ?
        L"Firefox or Mypal is here, but not signed in at youtube.com.\n\nPlease sign in there in a normal window, because "
        L"the browser does not save the cookies of a private one. Then press this button again." :
        L"No Firefox or Mypal was found for this Windows user.\n\nIf you have a portable one, press Open file and pick "
        L"cookies.sqlite in its profile folder.");
}

static void CreateCookieControls(HWND d) {
    bool only = AccountByCookies() || !AccountSignedIn();
    const wchar_t* texts[] = { only ?
        L"TubeXPerience can use the sign-in of a browser, which is in its cookies. Then you need no code, and everything that "
        L"needs YouTube's website works too. But a sign-in like this can run out sooner than one with a code. Cookies are "
        L"as good as your password. TubeXPerience keeps them encrypted for your Windows user, and sends them only to YouTube.\n\n"
        L"With Firefox, Mypal or Firefox for Windows 7 REWORK on this PC: sign in at youtube.com there, in a normal window. "
        L"Then press this button. Only YouTube's cookies are taken." :
        L"YouTube allows some things, " WEBSITE_USES L", only with the sign-in of its website. TubeXPerience can use "
        L"the one of a browser, which is in its cookies. Cookies are as good as your password. TubeXPerience keeps them "
        L"encrypted for your Windows user, and sends them only to YouTube.\n\n"
        L"With Firefox, Mypal or Firefox for Windows 7 REWORK on this PC: sign in at youtube.com there, in a normal window "
        L"and with the account that you use here. Then press this button. Only YouTube's cookies are taken.",
        L"With any other browser, on any PC:\n\n"
        L"1. Open a private window and sign in at youtube.com with the account that you want to use here.\n"
        L"2. Save the cookies of that page as a cookies.txt file with a browser add-on.\n"
        L"3. Close the private window without signing out, and open the file here or paste its text. Delete the file afterwards." };
    const int edge = S(12), w = T(530);
    int y = edge;
    for (int i = 0; i < 2; i++) {
        RECT r = { 0, 0, w, 0 };
        HDC dc = GetDC(d);
        HGDIOBJ old = SelectObject(dc, g_font);
        DrawTextW(dc, texts[i], -1, &r, DT_CALCRECT | DT_WORDBREAK | DT_NOPREFIX);
        SelectObject(dc, old);
        ReleaseDC(d, dc);
        OptionControl(d, L"STATIC", texts[i], SS_NOPREFIX, edge, y, w, r.bottom + S(4), -1);
        y += r.bottom + S(14);
        if (i) break;
        OptionControl(d, L"BUTTON", L"Take from Firefox or Mypal", BS_PUSHBUTTON | WS_TABSTOP, edge, y, T(190), S(25), IDC_COOKIES_FIREFOX);
        y += S(25) + S(16);
    }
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
        SetWindowTextW(d, !AccountSignedIn() ? L"Sign in with cookies" : WebsiteSignedIn() ? L"Website sign-in (saved)" : L"Website sign-in");
        CreateCookieControls(d);
        SendMessageW(d, DM_SETDEFID, IDOK, 0);
        SetFocus(GetDlgItem(d, IDC_COOKIES_FIREFOX));
        return FALSE;
    case WM_DRAWITEM: return DrawButton((const DRAWITEMSTRUCT*)lp);
    case WM_COMMAND:
        switch (LOWORD(wp)) {
        case IDCANCEL: EndDialog(d, 0); return TRUE;
        case IDC_COOKIES_FIREFOX: if (TakeFromFirefox(d)) EndDialog(d, IDOK); return TRUE;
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
        bool all = AccountByCookies();
        if (all) { LeaveVideo(); SignOut(); } else WebsiteForget();
        Log(L"Website sign-in removed");
        if (all) OpenHome();
        Status(L"The website sign-in was removed from this PC.");
    }
    if (pressed == IDC_COOKIES_BROWSER) ChatInBrowser();
    // Without a sign-in with a code, they are the sign-in.
    if (pressed == IDOK) { if (AccountByCookies() || !AccountSignedIn()) SignInWithCookies(); else CheckWebsite(); }
    if (pressed == IDOK || pressed == IDC_COOKIES_REMOVE) WebsiteChanged();
}
