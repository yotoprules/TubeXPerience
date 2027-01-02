// The settings that have a place in the options window, and the window. Included once, by main.cpp.
//
// A new setting is one line in OPTIONS. It is kept in TubeXPerience.ini, where Ini() and OptionOn()
// read it. If something has to happen when it changes, that goes into ApplyOptions().

struct Choice { const wchar_t *value, *text; };
struct Option {
    const wchar_t *section, *key, *normal, *text;
    const Choice* choices;             // ends with an empty one. NULL: a check box, kept as 1 or 0
};

static const Choice RESOLUTIONS[] = {
    { L"144p", L"144p" }, { L"240p", L"240p" }, { L"360p", L"360p" }, { L"480p", L"480p" }, { L"720p", L"720p" },
    { L"720p60", L"720p, 60 fps" }, { L"1080p", L"1080p" }, { L"1080p60", L"1080p, 60 fps" },
    { L"1440p", L"1440p" }, { L"1440p60", L"1440p, 60 fps" }, { L"2160p", L"2160p (4K)" }, { L"2160p60", L"2160p (4K), 60 fps" }, { NULL, NULL } };
static const Choice CODECS[] = {
    { L"h264", L"H.264, up to 1080p" }, { L"vp9", L"VP9, up to 4K" }, { L"av1", L"AV1, up to 4K" }, { NULL, NULL } };
static const Choice SOUNDS[] = {
    { L"251,234,233", L"Opus (best sound)" }, { L"234,233", L"AAC" },
    { L"233,234", L"AAC, low quality (less data)" }, { NULL, NULL } };
static const Choice THEMES[] = {
    { L"auto", L"As in Windows" }, { L"blue", L"Luna Blue" }, { L"olive", L"Luna Olive Green" }, { L"silver", L"Luna Silver" },
    { L"zune", L"Zune (dark)" }, { NULL, NULL } };

// Of everything in the window. The zoom comes on top of it, and is only for videos, comments and so on.
static const Choice UI_SIZES[] = {
    { L"80", L"80%" }, { L"90", L"90%" }, { L"100", L"100%, as in Windows" }, { L"110", L"110%" }, { L"125", L"125%" },
    { L"150", L"150%" }, { NULL, NULL } };

// The first one stands for none in particular. See subtitles.h, which also takes the names from here.
static const Choice LANGUAGES[] = {
    { L"auto", L"As in Windows" },
    { L"en", L"English" }, { L"de", L"German" }, { L"fr", L"French" }, { L"es", L"Spanish" }, { L"it", L"Italian" },
    { L"pt", L"Portuguese" }, { L"nl", L"Dutch" }, { L"pl", L"Polish" }, { L"ru", L"Russian" },
    { L"uk", L"Ukrainian" }, { L"tr", L"Turkish" }, { L"cs", L"Czech" }, { L"sk", L"Slovak" },
    { L"hu", L"Hungarian" }, { L"ro", L"Romanian" }, { L"bg", L"Bulgarian" }, { L"el", L"Greek" },
    { L"sr", L"Serbian" }, { L"hr", L"Croatian" }, { L"sl", L"Slovenian" }, { L"da", L"Danish" },
    { L"sv", L"Swedish" }, { L"no", L"Norwegian" }, { L"fi", L"Finnish" }, { L"et", L"Estonian" },
    { L"lv", L"Latvian" }, { L"lt", L"Lithuanian" }, { L"iw", L"Hebrew" }, { L"ar", L"Arabic" },
    { L"fa", L"Persian" }, { L"ur", L"Urdu" }, { L"hi", L"Hindi" }, { L"bn", L"Bengali" }, { L"ta", L"Tamil" },
    { L"te", L"Telugu" }, { L"id", L"Indonesian" }, { L"ms", L"Malay" }, { L"fil", L"Filipino" },
    { L"vi", L"Vietnamese" }, { L"th", L"Thai" }, { L"zh-Hans", L"Chinese (simplified)" },
    { L"zh-Hant", L"Chinese (traditional)" }, { L"ja", L"Japanese" }, { L"ko", L"Korean" }, { NULL, NULL } };
static const Choice SUB_SIZES[] = {
    { L"75", L"Small" }, { L"100", L"Normal" }, { L"140", L"Large" }, { L"180", L"Very large" }, { NULL, NULL } };

// Stands for a folder, which is typed in or picked.
static const Choice FOLDER[] = { { NULL, NULL } };

// No key: the title of a group. No section: a line of text.
static const Option OPTIONS[] = {
    { NULL, NULL, NULL, L"Video and sound", NULL },
    { L"Playback", L"Resolution", L"480p", L"Default resolution:", RESOLUTIONS },
    { L"Playback", L"RememberResolution", L"1", L"Make the resolution I pick during a video the default", NULL },
    { L"Playback", L"PlayOn", L"1", L"Play the next video automatically", NULL },
    { L"Playback", L"Codec", L"h264", L"Video codec:", CODECS },
    { L"Playback", L"Audio", L"251,234,233", L"Sound codec:", SOUNDS },
    { L"Playback", L"Avoid60fps", L"1", L"Avoid 60 fps, for slow PCs", NULL },
    { L"Playback", L"FastPicture", L"1", L"Faster H.264 decoding, slightly less clean picture", NULL },
    { L"Playback", L"GraphicsCard", L"1", L"Decode on the graphics card if it can do that", NULL },
    { NULL, L"", NULL, L"VP9, AV1 and the graphics card need 64-bit Windows 10 or 11.", NULL },
    { NULL, NULL, NULL, L"History", NULL },
    { L"History", L"Resume", L"1", L"Continue long videos where I stopped", NULL },
    { L"History", L"YouTubeHistory", L"1", L"Add videos I play to my YouTube history, when signed in", NULL },
    { NULL, NULL, NULL, L"Downloads", NULL },
    { L"Downloads", L"Folder", L"", L"Save in:", FOLDER },
    { NULL, NULL, NULL, L"Window", NULL },
    { L"Window", L"Theme", L"auto", L"Colors:", THEMES },
    { L"Window", L"InterfaceSize", L"100", L"Size of the interface:", UI_SIZES },
    { L"Window", L"SmoothScrolling", L"0", L"Smooth scrolling", NULL },
    { L"Window", L"Slide", L"1", L"Slide panels, boxes and the full screen controls in and out", NULL },
    { L"Window", L"TaskbarToolbar", L"0", L"Toolbar with playback buttons in the taskbar", NULL },
    { L"Window", L"FadeFullscreen", L"1", L"Fade to black when full screen begins or ends", NULL },
    { L"Window", L"NavigationSound", L"1", L"Play the Windows \"Start Navigation\" sound", NULL },
    { L"Window", L"SearchSuggestions", L"1", L"Suggest searches while I type", NULL },
    { NULL, NULL, NULL, L"Subtitles", NULL },
    { L"Subtitles", L"Show", L"0", L"Show subtitles if a video has them", NULL },
    { L"Subtitles", L"Language", L"auto", L"Language:", LANGUAGES },
    { L"Subtitles", L"Size", L"100", L"Text size:", SUB_SIZES },
    { NULL, NULL, NULL, L"Extras", NULL },
    { L"Extras", L"SkipSponsors", L"0", L"Skip sponsors automatically (SponsorBlock)", NULL },
    { L"Extras", L"DislikeEstimate", L"0", L"Show estimated dislikes (Return YouTube Dislike)", NULL },
    { NULL, L"", NULL, L"These ask services outside YouTube about the videos you play.", NULL },
    { NULL, NULL, NULL, L"Updates", NULL },
    { L"Updates", L"CheckYtDlp", L"1", L"Look for a new yt-dlp once a day, and ask first", NULL },
    { L"Updates", L"CheckSelf", L"1", L"Look for a new TubeXPerience once a day, and ask first", NULL },
};
enum { OPTION_COUNT = sizeof OPTIONS / sizeof *OPTIONS, IDC_OPTION = 1000, IDC_CHECKNOW = 990, IDC_BROWSE };

static HWND g_options;                 // the button

static Str OptionValue(const Option& o) { return Ini(o.section, o.key, o.normal); }

static bool OptionOn(const wchar_t* key) {
    for (int i = 0; i < OPTION_COUNT; i++)
        if (OPTIONS[i].section && !lstrcmpW(OPTIONS[i].key, key)) return OptionValue(OPTIONS[i]) != L"0";
    return false;
}

// ---------------------------------------------------------------- the folder for downloads

// The one from the options, or Windows' own for videos.
static Str DownloadFolder() {
    Str p = Ini(L"Downloads", L"Folder", L"");
    if (!p.empty()) return p;
    wchar_t b[MAX_PATH] = L"";
    if (SHGetFolderPathW(NULL, CSIDL_MYVIDEO, NULL, 0, b) != S_OK && SHGetFolderPathW(NULL, CSIDL_PERSONAL, NULL, 0, b) != S_OK) return g_dir + L"downloads";
    return b;
}

// What was typed in, without what Windows does not want around it.
static Str CleanFolder(Str p) {
    size_t a = p.find_first_not_of(L" \t\""), b = p.find_last_not_of(L" \t\"");
    p = a == Str::npos ? Str() : p.substr(a, b - a + 1);
    for (size_t i = 0; i < p.size(); i++) if (p[i] == L'/') p[i] = L'\\';
    while (p.size() > 3 && p[p.size() - 1] == L'\\') p.resize(p.size() - 1);
    return p;
}

// False if it cannot be kept. The file is not in Unicode, so it may not hold letters of other languages.
static bool SaveFolder(const Str& p) {
    if (p == DownloadFolder()) return true;
    if (WritePrivateProfileStringW(L"Downloads", L"Folder", p.c_str(), g_ini.c_str()) && Ini(L"Downloads", L"Folder", L"") == p) return true;
    WritePrivateProfileStringW(L"Downloads", L"Folder", NULL, g_ini.c_str());
    return false;
}

static int CALLBACK BrowseStart(HWND h, UINT m, LPARAM, LPARAM path) {
    if (m == BFFM_INITIALIZED) SendMessageW(h, BFFM_SETSELECTIONW, TRUE, path);
    return 0;
}

// Lets the user pick a folder for the text box with this id.
static void BrowseFolder(HWND d, int id) {
    Str now = CleanFolder(WindowText(GetDlgItem(d, id)));
    BROWSEINFOW b;
    wchar_t p[MAX_PATH] = L"";
    ZeroMemory(&b, sizeof b);
    b.hwndOwner = d;
    b.lpszTitle = L"Where should the videos be saved?";
    b.ulFlags = BIF_RETURNONLYFSDIRS | BIF_NEWDIALOGSTYLE;
    b.lpfn = BrowseStart;
    b.lParam = (LPARAM)now.c_str();
    bool ole = SUCCEEDED(OleInitialize(NULL));          // the button for a new folder needs it
    ITEMIDLIST* list = SHBrowseForFolderW(&b);
    if (list) {
        if (SHGetPathFromIDListW(list, p)) SetDlgItemTextW(d, id, p);
        CoTaskMemFree(list);
    }
    if (ole) OleUninitialize();
}

// ---------------------------------------------------------------- the navigation sound

static bool g_navSound;

// The sound that Windows Explorer makes when it opens a folder or page, as chosen in the Control Panel.
// PlaySound does not find it by name from another program, so its file is looked up here.
static void NavSound() {
    if (!g_navSound) return;
    HKEY k;
    wchar_t raw[MAX_PATH + 1], file[MAX_PATH + 1];
    DWORD n = sizeof raw - sizeof *raw, type = 0;
    ZeroMemory(raw, sizeof raw);
    if (RegOpenKeyExW(HKEY_CURRENT_USER, L"AppEvents\\Schemes\\Apps\\Explorer\\Navigating\\.Current", 0, KEY_READ, &k)) return;
    LONG e = RegQueryValueExW(k, NULL, NULL, &type, (BYTE*)raw, &n);
    RegCloseKey(k);
    if (e || (type != REG_SZ && type != REG_EXPAND_SZ) || !raw[0]) return;      // "None" is an empty name
    n = ExpandEnvironmentStringsW(raw, file, MAX_PATH);
    if (n && n <= MAX_PATH) PlaySoundW(file, NULL, SND_FILENAME | SND_ASYNC | SND_NODEFAULT);
}

// ---------------------------------------------------------------- the window

static void PrepareOpus();
static bool WarmYtDlp(bool ask);
static void DropYtDlp();
static void ApplyTheme();
static void ApplySize();               // see zoom.h
static bool g_sizeDue;
static void DressButtons(HWND window);
static void ShowPlayOn();
static LRESULT DrawButton(const DRAWITEMSTRUCT* d);
static void ExtrasChanged();
static void SubsChanged();             // see subtitles.h
static bool UpdateRunning();
static bool ToolbarPossible();         // see taskbar.h
static void ToolbarChanged();
static bool MpvPossible();             // see mpv.h
static Str MpvHere();
static void OfferMpv();                // see updates.h
static void PressCheckNow();
static bool g_resumeOn, g_historyOn;    // see history.h
static bool g_suggest;                  // see search.h
static void ReadOptions() {
    g_resumeOn = OptionOn(L"Resume");
    g_historyOn = OptionOn(L"YouTubeHistory");
    g_smooth = OptionOn(L"SmoothScrolling");
    CardStart((g_smooth || OptionOn(L"Slide")) && Ini(L"Window", L"GraphicsCard", L"1") != L"0");
    g_animate = OptionOn(L"Slide");
    g_navSound = OptionOn(L"NavigationSound");
    g_suggest = OptionOn(L"SearchSuggestions");
}

static void ApplyOptions(const std::vector<Str>& changed) {
    ReadOptions();
    for (size_t i = 0; i < changed.size(); i++) if (changed[i] == L"Audio") {
        PrepareOpus();
        // The copy of yt-dlp that is waiting was told which sounds to look for.
        if (g_ytIn) {
            Str busy = g_busyText;     // of a list, which goes on
            DropYtDlp();
            g_busyText = busy;
            WarmYtDlp(false);
        }
    }
    for (size_t i = 0; i < changed.size(); i++)
        if (changed[i] == L"SkipSponsors" || changed[i] == L"DislikeEstimate") { ExtrasChanged(); break; }
    for (size_t i = 0; i < changed.size(); i++)
        if (changed[i] == L"Show" || changed[i] == L"Language" || changed[i] == L"Size") { SubsChanged(); break; }
    for (size_t i = 0; i < changed.size(); i++) if (changed[i] == L"InterfaceSize") g_sizeDue = true;
    for (size_t i = 0; i < changed.size(); i++) if (changed[i] == L"PlayOn") ShowPlayOn();
    for (size_t i = 0; i < changed.size(); i++) if (changed[i] == L"TaskbarToolbar") ToolbarChanged();
    for (size_t i = 0; i < changed.size(); i++) if (changed[i] == L"Theme") g_themeDue = true;       // once this window is closed
    for (size_t i = 0; i < changed.size(); i++) if (changed[i] == L"GraphicsCard" || changed[i] == L"Codec") { OfferMpv(); break; }
}

static HWND OptionControl(HWND d, const wchar_t* cls, const wchar_t* text, DWORD style, int x, int y, int w, int h, int id) {
    HWND c = CreateWindowExW(0, cls, text, WS_CHILD | WS_VISIBLE | style, x, y, w, h, d, (HMENU)(INT_PTR)id, g_inst, NULL);
    SendMessageW(c, WM_SETFONT, (WPARAM)g_font, FALSE);
    return c;
}

// Of the monitor that the main window is on, without the taskbar.
static RECT WorkArea() {
    RECT wa;
    SystemParametersInfoW(SPI_GETWORKAREA, 0, &wa, 0);
    MONITORINFO mi = { sizeof mi, {0,0,0,0}, {0,0,0,0}, 0 };
    return GetMonitorInfoW(MonitorFromWindow(g_main, MONITOR_DEFAULTTONEAREST), &mi) ? mi.rcWork : wa;
}

// Gives a small window room for its contents, in the middle of the main one.
static void PlaceDialog(HWND d, int w, int h) {
    RECT r = { 0, 0, w, h }, m, wa = WorkArea();
    AddFrame(&r, GetWindowLongW(d, GWL_STYLE), GetWindowLongW(d, GWL_EXSTYLE));
    GetWindowRect(g_main, &m);
    int dw = r.right - r.left, dh = r.bottom - r.top, px = (m.left + m.right - dw) / 2, py = (m.top + m.bottom - dh) / 2;
    if (px + dw > wa.right) px = wa.right - dw;
    if (py + dh > wa.bottom) py = wa.bottom - dh;
    if (px < wa.left) px = wa.left;
    if (py < wa.top) py = wa.top;
    SetWindowPos(d, NULL, px, py, dw, dh, SWP_NOZORDER);
}

static void CreateOptionControls(HWND d) {
    HDC dc = GetDC(d);
    HGDIOBJ old = SelectObject(dc, g_font);
    TEXTMETRICW tm;
    GetTextMetricsW(dc, &tm);
    // As wide as the longest line needs, whatever font the user has. The second column starts with the group
    // "Window", and is only used on screens that are too low for one.
    int line = tm.tmHeight, row = line + S(9), wide[2] = { 0, 0 }, pick = 0, high = S(43), second = 0;
    for (int i = 0; i < OPTION_COUNT; i++) {
        const Option& o = OPTIONS[i];
        if (!o.key && !lstrcmpW(o.text, L"Window")) second = i;
        high += !o.key ? line + S(20) : !o.section ? line + S(6) : o.choices ? row + S(6) : row;
    }
    for (int pass = 0; pass < 2; pass++) for (int i = 0; i < OPTION_COUNT; i++) {
        const Option& o = OPTIONS[i];
        int& w = wide[i >= second];
        SIZE s;
        GetTextExtentPoint32W(dc, o.text, lstrlenW(o.text), &s);
        if (o.choices && !pass) { if (s.cx + S(10) > pick) pick = s.cx + S(10); }
        else if (!pass) { if (s.cx + S(24) > w) w = s.cx + S(24); }
        if (o.choices == FOLDER && pick + T(200) > w) w = pick + T(200);
        if (o.choices && pass) for (const Choice* c = o.choices; c->value; c++) {
            GetTextExtentPoint32W(dc, c->text, lstrlenW(c->text), &s);
            if (pick + s.cx + S(36) > w) w = pick + s.cx + S(36);
        }
    }
    SelectObject(dc, old);
    ReleaseDC(d, dc);

    RECT wa = WorkArea(), frame = { 0, 0, 0, high };
    AddFrame(&frame, GetWindowLongW(d, GWL_STYLE), GetWindowLongW(d, GWL_EXSTYLE));
    bool two = frame.bottom - frame.top > wa.bottom - wa.top;
    if (!two) wide[0] = wide[1] = wide[0] > wide[1] ? wide[0] : wide[1];
    const int edge = S(10), in = S(12);
    int left = edge, w = wide[0], y = S(8), top = 0, lowest = 0;
    HWND box = NULL;
    for (int i = 0; i <= OPTION_COUNT; i++) {
        bool title = i == OPTION_COUNT || !OPTIONS[i].key;
        if (title && box) { MoveWindow(box, left, top, w + 2 * in, y - top + S(6), FALSE); y += S(14); }
        if (y > lowest) lowest = y;
        if (i == OPTION_COUNT) break;
        const Option& o = OPTIONS[i];
        if (two && i == second) { left += w + 2 * in + S(8); w = wide[1]; y = S(8); }
        if (title) {
            top = y;
            box = OptionControl(d, L"BUTTON", o.text, BS_GROUPBOX, left, y, S(10), S(10), -1);
            y += line + S(6);
            continue;
        }
        int x = left + in, id = IDC_OPTION + i;
        if (!o.section) { OptionControl(d, L"STATIC", o.text, SS_NOPREFIX | WS_DISABLED, x, y + 2, w, line + 2, -1); y += line + S(6); continue; }
        Str now = OptionValue(o);
        if (!o.choices) {
            HWND c = OptionControl(d, L"BUTTON", o.text, BS_AUTOCHECKBOX | WS_TABSTOP, x, y, w, line + S(5), id);
            SendMessageW(c, BM_SETCHECK, now != L"0" ? BST_CHECKED : BST_UNCHECKED, 0);
            if (!lstrcmpW(o.key, L"GraphicsCard")) EnableWindow(c, MpvPossible());
            if (!lstrcmpW(o.key, L"FastPicture")) EnableWindow(c, MpvHere().empty());      // MPlayer's
            if (!lstrcmpW(o.key, L"TaskbarToolbar")) EnableWindow(c, ToolbarPossible());
            y += row;
            continue;
        }
        OptionControl(d, L"STATIC", o.text, 0, x, y + S(4), pick - S(6), line + 2, -1);
        if (o.choices == FOLDER) {
            HWND edit = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", DownloadFolder().c_str(), WS_CHILD | WS_VISIBLE | WS_TABSTOP | ES_AUTOHSCROLL,
                                        x + pick, y, w - pick - T(86), line + S(8), d, (HMENU)(INT_PTR)id, g_inst, NULL);
            SendMessageW(edit, WM_SETFONT, (WPARAM)g_font, FALSE);
            OptionControl(d, L"BUTTON", L"Browse...", BS_PUSHBUTTON | WS_TABSTOP, x + w - T(80), y - 1, T(80), line + S(10), IDC_BROWSE);
            y += row + S(6);
            continue;
        }
        HWND c = OptionControl(d, L"COMBOBOX", L"", CBS_DROPDOWNLIST | WS_VSCROLL | WS_TABSTOP, x + pick, y, w - pick, S(220), id);
        int at = -1, n = 0;
        for (; o.choices[n].value; n++) {
            SendMessageW(c, CB_ADDSTRING, 0, (LPARAM)o.choices[n].text);
            if (now == o.choices[n].value) at = n;
        }
        if (at < 0) {                  // written into the file by hand, and kept if nothing else is picked
            SendMessageW(c, CB_ADDSTRING, 0, (LPARAM)now.c_str());
            at = n;
        }
        SendMessageW(c, CB_SETCURSEL, at, 0);
        if (!lstrcmpW(o.key, L"Codec")) EnableWindow(c, MpvPossible());
        y += row + S(6);
    }
    int right = left + w + 2 * in;
    y = lowest;
    // Below the check box, because it belongs to it. A download that is running can be stopped here.
    OptionControl(d, L"BUTTON", UpdateRunning() ? L"Stop download" : L"Check now", BS_PUSHBUTTON | WS_TABSTOP, edge, y, T(104), S(25), IDC_CHECKNOW);
    OptionControl(d, L"BUTTON", L"OK", BS_DEFPUSHBUTTON | WS_TABSTOP, right - T(176), y, T(84), S(25), IDOK);
    OptionControl(d, L"BUTTON", L"Cancel", BS_PUSHBUTTON | WS_TABSTOP, right - T(84), y, T(84), S(25), IDCANCEL);
    DressButtons(d);
    y += S(25) + S(10);

    PlaceDialog(d, right + edge, y);
}

// Returns false if the file cannot be written.
static bool SaveOptions(HWND d) {
    std::vector<Str> changed;
    bool ok = true;
    for (int i = 0; i < OPTION_COUNT; i++) {
        const Option& o = OPTIONS[i];
        if (!o.section) continue;
        Str now = OptionValue(o), value = now;
        HWND c = GetDlgItem(d, IDC_OPTION + i);
        if (o.choices == FOLDER) {
            Str p = CleanFolder(WindowText(c));
            if (p.empty()) WritePrivateProfileStringW(o.section, o.key, NULL, g_ini.c_str());      // Windows' own again
            else if (!SaveFolder(p)) ok = false;
            continue;
        }
        if (o.choices) {
            int at = (int)SendMessageW(c, CB_GETCURSEL, 0, 0), n = 0;
            while (o.choices[n].value) n++;
            if (at >= 0 && at < n) value = o.choices[at].value;
        } else {
            bool on = SendMessageW(c, BM_GETCHECK, 0, 0) == BST_CHECKED;
            if (on != (now != L"0")) value = on ? L"1" : L"0";
        }
        if (value == now) continue;
        if (!WritePrivateProfileStringW(o.section, o.key, value.c_str(), g_ini.c_str())) { ok = false; continue; }
        Log(Str(L"Option ") + o.key + L" = " + value);
        changed.push_back(o.key);
    }
    if (!changed.empty()) ApplyOptions(changed);
    return ok;
}

static INT_PTR CALLBACK OptionsProc(HWND d, UINT m, WPARAM wp, LPARAM lp) {
    Sized as(WINDOW);
    if (LRESULT brush = ControlColor(m, wp, SHADE_FACE)) return brush;
    switch (m) {
    case WM_INITDIALOG:
        SetWindowTextW(d, L"TubeXPerience options");
        CreateOptionControls(d);
        SendMessageW(d, DM_SETDEFID, IDOK, 0);
        SetFocus(GetNextDlgTabItem(d, NULL, FALSE));
        return FALSE;
    case WM_DRAWITEM: return DrawButton((const DRAWITEMSTRUCT*)lp);
    case WM_COMMAND:
        if (LOWORD(wp) == IDCANCEL) { EndDialog(d, 0); return TRUE; }
        if (LOWORD(wp) == IDC_BROWSE) {
            for (int i = 0; i < OPTION_COUNT; i++) if (OPTIONS[i].choices == FOLDER) BrowseFolder(d, IDC_OPTION + i);
            return TRUE;
        }
        if (LOWORD(wp) != IDOK && LOWORD(wp) != IDC_CHECKNOW) break;
        if (!SaveOptions(d)) {
            MessageBoxW(d, (L"The settings could not be saved in\n" + g_ini + L"\n\nThe file or its folder may be read-only, or the name of the download folder has letters of another language.").c_str(),
                        L"TubeXPerience", MB_OK | MB_ICONWARNING);
            return TRUE;
        }
        EndDialog(d, LOWORD(wp));
        return TRUE;
    }
    return FALSE;
}

static void OpenOptions() {
    struct { DLGTEMPLATE t; WORD menu, cls, title; } empty;
    ZeroMemory(&empty, sizeof empty);
    empty.t.style = WS_POPUP | WS_CAPTION | WS_SYSMENU | DS_MODALFRAME;
    INT_PTR pressed = DialogBoxIndirectParamW(g_inst, &empty.t, g_main, OptionsProc, 0);
    if (g_themeDue) ApplyTheme();
    if (g_sizeDue) ApplySize();
    if (pressed == IDC_CHECKNOW) PressCheckNow();
}
