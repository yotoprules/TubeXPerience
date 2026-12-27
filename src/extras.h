// Two services outside YouTube, both off until the user switches them on in the options:
// SponsorBlock (sponsor.ajay.app) knows where the paid parts of a video are, so that they can be skipped.
// Return YouTube Dislike (returnyoutubedislikeapi.com) estimates how many people dislike a video.
// While a switch is off, nothing is sent to its service.
// Part of the window, included once, by main.cpp.

struct Sponsor { double from, to; bool done; };        // done: skipped already, or the user wants to see it

static int g_extraSerial;              // grows with every video, so late answers are ignored
static std::vector<Sponsor> g_sponsors;        // in order, never touching each other
static std::string g_sponsorAnswer;    // kept until the length of the video is known
static int g_sponsorTries, g_dislikeTries;     // how often we have asked about this video
static bool g_sponsorsMissing, g_dislikesMissing;      // the service could not be reached
static int g_skipNext = -1;            // the one that TIMER_SKIP is for
static int g_skipSerial;               // the MPlayer that it is for
static int g_staleSerial;              // this MPlayer still owes us an answer from before the last seek
static DWORD g_soughtAt;

static bool SkipOn() { return Ini(L"Extras", L"SkipSponsors", L"0") == L"1"; }
static bool DislikesOn() { return Ini(L"Extras", L"DislikeEstimate", L"0") == L"1"; }

static void AskExtra(FetchKind kind, const char* host, const std::string& path) {
    Fetch* f = new Fetch;
    f->kind = kind;
    f->list = g_extraSerial;
    f->item = 0;
    f->host = host;
    f->path = path;
    f->headers = "User-Agent: xp-video-client/1.0\r\nAccept: application/json\r\n";
    Ask(f, true);
}

// SponsorBlock is only told the first 4 digits of a checksum of the video's id. It answers for all
// videos that share them, so it does not learn which one is being watched.
static void AskSponsors() {
    static const char hex[] = "0123456789abcdef";
    std::string id = ToUtf8(g_playId), prefix;
    unsigned char sum[32];
    Sha256* s = Sha256Start();
    Sha256Add(s, id.data(), id.size());
    if (!Sha256End(s, sum)) return;
    for (int i = 0; i < 2; i++) { prefix += hex[sum[i] >> 4]; prefix += hex[sum[i] & 15]; }
    g_sponsorTries++;
    g_sponsorsMissing = false;
    AskExtra(FETCH_SPONSORS, "sponsor.ajay.app", "/api/skipSegments/" + prefix + "?category=sponsor&actionType=skip");
}

static void AskDislikes() {
    g_dislikeTries++;
    g_dislikesMissing = false;
    AskExtra(FETCH_DISLIKES, "returnyoutubedislikeapi.com", "/votes?videoId=" + ToUtf8(g_playId));
}

// Called when a video is chosen. Where the sponsors are is needed right away, because many are at the start.
static void ExtrasNewVideo() {
    g_extraSerial++;
    g_sponsors.clear();
    g_sponsorAnswer.clear();
    g_skipNext = -1;
    g_sponsorTries = g_dislikeTries = 0;
    g_sponsorsMissing = g_dislikesMissing = false;
    g_dislikeCount = -1;
    ShowRating();
    if (SkipOn()) AskSponsors();
}

// Called every second. The rest waits until the video runs, and so does a second try.
static void ExtrasTick() {
    if (!g_started || !g_playerView) return;
    if (g_sponsorsMissing && g_sponsorTries < 2) AskSponsors();
    if (g_dislikeTries == 0 ? DislikesOn() : g_dislikesMissing && g_dislikeTries < 2) AskDislikes();
}

// The user has changed one of the switches.
static void ExtrasChanged() {
    if (g_playerView) ExtrasNewVideo();
    Layout();
}

// Takes the sponsors of one video out of the answer.
static std::vector<Sponsor> ReadSponsors(const std::string& json, const std::string& id, int length) {
    std::vector<Sponsor> all;
    for (const char* v = JsonFirst(json.c_str()); v; v = JsonNext(v)) {
        if (JsonString(JsonGet(v, "videoID")) != id) continue;
        for (const char* s = JsonFirst(JsonGet(v, "segments")); s; s = JsonNext(s)) {
            const char* a = JsonFirst(JsonGet(s, "segment"));
            const char* b = a ? JsonNext(a) : NULL;
            if (!b || JsonString(JsonGet(s, "category")) != "sponsor" || JsonString(JsonGet(s, "actionType")) != "skip") continue;
            Sponsor n = { strtod(a, NULL), strtod(b, NULL), false };
            // If the video had another length back then, it was cut since, and the times are wrong.
            const char* d = JsonGet(s, "videoDuration");
            double then = d ? strtod(d, NULL) : 0;
            if (then > 0 && length > 0 && (then - length > 5 || length - then > 5)) continue;
            if (!(n.from >= 0 && n.to > n.from && n.to < 1e6)) continue;
            size_t at = 0;
            while (at < all.size() && all[at].from < n.from) at++;
            all.insert(all.begin() + at, n);
        }
    }
    // Parts that overlap or follow each other within a second are skipped in one go.
    for (size_t i = 1; i < all.size(); ) {
        if (all[i].from > all[i - 1].to + 1) { i++; continue; }
        if (all[i].to > all[i - 1].to) all[i - 1].to = all[i].to;
        all.erase(all.begin() + i);
    }
    return all;
}

static void TakeSponsors() {
    if (g_sponsorAnswer.empty() || !g_started) return;
    g_sponsors = ReadSponsors(g_sponsorAnswer, ToUtf8(g_playId), g_length);
    g_sponsorAnswer.clear();
    Str s;
    for (size_t i = 0; i < g_sponsors.size(); i++)
        s += (i ? L", " : L": ") + Clock((int)g_sponsors[i].from) + L" to " + Clock((int)g_sponsors[i].to);
    Log(L"SponsorBlock: " + Num((int)g_sponsors.size()) + L" sponsors" + s);
}

static void OnExtra(Fetch* f) {
    if (f->list != g_extraSerial) return;
    bool sponsors = f->kind == FETCH_SPONSORS;
    // 404 means that nobody has reported anything about this video. After 429 we have asked too often.
    if (!f->ok) {
        Log(Str(sponsors ? L"SponsorBlock: " : L"Return YouTube Dislike: ") +
            (f->status == 404 ? Str(L"knows nothing about this video") : FromUtf8(f->error)));
        if (f->status < 400 || f->status >= 500) (sponsors ? g_sponsorsMissing : g_dislikesMissing) = true;
        return;
    }
    if (sponsors) { g_sponsorAnswer.swap(f->body); TakeSponsors(); return; }
    const char* n = JsonGet(f->body.c_str(), "dislikes");
    if (!n || *n < '0' || *n > '9') { Log(L"Return YouTube Dislike: no number in the answer"); return; }
    g_dislikeCount = strtod(n, NULL);
    ShowRating();
}

// ---------------------------------------------------------------- skipping

// Finds where to go on after a part that ends at to, from the spot now. MPlayer can only start a video at
// the beginning of one of its pieces of about five seconds, and takes the one that the wanted time is in.
// So the last seconds of a sponsor can be left, but nothing of the video itself is lost, except up to a
// second if the next piece is that near. Below 0: a skip would not get us any further.
static double AfterSponsor(double now, double to) {
    int last = LastSeek();
    if (to > last) to = last;
    if (g_mpv) return to - now > 1 ? to : -1;      // it goes exactly where we want
    double from, next;
    if (!RelayPieceAt(to, &from, &next)) return to - now > 6 ? to : -1;
    if (next - to <= 1 && next + 0.1 <= last && next > now + 1) return next + 0.1;
    return from > now + 1 ? to : -1;
}

static void SkipSponsor(int i, double now) {
    Sponsor& s = g_sponsors[i];
    s.done = true;                     // even if we land in it again, it is not skipped twice
    if (s.to >= g_length - 1 && s.from > 5) {
        Log(L"Sponsor until the end, stopping at " + Clock((int)now));
        PlayerCmd(L"quit");            // the same as if the video had ended by itself
        return;
    }
    double to = AfterSponsor(now, s.to);
    if (to < 0) { Log(L"Sponsor at " + Clock((int)s.from) + L" is too short to skip"); return; }
    Log(L"Skipping a sponsor, from " + Clock((int)now) + L" to " + Clock((int)to));
    SeekPlayer(to);
    Status(L"SponsorBlock: skipped a sponsor (" + Clock((int)(s.to - s.from + 0.5)) + L").");
}

// Called with every seek. MPlayer may still answer a question from before it, with the old time.
static void SponsorSought() {
    g_soughtAt = GetTickCount();
    g_staleSerial = g_asked && g_mpv ? g_playerSerial : 0;      // for MPlayer see AskTime
    g_skipNext = -1;
}

// Called when the user goes somewhere, or a video starts from the beginning. Whoever goes into a
// sponsor wants to see it. Whoever goes back to before one does not.
static void SponsorUserSeek(double to) {
    for (size_t i = 0; i < g_sponsors.size(); i++) g_sponsors[i].done = to >= g_sponsors[i].from;
}

static bool CanSkip() { return g_started && !g_paused && !g_dragging && !g_ended && !g_live && g_length > 0; }

// Called when MPlayer says where it is, once a second.
static void SponsorAt(double now) {
    TakeSponsors();
    if (g_sponsors.empty()) return;
    bool stale = g_staleSerial == g_playerSerial;
    g_staleSerial = 0;
    if (stale || GetTickCount() - g_soughtAt < 700 || !CanSkip()) return;
    for (size_t i = 0; i < g_sponsors.size(); i++) {
        const Sponsor& s = g_sponsors[i];
        if (s.done || now >= s.to) continue;
        if (now >= s.from) { SkipSponsor((int)i, now); return; }
        if (s.from - now > 1.3 * (g_speed > 1 ? g_speed : 1)) return;
        g_skipNext = (int)i;           // before the next answer, so a timer takes over
        g_skipSerial = g_playerSerial;
        SetTimer(g_main, TIMER_SKIP, (UINT)((s.from - now) * 1000 / g_speed) + 1, NULL);
        return;
    }
}

static void SkipTimer() {
    KillTimer(g_main, TIMER_SKIP);
    int i = g_skipNext;
    g_skipNext = -1;
    if (i < 0 || i >= (int)g_sponsors.size() || g_skipSerial != g_playerSerial || g_sponsors[i].done || !CanSkip()) return;
    SkipSponsor(i, g_sponsors[i].from);
}
