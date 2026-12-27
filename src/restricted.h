// Age-restricted videos: YouTube shows them only to accounts that it knows to be of age. Included once, by main.cpp.
//
// Every video is first asked for without saying who the user is. Only if YouTube answers that it is age-restricted
// is it asked for again as the user: with the TV sign-in, or, if that does not help, with the one of the website.
// The app gets around nothing here. If YouTube does not show the video to this account, neither do we.
//
// For a signed-in TV, yt-dlp has to run a part of YouTube's player, which is JavaScript. For that there is
// QuickJS, see qjs.c and helpers.h. For a new version of the player that takes a Pentium 4 almost a minute, and a few
// seconds after that: qjs.exe keeps the result. The video comes as one large file instead of HLS, see RelayFilm.

static bool SaysAgeLimit(const Str& l) {
    return l.find(L"confirm your age") != Str::npos || l.find(L"age-restricted") != Str::npos ||
           l.find(L"inappropriate for some users") != Str::npos;
}

// For yt-dlp's options, which it reads the way a Unix shell does.
static std::string ShellQuote(const std::string& s) {
    std::string r = "'";
    for (size_t i = 0; i < s.size(); i++) if (s[i] == '\'') r += "'\"'\"'"; else r += s[i];
    return r + "'";
}

// Adds to a command line for yt-dlp what it takes to ask for a video as the user, and sets what has to go to its
// standard input. The sign-in is in that, because other programs can read a command line, and our log has it.
// False without qjs.exe, and then *why says what to tell the user, who was asked about it in front of owner.
static bool UserOptions(Via via, const Str& id, HWND owner, Str* cmd, std::string* in, Str* why) {
    Str js = FindHelper(QJS, owner, L"This age-restricted video", why);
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
    Str cmd = Quote(exe) + YtDlpOptions();
    std::string in;
    if (!UserOptions(g_via, g_playId, g_main, &cmd, &in, &g_ytError)) { Status(g_ytError); return false; }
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
