// Age-restricted videos: YouTube shows them only to accounts that it knows to be of age. Included once, by main.cpp.
//
// Every video is first asked for without saying who the user is. Only if YouTube answers that it is age-restricted
// is it asked for again as the user: with the TV sign-in, or, if that does not help, with the one of the website.
// The app gets around nothing here. If YouTube does not show the video to this account, neither do we.
//
// For a signed-in TV, yt-dlp has to run a part of YouTube's player, which is JavaScript. For that we bring QuickJS
// along, see qjs.c. It takes a few seconds, on a Pentium 4 rather half a minute, but only once for each version of
// the player: yt-dlp keeps the result. The video comes as one large file instead of HLS, see RelayFilm.

static bool SaysAgeLimit(const Str& l) {
    return l.find(L"confirm your age") != Str::npos || l.find(L"age-restricted") != Str::npos ||
           l.find(L"inappropriate for some users") != Str::npos;
}

// Puts a program that is inside this one next to it, so that an update brings the right one along.
static Str OwnProgram(int data, const wchar_t* name) {
    Str path = g_dir + name, fresh = path + L".new";
    HRSRC r = FindResourceW(g_inst, MAKEINTRESOURCEW(data), RT_RCDATA);
    HGLOBAL h = r ? LoadResource(g_inst, r) : NULL;
    const BYTE* p = h ? (const BYTE*)LockResource(h) : NULL;
    DWORD size = p ? SizeofResource(g_inst, r) : 0, n = 0;
    if (!size) return Str();
    HANDLE f = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
    if (f != INVALID_HANDLE_VALUE) {
        std::vector<BYTE> b(size);
        bool same = GetFileSize(f, NULL) == size && ReadFile(f, &b[0], size, &n, NULL) && n == size && !memcmp(&b[0], p, size);
        CloseHandle(f);
        if (same) return path;
    }
    f = CreateFileW(fresh.c_str(), GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, 0, NULL);
    bool ok = f != INVALID_HANDLE_VALUE && WriteFile(f, p, size, &n, NULL) && n == size;
    if (f != INVALID_HANDLE_VALUE) CloseHandle(f);
    if (ok && MoveFileExW(fresh.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING)) return path;
    Log(Str(name) + L" could not be written: " + LastErrorText(GetLastError()));
    DeleteFileW(fresh.c_str());
    return Str();
}

// For yt-dlp's options, which it reads the way a Unix shell does.
static std::string ShellQuote(const std::string& s) {
    std::string r = "'";
    for (size_t i = 0; i < s.size(); i++) if (s[i] == '\'') r += "'\"'\"'"; else r += s[i];
    return r + "'";
}

// Adds to a command line for yt-dlp what it takes to ask for a video as the user, and sets what has to go to its
// standard input. The sign-in is in that, because other programs can read a command line, and our log has it.
// False without qjs.exe.
static bool UserOptions(Via via, const Str& id, Str* cmd, std::string* in) {
    Str js = OwnProgram(QUICKJS_DATA, L"qjs.exe");
    if (js.empty()) return false;
    bool code = via == VIA_CODE;
    // With the TV sign-in, YouTube's web pages are of no use: they only know the one of the website.
    *cmd += Str(L" --extractor-args \"youtube:player_client=tv_downgraded") +
        (code ? L";player_skip=webpage,initial_data" : L"") + L"\" --js-runtimes " + Quote(L"quickjs:" + js) + L" --config-locations -";
    *in = "--add-headers " + ShellQuote(code ? AccountKeyHeader() : "Cookie:" + WebsiteCookieLine()) +
        "\nhttps://www.youtube.com/watch?v=" + ToUtf8(id) + "\n";
    return true;
}

static bool StartAsUser() {
    Str exe = FindYtDlp();
    if (exe.empty()) return false;
    Str cmd = Quote(exe) + YtDlpOptions(true);
    std::string in;
    if (!UserOptions(g_via, g_playId, &cmd, &in)) { Status(L"This video needs qjs.exe, which could not be written to the program's folder."); return false; }
    HANDLE out, to;
    DWORD err, n = 0;
    Log(cmd);
    if (!Start(cmd, g_dir, NULL, &out, &to, NULL, &err)) { Status(L"yt-dlp did not start: " + LastErrorText(err)); return false; }
    bool ok = WriteFile(to, in.data(), (DWORD)in.size(), &n, NULL) && n == in.size();
    CloseHandle(to);
    if (!ok) Log(L"yt-dlp did not take the sign-in");
    g_ytSerial++;
    StartReader(out, g_ytSerial, WM_YTDLP_LINE, WM_YTDLP_EXIT);
    return true;
}

// RunYtDlp for a video that needs the account.
static bool AskAsUser(Job job, const Str& busy) {
    DropYtDlp();                       // also the waiting copy, which cannot do this
    g_job = job;
    g_ytError.clear();
    g_ageLimit = false;
    g_busySince = GetTickCount();
    g_busyText = busy;
    Status(busy + L"...");
    Log(busy + (g_via == VIA_CODE ? L" with your account" : L" with the website sign-in"));
    if (g_via == VIA_CODE && !TokenFresh()) { g_keyWait = true; WhenTokenReady(WAIT_PLAY); return true; }
    if (StartAsUser()) return true;
    DropYtDlp();
    return false;
}

static void FinishYtDlp();

static void KeyIsHere() {
    if (!g_keyWait) return;
    g_keyWait = false;
    if (!StartAsUser()) { Str why = WindowText(g_status); DropYtDlp(); BackToResults(why); }
}

static void NoKeyToPlay(const Str& why) {
    if (!g_keyWait) return;
    g_ytError = why;
    FinishYtDlp();
}

// Who to ask as next, after an answer without a video. VIA_NOBODY if there is no other way.
static Via NextVia(Via via, bool ageLimit) {
    if (via == VIA_NOBODY && !ageLimit) return VIA_NOBODY;
    return via == VIA_NOBODY && AccountSignedIn() ? VIA_CODE : via != VIA_WEBSITE && WebsiteSignedIn() ? VIA_WEBSITE : VIA_NOBODY;
}

// There was no video in the answer. Returns whether it is being asked for in another way. If not, g_ytError says why.
static bool AskOtherwise() {
    if (g_via == VIA_NOBODY && !g_ageLimit) return false;
    if (g_via == VIA_CODE && g_ytError.find(L"player response") != Str::npos) TokenDrop();      // the key may be too old
    Via next = NextVia(g_via, g_ageLimit);
    if (next) {
        g_via = next;
        return AskAsUser(JOB_LINKS, L"Getting the age-restricted video");
    }
    if (g_via == VIA_NOBODY) g_ytError = L"This video is age-restricted. To watch it, sign in with an account that has its age confirmed.";
    else if (g_ageLimit) g_ytError = L"YouTube does not show this age-restricted video to your account. Is its age confirmed at youtube.com?";
    return false;
}
