// The page with the watch history of the account.
// Part of the window, included once, by main.cpp, after lists.h.
//
// Some accounts get only about 15 videos as a TV, the latest and a few very old ones, and no mark to go on with,
// although the website shows them thousands. So the website is asked if its cookies are there (see website.h).
// Without them it is asked with the sign-in of the app, but only if the TV's list cannot be followed.

enum HistoryWay { HISTORY_SITE, HISTORY_TV, HISTORY_WEB };     // with the cookies, as a TV, as the website without cookies
static HistoryWay g_historyWay;
static int g_historyList;                  // the list that is being asked for, see g_listSerial
static bool g_historySure, g_historyShort; // the way is settled. Short: YouTube has more than it gives us
static bool g_historyEnded;                // the cookies are there, but have run out
static std::string g_historyFirst;         // the TV's answer, in case that the website brings nothing

static Request HistoryRequest(const std::string& more, bool second) {
    if (more.empty() && g_historyList != g_listSerial) {
        g_historyList = g_listSerial;
        g_historyWay = WebsiteSignedIn() ? HISTORY_SITE : HISTORY_TV;
        g_historySure = g_historyShort = g_historyEnded = false;
        g_historyFirst.clear();
    }
    if (g_historyWay == HISTORY_SITE)
        return WebsiteAsk("browse", Country(), more.empty() ? std::string("\"browseId\":\"FEhistory\"") : "\"continuation\":\"" + more + "\"");
    if (g_historyWay == HISTORY_WEB) return WebHistoryRequest(Country(), more);
    return TvPageRequest(Country(), "FEhistory", more.empty() ? HISTORY_MASK : HISTORY_MORE_MASK, more, second);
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
    Str s = L"Watch history as a TV:";
    for (size_t i = 0; i < rows.size() && i < 12; i++)
        s += (i ? L", " : L" ") + Num((int)rows[i].videos.size()) + L" of " + Num(rows[i].tiles) +
             (rows[i].other ? L" from another list" : L"") + (rows[i].mark.empty() ? L"" : L" and more");
    Log(s + (rows.empty() ? L" no rows" : L"") + (mark.empty() ? L", no mark" : L", with a mark"));
}

// An answer of the website. Shorts are left out, as in the TV's list.
static std::vector<Video> ReadWebHistory(const std::string& json, std::string* mark) {
    std::vector<WebItem> all;
    std::vector<Video> videos;
    // Beside the list there are buttons, with marks of their own
    const char* list = JsonGet(JsonGet(JsonGet(json.c_str(), "contents"), "twoColumnBrowseResultsRenderer"), "tabs");
    ReadItems(list ? "{\"contents\":" + std::string(list, JsonSkip(list) - list) + "}" : json, &all, mark);
    // It goes into the next question as it is.
    if (mark->find_first_of("\"\\\r\n") != std::string::npos) mark->clear();
    for (size_t i = 0; i < all.size(); i++) {
        const WebItem& w = all[i];
        if (w.kind != WebItem::VIDEO || w.isShort) continue;
        Video v = NewVideo(FromUtf8(w.id));
        v.title = Rich(FromUtf8(w.title));
        v.channel = Rich(FromUtf8(w.channel));
        v.channelId = w.channelId;
        v.duration = FromUtf8(w.length);
        v.views = FromUtf8(w.views);
        v.age = FromUtf8(w.age);
        v.startAt = w.startAt;
        v.watched = w.watched;
        if (!v.startAt && v.watched && v.watched < 95) {       // percent only. A time that we know ourselves is more exact
            if (FindPosition(v.id)) v.watched = 0;
            else v.startAt = MulDiv(SecondsOf(v.duration), v.watched, 100);
        }
        v.listed = GetTickCount();
        videos.push_back(v);
    }
    return videos;
}

static void AddWatched(std::vector<Video>& videos) {
    for (size_t i = 0; i < videos.size(); i++) {
        if (HaveVideo(videos[i].id)) continue;     // watched more than once: the latest time counts
        videos[i].face = true;
        videos[i].avatar.state = PIC_NONE;
        g_videos.push_back(videos[i]);
    }
}

static void ReadHistory(const std::string& json, bool start) {
    std::string mark;
    if (g_historyWay != HISTORY_TV) {
        std::vector<Video> videos = ReadWebHistory(json, &mark);
        AddWatched(videos);
        if (!start && mark.empty() && videos.empty()) Log(L"Watch history: no more videos: " + FromUtf8(JsonShape(json)));
    } else {
        std::vector<HistoryRow> rows = HistoryRows(json, &mark);
        std::vector<std::string> marks;
        for (size_t i = 0; i < rows.size(); i++) {
            if (rows[i].other) continue;
            if (start && !rows[i].mark.empty()) marks.push_back(rows[i].mark);
            AddWatched(rows[i].videos);
        }
        g_more.insert(g_more.begin(), marks.begin(), marks.end());
    }
    if (!mark.empty()) g_more.insert(g_more.begin(), mark);
}

// Looks at an answer before it is read. True if YouTube is asked in another way first.
static bool HistoryAgain(Fetch* f) {
    if (PageNow().read != ReadHistory || g_historySure) return false;
    std::string mark;
    if (g_historyWay == HISTORY_TV) {
        std::vector<HistoryRow> rows;
        if (f->ok) { rows = HistoryRows(f->body, &mark); LogHistory(rows, mark); }
        // Nothing at all: that is for the second server. Its answer comes back to here.
        if (FirstOf(rows).empty()) return false;
        if (InOrder(rows, mark)) { g_historySure = true; return false; }
        g_historyFirst = f->body;
        g_historyWay = HISTORY_WEB;
        AskTvList(FETCH_TV_HOME, "", false);
        return true;
    }
    bool site = g_historyWay == HISTORY_SITE, out = f->status == 401 || (f->ok && WebsiteLoggedOut(f->body));
    std::vector<Video> videos;
    if (f->ok && !out) videos = ReadWebHistory(f->body, &mark);
    Log(Str(L"Watch history from the website, with ") + (site ? L"its cookies: " : L"the app's sign-in: ") +
        (out ? Str(L"not signed in") : !f->ok ? FromUtf8(f->error) : Num((int)videos.size()) + L" videos, " +
         Num((int)f->body.size() / 1024) + L" KB, " + (mark.empty() ? L"no mark" : L"with a mark") +
         (AccountChannel().page.empty() ? L", main channel" : L", extra channel") +
         (videos.empty() || mark.empty() ? L": " + FromUtf8(JsonShape(f->body)) : Str())));
    g_historySure = true;
    if (site) {
        if (!videos.empty() || !mark.empty()) return false;
        g_historyEnded = out;
        g_historySure = false;
        g_historyWay = HISTORY_TV;
        AskTvList(FETCH_TV_HOME, "", false);
        return true;
    }
    // It must have the video that is known to be the latest, or else it is something different.
    std::vector<HistoryRow> rows = HistoryRows(g_historyFirst, &mark);
    Str first = FirstOf(rows);
    size_t tv = 0, i = 0;
    int tiles = 0;
    for (size_t k = 0; k < rows.size(); k++) { tv += rows[k].videos.size(); tiles += rows[k].tiles; }
    while (i < videos.size() && videos[i].id != first) i++;
    if (i == videos.size() || videos.size() < tv) {
        f->ok = true;
        f->body.swap(g_historyFirst);
        g_historyWay = HISTORY_TV;
        g_historyShort = tiles >= 10;      // with fewer it can well be everything
    }
    g_historyFirst.clear();
    return false;
}

// For the status bar, after the number of videos.
static Str HistoryNote() {
    if (PageNow().read != ReadHistory || !g_historyShort) return Str();
    return g_historyEnded ? L" The website sign-in has run out. Click your name to renew it and see the whole history." :
           WebsiteSignedIn() ? L" YouTube did not send the whole history." :
           L" To see the whole history, click your name, then \"Website sign-in...\".";
}
