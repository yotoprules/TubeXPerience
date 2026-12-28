// The toolbar in the taskbar, for Windows XP to 10: putting it there, telling it what plays, doing what it asks for.
// Included once, by main.cpp. The toolbar itself is the DLL in the folder toolbar, which Windows Explorer loads.
//
// The DLLs for 32-bit and 64-bit Explorers are inside this program and are written to the user's application data when
// the option is on. Not next to TubeXPerience.exe: that folder can be on another PC, and Explorer would crash when the
// connection is lost. Explorer keeps a DLL that it has loaded, so a changed one gets another name.
//
// It is registered for this user only, which needs no administrator. TubeXPerience can be in several folders. The last
// one that was started with the option on is the one that the toolbar starts.

#include "toolbar/link.h"

static const wchar_t TOOLBAR_KEY[] = L"Software\\Classes\\CLSID\\" TOOLBAR_CLSID;
static const wchar_t DESK_BANDS[] = L"{00021492-0000-0000-C000-000000000046}";         // the category of toolbars
enum { TOOLBAR_ADDED = 200, TOOLBAR_HINT };        // from us to ourselves, next to those in link.h

static UINT g_toolbarMessage;
static HWND g_toolbar;                 // its window, in Explorer
static ToolbarState g_toolbarTold;

// ---------------------------------------------------------------- whether it is possible

// Windows 11 has no toolbars in its taskbar any more, and there is no DLL for ARM.
static bool ToolbarPossible() {
    OSVERSIONINFOW os;
    ReadWindows(&os);
    return (os.dwMajorVersion < 10 || (os.dwBuildNumber & 0xFFFF) < 22000) && NativeMachine() != IMAGE_FILE_MACHINE_ARM64;
}

static bool Explorer64() { return NativeMachine() == IMAGE_FILE_MACHINE_AMD64; }

// ---------------------------------------------------------------- the registry

// Explorer reads the keys of its own kind of program.
static REGSAM OwnView() { return Explorer64() ? KEY_WOW64_64KEY : 0; }

static Str ToolbarValue(const wchar_t* key, const wchar_t* name) {
    HKEY k;
    wchar_t b[MAX_PATH + 1];
    DWORD n = MAX_PATH * sizeof *b, type = 0;
    ZeroMemory(b, sizeof b);
    if (RegOpenKeyExW(HKEY_CURRENT_USER, key, 0, KEY_READ | OwnView(), &k)) return Str();
    LONG e = RegQueryValueExW(k, name, NULL, &type, (BYTE*)b, &n);
    RegCloseKey(k);
    return e || type != REG_SZ ? Str() : Str(b);
}

static bool SetToolbarValue(const Str& key, const wchar_t* name, const Str& value) {
    HKEY k;
    if (RegCreateKeyExW(HKEY_CURRENT_USER, key.c_str(), 0, NULL, 0, KEY_WRITE | OwnView(), NULL, &k, NULL)) return false;
    LONG e = value.empty() ? 0 : RegSetValueExW(k, name, 0, REG_SZ, (const BYTE*)value.c_str(), (DWORD)(value.size() + 1) * sizeof(wchar_t));
    RegCloseKey(k);
    return !e;
}

// A key must be empty before it can be deleted.
static void DropToolbarKey(const Str& key) {
    LONG (WINAPI *drop)(HKEY, LPCWSTR, REGSAM, DWORD) = Newer<LONG (WINAPI*)(HKEY, LPCWSTR, REGSAM, DWORD)>(L"advapi32.dll", "RegDeleteKeyExW");
    if (drop && Explorer64()) drop(HKEY_CURRENT_USER, key.c_str(), KEY_WOW64_64KEY, 0);        // not in 32-bit XP
    else RegDeleteKeyW(HKEY_CURRENT_USER, key.c_str());
}

// Explorer remembers which toolbars there are, and only looks again when this is gone.
static void ForgetToolbars() {
    static const wchar_t* const PLACES[] = { L"Component Categories\\", L"Component Categories64\\" };
    for (int i = 0; i < 2; i++)
        RegDeleteKeyW(HKEY_CURRENT_USER, (Str(L"Software\\Microsoft\\Windows\\CurrentVersion\\Explorer\\Discardable\\PostSetup\\") + PLACES[i] + DESK_BANDS + L"\\Enum").c_str());
}

static Str OwnPath() {
    wchar_t b[MAX_PATH];
    DWORD n = GetModuleFileNameW(NULL, b, MAX_PATH);
    return n && n < MAX_PATH ? Str(b) : Str();
}

// ---------------------------------------------------------------- the DLL

static Str ToolbarFolder() {
    wchar_t p[MAX_PATH];
    if (SHGetFolderPathW(NULL, CSIDL_APPDATA, NULL, 0, p) != S_OK) return Str();
    return Str(p) + L"\\TubeXPerience\\toolbar";
}

// Deletes the DLLs but for one. Those that Explorer still uses stay until the next time.
static void DropToolbarFiles(const Str& but) {
    Str folder = ToolbarFolder();
    if (folder.empty()) return;
    WIN32_FIND_DATAW d;
    HANDLE h = FindFirstFileW((folder + L"\\toolbar*").c_str(), &d);
    if (h != INVALID_HANDLE_VALUE) {
        do if (but != d.cFileName) DeleteFileW((folder + L"\\" + d.cFileName).c_str());
        while (FindNextFileW(h, &d));
        FindClose(h);
    }
    RemoveDirectoryW(folder.c_str());  // only if nothing is left in it
}

// Writes the DLL if it is not there yet. Returns its path, or nothing.
static Str WriteToolbar() {
    int id = Explorer64() ? TOOLBAR64_DATA : TOOLBAR32_DATA;
    HRSRC r = FindResourceW(g_inst, MAKEINTRESOURCEW(id), (LPCWSTR)RT_RCDATA);
    const BYTE* d = (const BYTE*)Resource(id);
    DWORD size = r ? SizeofResource(g_inst, r) : 0, n = 0, sum = 2166136261u;
    Str folder = ToolbarFolder();
    if (!d || !size || folder.empty()) return Str();
    for (DWORD i = 0; i < size; i++) sum = (sum ^ d[i]) * 16777619u;           // FNV-1a, only to tell versions apart
    wchar_t name[40];
    wsprintfW(name, L"toolbar%d-%08x.dll", Explorer64() ? 64 : 32, sum);
    Str path = folder + L"\\" + name, fresh = path + L".new";
    WIN32_FILE_ATTRIBUTE_DATA a;
    if (!GetFileAttributesExW(path.c_str(), GetFileExInfoStandard, &a) || a.nFileSizeLow != size) {
        CreateDirectoryW(folder.substr(0, folder.find_last_of(L'\\')).c_str(), NULL);
        CreateDirectoryW(folder.c_str(), NULL);
        HANDLE f = CreateFileW(fresh.c_str(), GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, 0, NULL);
        if (f == INVALID_HANDLE_VALUE) return Str();
        bool ok = WriteFile(f, d, size, &n, NULL) && n == size;
        CloseHandle(f);
        if (!ok || !MoveFileExW(fresh.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING)) { DeleteFileW(fresh.c_str()); return Str(); }
    }
    DropToolbarFiles(name);
    return path;
}

// ---------------------------------------------------------------- putting it there and taking it away

// Makes the toolbar one that the user can pick. Does nothing if all is as it should be.
static bool OfferToolbar() {
    Str dll = WriteToolbar(), self = OwnPath(), key = TOOLBAR_KEY, server = key + L"\\InprocServer32";
    if (dll.empty() || self.empty()) { Log(L"The toolbar could not be written"); return false; }
    if (ToolbarValue(server.c_str(), NULL) == dll && ToolbarValue(TOOLBAR_KEY, TOOLBAR_PROGRAM) == self) return true;
    bool ok = SetToolbarValue(key, NULL, L"TubeXPerience") && SetToolbarValue(key, TOOLBAR_PROGRAM, self) &&
              SetToolbarValue(server, NULL, dll) && SetToolbarValue(server, L"ThreadingModel", L"Apartment") &&
              SetToolbarValue(key + L"\\Implemented Categories\\" + DESK_BANDS, NULL, L"");
    ForgetToolbars();
    Log(ok ? L"The toolbar is registered" : L"The toolbar could not be registered");
    return ok;
}

static BOOL CALLBACK IsToolbar(HWND h, LPARAM found) {
    wchar_t b[40];
    if (!GetClassNameW(h, b, 40) || lstrcmpW(b, TOOLBAR_CLASS)) return TRUE;
    *(HWND*)found = h;
    return FALSE;
}

static HWND FindToolbar() {
    if (g_toolbar && IsWindow(g_toolbar)) return g_toolbar;
    HWND bar = NULL, h = NULL;
    while (!h && (bar = FindWindowExW(NULL, bar, L"Shell_TrayWnd", NULL)) != NULL) EnumChildWindows(bar, IsToolbar, (LPARAM)&h);
    return g_toolbar = h;
}

static void RemoveToolbar() {
    if (HWND h = FindToolbar()) PostMessageW(h, g_toolbarMessage, TOOLBAR_LEAVE, 0);
    Str key = TOOLBAR_KEY;
    DropToolbarKey(key + L"\\Implemented Categories\\" + DESK_BANDS);
    DropToolbarKey(key + L"\\Implemented Categories");
    DropToolbarKey(key + L"\\InprocServer32");
    DropToolbarKey(key);
    ForgetToolbars();
    DropToolbarFiles(Str());
}

// For the uninstaller, which runs TubeXPerience.exe /removetoolbar. One that belongs to another copy stays.
static void UninstallToolbar() {
    Str program = ToolbarValue(TOOLBAR_KEY, TOOLBAR_PROGRAM);
    if (!program.empty() && (!lstrcmpiW(program.c_str(), OwnPath().c_str()) || !Exists(program))) RemoveToolbar();
}

// ITrayDeskBand, which came with Vista. The headers leave it out in a program for XP.
struct TrayBand : public IUnknown {
    virtual HRESULT STDMETHODCALLTYPE ShowDeskBand(REFCLSID) = 0;
    virtual HRESULT STDMETHODCALLTYPE HideDeskBand(REFCLSID) = 0;
    virtual HRESULT STDMETHODCALLTYPE IsDeskBandShown(REFCLSID) = 0;
    virtual HRESULT STDMETHODCALLTYPE DeskBandRegistrationChanged() = 0;
};

// Explorer has a way to ask for it since Vista. From Windows 7 on it asks the user first. This can take a while.
static DWORD WINAPI AddToolbarThread(void*) {
    static const CLSID TRAY = /* CLSID_TrayDeskBand */ { 0xE6442437, 0x6C68, 0x4F52, { 0x94, 0xDD, 0x2C, 0xFE, 0xD2, 0x67, 0xEF, 0xB9 } };
    static const CLSID OURS = { 0x6E0D3C1B, 0x52A7, 0x4F0E, { 0x9B, 0x1D, 0x7C, 0x35, 0xA8, 0xE4, 0xF2, 0x16 } };
    static const IID ITRAY = { 0x6D67E846, 0x5B9C, 0x4DB8, { 0x9C, 0xBC, 0xDD, 0xE1, 0x2F, 0x42, 0x54, 0xF1 } };
    TrayBand* tray = NULL;
    HRESULT com = CoInitializeEx(NULL, COINIT_APARTMENTTHREADED), hr = CoCreateInstance(TRAY, NULL, CLSCTX_ALL, ITRAY, (void**)&tray);
    if (SUCCEEDED(hr) && tray) {
        // Explorer sometimes does not know a new one the first time.
        for (int i = 0; i < 3; i++) {
            tray->DeskBandRegistrationChanged();
            if (tray->IsDeskBandShown(OURS) == S_OK) { hr = S_OK; break; }
            if (SUCCEEDED(hr = tray->ShowDeskBand(OURS))) break;
            Sleep(500);
        }
        tray->Release();
    }
    if (SUCCEEDED(com)) CoUninitialize();
    PostMessageW(g_main, g_toolbarMessage, TOOLBAR_ADDED, hr);
    return 0;
}

// The option was changed. What there is to say comes when its window is closed.
static void ToolbarChanged() {
    if (!OptionOn(L"TaskbarToolbar")) { RemoveToolbar(); return; }
    bool ok = OfferToolbar();
    if (ok && FindToolbar()) return;
    if (ok && WindowsVersion() >= 0x0600) {
        HANDLE t = CreateThread(NULL, 0, AddToolbarThread, NULL, 0, NULL);
        if (t) { CloseHandle(t); return; }
    }
    PostMessageW(g_main, g_toolbarMessage, TOOLBAR_HINT, ok);
}

static void ToolbarHint(bool ok) {
    if (g_fullscreen || (ok && FindToolbar())) return;
    MessageBoxW(g_main, ok ?
        L"To see the toolbar, click an empty part of the taskbar with the right mouse button, and pick Toolbars, TubeXPerience.\n\n"
        L"If it is not in that menu, log off from Windows and on again." :
        L"The toolbar could not be set up. Details are in the logs folder.", L"TubeXPerience", MB_OK | (ok ? MB_ICONINFORMATION : MB_ICONWARNING));
}

// ---------------------------------------------------------------- talking to it

static void CopyText(wchar_t* to, int room, const Str& s) { lstrcpynW(to, s.c_str(), room); }

// Tells the toolbar what is new, if anything is. Called every second, and whenever something changes that should show at once.
static void TellToolbar(bool always, bool closing) {
    if (!g_toolbar) return;
    if (!IsWindow(g_toolbar)) { g_toolbar = NULL; return; }            // Explorer has ended. The next toolbar says hello
    ToolbarState s;
    ZeroMemory(&s, sizeof s);
    if (!closing) {
        s.flags = TOOLBAR_RUNS | (g_dark ? TOOLBAR_DARK : 0);
        s.volume = (int)SendMessageW(g_volume, TBM_GETPOS, 0, 0);
    }
    if (!closing && g_playerView) {
        s.flags |= TOOLBAR_VIDEO | (IsWindowEnabled(g_pause) ? TOOLBAR_CAN_TOGGLE : 0) | (IsWindowEnabled(g_seek) ? TOOLBAR_CAN_SEEK : 0) |
                   (!g_paused && !g_ended ? TOOLBAR_PLAYING : 0) | (HasNext() ? TOOLBAR_HAS_NEXT : 0) | (g_live ? TOOLBAR_LIVE : 0);
        s.pos = g_pos;
        s.length = g_length;
        CopyText(s.title, sizeof s.title / sizeof *s.title, g_playTitle);
        CopyText(s.channel, sizeof s.channel / sizeof *s.channel, NoEmoji(g_playChannel));
    }
    if (!always && !memcmp(&s, &g_toolbarTold, sizeof s)) return;
    g_toolbarTold = s;
    COPYDATASTRUCT c = { TOOLBAR_STATE, sizeof s, &s };
    DWORD_PTR answer;
    // An Explorer that hangs must not hold us up.
    SendMessageTimeoutW(g_toolbar, WM_COPYDATA, (WPARAM)g_main, (LPARAM)&c, SMTO_ABORTIFHUNG | SMTO_BLOCK, 200, &answer);
}

static void ToolbarSays(int what, LPARAM number) {
    switch (what) {
    case TOOLBAR_HELLO: {
        HWND h = (HWND)number, is = NULL;
        IsToolbar(h, (LPARAM)&is);
        if (is) { g_toolbar = h; TellToolbar(true); }
        return;
    }
    case TOOLBAR_OPEN: {
        if (IsIconic(g_main)) ShowWindow(g_main, SW_RESTORE);
        SetForegroundWindow(GetLastActivePopup(g_main));
        return;
    }
    case TOOLBAR_TOGGLE: MediaCommand(MEDIA_TOGGLE); break;
    case TOOLBAR_STOP: if (g_playerView) BackToResults(L""); break;       // MEDIA_STOP only pauses
    case TOOLBAR_PREVIOUS: MediaCommand(MEDIA_PREVIOUS); break;
    case TOOLBAR_NEXT: MediaCommand(MEDIA_NEXT); break;
    case TOOLBAR_SEEK: if (g_playerView) SeekTo((int)number); break;
    case TOOLBAR_VOLUME: SetVolume((int)number); break;
    case TOOLBAR_ADDED:
        Log(L"Windows was asked to show the toolbar: " + Num((int)number));
        if (number < 0) ToolbarHint(true);
        return;
    case TOOLBAR_HINT: ToolbarHint(number != 0); return;
    default: return;
    }
    TellToolbar();
}

// Once the window is there.
static void StartToolbar() {
    if (OptionOn(L"TaskbarToolbar") && ToolbarPossible()) OfferToolbar();
    if (FindToolbar()) TellToolbar(true);
}
