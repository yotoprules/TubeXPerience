// What plays after this video: the queue, and then the rest of the playlist that the video was started from.
// Outside a playlist it is the first similar video that has not been played yet.
// Part of the window, included once, by side.h, which shows it in the panel.
//
// The queue lasts until the program ends. A playlist is not copied: its videos stay in the grid behind the
// video, and g_listAt is the place in it. So more of it can be fetched the way it is done while scrolling.

static std::vector<Video> g_queue;
static std::vector<Video> g_next;      // what the panel shows: the queue, and the next ones of the playlist or the similar videos
static size_t g_nextQueued;            // how many of those are from the queue
static Str g_listAt, g_listName;       // the last video that came from the playlist. Empty: there is none
static int g_listIndex;                // where that is
static bool g_skipBad;                 // this video was not picked itself, so if it can't be played the next one is
static int g_misses;                   // videos in a row that did not play
static std::vector<Str> g_played;      // since the program started, the latest at the end
static std::vector<Video> g_spare;     // more similar videos, in case the one that was picked can't be played
static Video g_now;                    // the one that is playing, as its list has it
static std::vector<Video> g_before;    // those that were played before it, the latest at the end
static std::vector<Str> g_returned;    // videos that are in the queue only because the user went back from them
static bool g_nextAwaited;             // the video is over, and what comes next is still being fetched
static HWND g_playOn;                  // the check box in the panel
enum { MOST_NEXT = 50, MOST_MISSES = 3, LIST_AHEAD = 5, MOST_PLAYED = 500, MOST_SPARE = 10, MOST_BEFORE = 50,
       GOES_BACK = 5 };                // so many seconds into a video, the previous one is meant and not its beginning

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

static bool InList() { return !g_listAt.empty(); }

// Which of the similar videos is next, or -1. Two videos can name each other first, so those that were
// played already come last, the one from longest ago first. Live ones don't end and are left out.
static int NextSimilar() {
    int best = -1, bestAge = 0;
    for (size_t i = 0; i < g_similar.size(); i++) {
        const Video& v = g_similar[i];
        if (v.duration.empty() || v.duration == L"Live" || v.id == g_playId) continue;
        int age = 0;                   // 0: not played
        for (size_t k = g_played.size(); k-- > 0 && !age; ) if (g_played[k] == v.id) age = (int)k + 1;
        if (best < 0 || age < bestAge) { best = (int)i; bestAge = age; }
        if (!age) break;
    }
    return best;
}

static bool HasNext() { return !g_queue.empty() || (InList() ? NextInList() : NextSimilar()) >= 0; }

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
    if (InList()) {
        for (int i = NextInList(); i >= 0 && g_next.size() < g_nextQueued + MOST_NEXT; i = NextInList(i)) g_next.push_back(Kept(g_videos[i]));
    } else {                           // the one that will play stands first
        int first = NextSimilar();
        if (first >= 0) g_next.push_back(Kept(g_similar[first]));
        for (int i = 0; i < (int)g_similar.size(); i++) if (i != first) g_next.push_back(Kept(g_similar[i]));
    }
    for (size_t i = 0; i < g_next.size(); i++) for (size_t k = 0; k < old.size(); k++) {
        if (old[k].id != g_next[i].id || old[k].thumb.state == PIC_NONE) continue;
        g_next[i].thumb = old[k].thumb;
        old[k].thumb = NewPicture("");
        break;
    }
    for (size_t k = 0; k < old.size(); k++) FreePicture(&old[k].thumb);
    EnableWindow(g_playNext, HasNext());
}

static Str NextNote() {
    if (InList()) {
        if (!g_more.empty()) return L"More of the playlist follows.";
        return NextInList() >= 0 ? Str() : Str(L"This is the last video of the playlist.");
    }
    if (!g_sideError.empty()) return g_sideError + L"  Click here to try again.";
    if (!g_watchHere || g_similarAsked) return L"Loading...";
    return g_similar.empty() ? Str(L"YouTube has no similar videos for this one.") : Str();
}

static void DropQueued(const Str& id) {
    for (size_t i = 0; i < g_queue.size(); i++) if (g_queue[i].id == id) { g_queue.erase(g_queue.begin() + i); break; }
}

static bool IsQueued(const Str& id) {
    for (size_t i = 0; i < g_queue.size(); i++) if (g_queue[i].id == id) return true;
    return false;
}

static void Forget(std::vector<Str>* ids, const Str& id) {
    for (size_t i = ids->size(); i-- > 0; ) if ((*ids)[i] == id) ids->erase(ids->begin() + i);
}

static void AddToQueue(const Video& v, bool first) {
    DropQueued(v.id);
    Forget(&g_returned, v.id);
    g_queue.insert(first ? g_queue.begin() : g_queue.end(), Kept(v));
    Log(first ? L"Queued as the next video" : L"Added to the queue");
    NextChanged();
    Str n = Num((int)g_queue.size()) + (g_queue.size() == 1 ? L" video" : L" videos");
    Status(g_playerView ? (first ? Str(L"This video plays next.") : L"Added to the queue, " + n + L".") :
           L"The queue has " + n + L". To play it, right-click any video and choose Start the queue.");
}

// Going back puts the video that is left into the queue, as the next one. That ends when the user picks another.
static void DropReturned() {
    if (g_returned.empty()) return;
    for (size_t i = 0; i < g_returned.size(); i++) DropQueued(g_returned[i]);
    g_returned.clear();
    NextChanged();
}

// A video that is about to be played, with all that is known about it.
static Video Known(const Str& id, const Str& title) {
    const std::vector<Video>* const lists[] = { &g_queue, &g_next, &g_similar, &g_spare, &g_before, &g_videos };
    for (int k = 0; k < 6; k++) for (size_t i = 0; i < lists[k]->size(); i++) if ((*lists[k])[i].id == id) return Kept((*lists[k])[i]);
    Video v;
    v.id = id;
    v.title = title;
    v.thumb = NewPicture("https://i.ytimg.com/vi/" + ToUtf8(id) + "/mqdefault.jpg");
    v.avatar = NewPicture("");
    return v;
}

// Play calls this for every video, before anything else.
static void QueuePlays(const Str& id, const Str& title) {
    Video now = Known(id, title);
    if (!g_now.id.empty() && g_now.id != id) {
        if (g_before.size() >= MOST_BEFORE) g_before.erase(g_before.begin());
        g_before.push_back(g_now);
    }
    g_now = now;
    DropQueued(id);
    Forget(&g_returned, id);
    g_nextAwaited = false;
    for (size_t i = 0; i < g_played.size(); i++) if (g_played[i] == id) { g_played.erase(g_played.begin() + i); break; }
    if (g_played.size() >= MOST_PLAYED) g_played.erase(g_played.begin());
    g_played.push_back(id);
    if (!g_goingOn) {                  // the user has picked it. A playlist goes on from there
        DropReturned();
        g_misses = 0;
        g_skipBad = false;
        g_spare.clear();
        g_listName = g_playerView ? Str() : ShownPlaylist();
        g_listAt = !g_listName.empty() && HaveVideo(id) ? id : Str();
    }
    NextChanged();
}

// The list behind the video goes away, or can.
static void LeaveList() { g_listAt.clear(); g_skipBad = g_nextAwaited = false; DropReturned(); }

static void PlayListed(const Video& from, bool skipBad = true) {
    Video v = from;                    // the place that it is in can go away
    TakeListed(v);
    g_goingOn = true;
    g_skipBad = skipBad;
    Play(v.id, v.title);
    g_goingOn = false;
}

// Those next to a video that did not start have not been asked for. Then it is one from next to the video before.
static void UseSpare() { if (g_similar.empty()) g_similar.swap(g_spare); }

static void PlayNext() {
    if (!g_queue.empty()) { Log(L"Going on with the queue"); PlayListed(g_queue[0]); return; }
    if (!InList()) {
        int at = NextSimilar();
        if (at < 0) return;
        Log(L"Going on with a similar video");
        Video v = Kept(g_similar[at]);
        g_spare.clear();
        for (int i = 0; i < (int)g_similar.size() && g_spare.size() < MOST_SPARE; i++) if (i != at) g_spare.push_back(Kept(g_similar[i]));
        PlayListed(v);
        return;
    }
    int i = NextInList();
    if (i < 0) return;
    Log(L"Going on with the playlist");
    g_listAt = g_videos[i].id;
    PlayListed(g_videos[i]);
}

// The user wants the next one now.
static void PressNext() {
    UseSpare();
    if (!HasNext()) { Status(InList() || g_watchHere ? L"Nothing is up next." : L"What is up next is not known yet. Please try again in a moment."); return; }
    NavSound();
    g_misses = 0;
    PlayNext();
}

static bool HasPrevious() { return !g_before.empty() || (!g_live && g_length > 0); }

// Back to the beginning, as other players do it, and from there to the video that was played before.
static void PressPrevious() {
    if (g_before.empty() && g_ended) { TogglePause(); return; }        // from the beginning
    if (g_before.empty() || (g_started && !g_live && g_length > 0 && g_pos >= GOES_BACK)) { SeekTo(0); return; }
    Log(L"Going back to the video before");
    NavSound();
    g_misses = 0;
    Video v = g_before.back(), left = g_now;
    g_before.pop_back();
    g_now.id.clear();                  // it comes after this one, not before
    // The next one must be the one that is left. A playlist does that by itself if the two follow each other there.
    int at = -1;
    if (InList() && g_listAt == left.id)
        for (size_t i = 0; i < g_videos.size() && at < 0; i++) if (g_videos[i].id == v.id) at = (int)i;
    int next = at < 0 ? -1 : NextInList(at);
    if (next >= 0 && g_videos[next].id == left.id) g_listAt = v.id;
    else if (!left.id.empty()) {
        DropQueued(left.id);
        g_queue.insert(g_queue.begin(), left);
        g_returned.push_back(left.id);
    }
    PlayListed(v, false);
}

// Plays one that the panel shows. The playlist goes on after it, and the rest of the queue stays. If a
// similar video can't be played, the user hears about it, because it is that one that they wanted.
static bool PlayFromPanel(const Str& id) {
    size_t i = 0;
    while (i < g_next.size() && g_next[i].id != id) i++;
    if (i == g_next.size()) return false;
    NavSound();
    g_misses = 0;
    Video v = Kept(g_next[i]);
    bool similar = i >= g_nextQueued && !InList();
    if (i >= g_nextQueued && InList()) g_listAt = v.id;
    PlayListed(v, !similar);
    return true;
}

// Nothing that is being written may get lost.
static bool Writing() {
    return ((g_sideMode == SIDE_COMMENTS || g_writeOpen) && (g_writing || !WindowText(g_write).empty())) ||
           (g_sideMode == SIDE_CHAT && !WindowText(g_chatWrite).empty());
}

// For age-restricted videos the similar ones have to be asked for in another way.
static void AskEnd() {
    if (!g_watchHere || !g_similar.empty() || g_endAsked || !g_sideError.empty()) return;
    g_endAsked = g_similarAsked = true;
    QueueSide(NewSide(FETCH_SIMILAR, EndAsk(ToUtf8(g_sideVideo))));
}

// Whether what is up next is on its way.
static bool NextMayCome() {
    if (InList()) return g_moreAsked && !g_more.empty();
    return g_sideError.empty() && g_similar.empty() && (!g_watchHere || !g_endAsked || g_similarAsked);
}

// The video is over. Returns whether another one follows at once.
static bool GoOnByItself() {
    bool whole = g_live || g_length <= 0 || NearEnd(g_pos, g_length);
    g_misses = whole ? 0 : g_misses + 1;
    if (g_misses >= MOST_MISSES || !OptionOn(L"PlayOn")) return false;
    if (!HasNext()) {                  // a very short video can be over before the similar ones are here
        if (!InList()) AskWatch();
        g_nextAwaited = NextMayCome();
        return false;
    }
    if (Writing()) { Log(L"The next video waits, because something is being written"); return false; }
    PlayNext();
    return true;
}

// Whether a video that is over is left only when the user presses Back.
static bool StaysOpen() { return g_nextAwaited || !OptionOn(L"PlayOn"); }

// This video can't be played. One that was not picked by itself is passed over, as in a playlist with deleted videos.
static void GiveUp(const Str& why) {
    g_now.id.clear();                  // nothing to go back to
    if (g_skipBad) UseSpare();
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
    if (!g_playerView) return;
    if (g_nextAwaited && !(g_ended && OptionOn(L"PlayOn"))) g_nextAwaited = false;
    if (g_nextAwaited && HasNext() && !Writing()) { PlayNext(); return; }
    if (!InList()) {
        if (g_started || g_nextAwaited) AskEnd();
        return;
    }
    int next = NextInList();
    if (g_started && !g_more.empty() && !g_moreAsked && (int)g_videos.size() < MostVideos() &&
        (next < 0 || (int)g_videos.size() - next < LIST_AHEAD)) {
        g_moreAsked = true;
        AskMore();
    }
    if (g_videos.size() != shown) { shown = g_videos.size(); if (ShowsNext()) SideChanged(); }
}

// ---------------------------------------------------------------- the check box in the panel

// Also called when the option has changed.
static void ShowPlayOn() { SendMessageW(g_playOn, BM_SETCHECK, OptionOn(L"PlayOn") ? BST_CHECKED : BST_UNCHECKED, 0); }

// It is drawn in one way when it is dark and in another when it is not, so it is made anew when that changes.
static void MakePlayOn() {
    if (g_playOn) DestroyWindow(g_playOn);
    g_playOn = SideChild(L"BUTTON", L"Play the next video automatically", BS_AUTOCHECKBOX | WS_TABSTOP, IDC_PLAY_ON);
    DressButton(g_playOn, 0);
    ShowPlayOn();
}

static void PressPlayOn() {
    bool on = SendMessageW(g_playOn, BM_GETCHECK, 0, 0) == BST_CHECKED;
    if (!WritePrivateProfileStringW(L"Playback", L"PlayOn", on ? L"1" : L"0", g_ini.c_str())) {
        ShowPlayOn();
        Status(L"This could not be saved in " + g_ini);
        return;
    }
    Log(Str(L"Option PlayOn = ") + (on ? L"1" : L"0"));
    Status(on ? L"The next video starts by itself when this one is over." : L"When this video is over, it stays open until you press Back.");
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
