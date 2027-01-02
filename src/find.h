// The part of the window that has to do with channels. Included once, by main.cpp.
// ---------------------------------------------------------------- finding and opening channels

// A list of channels is shown in the same grid as videos, see Video::isChannel. Opening one puts a box with its
// picture, name, Subscribe, description and tabs into the task pane, see PaneChannel. If the pane is folded, a bar above
// the grid has them instead, with the description in the grid. The wide picture is always drawn in the grid, above the
// videos, and scrolls away with them.
static const Px CHANNEL_HEAD = { 46 }, TAB_ROW = { 28 }, CHANNEL_PHOTO = { 120 }, HEAD_PHOTO = { 36 }, BANNER_W = { 1060 }, BANNER_H = { 175 };
enum { MOST_PLACES = 10 };
enum { IDC_TAB = 200 };                    // and the numbers after it

// The channel that is open. Its videos are in the same grid as every other list.
enum TabKind { TAB_VIDEOS, TAB_SHORTS, TAB_LIVE, TAB_PODCASTS, TAB_COURSES, TAB_RELEASES, TAB_PLAYLISTS, TAB_ABOUT, TAB_COUNT };
static const wchar_t* const TAB_NAMES[TAB_COUNT] = { L"Videos", L"Shorts", L"Live", L"Podcasts", L"Courses", L"Releases", L"Playlists", L"About" };

// A list that is not on screen, so that it can be put back without asking for it again.
struct Listing {
    std::vector<Video> videos;
    std::vector<std::string> more;
    bool moreWeb = false;
    int scroll = 0, selected = 0;
    Str total;
};
struct Tab { bool here = false, loaded = false; std::string params; Listing list; };
struct HeadLink { Str title, shown, address; };
struct OpenedChannel {
    Str id, name;
    ChannelPage page;                      // what the TV app knows, among it if the user is subscribed
    bool pageHere = false;
    bool frontHere = false, aboutHere = false, aboutAsked = false;     // what the website shows
    std::string aboutMark;
    Str preview, links, description, facts;        // preview: the description without line ends
    std::vector<HeadLink> all;             // the links on the About tab
    Tab tabs[TAB_COUNT];
    int tab = TAB_VIDEOS;
    Str playlist, playlistId;              // the one that is open, if any
    bool own = false, editable = false;    // own: there is only the playlist, no channel. See lists.h
    Picture photo = NewPicture(""), banner = NewPicture("");
};
static OpenedChannel g_ch;
static HWND g_find, g_head, g_subscribe, g_tabs[TAB_COUNT];
static int g_channelTries, g_frontTries, g_aboutTries, g_tabTries;
static int g_channelSerial;                // grows with every channel, so late answers are ignored
struct HeadSpot { RECT at; Str address; }; // a link above the videos. Without an address it opens About
static std::vector<HeadSpot> g_spots;

// Where the Back button of a channel leads: a list, another channel, or a video that was playing.
struct Place {
    Listing list;
    bool searched = false, forVideos = false, channel = false;
    Str searchText;
    Filters filters;
    int page = PAGE_NONE;
    OpenedChannel ch;
    Str video, title;
    int position = 0, side = 0, sideScroll = 0;
    Str listAt, listName;                  // see queue.h
};
static std::vector<Place*> g_places;

// One change at a time, and it is finished even if the user goes on to something else.
static bool g_subBusy, g_subWant;
static int g_subTries, g_subSerial;
static Str g_subId, g_subName;
static std::string g_subParams;

static void AskAs(FetchKind kind, int serial, const VideoAsk& ask, bool second, bool account, bool once = false) {
    Request r = ask.web ? WebRequest(ask, Country(), second) :
                          VideoRequest(ask.path, Country(), ask.what, ask.mask, second, account);
    Fetch* f = new Fetch;
    f->kind = kind;
    f->list = serial;
    f->item = 0;
    f->host = r.host;
    f->path = r.path;
    f->headers = r.headers;
    f->json = r.json;
    f->once = once;
    Ask(f, true);
}

static bool SubscribeBusy() { return g_subBusy; }
static bool PaneDrawnOpen();           // see pane.h
static bool Subscribed() { return AccountSignedIn() && g_ch.page.sub.subscribed; }

// Something in the bar above the videos, or in the box of the task pane that takes its place, is new.
static void HeadNew() {
    InvalidateRect(g_head, NULL, FALSE);
    PaneCheck();
}

static void ShowSubscribe() {
    bool here = g_subBusy && g_subId == g_ch.id;
    SetWindowTextW(g_subscribe, here ? L"Wait..." : Subscribed() ? L"Unsubscribe" : L"Subscribe");
    EnableWindow(g_subscribe, g_ch.pageHere && !g_subBusy);
    HeadNew();
}

// The corners of the channel's picture have the color of what it stands on.
static void PhotoOn(COLORREF back) {
    static COLORREF was = CLR_INVALID;
    if (was != back) FreePicture(&g_ch.photo);
    was = back;
}

static void FreeHead() { FreePicture(&g_ch.photo); FreePicture(&g_ch.banner); }

static void ForgetPlaces() {
    for (size_t i = 0; i < g_places.size(); i++) delete g_places[i];
    g_places.clear();
}

// Every other list closes the channel, see BeginList.
static void CloseChannel() {
    ForgetPlaces();
    if (!g_channelOpen) return;
    g_channelOpen = false;
    g_channelSerial++;
    FreeHead();
    g_ch = OpenedChannel();
    g_spots.clear();
    Layout();
}

static void FindChannels() {
    Str q = WindowText(g_query);
    size_t a = q.find_first_not_of(L" \t"), b = q.find_last_not_of(L" \t");
    if (a == Str::npos) { SetFocus(g_query); Status(L"Type the name of a channel first."); return; }
    LeaveVideo();
    NavSound();
    CancelSignIn();
    g_notice.clear();
    HideSuggestions();
    g_typing = g_forVideos = false;
    g_searchText = q.substr(a, b - a + 1);
    g_searched = true;
    SetPage(PAGE_NONE);
    g_channelTries = 0;
    BeginList(FETCH_FIND);
    // Like the search for videos, this does not say who is asking.
    AskAs(FETCH_FIND, g_listSerial, FindChannelsAsk(ToUtf8(g_searchText)), false, false);
}

static void OnFound(Fetch* f) {
    Sized as(CONTENT);
    std::vector<FoundChannel> all;
    if (f->ok) all = ReadFoundChannels(f->body);
    if (all.empty() && g_channelTries++ == 0) {
        Log(L"No channels from the first server: " + FromUtf8(f->ok ? JsonShape(f->body) : f->error));
        AskAs(FETCH_FIND, g_listSerial, FindChannelsAsk(ToUtf8(g_searchText)), true, false);
        return;
    }
    g_feed = FETCH_NONE;
    g_busyText.clear();
    Log(f->ok ? Num((int)all.size()) + L" channels after " + Since(g_busySince) + L", " + Num((int)f->body.size() / 1024) + L" KB" :
                L"Failed after " + Since(g_busySince) + L": " + FromUtf8(f->error));
    if (all.empty()) { Status(f->ok ? Str(L"No channels found.") : L"No channels: " + FromUtf8(f->error)); return; }
    for (size_t i = 0; i < all.size(); i++) {
        Video v = NewVideo(FromUtf8(all[i].id));
        v.isChannel = true;
        v.title = Rich(FromUtf8(all[i].name));
        v.channel = Plain(FromUtf8(all[i].info));
        v.thumb = NewPicture(SizedUrl(all[i].photo, CHANNEL_PHOTO));
        v.avatar = NewPicture("");
        g_videos.push_back(v);
    }
    Status(Num((int)all.size()) + L" channels, found in " + Since(g_busySince) + L". Click one to see its videos and to subscribe.");
    ShowList();
}

// ---------------------------------------------------------------- lists that are out of sight

// Moves the list off the screen. Only the pictures around the place where the user was are kept, because
// ten long lists with all of theirs would be a lot for an old PC.
static void TakeList(Listing* l) {
    FreePictures();
    g_listSerial++;
    RECT rc;
    GetClientRect(g_list, &rc);
    int page = (rc.bottom / (g_itemH ? g_itemH : 1) + 1) * g_columns;
    int first = (g_itemH ? (g_scroll - g_headH) / g_itemH * g_columns : 0) - page, last = first + 3 * page;
    for (int i = 0; i < (int)g_videos.size(); i++) for (int k = 0; k < 2; k++) {
        Picture& p = k ? g_videos[i].avatar : g_videos[i].thumb;
        if (p.state == PIC_HERE && (i < first || i >= last)) { std::string().swap(p.data); p.state = PIC_NONE; }
        if (p.state == PIC_ASKED) p.state = PIC_NONE;
    }
    l->videos.clear();
    l->videos.swap(g_videos);
    l->more.swap(g_more);
    l->moreWeb = g_moreWeb;
    l->scroll = g_scroll;
    l->selected = g_selected;
    l->total.swap(g_listTotal);
    g_listTotal.clear();
    g_more.clear();
    g_moreAsked = g_moreWeb = false;
}

static void PutList(Listing* l) {
    ClearVideos();
    g_videos.swap(l->videos);
    g_more.swap(l->more);
    g_moreWeb = l->moreWeb;
    g_moreAsked = false;
    int scroll = l->scroll, selected = l->selected;
    g_listTotal = l->total;
    *l = Listing();
    ShowList();
    g_selected = selected < (int)g_videos.size() ? selected : 0;
    ScrollTo(scroll);
    DrawAgain(&g_glide, g_list, NULL);
}

// Like BeginList, for something that belongs to the channel that is open.
static void BeginPart(FetchKind kind, const Str& busy) {
    if (g_job != JOB_NONE) DropYtDlp();
    g_more.clear();
    g_moreAsked = g_moreWeb = false;
    g_feed = kind;
    ClearVideos();
    g_busySince = GetTickCount();
    g_busyText = busy;
    Status(busy + L"...");
}

static void StopPart() {
    if (g_feed == FETCH_NONE) return;
    g_feed = FETCH_NONE;
    g_listSerial++;
    g_busyText.clear();
}

// "24 videos", or "15 of 24 videos" as long as the others have not been asked for.
static Str CountText() {
    int n = (int)g_videos.size();
    if (!g_more.empty() && !g_listTotal.empty()) return Num(n) + L" of " + g_listTotal;
    return Num(n) + (n && g_videos[0].isChannel ? L" channel" : n && g_videos[0].isPlaylist ? L" playlist" : L" video") + (n == 1 ? L"" : L"s");
}

static Str ListText() {
    int n = (int)g_videos.size();
    if (g_channelOpen && g_ch.tab == TAB_ABOUT) return L"About " + g_ch.name + L".";
    if (!n) return !g_channelOpen ? Str() : g_ch.playlist.empty() ? Str(L"There is nothing here.") : Str(L"This playlist is empty.");
    Str count = CountText() + L".";
    if (!g_channelOpen) return count;
    if (!g_ch.playlist.empty()) return g_ch.playlist + L". " + count;
    return Str(g_ch.tab == TAB_VIDEOS ? L"Newest videos" : g_ch.tab == TAB_LIVE ? L"Live streams" : TAB_NAMES[g_ch.tab]) + L" of " + g_ch.name + L". " + count;
}

// ---------------------------------------------------------------- the tabs of a channel

static void ShowTabs() {
    for (int t = 0; t < TAB_COUNT; t++)
        SendMessageW(g_tabs[t], BM_SETCHECK, t == g_ch.tab ? BST_CHECKED : BST_UNCHECKED, 0);
    PaneCheck();
}

static void AskTab() {
    bool list = !g_ch.playlistId.empty();
    AskAs(FETCH_TAB, g_listSerial, list ? PlaylistAsk(ToUtf8(g_ch.playlistId)) :
          TabAsk(ToUtf8(g_ch.id), g_ch.tabs[g_ch.tab].params), g_tabTries > 0, false);
}

static void AskAbout() {
    if (g_ch.aboutHere || g_ch.aboutAsked || g_ch.aboutMark.empty()) return;
    g_ch.aboutAsked = true;
    AskAs(FETCH_ABOUT, g_channelSerial, AboutAsk(g_ch.aboutMark), g_aboutTries > 0, false);
}

// Keeps the list of the tab that is left, so that coming back to it takes no time.
static void LeaveTab() {
    StopPart();
    Tab& t = g_ch.tabs[g_ch.tab];
    if (g_ch.playlistId.empty() && t.loaded) TakeList(&t.list);
    g_ch.playlist.clear();
    g_ch.playlistId.clear();
}

static void ShowTab(int tab) {
    // The videos come together with what is in the bar at the top, so that has to be here first.
    if (!g_channelOpen || g_feed == FETCH_CHANNEL || !g_ch.tabs[tab].here) return;
    if (tab == g_ch.tab && g_ch.playlistId.empty() && (g_ch.tabs[tab].loaded || g_feed == FETCH_TAB)) return;
    NavSound();
    LeaveTab();
    g_ch.tab = tab;
    ShowTabs();
    Tab& t = g_ch.tabs[tab];
    if (tab == TAB_ABOUT) {
        t.loaded = true;
        g_aboutTries = 0;
        AskAbout();
    }
    if (t.loaded) {
        PutList(&t.list);
        Status(ListText());
        return;
    }
    Log(Str(L"Tab: ") + TAB_NAMES[tab]);
    g_tabTries = 0;
    BeginPart(FETCH_TAB, Str(L"Getting ") + TAB_NAMES[tab]);
    AskTab();
}

static void OpenPlaylist(const Video& from) {
    if (!g_channelOpen || g_ch.own) { OpenOwnPlaylist(from); return; }
    if (g_feed != FETCH_NONE) return;
    Video p = from;                        // the list that it is in goes away
    NavSound();
    LeaveTab();
    g_ch.playlist = p.title;
    g_ch.playlistId = p.id;
    g_tabTries = 0;
    BeginPart(FETCH_TAB, L"Opening the playlist");
    Log(L"Opening a playlist");
    AskTab();
}

static void AddItems(const std::vector<WebItem>& all) {
    for (size_t i = 0; i < all.size(); i++) {
        const WebItem& w = all[i];
        Str id = FromUtf8(w.id);
        if (HaveVideo(id)) continue;
        Video v = NewVideo(id);
        v.isPlaylist = w.kind == WebItem::PLAYLIST;
        if (v.isPlaylist) v.thumb = NewPicture(w.photo);
        v.avatar = NewPicture("");
        v.title = Rich(FromUtf8(w.title));
        v.channel = Rich(FromUtf8(w.channel));
        v.channelId = w.channelId.empty() && g_ch.playlistId.empty() ? ToUtf8(g_ch.id) : w.channelId;
        v.duration = FromUtf8(w.length);
        v.views = FromUtf8(w.views);
        v.age = FromUtf8(w.age);
        g_videos.push_back(v);
    }
}

static void AskWebMore() { AskAs(FETCH_WEB_MORE, g_listSerial, FurtherAsk(g_more[0]), false, false); }

static void OnTab(Fetch* f) {
    std::vector<WebItem> all;
    std::string more;
    bool ok = f->ok && ReadItems(f->body, &all, &more);
    if (!ok && g_tabTries++ == 0) {
        Log(L"No list from the first server: " + FromUtf8(f->ok ? JsonShape(f->body) : f->error));
        AskTab();
        return;
    }
    g_feed = FETCH_NONE;
    g_busyText.clear();
    if (!ok) {
        Str why = FromUtf8(f->ok ? std::string("YouTube sent an unexpected answer") : f->error);
        Log(L"No list: " + why);
        Status(L"This could not be opened: " + why);
        return;
    }
    AddItems(all);
    if (!more.empty()) { g_more.push_back(more); g_moreWeb = true; }
    if (g_ch.playlistId.empty()) g_ch.tabs[g_ch.tab].loaded = true;
    Log(Num((int)g_videos.size()) + L" entries after " + Since(g_busySince) + L", " + Num((int)f->body.size() / 1024) + L" KB, " +
        (g_more.empty() ? L"no more to come" : L"more to come"));
    Status(ListText());
    ShowList();
}

// What comes after a list from the website.
static void OnWebMore(Fetch* f) {
    std::vector<WebItem> all;
    std::string more;
    size_t before = g_videos.size();
    if (f->ok) ReadItems(f->body, &all, &more); else Log(L"Nothing further: " + FromUtf8(f->error));
    AddItems(all);
    g_more.clear();
    if (!more.empty() && g_videos.size() > before) g_more.push_back(more);
    g_moreAsked = false;
    Log(Num((int)(g_videos.size() - before)) + L" more entries");
    if (!g_playerView) Status(ListText());
    LayoutGrid();
}

// ---------------------------------------------------------------- opening a channel, and going back

// account: ask as the user, because only then does YouTube say whether they are subscribed.
static void AskChannelPage(bool account) {
    AskAs(FETCH_CHANNEL, g_listSerial, ChannelAsk(ToUtf8(g_ch.id)), g_channelTries > 0, account);
}

static void AskHeadPicture(Picture* p, FetchKind kind) {
    if (p->state != PIC_NONE) return;
    size_t slash = p->url.find('/', 8);
    if (p->url.compare(0, 8, "https://") != 0 || slash == std::string::npos) { p->state = PIC_FAILED; return; }
    Fetch* f = new Fetch;
    f->kind = kind;
    f->list = g_channelSerial;
    f->item = 0;
    f->host = p->url.substr(8, slash - 8);
    f->path = p->url.substr(slash);
    p->state = PIC_ASKED;
    Ask(f, true);
}

// Asks for what is still missing above the videos.
static void AskHead() {
    if (!g_ch.frontHere) { g_frontTries = 0; AskAs(FETCH_FRONT, g_channelSerial, FrontAsk(ToUtf8(g_ch.id)), false, false); }
    AskHeadPicture(&g_ch.photo, FETCH_HEAD_PHOTO);
    AskHeadPicture(&g_ch.banner, FETCH_BANNER);
}

static void AskWholeChannel() {
    g_channelTries = 0;
    BeginPart(FETCH_CHANNEL, L"Opening the channel");
    AskHead();
    if (AccountSignedIn()) WhenTokenReady(WAIT_CHANNEL); else AskChannelPage(false);
}

// Remembers what is on screen for the Back button, and leaves nothing of it there.
static void LeavePlace() {
    Place* p = new Place;
    if (g_playerView) {
        p->video = g_playId;
        p->title = g_playTitle;
        p->position = g_live || g_ended ? 0 : g_pos;
        if (g_length > 0 && p->position > g_length - 15) p->position = 0;
        p->side = g_sideMode;
        p->sideScroll = g_sideScroll;
        p->listAt = g_listAt;
        p->listName = g_listName;
    }
    StopPart();
    TakeList(&p->list);
    p->searched = g_searched;
    p->forVideos = g_forVideos;
    p->searchText = g_searchText;
    p->filters = g_filters;
    p->page = g_page;
    p->channel = g_channelOpen;
    if (g_channelOpen) {
        FreeHead();
        if (g_ch.photo.state == PIC_ASKED) g_ch.photo.state = PIC_NONE;
        if (g_ch.banner.state == PIC_ASKED) g_ch.banner.state = PIC_NONE;
        g_ch.aboutAsked = false;
        p->ch = g_ch;
    }
    g_places.push_back(p);
    if (g_places.size() > MOST_PLACES) { delete g_places[0]; g_places.erase(g_places.begin()); }
}

static void OpenChannel(const Video& from) {
    if (from.id.empty()) return;
    Video c = from;                        // the list that it is in goes away
    NavSound();
    CancelSignIn();
    LeavePlace();
    if (g_playerView) BackToResults(L"");
    Log(L"Opening a channel");
    g_notice.clear();
    g_channelOpen = true;
    g_channelSerial++;
    g_ch = OpenedChannel();
    g_ch.id = c.id;
    g_ch.name = NoEmoji(c.title);
    g_ch.page.info = ToUtf8(c.channel);
    g_ch.photo.data = c.thumb.data;
    g_ch.photo.url = c.thumb.url;
    if (c.thumb.state == PIC_HERE) g_ch.photo.state = PIC_HERE;
    g_ch.tabs[TAB_VIDEOS].here = true;
    ShowTabs();
    ShowSubscribe();
    Layout();
    AskWholeChannel();
}

static void OpenChannelById(const Str& id, const Str& name) {
    Video v;
    v.id = id;
    v.title = name;
    v.thumb = v.avatar = NewPicture("");
    OpenChannel(v);
}

// Names of commenters are all that YouTube tells the TV app about them, so it has to be asked whose it is.
// Lists do not always say whose video it is either. Then g_handleOf is the video, and g_handle only a name to show.
static Str g_handle, g_handleOf, g_handleVideo;
static int g_handleTries, g_handleList;

static void AskHandle() {
    AskAs(FETCH_RESOLVE, g_handleList, g_handleOf.empty() ? ResolveAsk(ToUtf8(g_handle)) : OwnerAsk(ToUtf8(g_handleOf)),
          g_handleTries > 0, false);
}

static void StartHandle(const Str& name, const Str& video) {
    g_handle = name;
    g_handleOf = video;
    g_handleVideo = g_playerView ? g_playId : Str();
    g_handleList = g_listSerial;
    g_handleTries = 0;
    Status(L"Opening the channel of " + name + L"...");
    AskHandle();
}

static void OpenChannelByHandle(const Str& handle) { StartHandle(handle, Str()); }

static void OpenChannelByVideo(const Str& video, const Str& name) {
    StartHandle(name.empty() ? Str(L"this video") : name, video);
}

static void OnResolved(Fetch* f) {
    // Unless the user has gone on to something else in the meantime
    if (g_handle.empty() || f->list != g_listSerial || g_handleVideo != (g_playerView ? g_playId : Str())) return;
    std::string id = !f->ok ? std::string() : g_handleOf.empty() ? ReadResolved(f->body) : ReadOwnerId(f->body);
    if (id.empty() && g_handleTries++ == 0) { AskHandle(); return; }
    Str name = g_handle;
    g_handle.clear();
    if (!id.empty()) { OpenChannelById(FromUtf8(id), name); return; }
    Log((g_handleOf.empty() ? L"No channel for a name: " : L"No channel for a video: ") + FromUtf8(f->ok ? JsonShape(f->body) : f->error));
    Status(L"The channel of " + name + L" could not be found" + (f->ok ? Str(L".") : L": " + FromUtf8(f->error)));
}

static void GoBack() {
    if (!g_channelOpen) return;
    NavSound();
    if (!g_ch.playlistId.empty() && !g_ch.own) {       // first back to the list that it was in
        LeaveTab();
        PutList(&g_ch.tabs[g_ch.tab].list);
        Status(ListText());
        return;
    }
    StopPart();
    ClearVideos();
    FreeHead();
    g_channelSerial++;
    g_spots.clear();
    g_ch = OpenedChannel();
    g_channelOpen = false;
    if (g_places.empty()) { Layout(); OpenHome(); return; }
    Place* p = g_places.back();
    g_places.pop_back();
    g_searched = p->searched;
    g_forVideos = p->forVideos;
    g_searchText = p->searchText;
    g_filters = p->filters;
    g_page = p->page;
    if (p->channel) { g_channelOpen = true; g_ch = p->ch; }
    ShowTabs();
    ShowSubscribe();
    ShowPages();
    ShowFilters();
    Layout();
    PutList(&p->list);
    Status((g_page >= 0 && !g_channelOpen ? Str(PAGES[g_page].title) : Str()) + ListText());
    if (g_channelOpen && g_ch.own) { if (g_videos.empty()) AskOwnPlaylist(); }
    else if (g_channelOpen && !g_ch.pageHere) AskWholeChannel();
    else if (g_channelOpen) AskHead();
    else if (g_videos.empty() && p->video.empty()) { if (g_page >= 0) OpenPage(g_page); else OpenHome(); }
    if (!p->video.empty()) {
        Play(p->video, p->title);
        if (g_playerView) {
            g_resume = g_pos = p->position;
            g_listAt = p->listAt;
            g_listName = p->listName;
            if (p->side && !g_sideMode) { OpenSide(p->side); ScrollSide(p->sideScroll); }
        }
    }
    delete p;
}

static void OnChannelPage(Fetch* f) {
    ChannelPage page;
    bool ok = f->ok && ReadChannelPage(f->body, &page);
    if (!ok && g_channelTries++ == 0) {
        Log(L"No channel from the first server: " + FromUtf8(f->ok ? JsonShape(f->body) : f->error));
        if (f->status == 401) TokenDrop();
        if (AccountSignedIn()) WhenTokenReady(WAIT_CHANNEL); else AskChannelPage(false);
        return;
    }
    g_feed = FETCH_NONE;
    g_busyText.clear();
    if (!ok) {
        Str why = FromUtf8(f->ok ? std::string("YouTube sent an unexpected answer") : f->error);
        Log(L"No channel: " + why + (f->ok ? L", " + FromUtf8(JsonShape(f->body)) : Str()));
        Status(L"The channel could not be opened: " + why);
        return;
    }
    int state = ReadSubscribed(f->body, ToUtf8(g_ch.id));
    if (state >= 0) { page.sub.known = true; page.sub.subscribed = state == 1; }
    if (page.info.empty()) page.info = g_ch.page.info;
    g_ch.page = page;
    g_ch.pageHere = true;
    g_ch.tabs[TAB_VIDEOS].loaded = true;
    if (!page.name.empty()) g_ch.name = Plain(FromUtf8(page.name));
    std::string videos = ReadChannelVideos(f->body);
    ReadTiles(videos);
    for (size_t i = 0; i < g_videos.size(); i++) if (g_videos[i].channelId.empty()) g_videos[i].channelId = ToUtf8(g_ch.id);
    std::string mark = NextMark(videos.c_str());
    if (!mark.empty()) g_more.push_back(mark);
    Log(Num((int)g_videos.size()) + L" videos of a channel after " + Since(g_busySince) + L", " + Num((int)f->body.size() / 1024) +
        L" KB, " + (g_more.empty() ? L"no more to come" : L"more to come") + (page.sub.known ? L"" : L", no word on the subscription"));
    if (g_ch.photo.state != PIC_HERE && !page.photo.empty()) {
        g_ch.photo = NewPicture(SizedUrl(page.photo, CHANNEL_PHOTO));
        AskHeadPicture(&g_ch.photo, FETCH_HEAD_PHOTO);
    }
    ShowSubscribe();
    Status(g_notice + (g_videos.empty() ? Str(L"This channel has no videos.") : ListText()));
    ShowList();
}

static void OnFront(Fetch* f) {
    Sized as(CONTENT);
    ChannelFront front;
    if (!f->ok || !ReadFront(f->body, &front)) {
        Log(L"No front page of the channel: " + FromUtf8(f->ok ? JsonShape(f->body) : f->error));
        // Without it there still are the videos and the Subscribe button.
        if (g_frontTries++ == 0) AskAs(FETCH_FRONT, g_channelSerial, FrontAsk(ToUtf8(g_ch.id)), true, false);
        return;
    }
    g_ch.frontHere = true;
    int tabs = 0;
    for (size_t i = 0; i < front.tabs.size(); i++) for (int t = 0; t < TAB_ABOUT; t++) {
        if (FromUtf8(front.tabs[i].title) != TAB_NAMES[t]) continue;
        g_ch.tabs[t].here = true;
        g_ch.tabs[t].params = front.tabs[i].params;
        tabs++;
    }
    g_ch.aboutMark = front.about;
    g_ch.description = CommentRich(FromUtf8(front.description));
    std::string flat = front.description;
    for (size_t i = 0; i < flat.size(); i++) if (flat[i] == '\n' || flat[i] == '\r') flat[i] = ' ';
    g_ch.preview = flat.empty() ? Str() : Rich(FromUtf8(flat));
    g_ch.links = Plain(FromUtf8(front.links));
    g_ch.tabs[TAB_ABOUT].here = !front.about.empty() || !flat.empty();
    g_ch.banner = NewPicture(WideUrl(front.banner, BANNER_W.normal));
    Log(Str(L"Front page of the channel: ") + Num(tabs) + L" tabs" + (front.banner.empty() ? L", no banner" : L", banner"));
    AskHead();
    Layout();
    LayoutGrid();
}

static void OnAbout(Fetch* f) {
    ChannelAbout about;
    g_ch.aboutAsked = false;
    if (!f->ok || !ReadAbout(f->body, &about)) {
        Log(L"No details of the channel: " + FromUtf8(f->ok ? JsonShape(f->body) : f->error));
        if (g_aboutTries++ == 0) AskAbout();
    } else {
        g_ch.aboutHere = true;
        if (!about.description.empty()) g_ch.description = CommentRich(FromUtf8(about.description));
        g_ch.facts = CommentRich(FromUtf8(about.facts));
        for (size_t i = 0; i < about.links.size(); i++) {
            HeadLink l;
            l.title = Rich(FromUtf8(about.links[i].title));
            l.shown = Plain(FromUtf8(about.links[i].shown));
            l.address = FromUtf8(about.links[i].address);
            g_ch.all.push_back(l);
        }
        Log(L"Details of the channel: " + Num((int)about.links.size()) + L" links");
    }
    LayoutGrid();
}

static void OnHeadPicture(Fetch* f, Picture* p) {
    if (f->ok) { p->data.swap(f->body); p->state = PIC_HERE; }
    else { p->state = PIC_FAILED; Log(L"Channel picture: " + FromUtf8(f->error)); }
    if (p == &g_ch.photo) HeadNew(); else InvalidateRect(g_list, NULL, FALSE);
}

// Answers that belong to the channel and not to the list in it.
static void OnChannelFetched(Fetch* f) {
    if (f->kind == FETCH_RESOLVE) { OnResolved(f); return; }
    if (!g_channelOpen || f->list != g_channelSerial) return;
    switch (f->kind) {
    case FETCH_FRONT: OnFront(f); break;
    case FETCH_ABOUT: OnAbout(f); break;
    case FETCH_HEAD_PHOTO: OnHeadPicture(f, &g_ch.photo); break;
    case FETCH_BANNER: OnHeadPicture(f, &g_ch.banner); break;
    default: break;
    }
}

// ---------------------------------------------------------------- what stands above the videos

// Draws a text of at most so many lines, or only finds out how high it is.
static int Paragraph(HDC dc, const Str& s, int x, int y, int w, int lines, bool draw) {
    int lineH = TextHeight(dc);
    if (lineH < EMOJI_LINE && HasEmoji(s)) lineH = EMOJI_LINE;
    RECT r = { x, y, x + w, y };
    UINT flags = DT_WORDBREAK | DT_NOPREFIX | DT_EDITCONTROL;
    if (HasEmoji(s)) DrawRich(dc, s, &r, flags | DT_CALCRECT, lineH);
    else DrawTextW(dc, s.c_str(), -1, &r, flags | DT_CALCRECT);
    r.right = x + w;
    if (r.bottom > y + lines * lineH) { r.bottom = y + lines * lineH; flags |= DT_END_ELLIPSIS; }
    if (draw && HasEmoji(s)) DrawRich(dc, s, &r, flags, lineH);
    else if (draw) DrawTextW(dc, s.c_str(), -1, &r, flags);
    return r.bottom - y;
}

static void AddSpot(int x, int y, int w, int h, const Str& address) {
    HeadSpot s = { { x, y, x + w, y + h }, address };
    g_spots.push_back(s);
}

// Draws it at -g_scroll, or only finds out how high it is and where its links are.
static int HeadPass(HDC dc, HDC mem, bool draw) {
    enum { MANY = 100000 };
    if (g_ch.own) { g_spots.clear(); return 0; }       // its name is in the bar
    COLORREF dark = ColorOf(SHADE_TEXT), grey = ColorOf(SHADE_GREY), link = ColorOf(SHADE_LINK);
    RECT rc = ItemRect(0);
    int x = rc.left, w, y = GAP + S(2), up = draw ? -g_scroll : 0;
    GetClientRect(g_list, &rc);
    w = rc.right - 2 * x;
    SetBkMode(dc, TRANSPARENT);
    if (!g_ch.banner.url.empty() && g_ch.playlistId.empty()) {
        int bw = w < BANNER_W ? w : (int)BANNER_W, bh = bw * BANNER_H / BANNER_W;
        static int unpacked;
        if (unpacked != bw) { FreePicture(&g_ch.banner); unpacked = bw; }
        if (draw) DrawPicture(dc, mem, &g_ch.banner, x + (w - bw) / 2, y + up, bw, bh, S(8));
        y += bh + S(10);
    }
    if (!draw) g_spots.clear();
    if (!g_ch.playlistId.empty()) {
        SelectObject(dc, g_bold);
        SetTextColor(dc, dark);
        y += Paragraph(dc, g_ch.playlist, x, y + up, w, 2, draw) + S(10);
        return y;
    }
    if (g_ch.tab != TAB_ABOUT) {
        if (PaneDrawnOpen()) return y > GAP + S(2) ? y : 0;        // the texts are in the pane
        int top = y;
        SelectObject(dc, g_font);
        SetTextColor(dc, grey);
        if (!g_ch.preview.empty()) y += Paragraph(dc, g_ch.preview, x, y + up, w, 2, draw) + S(3);
        SetTextColor(dc, link);
        if (!g_ch.links.empty()) y += Paragraph(dc, g_ch.links, x, y + up, w, 1, draw) + S(3);
        if (!draw && y > top) AddSpot(x, top, w, y - top, Str());
        return y > top ? y + S(7) : y > GAP + S(2) ? y : 0;
    }
    if (w > S(760)) w = S(760);                  // longer lines are hard to read
    struct { const wchar_t* title; const Str* text; } parts[] = { { L"Description", &g_ch.description }, { L"Links", NULL }, { L"Details", &g_ch.facts } };
    for (int i = 0; i < 3; i++) {
        if (parts[i].text ? parts[i].text->empty() : g_ch.all.empty()) continue;
        SelectObject(dc, g_bold);
        SetTextColor(dc, dark);
        y += Paragraph(dc, parts[i].title, x, y + up, w, 1, draw) + S(5);
        SelectObject(dc, g_font);
        if (parts[i].text) y += Paragraph(dc, *parts[i].text, x, y + up, w, MANY, draw);
        else for (size_t k = 0; k < g_ch.all.size(); k++) {
            const HeadLink& l = g_ch.all[k];
            int left = w / 3, h = g_lineH + S(3);
            SetTextColor(dc, grey);
            if (draw) Text(dc, l.title, x, y + up, left - S(10), g_lineH, DT_SINGLELINE);
            SetTextColor(dc, link);
            if (draw) Text(dc, l.shown, x + left, y + up, w - left, g_lineH, DT_SINGLELINE);
            else AddSpot(x + left, y, w - left, h, l.address);
            y += h;
        }
        y += S(16);
    }
    if (!g_ch.aboutHere && g_ch.aboutAsked) {
        SelectObject(dc, g_font);
        SetTextColor(dc, grey);
        y += Paragraph(dc, L"Loading...", x, y + up, w, 1, draw) + S(10);
    }
    return y;
}

static int MeasureHead() {
    Sized as(CONTENT);
    HDC dc = GetDC(g_list);
    int state = SaveDC(dc), h = HeadPass(dc, NULL, false);
    RestoreDC(dc, state);
    ReleaseDC(g_list, dc);
    return h;
}

static void DrawHead(HDC dc, HDC mem) {
    Sized as(CONTENT);
    int state = SaveDC(dc);
    HeadPass(dc, mem, true);
    RestoreDC(dc, state);
}

// Finds the link at a point of the grid, and follows it if press is set.
static bool HeadAt(int x, int y, bool press) {
    if (!g_channelOpen) return false;
    POINT p = { x, y + g_scroll };
    for (size_t i = 0; i < g_spots.size(); i++) {
        if (!PtInRect(&g_spots[i].at, p)) continue;
        if (!press) return true;
        Str a = g_spots[i].address, video = VideoIdFromLink(a);
        size_t at = a.find(L"youtube.com/@");
        if (a.empty()) ShowTab(TAB_ABOUT);
        else if (!video.empty()) Play(video, L"YouTube video");
        else if (at != Str::npos) OpenChannelByHandle(a.substr(at + 12, a.find_first_of(L"/?", at + 12) - at - 12));
        else OpenWeb(a);
        return true;
    }
    return false;
}

// ---------------------------------------------------------------- subscribing

static void SendSubscribe() {
    AskAs(FETCH_SUBSCRIBE, g_subSerial, SubscribeAsk(ToUtf8(g_subId), g_subWant, g_subParams), g_subTries > 0, true);
}

// Subscribes, or takes that back. state: what YouTube said about the channel.
static void ChangeSubscription(const Str& id, const Str& name, const SubscribeState& state) {
    if (g_subBusy) return;
    if (!AccountSignedIn()) {
        MessageBoxW(g_main, L"You need to be signed in to subscribe.\n\nPress Sign in at the top right.",
                    L"TubeXPerience", MB_OK | MB_ICONINFORMATION);
        return;
    }
    g_subBusy = true;
    g_subWant = !state.subscribed;
    g_subParams = g_subWant ? state.on : state.off;
    g_subId = id;
    g_subName = name;
    g_subTries = 0;
    g_subSerial++;
    Log(g_subWant ? L"Subscribing" : L"Unsubscribing");
    if (g_channelOpen) ShowSubscribe();
    ShowInfoButtons();
    WhenTokenReady(WAIT_SUBSCRIBE);
}

static void PressSubscribe() {
    if (!g_ch.pageHere) return;
    ChangeSubscription(g_ch.id, g_ch.name, g_ch.page.sub);
    SetFocus(g_list);
}

static void EndSubscribe(bool ok, const Str& why) {
    g_subBusy = false;
    Log(L"Subscription: " + (ok ? Str(L"accepted") : why));
    if (ok && g_channelOpen && g_subId == g_ch.id) g_ch.page.sub.subscribed = g_subWant;
    for (size_t i = 0; ok && i < g_places.size(); i++)
        if (g_places[i]->channel && g_places[i]->ch.id == g_subId) g_places[i]->ch.page.sub.subscribed = g_subWant;
    if (g_channelOpen) ShowSubscribe();
    for (size_t i = 0; ok && i < g_watch.owners.size(); i++)
        if (FromUtf8(g_watch.owners[i].id) == g_subId) g_watch.owners[i].sub.subscribed = g_subWant;
    ShowInfoButtons();
    if (ok) Status((g_subWant ? L"You are now subscribed to " : L"You are no longer subscribed to ") + g_subName + L".");
    else Status(L"YouTube did not change the subscription to " + g_subName + L": " + why);
}

// There is no key for the account, or it is another account now. Nothing may go out under that one.
static void DropSubscribe(const Str& why) {
    g_waiting &= ~WAIT_SUBSCRIBE;
    if (!g_subBusy) return;
    g_subSerial++;
    EndSubscribe(false, why);
}

static void OnSubscribed(Fetch* f) {
    if (f->list != g_subSerial || !g_subBusy) return;
    int now = f->ok ? ReadSubscribed(f->body, ToUtf8(g_subId)) : -1;
    // Asking twice does no harm: YouTube is told what it should be, not to change it.
    if (!f->ok && g_subTries++ == 0) {
        Log(L"The first server did not change the subscription: " + FromUtf8(f->error));
        if (f->status == 401) TokenDrop();
        WhenTokenReady(WAIT_SUBSCRIBE);
        return;
    }
    if (f->ok) Log(L"Answer: " + FromUtf8(AnswerParts(f->body)));
    if (f->ok && now >= 0 && (now == 1) != g_subWant) { EndSubscribe(false, L"it stayed as it was"); return; }
    std::string why = JsonString(JsonGet(JsonGet(f->body.c_str(), "error"), "message"));
    EndSubscribe(f->ok, FromUtf8(why.empty() ? f->error : why));
}

// ---------------------------------------------------------------- what it looks like

static void DrawChannel(HDC dc, HDC mem, Video& v, const RECT& r) {
    int y = r.top + (g_thumbH - CHANNEL_PHOTO) / 2 + S(10);
    DrawPicture(dc, mem, &v.thumb, r.left + (g_thumbW - CHANNEL_PHOTO) / 2, y, CHANNEL_PHOTO, CHANNEL_PHOTO, CHANNEL_PHOTO / 2);
    y += CHANNEL_PHOTO + S(10);
    SetBkMode(dc, TRANSPARENT);
    SelectObject(dc, g_bold);
    SetTextColor(dc, ColorOf(SHADE_TEXT));
    Text(dc, v.title, r.left, y, g_thumbW, g_lineH, DT_SINGLELINE | DT_CENTER);
    SelectObject(dc, g_font);
    SetTextColor(dc, ColorOf(SHADE_GREY));
    Text(dc, v.channel, r.left, y + g_lineH, g_thumbW, g_lineH, DT_SINGLELINE | DT_CENTER);
}

static void PaintHead() {
    PAINTSTRUCT ps;
    HDC dc = BeginPaint(g_head, &ps), mem = CreateCompatibleDC(dc);
    RECT rc;
    GetClientRect(g_head, &rc);
    int state = SaveDC(dc), x = g_ch.own ? 0 : HEAD_PHOTO + S(10), w = rc.right - x, line = g_textHigh + 1;
    COLORREF back = ColorOf(SHADE_PAGE);
    PhotoOn(back);
    FillRect(dc, &rc, BrushOf(SHADE_PAGE));
    SetBkMode(dc, TRANSPARENT);
    if (!g_ch.own) DrawPicture(dc, mem, &g_ch.photo, 0, (rc.bottom - HEAD_PHOTO) / 2, HEAD_PHOTO, HEAD_PHOTO, HEAD_PHOTO / 2, back);
    int top = (rc.bottom - 2 * line) / 2;
    SelectObject(dc, g_bold);
    SetTextColor(dc, ColorOf(SHADE_TEXT));
    Text(dc, g_ch.name, x, top, w, line, DT_SINGLELINE);
    SelectObject(dc, g_font);
    Str s = Plain(FromUtf8(g_ch.page.info));
    if (g_ch.pageHere && Subscribed()) s += (s.empty() ? L"" : L"  \x2022  ") + Str(L"You are subscribed");
    Text(dc, s, x, top + line, w, line, DT_SINGLELINE);
    RestoreDC(dc, state);
    DeleteDC(mem);
    EndPaint(g_head, &ps);
}

static LRESULT CALLBACK HeadProc(HWND h, UINT m, WPARAM wp, LPARAM lp) {
    Sized as(WINDOW);
    if (m == WM_PAINT && g_head) { PaintHead(); return 0; }
    if (m == WM_ERASEBKGND) return 1;
    return DefWindowProcW(h, m, wp, lp);
}

// Returns how much of the height it takes, starting at y.
static int LayoutChannel(int left, int y, int w) {
    bool show = g_channelOpen && !g_playerView && !g_signing && !PaneDrawnOpen();       // else it is in the pane, see pane.h
    if (show) {
        MoveWindow(g_subscribe, left + w - T(8) - T(114), y + S(10), T(114), S(24), TRUE);
        MoveWindow(g_head, left + T(10), y, w - T(10) - T(8) - T(114) - T(10), CHANNEL_HEAD - S(2), TRUE);
        int wide[TAB_COUNT], all = 0, count = 0, x = left + T(8);
        HDC dc = GetDC(g_main);
        HGDIOBJ old = SelectObject(dc, g_font);
        for (int t = 0; t < TAB_COUNT; t++) {
            if (!g_ch.tabs[t].here) continue;
            SIZE s;
            GetTextExtentPoint32W(dc, TAB_NAMES[t], lstrlenW(TAB_NAMES[t]), &s);
            all += wide[t] = s.cx + T(42);    // with room for the icon
            count++;
        }
        SelectObject(dc, old);
        ReleaseDC(g_main, dc);
        int over = all + (count - 1) * T(4) - (w - T(16));
        for (int t = 0; t < TAB_COUNT; t++) {
            if (!g_ch.tabs[t].here) continue;
            if (over > 0) wide[t] -= over / count + 1;
            MoveWindow(g_tabs[t], x, y + CHANNEL_HEAD, wide[t], S(24), TRUE);
            x += wide[t] + T(4);
        }
    }
    for (int t = 0; t < TAB_COUNT; t++) ShowWindow(g_tabs[t], show && g_ch.tabs[t].here ? SW_SHOW : SW_HIDE);
    ShowWindow(g_head, show ? SW_SHOW : SW_HIDE);
    ShowWindow(g_subscribe, show && !g_ch.own ? SW_SHOW : SW_HIDE);
    return !show ? 0 : g_ch.own ? CHANNEL_HEAD : CHANNEL_HEAD + TAB_ROW;
}

static void CreateFind() {
    WNDCLASSW wc;
    ZeroMemory(&wc, sizeof wc);
    wc.hInstance = g_inst;
    wc.hCursor = LoadCursorW(NULL, (LPCWSTR)IDC_ARROW);
    wc.lpfnWndProc = HeadProc;
    wc.lpszClassName = L"TxpHead";
    RegisterClassW(&wc);
    g_find = Child(L"BUTTON", L"Channels", WS_TABSTOP, IDC_FIND);
    g_head = Child(L"TxpHead", L"", 0, 0);
    g_subscribe = Child(L"BUTTON", L"Subscribe", WS_TABSTOP, IDC_SUBSCRIBE);
    for (int t = 0; t < TAB_COUNT; t++)
        g_tabs[t] = Child(L"BUTTON", TAB_NAMES[t], BS_CHECKBOX | BS_PUSHLIKE | WS_TABSTOP, IDC_TAB + t);
}

static bool FindCommand(int id) {
    if (id >= IDC_TAB && id < IDC_TAB + TAB_COUNT) {
        ShowTab(id - IDC_TAB);
        SetFocus(g_list);
        return true;
    }
    switch (id) {
    case IDC_FIND: FindChannels(); return true;
    case IDC_SUBSCRIBE: PressSubscribe(); return true;
    }
    return false;
}

// Enter and Esc in the lists. True if it was meant for something here.
static bool FindKey(WPARAM key, HWND focus) {
    if (g_channelOpen && !g_signing && (key == VK_ESCAPE || (key == VK_BACK && focus == g_list))) { GoBack(); return true; }
    if (key != VK_RETURN) return false;
    if (focus == g_find) return FindCommand(IDC_FIND);
    if (focus == g_subscribe) return FindCommand(IDC_SUBSCRIBE);
    for (int t = 0; t < TAB_COUNT; t++) if (focus == g_tabs[t]) return FindCommand(IDC_TAB + t);
    return false;
}
