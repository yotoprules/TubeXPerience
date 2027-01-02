// The pages of someone who is signed in. The task pane, see pane.h, has a line for each of them.
// Part of the window, included once, by main.cpp, before signin.h.
//
// To add a page: a number in enum PageId and a line in PAGES, in the same order. Its line gets the
// icon that BUTTON_ICONS in icons.h has for that text.

// Takes the videos out of an answer and adds them to g_videos. start: false for a further part of the list.
typedef void (*PageReader)(const std::string& json, bool start);
static void ReadHome(const std::string& json, bool start);
static void ReadSubscriptions(const std::string& json, bool start);
static void ReadPlaylistVideos(const std::string& json, bool start);     // see lists.h
static void ReadPlaylistTiles(const std::string& json, bool start);
static void ReadHistory(const std::string& json, bool start);           // see watched.h
static bool HistoryAgain(Fetch* f);
static Request HistoryRequest(const std::string& more, bool second);
static Str HistoryNote();
static void PageEnded(size_t before);   // nothing further comes. before: how many videos there were before the last part

enum PageId { PAGE_NONE = -1, PAGE_RECOMMENDED, PAGE_SUBSCRIPTIONS, PAGE_LATER, PAGE_PLAYLISTS, PAGE_HISTORY, PAGE_COUNT };
struct Page {
    const wchar_t* button;             // what its line says
    const char* browse;                // YouTube's name for it
    const char* mask;                  // what we want of the first answer, see account.h
    const char* more;                  // and of the further ones
    const wchar_t *busy, *title;       // in the status bar: while it is on its way, and in front of the count
    const wchar_t* empty;              // instead of the count. NULL: show the public start page then
    PageReader read;
};
static const Page PAGES[PAGE_COUNT] = {
    { L"Recommended", "default", HOME_MASK, HOME_MORE_MASK, L"Getting recommended videos", L"Recommended for you. ", NULL, ReadHome },
    { L"Subscriptions", "FEsubscriptions", SUBSCRIPTIONS_MASK, SUBSCRIPTIONS_MORE_MASK, L"Getting the newest videos of your subscriptions",
      L"Newest from your subscriptions. ", L"There are no videos from your subscriptions. You can find channels with the Channels button.", ReadSubscriptions },
    { L"Watch later", "VL" WATCH_LATER, PLAYLIST_MASK, LIST_MORE_MASK, L"Getting your Watch later list", L"Watch later. ",
      L"Watch later is empty. Right-click a video to add it.", ReadPlaylistVideos },
    { L"Playlists", "FEplaylist_aggregation", PLAYLISTS_MASK, LIST_MORE_MASK, L"Getting your playlists", L"Your playlists. ",
      L"You have no playlists.", ReadPlaylistTiles },
    { L"History", "FEhistory", HISTORY_MASK, HISTORY_MORE_MASK, L"Getting your watch history", L"Your watch history. ",
      L"Your watch history is empty. YouTube may have it paused for your account.", ReadHistory },
};

static const Px PAGE_ROW = { 30 };      // the filters, and the row for a channel
enum { IDC_PAGE = 220 };    // IDC_PAGE: and the numbers after it
static int g_page = PAGE_NONE;             // the one in the grid, PAGE_NONE for search results and without a sign-in
// A channel can lie over a page, and its list is read like the start page.
static const Page* OwnPage();               // the playlist that was opened from a page, or NULL. See lists.h
static const Page& PageNow() { return OwnPage() ? *OwnPage() : PAGES[g_channelOpen || g_page < 0 ? 0 : g_page]; }

static const wchar_t* PageBusy() { return PageNow().busy; }

static void PaneCheck();                // see pane.h

// Call it when g_page has changed, or the account.
static void ShowPages() { PaneCheck(); }

static void SetPage(int page) { g_page = page; ShowPages(); }

// Only for someone who is signed in.
static void OpenPage(int page) {
    CancelSignIn();
    g_searched = false;
    g_notice.clear();
    SetPage(page);
    BeginList(FETCH_TV_HOME);
    g_homeTries = 0;
    WhenTokenReady(WAIT_HOME);
}

static void LeaveVideo();              // see main.cpp

static bool PageCommand(int id) {
    if (id < IDC_PAGE || id >= IDC_PAGE + PAGE_COUNT) return false;
    LeaveVideo();
    NavSound();
    OpenPage(id - IDC_PAGE);
    SetFocus(g_list);
    return true;
}

// Nothing came. The account's own start page has a public one to fall back on, the others say why.
static void PageFailed(const Str& error) {
    if (!PageNow().empty) { OpenPublicHome(error.empty() ? Str(L"YouTube sent nothing for your account, so these are not your own. ") : error); return; }
    g_feed = FETCH_NONE;
    g_busyText.clear();
    Status(error.empty() ? Str(PageNow().empty) : error);
}
