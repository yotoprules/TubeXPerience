// A newer TubeXPerience: where it comes from, and putting it in the place of the one that is running.
// Included once, by updates.h, which asks the user and does the download like that of the other programs.
//
// Every release at GitHub is called v<version> and has the two files below. The zip holds one folder with
// TubeXPerience.exe and what belongs to it. The version is the one in app.rc, which must be the same.
//
// Windows lets a running program be renamed but not overwritten or deleted. So the running one becomes
// TubeXPerience.old.exe, the new one takes its name and is started, and that one deletes the old one.

static const char SELF_REPO[] = "yotoprules/TubeXPerience";
static const char SELF_SUMS[] = "SHA2-256SUMS";
static std::string SelfFile(const std::string& tag) { return "TubeXPerience-" + tag.substr(tag[0] == 'v') + ".zip"; }

static const wchar_t OLD_EXE[] = L"TubeXPerience.old.exe";

// What app.rc says that this program is, so the number is only kept there.
static Str OwnVersion() {
    HRSRC r = FindResourceW(g_inst, MAKEINTRESOURCEW(VS_VERSION_INFO), (LPCWSTR)RT_VERSION);
    HGLOBAL h = r ? LoadResource(g_inst, r) : NULL;
    const BYTE* p = h ? (const BYTE*)LockResource(h) : NULL;
    DWORD size = p ? SizeofResource(g_inst, r) : 0;
    for (DWORD i = 0; i + sizeof(VS_FIXEDFILEINFO) <= size; i += 4) {
        const VS_FIXEDFILEINFO* f = (const VS_FIXEDFILEINFO*)(p + i);
        if (f->dwSignature != VS_FFI_SIGNATURE) continue;
        Str v = Num(HIWORD(f->dwFileVersionMS)) + L"." + Num(LOWORD(f->dwFileVersionMS));
        if (HIWORD(f->dwFileVersionLS)) v += L"." + Num(HIWORD(f->dwFileVersionLS));
        return v;
    }
    return Str();
}

// Puts fresh, a file in the same folder, in the place of the running program. If any step fails,
// everything is as it was before and *error says why.
static bool ReplaceSelf(const Str& fresh, std::string* error) {
    wchar_t self[MAX_PATH];
    DWORD n = GetModuleFileNameW(NULL, self, MAX_PATH), type = 0;
    if (!n || n >= MAX_PATH) { *error = "the folder's name is too long"; return false; }
    if (!GetBinaryTypeW(fresh.c_str(), &type) || type != SCS_32BIT_BINARY) { *error = "the new file is not a program"; return false; }
    Str old = g_dir + OLD_EXE;
    DeleteFileW(old.c_str());
    if (!MoveFileExW(self, old.c_str(), MOVEFILE_REPLACE_EXISTING)) {
        *error = "the old program could not be renamed (error " + ToUtf8(Num((int)GetLastError())) + ")";
        return false;
    }
    if (!MoveFileW(fresh.c_str(), self)) {
        *error = "the new program could not be put in place (error " + ToUtf8(Num((int)GetLastError())) + ")";
        if (!MoveFileW(old.c_str(), self)) *error += ". The old one is now called TubeXPerience.old.exe";
        return false;
    }
    return true;
}

// Takes over what came along with the new program. The user's settings stay, new ones have a default.
static void TakeCompanions(const Str& folder) {
    static const wchar_t* const FILES[] = { L"README.txt", L"LICENSE", L"COPYRIGHT.txt", L"THIRD-PARTY.txt" };
    for (size_t i = 0; i < sizeof FILES / sizeof *FILES; i++)
        MoveFileExW((folder + L"\\" + FILES[i]).c_str(), (g_dir + FILES[i]).c_str(), MOVEFILE_REPLACE_EXISTING);
    MoveFileW((folder + L"\\TubeXPerience.ini").c_str(), g_ini.c_str());       // fails if there is one
}

// Starts the program that ReplaceSelf put in place. The caller closes this one.
static bool StartReplaced() {
    wchar_t self[MAX_PATH];
    // Windows still knows this program by the name that it was started with.
    if (!GetModuleFileNameW(NULL, self, MAX_PATH)) return false;
    STARTUPINFOW si;
    PROCESS_INFORMATION pi;
    ZeroMemory(&si, sizeof si);
    si.cb = sizeof si;
    if (!CreateProcessW(self, NULL, NULL, NULL, FALSE, 0, NULL, g_dir.c_str(), &si, &pi)) return false;
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    return true;
}

// At the start: the replaced program may take a moment to close. Not worth waiting for, as the next start tries again.
static DWORD WINAPI DropOldThread(void*) {
    Str old = g_dir + OLD_EXE;
    for (int i = 0; i < 20 && !DeleteFileW(old.c_str()) && GetLastError() != ERROR_FILE_NOT_FOUND; i++) Sleep(500);
    return 0;
}

static void DropOldSelf() {
    if (GetFileAttributesW((g_dir + OLD_EXE).c_str()) == INVALID_FILE_ATTRIBUTES) return;
    HANDLE t = CreateThread(NULL, 0, DropOldThread, NULL, 0, NULL);
    if (t) CloseHandle(t);
}
