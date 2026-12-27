// Where the user stopped in each video, and the account's watch history on YouTube.
// Part of the window, included once, by main.cpp.
//
// Positions are kept on this PC, also without a sign-in. The history needs one: YouTube gives us two
// addresses for each video. The first puts the video into the history, the second says which parts were
// watched, and that is where other devices go on from.
// ---------------------------------------------------------------- positions on this PC

enum { LONG_VIDEO = 180, LEAST_POSITION = 30, MOST_POSITIONS = 500 };

// pos is the length if the video was watched to its end. known: YouTube has this position too.
struct Position { Str id; int pos, length; bool known; DWORD at; bool now; };     // at: only if now, which is this run
static std::vector<Position> g_positions;      // the latest first
static int g_statsWay;                 // the way that worked last time, see PlayerRequest
static std::string g_sts;              // the number of YouTube's player that goes with it

static Str PositionsFile() {
    wchar_t p[MAX_PATH];
    if (SHGetFolderPathW(NULL, CSIDL_APPDATA, NULL, 0, p) != S_OK) return Str();
    CreateDirectoryW((Str(p) + L"\\TubeXPerience").c_str(), NULL);
    return Str(p) + L"\\TubeXPerience\\positions.txt";
}

static void LoadPositions() {
    HANDLE f = CreateFileW(PositionsFile().c_str(), GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
    if (f == INVALID_HANDLE_VALUE) return;
    std::string s(65536, 0);
    DWORD n = 0;
    if (!ReadFile(f, &s[0], (DWORD)s.size(), &n, NULL)) n = 0;
    CloseHandle(f);
    s.resize(n);
    std::vector<Str> lines = Split(FromUtf8(s), L'\n');
    for (size_t i = 0; i < lines.size() && g_positions.size() < MOST_POSITIONS; i++) {
        std::vector<Str> w = Split(lines[i], L' ');
        if (w.size() == 3 && w[0] == L"player") { g_statsWay = _wtoi(w[1].c_str()); g_sts = ToUtf8(w[2]); }
        if (w.size() != 4 || w[0].size() != 11) continue;
        Position p = { w[0], _wtoi(w[1].c_str()), _wtoi(w[2].c_str()), w[3] == L"1", 0, false };
        if (p.pos > 0 && p.length > 0) g_positions.push_back(p);
    }
    if (g_statsWay < 0 || g_statsWay >= PLAYER_WAYS || g_sts.size() > 8 ||
        g_sts.find_first_not_of("0123456789") != std::string::npos) { g_statsWay = 0; g_sts.clear(); }
    if (g_statsWay && g_sts.empty()) g_statsWay = 0;
}

static void SavePositions() {
    Str s = L"player " + Num(g_statsWay) + L" " + FromUtf8(g_sts) + L"\n";
    for (size_t i = 0; i < g_positions.size(); i++) {
        const Position& p = g_positions[i];
        s += p.id + L" " + Num(p.pos) + L" " + Num(p.length) + (p.known ? L" 1\n" : L" 0\n");
    }
    std::string b = ToUtf8(s);
    Str name = PositionsFile(), fresh = name + L".new";
    HANDLE f = CreateFileW(fresh.c_str(), GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, 0, NULL);
    if (f == INVALID_HANDLE_VALUE) return;
    DWORD n = 0;
    bool ok = WriteFile(f, b.data(), (DWORD)b.size(), &n, NULL) && n == b.size();
    CloseHandle(f);
    if (ok) MoveFileExW(fresh.c_str(), name.c_str(), MOVEFILE_REPLACE_EXISTING); else DeleteFileW(fresh.c_str());
}

static Position* FindPosition(const Str& id) {
    for (size_t i = 0; i < g_positions.size(); i++) if (g_positions[i].id == id) return &g_positions[i];
    return NULL;
}

static void SetPosition(const Str& id, int pos, int length, bool known) {
    Position p = { id, pos, length, known, GetTickCount(), true };
    for (size_t i = 0; i < g_positions.size(); i++) if (g_positions[i].id == id) { g_positions.erase(g_positions.begin() + i); break; }
    g_positions.insert(g_positions.begin(), p);
    if (g_positions.size() > MOST_POSITIONS) g_positions.resize(MOST_POSITIONS);
}

// Nothing worth seeing is left: the last twentieth, a few seconds, or a sponsor until the end.
static bool NearEnd(int pos, int length) {
    if (pos >= length - length / 20 || length - pos <= 15) return true;
    for (size_t i = 0; SkipOn() && i < g_sponsors.size(); i++)
        if (g_sponsors[i].to >= length - 1 && pos >= g_sponsors[i].from - 2) return true;
    return false;
}

static int SecondsOf(const Str& clock) {
    int s = 0, part = 0;
    for (size_t i = 0; i < clock.size(); i++) {
        if (clock[i] == L':') { s = (s + part) * 60; part = 0; }
        else if (clock[i] >= L'0' && clock[i] <= L'9') part = part * 10 + clock[i] - L'0';
        else return 0;
    }
    return s + part;
}

// The user can have gone on on another device. The list says where, if it is newer than what we know.
static bool ListKnowsBetter(const Video& v, const Position* p) {
    if (!v.startAt && !v.watched) return false;
    return !p || (p->known && !(p->now && (int)(p->at - v.listed) > 0));
}

// How much of a video was watched, in percent, for the line in its picture.
static int WatchedPercent(const Video& v) {
    if (!g_resumeOn || v.isChannel || v.isPlaylist) return 0;
    const Position* p = FindPosition(v.id);
    if (!p || ListKnowsBetter(v, p)) return v.watched;
    int n = MulDiv(p->pos, 100, p->length);
    return n < 1 ? 1 : n > 100 ? 100 : n;
}

// Where a video from a list will start.
static int StartOf(const Video& v) {
    if (!g_resumeOn || v.isChannel || v.isPlaylist) return 0;
    const Position* p = FindPosition(v.id);
    int pos = ListKnowsBetter(v, p) ? v.startAt : p ? p->pos : 0, length = p ? p->length : SecondsOf(v.duration);
    return length < LONG_VIDEO || pos < LEAST_POSITION || NearEnd(pos, length) ? 0 : pos;
}

// Called before a video from a list is played: takes over what YouTube knows.
static void TakeListed(const Video& v) {
    int length = SecondsOf(v.duration);
    if (!g_resumeOn || v.isChannel || v.isPlaylist || length < LONG_VIDEO || !ListKnowsBetter(v, FindPosition(v.id))) return;
    if (v.startAt) SetPosition(v.id, v.startAt, length, true);
    else if (v.watched >= 95) SetPosition(v.id, length, length, true);
}

static int g_continueAt;               // where this video goes on from an earlier time, or 0
static bool g_fromStart;               // the user asked for the beginning

static int ResumePosition() {
    const Position* p = g_resumeOn && !g_fromStart ? FindPosition(g_playId) : NULL;
    g_fromStart = false;
    g_continueAt = p && p->pos >= LEAST_POSITION && !NearEnd(p->pos, p->length) ? p->pos : 0;
    return g_continueAt;
}

// The length and the kind of video are known now.
static void CheckResume() {
    if (!g_continueAt || g_resume != g_continueAt) { g_continueAt = 0; return; }
    if (g_live || g_length < LONG_VIDEO || NearEnd(g_resume, g_length)) g_resume = g_continueAt = 0;
}

// Tells it once, when the picture is there.
static Str PlayingText() {
    int at = g_continueAt;
    g_continueAt = 0;
    return at ? L"Continuing from " + Clock(at) + L". The Home key goes back to the beginning." : Str(L"Playing");
}

// Called whenever MPlayer is stopped, and once a minute.
static void KeepPosition() {
    if (!g_resumeOn || !g_started || g_live || g_length < LONG_VIDEO) return;
    Position* p = FindPosition(g_playId);
    if (g_pos < LEAST_POSITION && !p) return;          // whoever went back to the beginning starts there again
    int pos = NearEnd(g_pos, g_length) ? g_length : g_pos < 1 ? 1 : g_pos;
    if (p && p->pos == pos) return;
    SetPosition(g_playId, pos, g_length, false);
    SavePositions();
}

// ---------------------------------------------------------------- the history on YouTube

struct Part { double from, to; };
// One playing of one video. It lives on after the video is closed, until YouTube has been told.
struct Playing {
    int no;
    Str id;
    int length, way, tries;
    bool live;
    std::string cpn;                   // a random name for this playing
    std::string create, update;        // YouTube's addresses
    std::vector<Part> parts;           // watched, but not told yet
    double seen;                       // seconds watched altogether
    double last;
    DWORD lastAt, toldAt, noKeyAt;     // noKeyAt: when there was no key for the account, or 0
    int telling;                       // the position that is on its way, in seconds
    std::string path;                  // the message that is on its way
    bool asked, created, busy, over, due;      // due: tell it as soon as possible
};
static std::vector<Playing*> g_playings;       // the last one is running, if it is not over
static int g_playingNo, g_historyFailures;
static bool g_stsAsked, g_stsFailed;

static Playing* Running() {
    return g_playings.empty() || g_playings.back()->over ? NULL : g_playings.back();
}

static void DropPlaying(Playing* p) {
    for (size_t i = 0; i < g_playings.size(); i++) if (g_playings[i] == p) { g_playings.erase(g_playings.begin() + i); break; }
    delete p;
}

// The account is another one now, and must not get what the last one watched.
static void DropHistory() {
    for (size_t i = 0; i < g_playings.size(); i++) delete g_playings[i];
    g_playings.clear();
}

static std::string RandomName() {
    static const char set[] = "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-_";
    GUID g[2];
    ZeroMemory(g, sizeof g);
    CoCreateGuid(&g[0]);
    CoCreateGuid(&g[1]);
    std::string s;
    for (int i = 0; i < 16; i++) s += set[(((BYTE*)&g[0])[i] ^ ((BYTE*)&g[1])[15 - i]) & 63];
    return s;
}

static std::string Tenths(double t) {
    char b[24];
    int n = (int)(t * 10 + 0.5);
    wsprintfA(b, "%d.%d", n / 10, n % 10);
    return b;
}

static void AskHistory(FetchKind kind, int no, const Request& r) {
    Fetch* f = new Fetch;
    f->kind = kind;
    f->list = no;
    f->item = 0;
    f->host = r.host;
    f->path = r.path;
    f->headers = r.headers;
    f->json = r.json;
    Ask(f, true);
}

// YouTube's address with what we have to say added. The first message, without parts, makes the entry.
static std::string Message(const Playing& p, bool update) {
    const std::string& base = update ? p.update : p.create;
    std::string s = base + "&ver=2&cpn=" + p.cpn;
    if (base.find("&el=") == std::string::npos && base.find("?el=") == std::string::npos) s += "&el=detailpage";
    if (!p.live && base.find("&len=") == std::string::npos && base.find("?len=") == std::string::npos) s += "&len=" + Num8(p.length);
    if (!update) return s + "&cmt=" + (p.parts.empty() ? std::string("0") : Tenths(p.parts[0].from));
    std::string from, to;
    for (size_t i = 0; i < p.parts.size(); i++) {
        from += (i ? "," : "") + Tenths(p.parts[i].from);
        to += (i ? "," : "") + Tenths(p.parts[i].to);
    }
    // YouTube only keeps the position of a message that says it is the last. Others may still follow it.
    return s + "&cmt=" + Tenths(p.parts.back().to) + "&st=" + from + "&et=" + to + "&final=1";
}

static bool WantsToTell(const Playing& p) { return !p.live && !p.parts.empty() && (p.due || p.over); }

// Does the next step for this playing. The answers lead back to here.
static void GoOn(Playing* p) {
    if (p->busy) return;
    if (p->path.empty()) {
        if (p->create.empty()) {
            if (p->asked) { if (p->over) DropPlaying(p); return; }     // YouTube gave no addresses
        } else if (!p->created) p->path = Message(*p, false);
        else if (WantsToTell(*p)) {
            p->telling = (int)p->parts.back().to;
            p->path = Message(*p, true);
            p->parts.clear();
            p->due = false;
            p->toldAt = GetTickCount();
        } else { if (p->over) DropPlaying(p); return; }
    }
    p->busy = true;
    WhenTokenReady(WAIT_HISTORY);
}

// Called when there is a key.
static void SendHistory() {
    for (size_t i = 0; i < g_playings.size(); i++) {
        Playing* p = g_playings[i];
        if (!p->busy || p->tries < 0) continue;        // below 0: it is on its way
        p->tries = ~p->tries;
        if (!p->path.empty()) AskHistory(FETCH_TELL, p->no, StatsRequest(p->path));
        else if (p->way && g_sts.empty()) {
            if (g_stsAsked) continue;
            g_stsAsked = true;
            AskHistory(FETCH_STS, 0, WebsiteRequest("/iframe_api"));
        } else AskHistory(FETCH_TRACKING, p->no, PlayerRequest(ToUtf8(p->id), Country(), p->cpn, g_sts, p->way));
    }
}

// There is no key for the account.
static void HistoryNoKey() {
    for (size_t i = g_playings.size(); i-- > 0; ) {
        Playing* p = g_playings[i];
        if (!p->busy || p->tries < 0) continue;
        p->busy = false;
        p->noKeyAt = GetTickCount() | 1;
        if (p->over) DropPlaying(p);
    }
}

static void HistoryFailed(Playing* p, const Str& why) {
    Log(L"YouTube history: " + why);
    p->asked = true;
    p->create.clear();
    p->path.clear();
    if (++g_historyFailures == 1 && !p->over) Status(L"This video could not be added to your YouTube history.");
}

// Called once a second, with the time that MPlayer has just told.
static void HistoryAt(double now) {
    DWORD tick = GetTickCount();
    Playing* p = Running();
    // After three failures in a row it is not this video, so YouTube is left alone until the next start.
    if (!g_historyOn || !AccountSignedIn() || g_historyFailures >= 3) return;
    if (!p) {
        p = new Playing();
        p->no = ++g_playingNo;
        p->id = g_playId;
        p->length = g_length;
        p->live = g_live;
        p->way = g_statsWay;
        p->cpn = RandomName();
        p->last = -1;
        p->toldAt = tick;
        g_playings.push_back(p);
    }
    // A jump starts a new part, whoever has caused it.
    double most = (tick - p->lastAt) / 1000.0 * (g_speed > 1 ? g_speed : 1) + 2;
    bool on = !p->parts.empty() && now >= p->last && now - p->last < most;
    if (on) p->seen += now - p->last;
    if (on) p->parts.back().to = now;
    else {
        if (!p->parts.empty() && p->parts.back().to - p->parts.back().from < 0.5) p->parts.pop_back();
        // Right after a message the next part begins where that one ended.
        bool next = p->parts.empty() && p->last >= 0 && now >= p->last && now - p->last < most;
        Part a = { next ? p->last : now, now };
        if (next) p->seen += now - p->last;
        if (p->parts.size() >= 30) p->parts.erase(p->parts.begin());
        p->parts.push_back(a);
    }
    p->last = now;
    p->lastAt = tick;
    if (p->seen < 5) return;           // opened by mistake
    if (p->noKeyAt && tick - p->noKeyAt < 60000) return;       // not every second
    p->noKeyAt = 0;
    if (tick - p->toldAt > 60000) p->due = true;
    if (p->due || !p->created) GoOn(p);
}

// Called once a second, also while the video is paused.
static void HistoryTick() {
    static int seconds;
    if (++seconds % 60 == 0) KeepPosition();
}

static void HistoryPaused() {
    Playing* p = Running();
    if (!p || p->seen < 5) return;
    p->due = true;
    GoOn(p);
}

// The video is closed, or over. g_pos must still be there.
static void HistoryEnd() {
    KeepPosition();
    Playing* p = Running();
    if (!p) return;
    p->over = true;
    if (p->seen < 5) { DropPlaying(p); return; }
    if (!p->live && p->length > 0 && NearEnd((int)p->last, p->length)) {
        Part a = { p->last, p->last };
        if (p->parts.empty()) p->parts.push_back(a);
        p->parts.back().to = p->length;
    }
    if (!p->parts.empty() && p->parts.back().to - p->parts.back().from < 0.5) p->parts.pop_back();
    GoOn(p);
}

// Checks one of YouTube's addresses and returns what comes after the server's name.
static std::string StatsPath(const char* at, const char* kind) {
    std::string s = JsonString(JsonGet(at, "baseUrl"));
    size_t p = s.find("/api/stats/");
    if (p == std::string::npos || s.find('?', p) == std::string::npos) return std::string();
    s.erase(0, p);
    for (size_t i = 0; i < s.size(); i++) if ((unsigned char)s[i] <= 32) return std::string();
    return s.compare(11, strlen(kind), kind) ? std::string() : s;
}

static void OnTracking(Playing* p, Fetch* f) {
    const char* t = JsonGet(f->body.c_str(), "playbackTracking");
    std::string create = f->ok ? StatsPath(JsonGet(t, "videostatsPlaybackUrl"), "playback?") : "";
    std::string update = f->ok ? StatsPath(JsonGet(t, "videostatsWatchtimeUrl"), "watchtime?") : "";
    if (!create.empty() && !update.empty()) {
        p->asked = true;
        p->create = create;
        p->update = update;
        p->tries = 0;
        if (g_statsWay != p->way) { g_statsWay = p->way; SavePositions(); }
        GoOn(p);
        return;
    }
    const char* s = JsonGet(f->body.c_str(), "playabilityStatus");
    Log(L"YouTube history: no addresses, way " + Num(p->way) + L": " + (f->ok ?
        FromUtf8(JsonString(JsonGet(s, "status")) + " " + JsonString(JsonGet(s, "reason"))) : FromUtf8(f->error)));
    if (f->status == 401 && p->tries == 0) { TokenDrop(); p->tries = 1; GoOn(p); return; }
    // The number of the player is from an earlier day, and may be too old.
    if (p->way && !g_stsAsked) g_sts.clear();
    else if (++p->way >= PLAYER_WAYS || (p->way && g_stsFailed)) {
        g_statsWay = 0;
        HistoryFailed(p, L"this video cannot be added");
        if (p->over) DropPlaying(p);
        return;
    }
    p->tries = 0;
    GoOn(p);
}

static void OnTold(Playing* p, Fetch* f) {
    // YouTube's answer has nothing in it.
    if (f->status == 200 || f->status == 204) {
        g_historyFailures = 0;
        p->path.clear();
        p->tries = 0;
        if (!p->created) { p->created = true; Log(L"YouTube history: the video was added"); }
        else {
            Log(L"YouTube history: watched until " + Clock(p->telling));
            Position* k = FindPosition(p->id);
            if (k && !k->known && k->pos - p->telling <= 3 && p->telling - k->pos <= 3) { k->known = true; SavePositions(); }
        }
        GoOn(p);
        return;
    }
    if (p->tries == 0) {
        if (f->status == 401) TokenDrop();
        p->tries = 1;
        GoOn(p);
        return;
    }
    HistoryFailed(p, L"not accepted, " + FromUtf8(f->error));
    if (p->over) DropPlaying(p);
}

// First the page that names the player, then the player, a script of 2 to 3 MB with the number in it.
static void OnSts(Fetch* f) {
    size_t at = f->body.find("signatureTimestamp:");
    if (at != std::string::npos) at += 19;
    else if ((at = f->body.find(",sts:")) != std::string::npos) at += 5;
    std::string number, player;
    while (at != std::string::npos && at < f->body.size() && number.size() < 5 && f->body[at] >= '0' && f->body[at] <= '9')
        number += f->body[at++];
    if (number.size() == 5) { g_sts = number; Log(L"YouTube history: the player's number is " + FromUtf8(number)); }
    else {
        if ((at = f->body.find("player\\/")) != std::string::npos) player = f->body.substr(at + 8, 8);
        else if ((at = f->body.find("/player/")) != std::string::npos) player = f->body.substr(at + 8, 8);
        if (f->ok && !f->item && player.size() == 8 && player.find_first_not_of("0123456789abcdefABCDEF") == std::string::npos) {
            Request r = WebsiteRequest("/s/player/" + player + "/player_ias.vflset/en_US/base.js");
            Fetch* n = new Fetch;
            n->kind = FETCH_STS;
            n->list = 0;
            n->item = 1;
            n->host = r.host;
            n->path = r.path;
            n->headers = r.headers;
            Ask(n, false);
            return;
        }
        g_stsFailed = true;
        Log(L"YouTube history: no number for the player" + (f->ok ? Str() : L": " + FromUtf8(f->error)));
    }
    for (size_t i = g_playings.size(); i-- > 0; ) {
        Playing* p = g_playings[i];
        if (!p->busy || p->create.size() || !p->way) continue;
        p->busy = false;
        p->tries = 0;
        if (!g_stsFailed) { GoOn(p); continue; }
        HistoryFailed(p, L"this video cannot be added");
        if (p->over) DropPlaying(p);
    }
}

static void OnHistory(Fetch* f) {
    if (f->kind == FETCH_STS) { OnSts(f); return; }
    for (size_t i = 0; i < g_playings.size(); i++) {
        Playing* p = g_playings[i];
        if (p->no != f->list) continue;
        p->busy = false;
        p->tries = ~p->tries;
        if (f->kind == FETCH_TRACKING) OnTracking(p, f); else OnTold(p, f);
        return;
    }
}

// The program ends. The window is gone already, but the last message gets a few seconds to go out.
static void FinishHistory() {
    HistoryEnd();
    StopPlayer();
    if (g_playings.empty()) return;
    ShowWindow(g_main, SW_HIDE);
    DWORD start = GetTickCount(), gone;
    while (!g_playings.empty() && (gone = GetTickCount() - start) < 4000) {
        MSG m;
        while (PeekMessageW(&m, g_main, WM_FETCHED, WM_FETCHED, PM_REMOVE)) {
            Fetch* f = (Fetch*)m.lParam;
            if (f->kind == FETCH_TOKEN) OnAccountFetched(f);
            else if (f->kind == FETCH_TRACKING || f->kind == FETCH_TELL || f->kind == FETCH_STS) OnHistory(f);
            delete f;
        }
        if (!g_playings.empty()) MsgWaitForMultipleObjects(0, NULL, FALSE, 100, QS_POSTMESSAGE);
    }
    if (!g_playings.empty()) Log(L"YouTube history: no time left for the last message");
}
