// Which build of yt-dlp suits the Windows that we run on. Included once, by main.cpp.
//
// The normal yt-dlp needs Windows 10. nicolaasjan makes builds for older versions, and the one for XP comes
// with a stand-in for some of Windows' own functions that does not work on newer versions. So there is one for
// each time, and each has a folder of its own: a folder that XP and a newer PC share keeps both.

struct YtDlpBuild {
    const char *repo, *file;           // at GitHub
    const wchar_t *folder, *windows;   // ours, and what the build is for
    int mb;                            // to download
};

// GetVersionEx says 6.2 for all versions after Windows 8.
static void ReadWindows(OSVERSIONINFOW* os) {
    ZeroMemory(os, sizeof *os);
    os->dwOSVersionInfoSize = sizeof *os;
    LONG (WINAPI *get)(OSVERSIONINFOW*) = Newer<LONG (WINAPI*)(OSVERSIONINFOW*)>(L"ntdll.dll", "RtlGetVersion");
    if (!get || get(os) != 0) GetVersionExW(os);
}

// 0x0501 for XP, 0x0601 for 7, 0x0A00 for 10 and 11.
static int WindowsVersion() {
    static int version;
    if (version) return version;
    OSVERSIONINFOW os;
    ReadWindows(&os);
    return version = os.dwMajorVersion << 8 | os.dwMinorVersion;
}

// The processor's own kind: IMAGE_FILE_MACHINE_I386, _AMD64 or _ARM64. We are always I386.
static int NativeMachine() {
    USHORT process, native;
    BOOL (WINAPI *wow)(HANDLE, USHORT*, USHORT*) =
        Newer<BOOL (WINAPI*)(HANDLE, USHORT*, USHORT*)>(L"kernel32.dll", "IsWow64Process2");      // Windows 10
    if (wow && wow(GetCurrentProcess(), &process, &native)) return native;
    SYSTEM_INFO si;
    GetNativeSystemInfo(&si);
    return si.wProcessorArchitecture == PROCESSOR_ARCHITECTURE_AMD64 ? IMAGE_FILE_MACHINE_AMD64 : IMAGE_FILE_MACHINE_I386;
}

static const YtDlpBuild& RightYtDlp() {
    static const YtDlpBuild BUILDS[] = {
        { "nicolaasjan/yt-dlp", "yt-dlp_x86_winXP.zip", L"yt-dlp_x86_winXP", L"Windows XP and Vista", 18 },
        { "nicolaasjan/yt-dlp", "yt-dlp_x86_win7.zip", L"yt-dlp_win7", L"Windows 7 and 8", 17 },
        { "nicolaasjan/yt-dlp", "yt-dlp_win7.zip", L"yt-dlp_win7", L"Windows 7 and 8", 22 },
        { "yt-dlp/yt-dlp", "yt-dlp_win_x86.zip", L"yt-dlp_win", L"Windows 10 and 11", 18 },
        { "yt-dlp/yt-dlp", "yt-dlp_win.zip", L"yt-dlp_win", L"Windows 10 and 11", 23 },
        { "yt-dlp/yt-dlp", "yt-dlp_win_arm64.zip", L"yt-dlp_win", L"Windows 10 and 11", 22 },
    };
    int w = WindowsVersion(), m = NativeMachine();
    if (w < 0x0601) return BUILDS[0];
    if (w < 0x0A00) return BUILDS[m == IMAGE_FILE_MACHINE_AMD64 ? 2 : 1];
    return BUILDS[m == IMAGE_FILE_MACHINE_ARM64 ? 5 : m == IMAGE_FILE_MACHINE_AMD64 ? 4 : 3];
}

// Whether this Windows can start a program at all. The normal yt-dlp.exe needs a newer one than XP.
static bool RunsHere(const Str& path) {
    BYTE b[4096];
    DWORD n = 0;
    HANDLE f = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
    if (f == INVALID_HANDLE_VALUE) return false;
    BOOL ok = ReadFile(f, b, sizeof b, &n, NULL);
    CloseHandle(f);
    if (!ok || n < sizeof(IMAGE_DOS_HEADER)) return false;
    DWORD at = ((IMAGE_DOS_HEADER*)b)->e_lfanew;
    if (at > n || n - at < sizeof(IMAGE_NT_HEADERS32)) return false;
    const IMAGE_NT_HEADERS32* h = (const IMAGE_NT_HEADERS32*)(b + at);
    if (h->Signature != IMAGE_NT_SIGNATURE) return false;
    // These two are at the same place in 64-bit programs.
    if ((h->OptionalHeader.MajorSubsystemVersion << 8 | h->OptionalHeader.MinorSubsystemVersion) > WindowsVersion()) return false;
    int is = h->FileHeader.Machine, native = NativeMachine();
    return is == IMAGE_FILE_MACHINE_I386 || is == native ||
           (is == IMAGE_FILE_MACHINE_AMD64 && native == IMAGE_FILE_MACHINE_ARM64);      // Windows 11 can
}

// Whether a yt-dlp is the build for XP. Its stand-in is KERNELxp.dll, next to the program or, if that is
// a single file, in the list of what it holds, which is at its end.
static bool MadeForXp(const Str& path) {
    static const char MARK[] = "KERNELxp.dll";
    Str folder = path.substr(0, path.rfind(L'\\') + 1) + L"_internal\\";
    if (Exists(folder + L"KERNELxp.dll")) return true;
    if (GetFileAttributesW(folder.c_str()) != INVALID_FILE_ATTRIBUTES) return false;
    HANDLE f = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
    if (f == INVALID_HANDLE_VALUE) return false;
    std::vector<char> b(256 << 10);
    DWORD size = GetFileSize(f, NULL), n = 0;
    SetFilePointer(f, size > b.size() ? size - b.size() : 0, NULL, FILE_BEGIN);
    if (!ReadFile(f, &b[0], b.size(), &n, NULL)) n = 0;
    CloseHandle(f);
    for (DWORD i = 0; i + sizeof MARK - 1 <= n; i++) if (!memcmp(&b[i], MARK, sizeof MARK - 1)) return true;
    return false;
}

static bool YtDlpFits(const Str& path) { return RunsHere(path) && (WindowsVersion() < 0x0601 || !MadeForXp(path)); }

// The folder version comes first: it starts faster because it has nothing to unpack.
static std::vector<Str> YtDlpGuesses() {
    std::vector<Str> g;
    g.push_back(g_dir + RightYtDlp().folder + L"\\yt-dlp.exe");
    g.push_back(g_dir + L"yt-dlp\\yt-dlp.exe");
    g.push_back(g_dir + L"yt-dlp.exe");
    g.push_back(g_dir + L"yt-dlp_x86_winXP.exe");
    g.push_back(g_dir + L"yt-dlp_x86_winXP\\yt-dlp.exe");      // only so that we can say what is wrong with it
    return g;
}
