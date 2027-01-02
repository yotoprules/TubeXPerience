// The part of the window that has to do with the account. Included once, by main.cpp.
// ---------------------------------------------------------------- signing in

static int g_accountSerial;            // grows when the account changes, so late answers are ignored
static bool g_tokenAsked, g_channelsAgain;
static int g_waiting;                  // WAIT_...: what will be asked once there is a key
static int g_waitingList;              // the list that this was for
static bool g_freshSignIn;             // the channel has not been chosen yet
static SignInCode g_code;              // empty while YouTube is asked for one
static DWORD g_codeSince;
static int g_codeMinutes;
static Str g_codeError;
static std::vector<Channel> g_channels;
static Picture g_photo = NewPicture("");

static void AskAccount(FetchKind kind, const Request& r) {
    Fetch* f = new Fetch;
    f->kind = kind;
    f->list = g_accountSerial;
    f->item = 0;
    f->host = r.host;
    f->path = r.path;
    f->headers = r.headers;
    f->json = r.json;
    Ask(f, true);
}

static std::vector<Video> ReadWebHistory(const std::string& json, std::string* mark);     // see watched.h
static void AddWatched(std::vector<Video>& videos);

// With only the cookies, the website is asked for a page if it does not come as a TV's. Its lists look different.
static int g_siteList = -1;            // the list that it was asked for, see g_listSerial
static std::string SiteRequest(const std::string& more) {
    static const char* const NAMES[] = { "FEwhat_to_watch", "FEsubscriptions", "VL" WATCH_LATER };
    return more.empty() ? std::string("\"browseId\":\"") + NAMES[g_page] + "\"" : "\"continuation\":\"" + more + "\"";
}

static bool CanAskSite() {
    return AccountByCookies() && g_siteList != g_listSerial && !OwnPage() && !g_channelOpen && g_page >= 0 && g_page <= PAGE_LATER;
}

static void ReadPage(const std::string& json, bool start) {
    if (g_siteList != g_listSerial) { PageNow().read(json, start); return; }
    std::string mark;
    std::vector<Video> videos = ReadWebHistory(json, &mark);
    AddWatched(videos);
    if (!mark.empty()) g_more.insert(g_more.begin(), mark);
}

static void AskTvList(FetchKind kind, const std::string& more, bool second) {
    const Page& p = PageNow();
    Request r = g_siteList == g_listSerial ? WebsiteAsk("browse", Country(), SiteRequest(more)) : p.read == ReadHistory ? HistoryRequest(more, second) :
                TvPageRequest(Country(), p.browse, more.empty() ? p.mask : p.more, more, second);
    Fetch* f = new Fetch;
    f->kind = kind;
    f->list = g_listSerial;
    f->item = 0;
    f->host = r.host;
    f->path = r.path;
    f->headers = r.headers;
    f->json = r.json;
    Ask(f, true);
}

// Asks for these things now if there is a key that works, or else gets one first.
static void WhenTokenReady(int what) {
    if (g_waitingList != g_listSerial) g_waiting &= ~(WAIT_HOME | WAIT_MORE | WAIT_CHANNEL);
    g_waitingList = g_listSerial;
    g_waiting |= what;
    if (!TokenFresh()) {
        if (!g_tokenAsked) { g_tokenAsked = true; AskAccount(FETCH_TOKEN, TokenRequest()); }
        return;
    }
    what = g_waiting;
    g_waiting = 0;
    if (what & WAIT_HOME) AskTvList(FETCH_TV_HOME, "", g_homeTries > 0);
    if ((what & WAIT_MORE) && !g_more.empty()) AskTvList(FETCH_MORE, g_more[0], false);
    if (what & WAIT_CHANNEL) AskChannelPage(true);
    if (what & WAIT_SUBSCRIBE) SendSubscribe();
    if (what & WAIT_HISTORY) SendHistory();
    if (what & WAIT_EDIT) SendEdit();
    if (what & WAIT_SAVE) AskSaveTo();
    if (what & WAIT_SIDE) SendSide();
    if (what & WAIT_PLAY) KeyIsHere();
    if (what & WAIT_SAVING) SavingKeyHere();
    if (what & WAIT_CHANNELS) AskAccount(FETCH_CHANNELS, ChannelsRequest(g_channelsAgain));
}

// The next part of the list, which goes on without an account if there is none.
static void AskWebMore();
static void AskMore() {
    if (g_moreWeb) { AskWebMore(); return; }
    if (AccountSignedIn()) WhenTokenReady(WAIT_MORE); else AskTvList(FETCH_MORE, g_more[0], false);
}

static void AskPhoto() {
    FreePicture(&g_photo);
    std::string url = AccountChannel().photo;
    url = SizedUrl(url, PHOTO);
    g_photo = NewPicture(url);
    size_t slash = url.find('/', 8);
    if (url.compare(0, 8, "https://") != 0 || slash == std::string::npos) return;
    Request r;
    r.host = url.substr(8, slash - 8);
    r.path = url.substr(slash);
    AskAccount(FETCH_PHOTO, r);
}

static void ShowAccount() {
    SetWindowTextW(g_signButton, g_signing ? L"Cancel" : AccountSignedIn() ? L"Sign out" : L"Sign in");
    InvalidateRect(g_account, NULL, FALSE);
    ShowSubscribe();
    ShowPages();
    Layout();
}

static void UseChannel(const Channel& c) {
    bool photo = c.photo != AccountChannel().photo || g_photo.state != PIC_HERE;
    if (!AccountKeep(c)) Log(L"The sign-in could not be saved, so it ends with the program");
    if (photo) AskPhoto();
    ShowAccount();
}

static void EndSignInView() {
    KillTimer(g_main, TIMER_POLL);
    g_signing = false;
    g_code = SignInCode();
    g_codeError.clear();
    ShowAccount();
    Layout();
}

static void CancelSignIn() {
    if (!g_signing) return;
    g_accountSerial++;
    EndSignInView();
    if (!g_videos.empty()) SetFocus(g_list);
}

static void AskCode() {
    g_code = SignInCode();
    g_codeError.clear();
    AskAccount(FETCH_CODE, CodeRequest());
    InvalidateRect(g_codeView, NULL, FALSE);
}

static void StartSignIn() {
    Log(L"Asking for a sign-in code");
    g_accountSerial++;
    g_signing = true;
    AskCode();
    ShowAccount();
    Layout();
}

// cookies: those of the website go too.
static void SignOut(bool cookies = true) {
    g_accountSerial++;
    g_tokenAsked = false;
    g_waiting = 0;
    DropSide(L"you signed out");       // nothing may go out under the next account
    DropSubscribe(L"you signed out");
    DropHistory();
    DropEdits(L"you signed out");
    g_sideStale = true;
    AccountForget();
    if (cookies) WebsiteForget();
    g_channels.clear();
    FreePicture(&g_photo);
    g_photo = NewPicture("");
    ShowAccount();
}

static void PressSignIn() {
    if (g_signing) { CancelSignIn(); return; }
    LeaveVideo();
    if (!AccountSignedIn()) { StartSignIn(); return; }
    if (MessageBoxW(g_main, L"Sign out of YouTube on this PC?", L"TubeXPerience",
                    MB_YESNO | MB_ICONQUESTION) != IDYES) return;
    Log(L"Signed out by the user");
    SignOut();
    OpenHome();
}

static void Poll() {
    KillTimer(g_main, TIMER_POLL);
    if (g_signing) AskAccount(FETCH_POLL, PollRequest());
}

static int MinutesLeft() {
    int s = g_code.seconds - (int)((GetTickCount() - g_codeSince) / 1000);
    return s <= 0 ? 0 : (s + 59) / 60;
}

static void TickCode() {
    if (g_code.code.empty() || MinutesLeft() == g_codeMinutes) return;
    g_codeMinutes = MinutesLeft();
    InvalidateRect(g_codeView, NULL, FALSE);
}

static void OnCode(Fetch* f) {
    if (!f->ok || !ReadCode(f->body, &g_code)) {
        g_code = SignInCode();
        g_codeError = L"There is no code: " + (f->ok ? Str(L"YouTube sent an unexpected answer") : FromUtf8(f->error));
        Log(g_codeError);
    } else {
        g_codeSince = GetTickCount();
        g_codeMinutes = MinutesLeft();
        SetTimer(g_main, TIMER_POLL, g_code.interval * 1000, NULL);
    }
    InvalidateRect(g_codeView, NULL, FALSE);
}

// After this, the account is asked for its channels, and then for its start page.
static void BeginAccount() {
    Log(L"Signed in");
    g_sideStale = true;
    g_freshSignIn = true;
    EndSignInView();
    UseChannel(Channel());
    g_channelsAgain = false;
    g_searched = false;
    // The list waits for the channels, because each channel has its own recommendations.
    SetPage(PAGE_RECOMMENDED);
    BeginList(FETCH_TV_HOME);
    WhenTokenReady(WAIT_CHANNELS);
}

// With the cookies that were just kept, and without a code.
static void SignInWithCookies() {
    Log(L"Signing in with only the cookies of the website");
    LeaveVideo();
    SignOut(false);
    AccountUseCookies();
    BeginAccount();
}

static void CookiesRunOut() {
    bool fresh = g_freshSignIn, home = g_feed == FETCH_TV_HOME;
    g_freshSignIn = false;
    Log(L"The cookies are not a sign-in any more");
    SignOut();
    Str why = fresh ? L"YouTube does not accept these cookies. " : L"The sign-in of your browser has run out, please sign in again. ";
    if (!g_playerView && (home || g_page >= 0)) OpenPublicHome(why); else Status(why);
}

static void OnPoll(Fetch* f) {
    std::string error;
    TokenAnswer a = ReadToken(f->body, true, &error);
    if (a == TOKEN_OK) {
        BeginAccount();
        return;
    }
    if (a == TOKEN_REFUSED) {
        Log(L"The sign-in was refused on the other device");
        g_code = SignInCode();
        g_codeError = L"The sign-in was refused on the other device";
        InvalidateRect(g_codeView, NULL, FALSE);
        return;
    }
    if (a == TOKEN_EXPIRED || !MinutesLeft()) { Log(L"The code is too old, asking for another"); AskCode(); return; }
    if (a == TOKEN_SLOWER) g_code.interval += 5;
    if (a == TOKEN_FAILED) Log(L"Waiting for the sign-in: " + FromUtf8(error.empty() ? f->error : error));
    SetTimer(g_main, TIMER_POLL, g_code.interval * 1000, NULL);
}

static void OnToken(Fetch* f) {
    g_tokenAsked = false;
    std::string error;
    TokenAnswer a = ReadToken(f->body, false, &error);
    if (a == TOKEN_OK) { WhenTokenReady(0); return; }
    // After a new sign-in the list has not been asked for yet: it still waits for the channels.
    bool home = ((g_waiting & WAIT_HOME) && g_waitingList == g_listSerial) || (g_freshSignIn && g_feed == FETCH_TV_HOME);
    bool channel = (g_waiting & WAIT_CHANNEL) && g_waitingList == g_listSerial;
    g_freshSignIn = false;
    if ((g_waiting & WAIT_MORE) && g_waitingList == g_listSerial) g_more.clear();
    g_waiting = 0;
    Log(L"No new key for the account: " + FromUtf8(error.empty() ? f->error : error));
    Str why = a == TOKEN_EXPIRED ? L"YouTube has signed you out" : L"your account could not be reached";
    DropSide(why);
    DropSubscribe(why);
    HistoryNoKey();
    SavingNoKey(a == TOKEN_EXPIRED ? L"YouTube has signed you out, please sign in again." : L"Your account could not be reached. Please try again.");
    NoKeyToPlay(a == TOKEN_EXPIRED ? L"YouTube has signed you out, please sign in again." :
                L"Your account could not be reached, and this video needs it. Please try again.");
    DropEdits(why);
    if (a == TOKEN_EXPIRED) {          // the user or Google has ended it
        SignOut();
        if (home) OpenPublicHome(L"YouTube has signed you out, please sign in again. ");
        else Status(L"YouTube has signed you out, please sign in again.");
    } else if (home) PageFailed(PageNow().empty ? L"Your account could not be reached. Please try again." :
                                L"Your account could not be reached, so these are not your own. ");
    if (channel) {                     // its videos can be seen without an account
        g_notice = a == TOKEN_EXPIRED ? L"YouTube has signed you out, please sign in again. " : L"Your account could not be reached. ";
        AskChannelPage(false);
    }
}

static void OnChannels(Fetch* f) {
    if (AccountByCookies() && (f->status == 401 || (f->ok && WebsiteLoggedOut(f->body)))) { CookiesRunOut(); return; }
    std::vector<Channel> all;
    if (f->ok) all = ReadChannels(f->body);
    if (all.empty() && !g_channelsAgain) {
        Log(L"No channels from the first server: " + FromUtf8(f->ok ? JsonShape(f->body) : f->error));
        g_channelsAgain = true;
        if (f->status == 401) TokenDrop();
        WhenTokenReady(WAIT_CHANNELS);
        return;
    }
    Log(all.empty() ? L"No channels: " + FromUtf8(f->ok ? JsonShape(f->body) : f->error) :
                      Num((int)all.size()) + L" channels in the account");
    g_channelsAgain = false;
    int use = -1;
    for (int i = (int)all.size(); i-- > 0; )
        if (g_freshSignIn ? all[i].selected : all[i].page == AccountChannel().page) use = i;
    if (use < 0 && g_freshSignIn && !all.empty()) use = 0;
    if (!all.empty()) g_channels = all;
    if (use >= 0) UseChannel(all[use]);
    if (g_freshSignIn) {
        g_freshSignIn = false;
        // Unless the user has gone on to something else in the meantime
        if (g_feed == FETCH_TV_HOME) { g_homeTries = 0; WhenTokenReady(WAIT_HOME); }
    }
}

static void OnAccountFetched(Fetch* f) {
    if (f->list != g_accountSerial) return;
    switch (f->kind) {
    case FETCH_CODE: OnCode(f); break;
    case FETCH_POLL: OnPoll(f); break;
    case FETCH_TOKEN: OnToken(f); break;
    case FETCH_CHANNELS: OnChannels(f); break;
    case FETCH_WEBSITE: OnWebsiteChecked(f); break;
    default:
        if (f->ok) { g_photo.data.swap(f->body); g_photo.state = PIC_HERE; }
        else { g_photo.state = PIC_FAILED; Log(L"Profile picture: " + FromUtf8(f->error)); }
        InvalidateRect(g_account, NULL, FALSE);
    }
}

// ---------------------------------------------------------------- the start page of the account

static std::string NextMark(const char* list) {
    return JsonString(JsonGet(JsonGet(JsonFirst(JsonGet(list, "continuations")), "nextContinuationData"), "continuation"));
}

// The menu that a TV shows for a long press has "Go to channel" in it.
static std::string TileChannel(const char* tile) {
    const char* menus[] = { JsonGet(tile, "menu"),
        JsonGet(JsonGet(JsonGet(tile, "onLongPressCommand"), "showMenuCommand"), "menu") };
    for (int k = 0; k < 2; k++) {
        const char* i = JsonFirst(JsonGet(JsonGet(menus[k], "menuRenderer"), "items"));
        for (; i; i = JsonNext(i)) {
            std::string id = JsonString(JsonGet(JsonGet(JsonGet(JsonGet(i, "menuNavigationItemRenderer"),
                                                                "navigationEndpoint"), "browseEndpoint"), "browseId"));
            if (id.size() == 24 && id.compare(0, 2, "UC") == 0 &&
                id.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-_") == std::string::npos) return id;
        }
    }
    return std::string();
}

// The TV app's page is made of tiles. They have no channel pictures. False for what is not a video.
// shorts: take Shorts too, as in a playlist.
static bool ReadTile(const char* p, Video* to, bool shorts = false) {
    Str id = FromUtf8(JsonString(JsonGet(JsonGet(JsonGet(p, "onSelectCommand"), "watchEndpoint"), "videoId")));
    if (id.empty()) return false;
    bool isShort = JsonString(JsonGet(p, "style")).find("SHORTS") != std::string::npos;
    if (isShort && !shorts) return false;
    Video v = NewVideo(id);
    v.channelId = TileChannel(p);
    v.avatar = NewPicture("");
    const char* at = JsonGet(JsonGet(JsonGet(p, "onSelectCommand"), "watchEndpoint"), "startTimeSeconds");
    v.startAt = at ? atoi(*at == '"' ? at + 1 : at) : 0;
    const char* o = JsonFirst(JsonGet(JsonGet(JsonGet(p, "header"), "tileHeaderRenderer"), "thumbnailOverlays"));
    for (; o; o = JsonNext(o)) {
        const char* w = JsonGet(JsonGet(o, "thumbnailOverlayResumePlaybackRenderer"), "percentDurationWatched");
        if (w) v.watched = atoi(w) > 100 ? 100 : atoi(w);
        const char* t = JsonGet(o, "thumbnailOverlayTimeStatusRenderer");
        if (!t) continue;
        std::string style = JsonString(JsonGet(t, "style"));
        if (style == "SHORTS") isShort = true;
        v.duration = style == "LIVE" ? Str(L"Live") : style == "DEFAULT" ? FromUtf8(JsonText(JsonGet(t, "text"))) : Str();
    }
    // Without a length it is a Short, a mix, or has not started yet.
    if (v.duration != L"Live" && !(isShort && shorts) && (v.duration.empty() || v.duration[0] < L'0' || v.duration[0] > L'9')) return false;
    const char* m = JsonGet(JsonGet(p, "metadata"), "tileMetadataRenderer");
    v.title = Rich(FromUtf8(JsonText(JsonGet(m, "title"))));
    for (const char* l = JsonFirst(JsonGet(m, "lines")); l; l = JsonNext(l)) {
        for (const char* i = JsonFirst(JsonGet(JsonGet(l, "lineRenderer"), "items")); i; i = JsonNext(i)) {
            Str s = FromUtf8(JsonText(JsonGet(JsonGet(i, "lineItemRenderer"), "text")));
            if (s.find_first_not_of(L" \x2022\xB7\xA0") == Str::npos) continue;
            if (v.channel.empty()) {
                v.channel = Rich(s);
                // A video of several channels has a list of them here, the first one first.
                const char *b = strstr(i, "\"browseId\":"), *end = JsonSkip(i);
                std::string c = b && b < end ? JsonString(b + 11) : std::string();
                if (v.channelId.empty() && c.compare(0, 2, "UC") == 0) v.channelId = c;
            }
            else if (s.find(L" ago") != Str::npos) v.age = s;
            else if (v.views.empty()) v.views = s[s.size() - 1] < L'a' ? s + L" views" : s;
        }
    }
    *to = v;
    return true;
}

static void ReadTiles(const std::string& json, bool shorts = false) {
    static const char mark[] = "\"tileRenderer\":";
    for (const char* p = json.c_str(); (p = strstr(p, mark)) != NULL; ) {
        p += sizeof mark - 1;
        Video v;
        if (!ReadTile(p, &v, shorts) || HaveVideo(v.id)) continue;
        // On a channel's own page they would all be the same.
        if (!g_channelOpen || OwnPage()) { v.face = true; v.avatar.state = PIC_NONE; }
        g_videos.push_back(v);
    }
}

// The list in an answer: rows in a sectionListRenderer, or a plain gridRenderer.
static const char* TvRows(const std::string& json) {
    const char *p = json.c_str(), *next = JsonGet(p, "continuationContents");
    if (next) {
        const char* rows = JsonGet(next, "sectionListContinuation");
        if (!rows) rows = JsonGet(next, "gridContinuation");
        return rows ? rows : JsonGet(next, "horizontalListContinuation");
    }
    const char* top = JsonGet(JsonGet(JsonGet(p, "contents"), "tvBrowseRenderer"), "content");
    const char* tabs = JsonGet(JsonGet(JsonFirst(JsonGet(JsonGet(top, "tvSecondaryNavRenderer"), "sections")),
                                       "tvSecondaryNavSectionRenderer"), "tabs");
    if (tabs) top = JsonGet(JsonGet(JsonFirst(tabs), "tabRenderer"), "content");       // the first one is "All"
    const char* list = JsonGet(JsonGet(top, "tvSurfaceContentRenderer"), "content");
    const char* rows = JsonGet(list, "sectionListRenderer");
    return rows ? rows : JsonGet(list, "gridRenderer");
}

// Remembers how to go on: first with further rows, then with more of the first row.
static void ReadMarks(const std::string& json, bool start) {
    const char* rows = TvRows(json);
    std::string mark = NextMark(rows);
    if (!mark.empty()) g_more.insert(g_more.begin(), mark);
    if (!start) return;
    for (const char* r = JsonFirst(JsonGet(rows, "contents")); r; r = JsonNext(r)) {
        const char* row = JsonGet(JsonGet(JsonGet(r, "shelfRenderer"), "content"), "horizontalListRenderer");
        if (!row) continue;
        mark = NextMark(row);
        if (!mark.empty()) g_more.push_back(mark);
        break;
    }
}

static void ReadHome(const std::string& json, bool start) {
    ReadTiles(json);
    ReadMarks(json, start);
}

static void OnTvHome(Fetch* f) {
    if (HistoryAgain(f)) return;
    if (f->ok) ReadPage(f->body, true);
    if (g_videos.empty() && g_homeTries++ == 0) {
        Log(L"No videos from the first server: " + FromUtf8(f->ok ? JsonShape(f->body) : f->error));
        if (f->status == 401) TokenDrop();
        g_more.clear();
        WhenTokenReady(WAIT_HOME);
        return;
    }
    Str error = FromUtf8(f->ok ? JsonShape(f->body) : f->error);
    if (g_videos.empty() && CanAskSite()) {
        Log(L"Nothing as a TV, asking as the website: " + error);
        g_siteList = g_listSerial;
        g_more.clear();
        AskTvList(FETCH_TV_HOME, "", false);
        return;
    }
    if (g_videos.empty()) {
        Log(L"No videos for the account: " + error);
        g_more.clear();
        PageFailed(f->ok || !PageNow().empty ? Str() : L"This page could not be opened: " + error);
        return;
    }
    g_feed = FETCH_NONE;
    g_busyText.clear();
    Log(Num((int)g_videos.size()) + L" videos after " + Since(g_busySince) + L", " + Num((int)f->body.size() / 1024) +
        L" KB, " + (g_more.empty() ? L"no more to come" : L"more to come"));
    Status(PageNow().title + CountText() + L", found in " + Since(g_busySince) + L"." + HistoryNote());
    ShowList();
}

static void OnMore(Fetch* f) {
    size_t before = g_videos.size();
    if (!g_more.empty()) g_more.erase(g_more.begin());
    if (f->ok) ReadPage(f->body, false);
    else { Log(L"No further videos: " + FromUtf8(f->error)); if (f->status == 401) TokenDrop(); g_more.clear(); }
    static int empty;                  // YouTube could go on sending parts without videos
    if (g_videos.size() > before) empty = 0;
    else if (++empty >= (PageNow().read == ReadHistory ? 40 : 5)) {      // a history can have many Shorts in a row
        empty = 0; g_more.clear(); }
    if (g_more.empty()) PageEnded(before);
    Log(Num((int)(g_videos.size() - before)) + L" more videos");
    g_moreAsked = false;
    if (!g_playerView) Status((g_channelOpen ? Str() : Str(PageNow().title)) + ListText());
    GridGrows(before);
}

// ---------------------------------------------------------------- what the account looks like

static void PaintAccount() {
    PAINTSTRUCT ps;
    HDC dc = BeginPaint(g_account, &ps), mem = CreateCompatibleDC(dc);
    RECT rc;
    GetClientRect(g_account, &rc);
    int state = SaveDC(dc), x = PHOTO + S(8), w = rc.right - x, line = g_lineH ? g_lineH : S(14);
    COLORREF a = Look().tool[0], b = Look().tool[1];
    COLORREF back = RGB((GetRValue(a) + GetRValue(b)) / 2, (GetGValue(a) + GetGValue(b)) / 2, (GetBValue(a) + GetBValue(b)) / 2);
    PaintBehind(dc, g_account, rc.right, rc.bottom);
    w -= S(16);
    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, ColorOf(SHADE_LABEL));
    if (AccountSignedIn()) {
        Str name = Rich(FromUtf8(AccountChannel().name));
        DrawPicture(dc, mem, &g_photo, 0, S(2), PHOTO, PHOTO, PHOTO / 2, back);
        int top = (rc.bottom - 2 * line) / 2;
        SelectObject(dc, g_bold);
        Text(dc, name.empty() ? L"YouTube account" : name, x, top, w, line, DT_SINGLELINE);
        SelectObject(dc, g_font);
        SetTextColor(dc, ColorOf(SHADE_SIGNED));
        Text(dc, L"Signed in", x, top + line, w, line, DT_SINGLELINE);
        if (w > 0) {                   // the arrow that says that there is a menu
            int mx = rc.right - S(8), my = rc.bottom / 2;
            POINT p[] = { { mx - S(4), my - S(2) }, { mx + S(4), my - S(2) }, { mx, my + S(2) } };
            SelectObject(dc, GetStockObject(DC_BRUSH));
            SelectObject(dc, GetStockObject(NULL_PEN));
            SetDCBrushColor(dc, ColorOf(SHADE_LABEL));
            Polygon(dc, p, 3);
        }
    }
    RestoreDC(dc, state);
    DeleteDC(mem);
    EndPaint(g_account, &ps);
}

static void PickChannel() {
    if (!AccountSignedIn()) return;
    enum { WEBSITE = 9999, LEAVE };
    HMENU menu = CreatePopupMenu();
    for (size_t i = 0; g_channels.size() > 1 && i < g_channels.size(); i++) {
        Str name = Plain(FromUtf8(g_channels[i].name)), safe;
        for (size_t k = 0; k < name.size(); k++) { if (name[k] == L'&') safe += L'&'; safe += name[k]; }
        AppendMenuW(menu, MF_STRING | (g_channels[i].page == AccountChannel().page ? MF_CHECKED : 0), i + 1, safe.c_str());
    }
    if (g_channels.size() > 1) AppendMenuW(menu, MF_SEPARATOR, 0, NULL);
    AppendMenuW(menu, MF_STRING | (WebsiteSignedIn() ? MF_CHECKED : 0), WEBSITE, L"Website sign-in...");
    AppendMenuW(menu, MF_SEPARATOR, 0, NULL);
    AppendMenuW(menu, MF_STRING, LEAVE, L"Sign out");
    RECT rc;
    GetWindowRect(g_account, &rc);
    size_t i = TrackPopupMenu(menu, TPM_RETURNCMD | TPM_NONOTIFY, rc.left, rc.bottom, 0, g_main, NULL);
    DestroyMenu(menu);
    if (i == WEBSITE) { OpenCookies(); return; }
    if (i == LEAVE) { PressSignIn(); return; }
    // The list can have changed while the menu was open.
    if (!i || i > g_channels.size() || g_channels[i - 1].page == AccountChannel().page) return;
    Channel c = g_channels[i - 1];
    Log(L"Another channel was chosen");
    DropSide(L"you changed the channel");
    DropSubscribe(L"you changed the channel");
    DropHistory();
    DropEdits(L"you changed the channel");
    g_sideStale = true;
    UseChannel(c);
    LeaveVideo();
    OpenPage(g_page < 0 || g_channelOpen ? (int)PAGE_RECOMMENDED : g_page);
}

static LRESULT CALLBACK AccountProc(HWND h, UINT m, WPARAM wp, LPARAM lp) {
    Sized as(WINDOW);
    if (m == WM_PAINT && g_account) { PaintAccount(); return 0; }
    if (m == WM_ERASEBKGND) return 1;
    if (m == WM_LBUTTONUP) { PickChannel(); return 0; }
    if (m == WM_SETCURSOR && AccountSignedIn()) { SetCursor(LoadCursorW(NULL, (LPCWSTR)IDC_HAND)); return TRUE; }
    return DefWindowProcW(h, m, wp, lp);
}

static void CopyText(const Str& s);    // see menu.h for these
static void OpenWeb(const Str& address);

// The address and the code on the sign-in page can be clicked.
enum CodeSpot { SPOT_NONE, SPOT_ADDRESS, SPOT_CODE, SPOT_COOKIES, SPOTS };
static RECT g_codeSpots[SPOTS];
static std::string g_codeCopied;       // the code that is on the clipboard

static CodeSpot CodeSpotAt(HWND h) {
    POINT p;
    GetCursorPos(&p);
    ScreenToClient(h, &p);
    for (int i = SPOT_ADDRESS; i < SPOTS; i++) if (PtInRect(&g_codeSpots[i], p)) return (CodeSpot)i;
    return SPOT_NONE;
}

static void PressCodeSpot(HWND h) {
    CodeSpot s = CodeSpotAt(h);
    if (s == SPOT_ADDRESS) OpenWeb(L"https://www." + FromUtf8(g_code.address));
    if (s == SPOT_COOKIES) OpenCookies();
    if (s == SPOT_CODE) {
        CopyText(FromUtf8(g_code.code));
        g_codeCopied = IsClipboardFormatAvailable(CF_UNICODETEXT) && GetClipboardOwner() == g_main ? g_code.code : std::string();
        InvalidateRect(h, NULL, FALSE);
    }
}

// spot: gets the place of the text itself, if given.
static int CodeLine(HDC dc, HFONT font, COLORREF color, const Str& s, int y, int w, RECT* spot = NULL) {
    SelectObject(dc, font);
    SetTextColor(dc, color);
    RECT r = { S(16), y, w - S(16), y };
    DrawTextW(dc, s.c_str(), -1, &r, DT_WORDBREAK | DT_NOPREFIX | DT_CALCRECT);
    if (spot) {
        int wide = r.right - r.left;
        SetRect(spot, (w - wide) / 2, r.top, (w - wide) / 2 + wide, r.bottom);
    }
    r.left = S(16);
    r.right = w - S(16);
    DrawTextW(dc, s.c_str(), -1, &r, DT_WORDBREAK | DT_NOPREFIX | DT_CENTER);
    return r.bottom;
}

static LRESULT CALLBACK CodeProc(HWND h, UINT m, WPARAM wp, LPARAM lp) {
    Sized as(WINDOW);
    if (m == WM_ERASEBKGND) return 1;
    if (m == WM_LBUTTONUP) { PressCodeSpot(h); return 0; }
    if (m == WM_SETCURSOR && LOWORD(lp) == HTCLIENT && CodeSpotAt(h)) { SetCursor(LoadCursorW(NULL, (LPCWSTR)IDC_HAND)); return TRUE; }
    if (m != WM_PAINT) return DefWindowProcW(h, m, wp, lp);
    ZeroMemory(g_codeSpots, sizeof g_codeSpots);
    PAINTSTRUCT ps;
    HDC to = BeginPaint(h, &ps), dc = CreateCompatibleDC(to);
    RECT rc;
    GetClientRect(h, &rc);
    int w = rc.right, y = rc.bottom > S(460) ? rc.bottom / 2 - S(210) : S(12), state = SaveDC(dc);
    HBITMAP bmp = CreateCompatibleBitmap(to, w, rc.bottom);
    SelectObject(dc, bmp);
    FillRect(dc, &rc, BrushOf(SHADE_PAGE));
    SetBkMode(dc, TRANSPARENT);
    COLORREF dark = ColorOf(SHADE_TEXT), grey = ColorOf(SHADE_GREY);
    y = CodeLine(dc, g_large, dark, L"Sign in to YouTube", y, w) + S(24);
    if (!g_codeError.empty())
        y = CodeLine(dc, g_font, dark, g_codeError + L".\nPress Cancel, then Sign in to try again.", y, w);
    else if (g_code.code.empty())
        y = CodeLine(dc, g_font, grey, L"Getting a code...", y, w);
    else {
        y = CodeLine(dc, g_font, grey, L"1. Open this page on your phone or another PC, or click it to open it here", y, w) + S(4);
        LOGFONTW line;
        GetObjectW(g_large, sizeof line, &line);
        line.lfUnderline = TRUE;
        HFONT link = CreateFontIndirectW(&line);
        y = CodeLine(dc, link, ColorOf(SHADE_LINK), FromUtf8(g_code.address), y, w, &g_codeSpots[SPOT_ADDRESS]) + S(20);
        SelectObject(dc, g_font);
        DeleteObject(link);
        y = CodeLine(dc, g_font, grey, g_codeCopied == g_code.code ? L"2. Type in this code. It is copied, so you can also paste it" : L"2. Type in this code, or click it to copy it", y, w) + S(4);
        y = CodeLine(dc, g_huge, dark, FromUtf8(g_code.code), y, w, &g_codeSpots[SPOT_CODE]) + S(20);
        y = CodeLine(dc, g_font, grey, L"3. Choose your account and allow access. Google calls this program \"YouTube on TV\".", y, w) + S(28);
        y = CodeLine(dc, g_font, grey, L"This page closes by itself when you are done. The code works for another " +
                 Num(g_codeMinutes) + (g_codeMinutes == 1 ? L" minute." : L" minutes."), y, w);
    }
    CodeLine(dc, g_font, ColorOf(SHADE_LINK), L"Sign in with a browser's cookies instead, without a code", y + S(24), w, &g_codeSpots[SPOT_COOKIES]);
    BitBlt(to, 0, 0, w, rc.bottom, dc, 0, 0, SRCCOPY);
    RestoreDC(dc, state);
    DeleteObject(bmp);
    DeleteDC(dc);
    EndPaint(h, &ps);
    return 0;
}
