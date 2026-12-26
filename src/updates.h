// Checks whether yt-dlp and MPlayer are there and right, asks the user, and fetches them.
// Part of the window, included once, by main.cpp. The work is done by download.cpp and unpack.cpp.
//
// yt-dlp: always the newest build for Windows XP, by nicolaasjan at GitHub. YouTube changes often, so an old
// one stops working. MPlayer: only the build that PATCHES in main.cpp was made for, never a newer one.
//
// TubeXPerience itself: see selfupdate.h. It goes on running as it is until the user starts it again.
//
// Nothing is fetched before the user has said yes. What was fetched is unpacked next to the old one, which
// is only replaced once everything is there and its checksum is right.

static const char YTDLP_REPO[] = "nicolaasjan/yt-dlp";
static const char YTDLP_FILE[] = "yt-dlp_x86_winXP.zip";
static const char MPLAYER_URL[] = "https://downloads.sourceforge.net/project/mplayer-win32/MPlayer%20and%20MEncoder/"
    "r38677%2Bg1bce40cb73/MPlayer-generic-r38677%2Bg1bce40cb73.7z";
static const char MPLAYER_SUM[] = "b6e3b2ee09a5758e17d0cf577f0774fee23d5b5e131a497e5d3748773721bde6";
enum { MPLAYER_SIZE = 45853710 };      // of mplayer.exe

enum { YTDLP = 1, MPLAYER = 2, SELF = 4 };     // used as flags

#include "selfupdate.h"

enum UpdateStage { STAGE_CHECKED, STAGE_READY, STAGE_DONE };
enum { FIRST_CHECK_MS = 20000, QUIET_MS = 2000 };

// What the thread works on. While it runs, the window only looks at the fields that say so.
struct Update {
    int agreed;                        // the user wants these, so do not ask again
    bool asked;                        // the user pressed the button, so tell the outcome
    bool online;                       // whether to look for a new yt-dlp
    bool selfOnline;                   // and for a new TubeXPerience
    int offer, missing;                // what there is to install, and which of it is not there at all
    Str ytPath, mpPath;                // where they are now
    Str ytHave;                        // its version
    std::string ytNew, ytSum;          // the newest version, and the checksum of its zip
    std::string selfNew, selfSum;      // the same for TubeXPerience, its version as the release calls it
    std::string error, selfError;      // the second is about looking for a new TubeXPerience
    int failed;                        // the one that error is about, 0: the check
    int tool;                          // the one that is being installed
    int installed;                     // what is done
    HANDLE go;                         // set by the window when the old one may be replaced
};

static Update* g_update;               // what is being done now, or waits for an answer
static bool g_updateRunning;           // a thread is at it
static bool g_updateAsk;               // it is time to ask the user
static bool g_updateDialog;            // we are asking right now
static bool g_updateReady;             // the thread waits for go
static Str g_selfInstalled;            // the version that is in place, and runs once we are started again
static bool g_selfAsk;                 // it is time to offer that
static Str g_updateNews;               // to be told when the user is back at the list
static bool g_updateBad;               // and it is bad news
static DWORD g_updateAt;               // when to look for the first time, 0 for never
static volatile LONG g_updateDone, g_updateTotal;      // in KB
static volatile LONG g_updateUnpacks, g_updateStop;

static const wchar_t* ToolName(int tool) { return tool == YTDLP ? L"yt-dlp" : tool == MPLAYER ? L"MPlayer" : L"TubeXPerience"; }
static Str ToolFolder(int tool) { return g_dir + (tool == YTDLP ? L"yt-dlp_x86_winXP" : tool == MPLAYER ? L"mplayer" : L"TubeXPerience"); }
static Str ToolArchive(int tool) { return ToolFolder(tool) + L".download"; }

static void UpdateLog(const std::string& s) {          // from the thread
    std::string* m = new std::string(s);
    if (!PostMessageW(g_main, WM_RELAY_LOG, 0, (LPARAM)m)) delete m;
}

// ---------------------------------------------------------------- what is there

// The version that is written into a program, without starting it.
static Str FileVersion(const Str& path) {
    DWORD zero, n = GetFileVersionInfoSizeW(path.c_str(), &zero);
    if (!n) return Str();
    std::vector<BYTE> b(n);
    wchar_t key[64], *text;
    UINT len;
    if (!GetFileVersionInfoW(path.c_str(), 0, n, &b[0])) return Str();
    // yt-dlp says that its texts have no language, but files them under American English.
    WORD ids[] = { 0x0409, 1200, 0, 1200 }, *said;
    for (int i = -2; i < 4; i += 2) {
        const WORD* t = ids + i;
        if (i < 0) {
            if (!VerQueryValueW(&b[0], (LPWSTR)L"\\VarFileInfo\\Translation", (void**)&said, &len) || len < 4) continue;
            t = said;
        }
        wsprintfW(key, L"\\StringFileInfo\\%04x%04x\\FileVersion", t[0], t[1]);
        if (VerQueryValueW(&b[0], key, (void**)&text, &len) && len) return text;
    }
    return Str();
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
    OSVERSIONINFOW os;
    os.dwOSVersionInfoSize = sizeof os;
    GetVersionExW(&os);
    DWORD needs = h->OptionalHeader.MajorSubsystemVersion << 16 | h->OptionalHeader.MinorSubsystemVersion;
    if (needs > (os.dwMajorVersion << 16 | os.dwMinorVersion)) return false;
    SYSTEM_INFO si;
    GetNativeSystemInfo(&si);
    return h->FileHeader.Machine == IMAGE_FILE_MACHINE_I386 || si.wProcessorArchitecture != PROCESSOR_ARCHITECTURE_INTEL;
}

// Whether PATCHES fits. The size tells for the build that we know, and any other is searched.
static bool RightMPlayer(const Str& path) {
    HANDLE f = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
    if (f == INVALID_HANDLE_VALUE) return true;        // nothing to be said about it
    DWORD size = GetFileSize(f, NULL);
    bool ok = size == MPLAYER_SIZE;
    HANDLE m = ok ? NULL : CreateFileMappingW(f, NULL, PAGE_READONLY, 0, 0, NULL);
    const BYTE* d = m ? (const BYTE*)MapViewOfFile(m, FILE_MAP_READ, 0, 0, 0) : NULL;
    if (d) {
        std::vector<Change> changes;
        ok = FindPatches(d, size, &changes);
        UnmapViewOfFile(d);
    }
    if (m) CloseHandle(m);
    CloseHandle(f);
    return ok;
}

// ---------------------------------------------------------------- the thread

// Deletes a folder that we have made, with everything in it. Links are not followed.
static void DeleteTree(const Str& folder) {
    WIN32_FIND_DATAW d;
    HANDLE h = FindFirstFileW((folder + L"\\*").c_str(), &d);
    if (h == INVALID_HANDLE_VALUE) return;
    do {
        if (!lstrcmpW(d.cFileName, L".") || !lstrcmpW(d.cFileName, L"..")) continue;
        Str p = folder + L"\\" + d.cFileName;
        bool link = d.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT;
        if (!(d.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) {
            if (d.dwFileAttributes & FILE_ATTRIBUTE_READONLY) SetFileAttributesW(p.c_str(), FILE_ATTRIBUTE_NORMAL);
            DeleteFileW(p.c_str());
        } else if (link) RemoveDirectoryW(p.c_str());
        else DeleteTree(p);
    } while (FindNextFileW(h, &d));
    FindClose(h);
    RemoveDirectoryW(folder.c_str());
}

// Deletes what came with yt-dlp. If the user has put something else there, that stays.
static void DeleteYtDlp(const Str& folder) {
    DeleteTree(folder + L"\\_internal");
    DeleteFileW((folder + L"\\yt-dlp.exe").c_str());
    DeleteFileW((folder + L"\\psapi.dll").c_str());
    RemoveDirectoryW(folder.c_str());
}

static bool Progress(void*, long long done, long long total) {
    g_updateDone = (LONG)(done >> 10);
    g_updateTotal = (LONG)(total >> 10);
    return !g_updateStop;
}

static void CheckTools(Update* u, Net* n) {
    if (u->ytPath.empty()) u->missing |= YTDLP;
    if (u->mpPath.empty()) u->missing |= MPLAYER;
    else if (!RightMPlayer(u->mpPath)) u->offer |= MPLAYER;
    u->offer |= u->missing;
    if (!u->ytPath.empty()) {
        u->ytHave = FileVersion(u->ytPath);
        if (!RunsHere(u->ytPath)) u->ytHave.clear();
        UpdateLog("yt-dlp here: " + (u->ytHave.empty() ? std::string("unknown version") : ToUtf8(u->ytHave)));
    }
    if (!u->online && !(u->offer & YTDLP)) return;
    std::string list;
    if (!n) { u->error = "no network"; return; }
    if (!LatestRelease(n, YTDLP_REPO, &u->ytNew, &u->error)) return;
    UpdateLog("Newest yt-dlp for XP: " + u->ytNew);
    if (!(u->offer & YTDLP) && CompareVersions(ToUtf8(u->ytHave).c_str(), u->ytNew.c_str()) >= 0) return;
    if (!FetchText(n, ReleaseFile(YTDLP_REPO, u->ytNew, "SHA2-256SUMS"), &list, &u->error)) return;
    u->ytSum = SumOf(list, YTDLP_FILE);
    if (u->ytSum.empty()) { u->error = "the newest yt-dlp has no version for Windows XP"; return; }
    u->offer |= YTDLP;
}

// Failing here is no reason to bother anyone, unless they asked.
static void CheckSelf(Update* u, Net* n) {
    std::string list, *e = &u->selfError;
    if (!u->selfOnline || u->missing) return;          // first things first
    if (!n) { *e = "no network"; return; }
    if (!LatestRelease(n, SELF_REPO, &u->selfNew, e)) return;
    UpdateLog("Newest TubeXPerience: " + u->selfNew);
    if (CompareVersions(ToUtf8(OwnVersion()).c_str(), u->selfNew.c_str()) >= 0) return;
    if (!FetchText(n, ReleaseFile(SELF_REPO, u->selfNew, SELF_SUMS), &list, e)) return;
    u->selfSum = SumOf(list, SelfFile(u->selfNew));
    if (u->selfSum.empty()) { *e = "the newest release is not complete yet"; return; }
    u->offer |= SELF;
}

static bool Enough(int tool) {
    ULARGE_INTEGER avail;
    return !GetDiskFreeSpaceExW(g_dir.c_str(), &avail, NULL, NULL) || avail.QuadPart >> 20 >= (tool == YTDLP ? 60 : tool == MPLAYER ? 130 : 20);
}

// Puts the new folder in the place of the old one. A folder cannot be renamed while something in it runs,
// and the yt-dlp that we have just let go of takes a moment to end.
static bool Replace(Update* u, const Str& fresh) {
    Str to = ToolFolder(u->tool), old;
    if (GetFileAttributesW(to.c_str()) != INVALID_FILE_ATTRIBUTES) {
        for (int i = 1; old.empty(); i++) {
            Str name = to + L"-old" + (i > 1 ? Num(i) : Str());
            if (u->tool == YTDLP) DeleteYtDlp(name);
            if (GetFileAttributesW(name.c_str()) == INVALID_FILE_ATTRIBUTES) old = name;
        }
        BOOL ok = FALSE;
        for (int i = 0; i < 60 && !(ok = MoveFileW(to.c_str(), old.c_str())); i++) Sleep(500);
        if (!ok) { u->error = "the old one is still in use. Close other copies of TubeXPerience and try again"; return false; }
    }
    // Virus scanners like to hold on to new files for a moment.
    BOOL ok = FALSE;
    for (int i = 0; i < 20 && !(ok = MoveFileW(fresh.c_str(), to.c_str())); i++) Sleep(500);
    if (!ok) {
        if (!old.empty()) MoveFileW(old.c_str(), to.c_str());
        u->error = "the new folder could not be put in place";
        return false;
    }
    if (u->tool == YTDLP && !old.empty()) for (int i = 0; i < 20; i++) {
        DeleteYtDlp(old);
        if (!Exists(old + L"\\yt-dlp.exe")) break;
        Sleep(500);
    }
    return true;
}

static bool Install(Update* u, Net* n) {
    static const char* const UNWANTED[] = { "mencoder.exe", "vfw2menc.exe", NULL };       // 44 MB that we never use
    bool yt = u->tool == YTDLP, self = u->tool == SELF;
    Str archive = ToolArchive(u->tool), fresh = ToolFolder(u->tool) + L".new";
    if (!Enough(u->tool)) { u->error = "there is not enough room on the disk"; return false; }
    if (!n) { u->error = "no network"; return false; }
    g_updateDone = g_updateTotal = g_updateUnpacks = 0;
    if (!Download(n, yt ? ReleaseFile(YTDLP_REPO, u->ytNew, YTDLP_FILE) :
                  self ? ReleaseFile(SELF_REPO, u->selfNew, SelfFile(u->selfNew)) : MPLAYER_URL, archive.c_str(),
                  yt ? u->ytSum : self ? u->selfSum : MPLAYER_SUM, Progress, NULL, &u->error)) return false;
    // Unpacking needs the processor and up to 110 MB of memory, and a video that is playing needs them more.
    while (g_playerView && !g_updateStop) Sleep(500);
    g_updateDone = g_updateTotal = 0;
    g_updateUnpacks = 1;
    DeleteTree(fresh);
    UnpackOptions o;
    o.progress = Progress;
    if (!yt) { o.dropTop = true; o.skip = UNWANTED; }
    bool ok = Unpack(archive.c_str(), fresh.c_str(), o, &u->error);
    DeleteFileW(archive.c_str());
    Str exe = fresh + (yt ? L"\\yt-dlp.exe" : self ? L"\\TubeXPerience.exe" : L"\\mplayer.exe");
    if (ok && (!Exists(exe) || !RunsHere(exe))) { ok = false; u->error = "it does not run on this Windows"; }
    if (ok && self) {
        // A release with the wrong program in it would be offered again and again.
        if (CompareVersions(ToUtf8(FileVersion(exe)).c_str(), u->selfNew.c_str())) { ok = false; u->error = "the release holds another version"; }
        else if (ReplaceSelf(exe, &u->error)) TakeCompanions(fresh);
        else ok = false;
        DeleteTree(fresh);
    } else if (ok) {
        PostMessageW(g_main, WM_UPDATE, STAGE_READY, 0);
        WaitForSingleObject(u->go, INFINITE);
        ok = Replace(u, fresh);
    }
    if (!ok) DeleteTree(fresh);
    return ok;
}

static DWORD WINAPI UpdateThread(void* p) {
    Update* u = (Update*)p;
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL);
    // Two copies of TubeXPerience in one folder must not do this at the same time.
    Str name = L"TubeXPerience update " + g_dir;
    for (size_t i = 0; i < name.size(); i++) if (name[i] == L'\\') name[i] = L'/';
    if (name.size() > 250) name.erase(0, name.size() - 250);
    HANDLE only = CreateMutexW(NULL, FALSE, name.c_str());
    DWORD w = only ? WaitForSingleObject(only, 0) : WAIT_FAILED;
    bool mine = w == WAIT_OBJECT_0 || w == WAIT_ABANDONED;
    if (mine) for (int t = YTDLP; t <= SELF; t <<= 1) {         // left over if we were closed in the middle
        DeleteFileW(ToolArchive(t).c_str());
        DeleteTree(ToolFolder(t) + L".new");
    }
    Net* n = NetOpen();
    UpdateStage stage = STAGE_CHECKED;
    if (!u->offer) { CheckTools(u, n); CheckSelf(u, n); }
    int todo = u->offer & u->agreed;
    if (todo) {
        if (!(todo & YTDLP)) u->error.clear();         // it was about yt-dlp
        stage = STAGE_DONE;
        if (!mine) u->error = "another copy of TubeXPerience is just doing that";
        else for (int t = YTDLP; t <= SELF; t <<= 1) if (todo & t) {
            if (t == YTDLP && u->ytSum.empty()) continue;      // u->error says why
            std::string before;
            before.swap(u->error);
            u->tool = t;
            if (Install(u, n)) u->installed |= t;
            else if (before.empty()) u->failed = t;
            if (u->error.empty()) u->error.swap(before);
            PostMessageW(g_main, WM_UPDATE, STAGE_READY, 1);   // it may be started again
            if (g_updateStop) break;
        }
    }
    if (n) NetClose(n);
    if (mine) ReleaseMutex(only);
    if (only) CloseHandle(only);
    PostMessageW(g_main, WM_UPDATE, stage, 0);
    return 0;
}

// ---------------------------------------------------------------- the window's side

static void RunUpdate(Update* u) {
    g_update = u;
    g_updateAsk = g_updateReady = false;
    g_updateStop = g_updateDone = g_updateTotal = g_updateUnpacks = 0;
    g_updateAt = 0;
    if (!u->go) u->go = CreateEventW(NULL, FALSE, FALSE, NULL);
    HANDLE th = CreateThread(NULL, 0, UpdateThread, u, 0, NULL);
    g_updateRunning = th != NULL;
    if (th) CloseHandle(th);
}

static void EndUpdate() {
    if (g_update && g_update->go) CloseHandle(g_update->go);
    delete g_update;
    g_update = NULL;
    g_updateAsk = false;
}

static Str CheckDay() { return Num(Today()); }

// agreed: what to install without asking first. asked: the user wants to know how it turns out.
static void CheckForUpdates(int agreed, bool asked) {
    if (g_updateRunning) return;
    EndUpdate();
    Update* u = new Update();
    u->agreed = agreed;
    u->asked = asked;
    u->ytPath = ToolHere(L"YtDlp", YtDlpGuesses());
    u->mpPath = ToolHere(L"MPlayer", MPlayerGuesses());
    u->selfOnline = g_selfInstalled.empty() &&
        (asked || (OptionOn(L"CheckSelf") && Ini(L"Updates", L"LastSelfCheck", L"") != CheckDay()));
    u->online = asked || (OptionOn(L"CheckYtDlp") && Ini(L"Updates", L"LastCheck", L"") != CheckDay());
    RunUpdate(u);
}

// At the start. Only what is missing is urgent, the rest waits until the first list is there.
static void StartUpdates() {
    bool all = !ToolHere(L"YtDlp", YtDlpGuesses()).empty() && !ToolHere(L"MPlayer", MPlayerGuesses()).empty();
    if (all) { g_updateAt = GetTickCount() + FIRST_CHECK_MS; if (!g_updateAt) g_updateAt = 1; }
    else CheckForUpdates(0, false);
}

// For a program that is needed right now and not there. True if it is on its way already.
static bool ToolOnItsWay(int tool) {
    if (!(g_held & tool) && !(g_updateRunning && (g_update->agreed & tool))) return false;
    Status(Str(ToolName(tool)) + L" is being installed. Please try again in a moment.");
    return true;
}

static void FetchTool(int tool) {
    if (g_updateRunning) {             // it is only looking so far
        g_update->agreed |= tool;      // read when that is over, here or in the thread
        return;
    }
    CheckForUpdates(tool, true);
}

// Neither in the way of a video or a search, nor of a menu, another question or someone who is typing.
static bool GoodMoment(bool urgent) {
    if (g_updateDialog || g_playerView || g_job != JOB_NONE || !IsWindowEnabled(g_main) || IsIconic(g_main) || GetCapture()) return false;
    if (urgent) return true;
    LASTINPUTINFO li = { sizeof li, 0 };
    GetLastInputInfo(&li);
    return g_feed == FETCH_NONE && !g_signing && GetForegroundWindow() == g_main && GetTickCount() - li.dwTime > QUIET_MS;
}

static Str SelfVersion(const Update* u) { return FromUtf8(u->selfNew.substr(u->selfNew[0] == 'v')); }

static void AskToUpdate() {
    Update* u = g_update;
    g_updateAsk = false;
    Str s = u->missing ? L"TubeXPerience needs these programs, and they are not there or not the right ones:\n"
                       : L"There is something to update:\n";
    if (u->offer & YTDLP) {
        s += L"\n    yt-dlp " + FromUtf8(u->ytNew) + L", 18 MB";
        s += u->missing & YTDLP ? Str(L"\n        It finds the videos.") :
             u->ytHave.empty() ? Str(L"\n        Yours does not run on this Windows, or has no version number.") :
             L"\n        You have " + u->ytHave + L". Old versions stop working when YouTube changes something.";
    }
    if (u->offer & MPLAYER) {
        s += L"\n    MPlayer 38677 (March 9, 2025), 15 MB";
        s += u->missing & MPLAYER ? L"\n        It plays the videos." :
             L"\n        Yours is a different build. Opus sound and exact seeking only work with this one.";
    }
    if (u->offer & SELF)
        s += L"\n    TubeXPerience " + SelfVersion(u) + L", 1 MB\n        You have " + OwnVersion() +
             L". Your settings and sign-in stay as they are.\n        What is new: github.com/" + FromUtf8(SELF_REPO) + L"/releases";
    s += L"\n\nDownload and install now? You can keep using TubeXPerience meanwhile.";
    g_updateDialog = true;
    // Not MB_ICONQUESTION: with that one Windows plays the Question sound, which is none unless the user
    // has set it. This one plays Asterisk.
    bool yes = MessageBoxW(g_main, s.c_str(), L"TubeXPerience", MB_YESNO | MB_ICONINFORMATION) == IDYES;
    g_updateDialog = false;
    Log(yes ? L"Update: the user agreed" : L"Update: the user said no");
    if (yes) {
        u->agreed = u->offer;
        u->asked = true;
        RunUpdate(u);
        return;
    }
    // The same is not offered again by itself. What is missing is, because nothing works without it.
    if (u->offer & ~u->missing & YTDLP) WritePrivateProfileStringW(L"Updates", L"NotYtDlp", FromUtf8(u->ytNew).c_str(), g_ini.c_str());
    if (u->offer & ~u->missing & MPLAYER) WritePrivateProfileStringW(L"Updates", L"NotMPlayer", L"38677", g_ini.c_str());
    if (u->offer & SELF) WritePrivateProfileStringW(L"Updates", L"NotSelf", FromUtf8(u->selfNew).c_str(), g_ini.c_str());
    EndUpdate();
}

static void OnChecked() {
    Update* u = g_update;
    if (u->ytNew.size() && u->error.empty()) WritePrivateProfileStringW(L"Updates", L"LastCheck", CheckDay().c_str(), g_ini.c_str());
    if (u->selfNew.size() && u->selfError.empty()) WritePrivateProfileStringW(L"Updates", L"LastSelfCheck", CheckDay().c_str(), g_ini.c_str());
    if (!u->error.empty()) Log(L"Update check: " + FromUtf8(u->error));
    if (!u->selfError.empty()) Log(L"TubeXPerience update check: " + FromUtf8(u->selfError));
    if (!u->asked) {
        if (!(u->missing & YTDLP) && Ini(L"Updates", L"NotYtDlp", L"") == FromUtf8(u->ytNew)) u->offer &= ~YTDLP;
        if (!(u->missing & MPLAYER) && !Ini(L"Updates", L"NotMPlayer", L"").empty()) u->offer &= ~MPLAYER;
        if (Ini(L"Updates", L"NotSelf", L"") == FromUtf8(u->selfNew)) u->offer &= ~SELF;
    }
    if ((u->offer & YTDLP) && u->ytSum.empty()) {              // we do not know what to fetch
        u->offer &= ~YTDLP;
        if (!u->asked) {
            g_updateNews = L"yt-dlp is missing, and TubeXPerience could not look for it:\n" + FromUtf8(u->error) + L".";
            g_updateBad = true;
        }
    }
    if (u->offer & u->agreed) { RunUpdate(u); return; }
    if (u->asked && !u->error.empty()) {
        g_updateNews = L"The check for a new yt-dlp failed:\n" + FromUtf8(u->error) + L".";
        g_updateBad = true;
    } else if (u->asked && !u->selfError.empty()) {
        g_updateNews = L"The check for a new TubeXPerience failed:\n" + FromUtf8(u->selfError) + L".";
        g_updateBad = true;
    } else if (u->asked && !u->offer && g_selfInstalled.empty()) {
        g_updateNews = L"You have the newest TubeXPerience, " + OwnVersion() + L", the newest yt-dlp for Windows XP, " +
                       u->ytHave + L", and the right MPlayer.";
        g_updateBad = false;
    }
    if (u->asked && !g_selfInstalled.empty()) g_selfAsk = true;
    if (u->offer) g_updateAsk = true;
    else EndUpdate();
}

static void OnInstalled() {
    Update* u = g_update;
    Str names;
    for (int t = YTDLP; t <= SELF; t <<= 1) if (u->installed & t) {
        // An address in the ini file would lead to the old one.
        if (t != SELF) WritePrivateProfileStringW(L"Paths", t == YTDLP ? L"YtDlp" : L"MPlayer", L"", g_ini.c_str());
        names += (names.empty() ? L"" : L" and ") + Str(ToolName(t)) +
                 (t == YTDLP ? L" " + FromUtf8(u->ytNew) : t == MPLAYER ? Str(L" 38677") : L" " + SelfVersion(u));
    }
    if (u->installed & MPLAYER) { g_opusPlayer.clear(); PrepareOpus(); }
    if (u->installed & YTDLP) WritePrivateProfileStringW(L"Updates", L"LastCheck", CheckDay().c_str(), g_ini.c_str());
    if (u->installed && g_job == JOB_NONE && !g_playerView) {
        DropYtDlp();                   // it was told which sounds to look for
        WarmYtDlp(false);
    }
    if (u->installed & SELF) { g_selfInstalled = SelfVersion(u); g_selfAsk = true; }
    if (!names.empty()) { Log(L"Installed " + names); Status(names + L" installed."); }
    if (!u->error.empty()) {
        Log(L"Update: " + FromUtf8(u->error));
        if (u->error != "stopped") {
            g_updateNews = (names.empty() ? Str() : names + L" installed.\n\n") + ToolName(u->failed ? u->failed : YTDLP) +
                L" was not installed:\n" + FromUtf8(u->error) + L".";
            g_updateBad = true;
        } else Status(L"The download was stopped.");
    }
    EndUpdate();
}

static void OnUpdate(int stage, bool over) {
    if (stage == STAGE_READY) {
        g_updateReady = !over;
        if (over) g_held = 0;
        return;
    }
    g_updateRunning = false;
    g_held = 0;
    if (stage == STAGE_DONE) OnInstalled();
    else OnChecked();
}

static bool UpdateRunning() { return g_updateRunning && g_update->tool; }

// The button in the options window.
static void PressCheckNow() {
    if (g_updateRunning && g_update->tool) { g_updateStop = 1; return; }
    if (g_updateRunning) { g_update->asked = true; return; }   // it is looking already
    CheckForUpdates(0, true);
    Status(L"Looking for updates...");
}

static void AskToRestart() {
    g_selfAsk = false;
    g_updateDialog = true;
    bool yes = MessageBoxW(g_main, (L"TubeXPerience " + g_selfInstalled + L" is installed.\n\nClose this one and start it now? "
        L"Otherwise it runs the next time that you start TubeXPerience.").c_str(), L"TubeXPerience", MB_YESNO | MB_ICONINFORMATION) == IDYES;
    g_updateDialog = false;
    if (!yes) return;
    if (StartReplaced()) { Log(L"Closing for TubeXPerience " + g_selfInstalled); PostMessageW(g_main, WM_CLOSE, 0, 0); }
    else MessageBoxW(g_main, L"It could not be started. Please close TubeXPerience and start it yourself.", L"TubeXPerience", MB_OK | MB_ICONWARNING);
}

// Called every second.
static void UpdateTick() {
    if (g_updateRunning && g_updateReady) {
        bool yt = g_update->tool == YTDLP;
        if (yt ? g_job == JOB_NONE : !g_playerProc) {
            g_updateReady = false;
            g_held = g_update->tool;
            if (yt) DropYtDlp();
            SetEvent(g_update->go);
        }
    } else if (g_updateRunning && g_update->tool && g_busyText.empty() && !g_playerView && !g_signing) {
        LONG done = g_updateDone, total = g_updateTotal;
        Status(Str(g_updateUnpacks ? L"Unpacking " : L"Downloading ") + ToolName(g_update->tool) + L": " +
               (total > 0 ? Num(MulDiv(done, 100, total)) + L"%" : Num(done / 1024) + L" MB"));
    }
    if (g_updateAt && (int)(GetTickCount() - g_updateAt) >= 0 && !g_playerView && !g_updateRunning) CheckForUpdates(0, false);
    if (!g_updateNews.empty() && GoodMoment(true)) {
        Str s;
        s.swap(g_updateNews);
        g_updateDialog = true;
        MessageBoxW(g_main, s.c_str(), L"TubeXPerience", MB_OK | (g_updateBad ? MB_ICONWARNING : MB_ICONINFORMATION));
        g_updateDialog = false;
    } else if (g_updateAsk && !g_updateRunning && GoodMoment(g_update->missing || g_update->asked)) AskToUpdate();
    else if (g_selfAsk && !g_updateRunning && GoodMoment(true)) AskToRestart();
}
