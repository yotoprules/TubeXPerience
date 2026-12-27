// The page with the watch history of the account.
// Part of the window, included once, by main.cpp, after lists.h.
//
// YouTube answers in more than one way. Most accounts get one list, newest first, with a mark to go on with.
// Others get a few videos of each of several lists, without a mark: the latest of the history, then the first
// ones of Watch later, for example. The history can still be had in full then. Its marks only say "what
// was watched before this moment", so a mark for the present moment gives all of it, from the newest on.

enum { HISTORY_PLAIN, HISTORY_BY_TIME, HISTORY_SIMPLE_TV, HISTORY_LAST };     // the ways to ask, in this order
static int g_historyList, g_historyWay;    // the list that is being asked for, see g_listSerial, and how
static std::string g_historyFirst;         // the first answer, in case that the other ways bring nothing

static std::string Varint(unsigned n) {
    std::string r;
    for (; n > 127; n >>= 7) r += (char)(n | 128);
    return r + (char)n;
}

// A mark as YouTube makes them: small protobuf messages inside each other, partly in Base64.
static std::string HistoryMark(unsigned seconds, unsigned nanoseconds) {
    std::string time, moment, in, all;
    Field(&time, 1, "\x08" + Varint(seconds) + "\x10" + Varint(nanoseconds));
    moment = "\xCA\xB6\xB9\x87\x0A" + std::string(1, (char)time.size()) + time;
    moment = Base64(moment);
    for (size_t p; (p = moment.find('%')) != std::string::npos; )       // without the signs for web addresses here
        moment.replace(p, 3, moment.compare(p, 3, "%2B") == 0 ? "-" : moment.compare(p, 3, "%2F") == 0 ? "_" : "");
    in = "\x08\x01";
    Field(&in, 15, moment);
    in = Base64(in);
    Field(&all, 2, "FEhistory");
    Field(&all, 3, in);
    return Base64("\xE2\xA9\x85\xB2\x02" + std::string(1, (char)all.size()) + all);
}

// A row of the answer, or all of it if it has no rows.
struct HistoryRow { std::vector<Video> videos; std::string mark; int tiles; bool other; };

static HistoryRow ReadHistoryRow(const char* list, const std::string& page) {
    HistoryRow r;
    r.mark = NextMark(list);
    r.tiles = 0;
    int listed = 0;
    const char* items = JsonGet(list, "items");
    for (const char* i = JsonFirst(items ? items : JsonGet(list, "contents")); i; i = JsonNext(i)) {
        const char* go = JsonGet(JsonGet(JsonGet(i, "continuationItemRenderer"), "continuationEndpoint"), "continuationCommand");
        if (go) r.mark = JsonString(JsonGet(go, "token"));
        const char* tile = JsonGet(i, "tileRenderer");
        if (!tile) continue;
        r.tiles++;
        if (JsonGet(JsonGet(JsonGet(tile, "onSelectCommand"), "watchEndpoint"), "playlistId")) listed++;
        Video v;
        if (ReadTile(tile, &v)) r.videos.push_back(v);
    }
    // A row that belongs to another page, or whose videos all play as part of a playlist
    r.other = (!page.empty() && page != "FEhistory") || (r.tiles && listed == r.tiles);
    return r;
}

// mark: how to go on after all rows.
static std::vector<HistoryRow> HistoryRows(const std::string& json, std::string* mark) {
    std::vector<HistoryRow> all;
    const char* rows = TvRows(json);
    *mark = NextMark(rows);
    if (!JsonGet(rows, "contents")) {
        all.push_back(ReadHistoryRow(rows, ""));
        *mark = all[0].mark;
        all[0].mark.clear();
        return all;
    }
    for (const char* r = JsonFirst(JsonGet(rows, "contents")); r; r = JsonNext(r)) {
        const char* go = JsonGet(JsonGet(JsonGet(r, "continuationItemRenderer"), "continuationEndpoint"), "continuationCommand");
        if (go) *mark = JsonString(JsonGet(go, "token"));
        const char *shelf = JsonGet(r, "shelfRenderer"), *in = JsonGet(shelf, "content");
        const char* list = JsonGet(shelf ? in : r, "gridRenderer");
        if (!list) list = JsonGet(in, "horizontalListRenderer");
        if (list) all.push_back(ReadHistoryRow(list, JsonString(JsonGet(JsonGet(JsonGet(shelf, "endpoint"), "browseEndpoint"), "browseId"))));
    }
    return all;
}

static bool HasVideo(const std::vector<HistoryRow>& rows, const Str& id) {
    for (size_t i = 0; i < rows.size(); i++)
        for (size_t k = 0; k < rows[i].videos.size(); k++) if (rows[i].videos[k].id == id) return true;
    return false;
}

static Str FirstOf(const std::vector<HistoryRow>& rows) {
    for (size_t i = 0; i < rows.size(); i++) if (!rows[i].other && !rows[i].videos.empty()) return rows[i].videos[0].id;
    return Str();
}

// One list that can be followed to its end.
static bool InOrder(const std::vector<HistoryRow>& rows, const std::string& mark) {
    for (size_t i = 0; i < rows.size(); i++) if (rows[i].other || !rows[i].mark.empty()) return false;
    return !mark.empty();
}

// What the answer is made of, without a name or title in it.
static void LogHistory(const std::vector<HistoryRow>& rows, const std::string& mark) {
    Str s = L"Watch history, way " + Num(g_historyWay + 1) + L":";
    for (size_t i = 0; i < rows.size() && i < 12; i++)
        s += (i ? L", " : L" ") + Num((int)rows[i].videos.size()) + L" of " + Num(rows[i].tiles) +
             (rows[i].other ? L" from another list" : L"") + (rows[i].mark.empty() ? L"" : L" and more");
    Log(s + (rows.empty() ? L" no rows" : L"") + (mark.empty() ? L", no mark" : L", with a mark"));
}

static void ReadHistory(const std::string& json, bool start) {
    std::string mark;
    std::vector<HistoryRow> rows = HistoryRows(json, &mark);
    std::vector<std::string> marks;
    for (size_t i = 0; i < rows.size(); i++) {
        if (rows[i].other) continue;
        if (start && !rows[i].mark.empty()) marks.push_back(rows[i].mark);
        for (size_t k = 0; k < rows[i].videos.size(); k++) {
            Video& v = rows[i].videos[k];
            if (HaveVideo(v.id)) continue;
            v.face = true;
            v.avatar.state = PIC_NONE;
            g_videos.push_back(v);
        }
    }
    g_more.insert(g_more.begin(), marks.begin(), marks.end());
    if (!mark.empty()) g_more.insert(g_more.begin(), mark);
}

// Looks at an answer before it is read. True if YouTube is asked in another way first.
static bool HistoryAgain(Fetch* f) {
    if (PageNow().read != ReadHistory) return false;
    if (g_historyList != g_listSerial) { g_historyList = g_listSerial; g_historyWay = HISTORY_PLAIN; g_historyFirst.clear(); }
    if (g_historyWay == HISTORY_LAST) return false;
    std::string mark;
    std::vector<HistoryRow> rows;
    if (f->ok) { rows = HistoryRows(f->body, &mark); LogHistory(rows, mark); }
    else Log(L"Watch history, way " + Num(g_historyWay + 1) + L": " + FromUtf8(f->error));
    if (g_historyWay == HISTORY_PLAIN) {
        // Nothing at all: that is for the second server. Its answer comes back to here.
        if (FirstOf(rows).empty()) return false;
        if (InOrder(rows, mark)) { g_historyWay = HISTORY_LAST; return false; }
        g_historyFirst = f->body;
    } else {
        // It must have the video that is known to be the latest, or else it is something different, or the
        // clock of this PC is wrong.
        std::string none;
        if (InOrder(rows, mark) && HasVideo(rows, FirstOf(HistoryRows(g_historyFirst, &none)))) {
            g_historyWay = HISTORY_LAST;
            g_historyFirst.clear();
            return false;
        }
    }
    if (++g_historyWay == HISTORY_LAST) {       // so there is no more than the first answer
        f->ok = true;
        f->body.swap(g_historyFirst);
        g_historyFirst.clear();
        return false;
    }
    FILETIME now;
    GetSystemTimeAsFileTime(&now);
    ULONGLONG t = ((ULONGLONG)now.dwHighDateTime << 32 | now.dwLowDateTime) / 10000000 - 11644473600ULL;
    // A day more, for clocks that are slow
    AskTvList(FETCH_TV_HOME, g_historyWay == HISTORY_BY_TIME ? HistoryMark((unsigned)t + 86400, 500000000) : std::string(), false,
              g_historyWay == HISTORY_SIMPLE_TV);
    return true;
}
