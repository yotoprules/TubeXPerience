// What plays after this video: the queue, and then the rest of the playlist that the video was started from.
// Part of the window, included once, by side.h, which shows it in the panel.
//
// The queue lasts until the program ends. A playlist is not copied: its videos stay in the grid behind the
// video, and g_listAt is the place in it. So more of it can be fetched the way it is done while scrolling.

static std::vector<Video> g_queue;
static std::vector<Video> g_next;      // what the panel shows: the queue and the next ones of the playlist
static size_t g_nextQueued;            // how many of those are from the queue
static Str g_listAt, g_listName;       // the last video that came from the playlist. Empty: there is none
static int g_listIndex;                // where that is
static bool g_skipBad;                 // this video was not picked itself, so if it can't be played the next one is
static int g_misses;                   // videos in a row that did not play
enum { MOST_NEXT = 50, MOST_MISSES = 3, LIST_AHEAD = 5 };

static Str ShownPlaylist();            // the name of the one in the grid, or empty. See lists.h
static bool NearEnd(int pos, int length);      // see history.h

// A copy that can be kept: the pictures on screen and those on their way belong to the list it is from.
static Video Kept(const Video& from) {
    Video v = from;
    v.thumb.bitmap = NULL;
    if (v.thumb.state == PIC_ASKED) v.thumb.state = PIC_NONE;
    v.avatar = NewPicture("");
    return v;
}

static bool ShowsNext() { return g_sideMode == SIDE_NEXT; }

// Where the next video of the playlist is in the grid, or -1.
static int NextInList(int after) {
    for (int i = after + 1; i < (int)g_videos.size(); i++) if (!g_videos[i].isChannel && !g_videos[i].isPlaylist) return i;
    return -1;
}

static int NextInList() {
    if (g_listAt.empty()) return -1;
    int i = 0, n = (int)g_videos.size();
    while (i < n && g_videos[i].id != g_listAt) i++;
    if (i < n) g_listIndex = i; else i = g_listIndex - 1;      // taken out of the playlist, so the next one is there now
    return NextInList(i);
}

static bool HasNext() { return !g_queue.empty() || NextInList() >= 0; }

static void NextChanged() {
    SetWindowTextW(g_nextButton, (g_queue.empty() ? Str(L"Up next") : L"Up next " + Num((int)g_queue.size())).c_str());
    if (ShowsNext()) SideChanged();
}

// Puts together what the panel shows. Pictures that it has already stay.
static void FillNext() {
    std::vector<Video> old;
    old.swap(g_next);
    g_next = g_queue;
    g_nextQueued = g_queue.size();
    for (int i = NextInList(); i >= 0 && g_next.size() < g_nextQueued + MOST_NEXT; i = NextInList(i)) g_next.push_back(Kept(g_videos[i]));
    for (size_t i = 0; i < g_next.size(); i++) for (size_t k = 0; k < old.size(); k++) {
        if (old[k].id != g_next[i].id || old[k].thumb.state == PIC_NONE) continue;
        g_next[i].thumb = old[k].thumb;
        old[k].thumb = NewPicture("");
        break;
    }
    for (size_t k = 0; k < old.size(); k++) FreePicture(&old[k].thumb);
    EnableWindow(g_playNext, !g_next.empty());
}

static Str NextNote() {
    if (!g_next.empty()) return NextInList() >= 0 && !g_more.empty() ? L"More of the playlist follows." : Str();
    return L"Nothing yet. Right-click a video, in Similar videos or in any list, and choose Add to queue. "
           L"The rest of a playlist comes here by itself.";
}

static void DropQueued(const Str& id) {
    for (size_t i = 0; i < g_queue.size(); i++) if (g_queue[i].id == id) { g_queue.erase(g_queue.begin() + i); break; }
}

static bool IsQueued(const Str& id) {
    for (size_t i = 0; i < g_queue.size(); i++) if (g_queue[i].id == id) return true;
    return false;
}

static void AddToQueue(const Video& v, bool first) {
    DropQueued(v.id);
    g_queue.insert(first ? g_queue.begin() : g_queue.end(), Kept(v));
    Log(first ? L"Queued as the next video" : L"Added to the queue");
    NextChanged();
    Str n = Num((int)g_queue.size()) + (g_queue.size() == 1 ? L" video" : L" videos");
    Status(g_playerView ? (first ? Str(L"This video plays next.") : L"Added to the queue, " + n + L".") :
           L"The queue has " + n + L". To play it, right-click any video and choose Start the queue.");
}

// Play calls this for every video, before anything else.
static void QueuePlays(const Str& id) {
    DropQueued(id);
    if (!g_goingOn) {                  // the user has picked it. A playlist goes on from there
        g_misses = 0;
        g_skipBad = false;
        g_listName = g_playerView ? Str() : ShownPlaylist();
        g_listAt = !g_listName.empty() && HaveVideo(id) ? id : Str();
    }
    NextChanged();
}

// The list behind the video goes away, or can.
static void LeaveList() { g_listAt.clear(); g_skipBad = false; }

static void PlayListed(const Video& from) {
    Video v = from;                    // the place that it is in can go away
    TakeListed(v);
    g_goingOn = g_skipBad = true;
    Play(v.id, v.title);
    g_goingOn = false;
}

static void PlayNext() {
    if (!g_queue.empty()) { Log(L"Going on with the queue"); PlayListed(g_queue[0]); return; }
    int i = NextInList();
    if (i < 0) return;
    Log(L"Going on with the playlist");
    g_listAt = g_videos[i].id;
    PlayListed(g_videos[i]);
}

// The user wants the next one now.
static void PressNext() {
    if (!HasNext()) { Status(L"Nothing is up next."); return; }
    NavSound();
    g_misses = 0;
    PlayNext();
}

// Plays one that the panel shows. The playlist goes on after it, and the rest of the queue stays.
static bool PlayFromPanel(const Str& id) {
    size_t i = 0;
    while (i < g_next.size() && g_next[i].id != id) i++;
    if (i == g_next.size()) return false;
    NavSound();
    g_misses = 0;
    Video v = Kept(g_next[i]);
    if (i >= g_nextQueued) g_listAt = v.id;
    PlayListed(v);
    return true;
}

// The video is over. Returns whether another one follows.
static bool GoOnByItself() {
    bool whole = g_live || g_length <= 0 || NearEnd(g_pos, g_length);
    g_misses = whole ? 0 : g_misses + 1;
    if (g_misses >= MOST_MISSES || (g_queue.empty() && !OptionOn(L"PlayOn")) || !HasNext()) return false;
    // Nothing that is being written may get lost.
    bool writing = (g_sideMode == SIDE_COMMENTS && (g_writing || !WindowText(g_write).empty())) ||
                   (g_sideMode == SIDE_CHAT && !WindowText(g_chatWrite).empty());
    if (writing) { Log(L"The next video waits, because something is being written"); return false; }
    PlayNext();
    return true;
}

// This video can't be played. One that was not picked by itself is passed over, as in a playlist with deleted videos.
static void GiveUp(const Str& why) {
    if (g_skipBad && ++g_misses < MOST_MISSES && HasNext()) {
        Log(L"Passing over this video: " + why);
        PlayNext();
        return;
    }
    BackToResults(why);
}

// Called every second. Fetches more of the playlist before its end is reached.
static void QueueTick() {
    static size_t shown;
    if (!g_playerView || g_listAt.empty()) return;
    int next = NextInList();
    if (g_started && !g_more.empty() && !g_moreAsked && (int)g_videos.size() < MostVideos() &&
        (next < 0 || (int)g_videos.size() - next < LIST_AHEAD)) {
        g_moreAsked = true;
        AskMore();
    }
    if (g_videos.size() != shown) { shown = g_videos.size(); if (ShowsNext()) SideChanged(); }
}

// ---------------------------------------------------------------- in the right-click menu

enum { MENU_NEXT = 30, MENU_QUEUE, MENU_UNQUEUE, MENU_START_QUEUE, MENU_CLEAR_QUEUE };

static void AddQueueMenu(HMENU menu, const Video& v) {
    AppendMenuW(menu, MF_SEPARATOR, 0, NULL);
    AppendMenuW(menu, MF_STRING, MENU_NEXT, L"Play &next");
    if (IsQueued(v.id)) AppendMenuW(menu, MF_STRING, MENU_UNQUEUE, L"Remove from &queue");
    else AppendMenuW(menu, MF_STRING, MENU_QUEUE, L"Add to &queue");
    if (g_queue.empty()) return;
    if (!g_playerView) AppendMenuW(menu, MF_STRING, MENU_START_QUEUE, (L"&Start the queue (" + Num((int)g_queue.size()) + L")").c_str());
    AppendMenuW(menu, MF_STRING, MENU_CLEAR_QUEUE, L"C&lear the queue");
}

static void Unqueue(const Str& id) {
    DropQueued(id);
    NextChanged();
    Status(L"Removed from the queue.");
}

static void QueueMenuPick(int pick, const Video& v) {
    if (pick == MENU_NEXT || pick == MENU_QUEUE) AddToQueue(v, pick == MENU_NEXT);
    if (pick == MENU_UNQUEUE) Unqueue(v.id);
    if (pick == MENU_START_QUEUE && !g_queue.empty()) { LeaveList(); PressNext(); }
    if (pick == MENU_CLEAR_QUEUE) { g_queue.clear(); NextChanged(); Status(L"The queue is empty now."); }
}
