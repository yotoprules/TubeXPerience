// The page with the newest videos of the channels that the user follows.
// Part of the window, included once, by main.cpp, after signin.h.
//
// YouTube puts about 15 older videos in front of the newest ones, called "Most relevant". They are held
// back until the list has come to their age, so that the page goes from new to old and none gets lost.
struct Held { Video video; int age; };
static std::vector<Held> g_older;

// "Streamed 3 hours ago" in minutes, 0 for what is live or not known.
static int AgeOf(const Str& s) {
    static const struct { const wchar_t* word; int minutes; } units[] = {
        { L"minute", 1 }, { L"hour", 60 }, { L"day", 1440 }, { L"week", 10080 }, { L"month", 43200 }, { L"year", 525600 } };
    size_t p = s.find_first_of(L"0123456789");
    if (p == Str::npos) return 0;
    for (int i = 0; i < 6; i++) if (s.find(units[i].word, p) != Str::npos) return _wtoi(s.c_str() + p) * units[i].minutes;
    return 0;
}

// Puts the held videos in their places among those from number first on. The places before that must
// not move, because pictures are on their way to them.
static void ReleaseHeld(size_t first, bool all) {
    for (size_t i = 0; i < g_older.size(); ) {
        Held& h = g_older[i];
        bool here = HaveVideo(h.video.id);
        size_t at = first;
        while (!here && at < g_videos.size() && AgeOf(g_videos[at].age) <= h.age) at++;
        if (!here && at == g_videos.size() && !all) { i++; continue; }      // the list has not come that far
        if (!here) g_videos.insert(g_videos.begin() + at, h.video);
        g_older.erase(g_older.begin() + i);
    }
}

static void ReadSubscriptions(const std::string& json, bool start) {
    if (start) g_older.clear();
    size_t first = g_videos.size();
    const char* rows = TvRows(json);
    if (!JsonGet(rows, "contents")) ReadTiles(json);           // one plain grid, as in older answers
    for (const char* r = JsonFirst(JsonGet(rows, "contents")); r; r = JsonNext(r)) {
        const char* shelf = JsonGet(r, "shelfRenderer");
        size_t before = g_videos.size();
        ReadTiles(std::string(r, JsonSkip(r) - r));
        // The newest ones come in rows of three without a title.
        if (shelf && !JsonGet(shelf, "headerRenderer")) continue;
        for (size_t i = before; i < g_videos.size(); i++) {
            Held h = { g_videos[i], AgeOf(g_videos[i].age) };
            g_older.push_back(h);
        }
        g_videos.resize(before);
    }
    ReadMarks(json, start);
    ReleaseHeld(first, g_more.empty() || (start && g_videos.size() == first));
}

static void PageEnded(size_t before) { if (PageNow().read == ReadSubscriptions) ReleaseHeld(before, true); }
