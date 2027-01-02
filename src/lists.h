// The user's own playlists: looking into one, adding a video to them and taking it out again.
// Part of the window, included once, by main.cpp, after find.h.
//
// Watch later and the list of playlists are pages, see pages.h. A playlist that is opened from there
// takes the place of a channel, but without one: g_ch.own. That gives it the bar with its name and the
// Back button. Its videos are read like those of a page.

static std::string g_ownBrowse;
static const Page* OwnPage() {
    static Page p = { L"", "", PLAYLIST_MASK, LIST_MORE_MASK, L"Opening the playlist", L"", L"There are no videos in this playlist.", ReadPlaylistVideos };
    if (!g_channelOpen || !g_ch.own) return NULL;
    g_ownBrowse = "VL" + ToUtf8(g_ch.playlistId);
    p.browse = g_ownBrowse.c_str();
    return &p;
}

// The playlist whose videos are in the grid, if the user may change it.
static Str ShownList() {
    if (g_searched || g_playerView) return Str();
    if (g_channelOpen) return g_ch.own && g_ch.editable ? g_ch.playlistId : Str();
    return g_page == PAGE_LATER ? Str(L"" WATCH_LATER) : Str();
}

// The name of the playlist in the grid, whoever it belongs to. Its videos play one after the other.
static Str ShownPlaylist() {
    if (g_channelOpen) return g_ch.playlistId.empty() ? Str() : g_ch.playlist.empty() ? Str(L"Playlist") : g_ch.playlist;
    return !g_searched && g_page == PAGE_LATER ? L"Watch later" : Str();
}

// Lists that YouTube makes up go on without end. A playlist and the history are shown to the last video.
static int MostVideos() { return OwnPage() || (!g_channelOpen && (g_page == PAGE_LATER || g_page == PAGE_HISTORY)) ? MOST_IN_LIST : MOST_VIDEOS; }

// ---------------------------------------------------------------- reading them

static void ReadPlaylistVideos(const std::string& json, bool start) {
    OwnPlaylist l;
    if (start && ReadOwnPlaylist(json, &l)) {
        if (g_channelOpen) {
            if (!l.title.empty()) { g_ch.playlist = Rich(FromUtf8(l.title)); g_ch.name = g_ch.playlist; }
            g_ch.page.info = l.info;
            g_ch.editable = l.editable && g_ch.playlistId != L"LL";    // a like is not taken back this way
            InvalidateRect(g_head, NULL, FALSE);
        }
        g_listTotal = Plain(FromUtf8(l.count));
    }
    ReadTiles(json, true);
    std::string mark = ReadListMore(json);
    if (!mark.empty()) g_more.push_back(mark);
}

static void ReadPlaylistTiles(const std::string& json, bool) {
    std::vector<FoundPlaylist> all = ReadPlaylists(json);
    for (size_t i = 0; i < all.size(); i++) {
        Str id = FromUtf8(all[i].id);
        if (HaveVideo(id)) continue;
        Video v = NewVideo(id);
        v.isPlaylist = true;
        v.thumb = NewPicture(all[i].photo);
        v.avatar = NewPicture("");
        v.title = Rich(FromUtf8(all[i].title));
        v.channel = Rich(FromUtf8(all[i].owner));
        v.channelId = all[i].ownerId;
        v.duration = FromUtf8(all[i].count);
        g_videos.push_back(v);
    }
    std::string mark = ReadListMore(json);
    if (!mark.empty()) g_more.push_back(mark);
}

// ---------------------------------------------------------------- opening one

static void AskOwnPlaylist() {
    BeginPart(FETCH_TV_HOME, L"Opening the playlist");
    g_homeTries = 0;
    WhenTokenReady(WAIT_HOME);
}

static void OpenOwnPlaylist(const Video& from) {
    Str id = from.id, title = from.title;  // the list that it is in goes away
    NavSound();
    CancelSignIn();
    LeavePlace();
    Log(L"Opening a playlist of the account");
    g_notice.clear();
    g_channelOpen = true;
    g_channelSerial++;
    g_ch = OpenedChannel();
    g_ch.own = true;
    g_ch.name = g_ch.playlist = title;
    g_ch.playlistId = id;
    Layout();
    InvalidateRect(g_head, NULL, FALSE);
    AskOwnPlaylist();
}

// ---------------------------------------------------------------- changing them

// The changes go out one after the other, also if the user goes on to something else.
struct ListEdit { Str list, name, video; bool add; int tries; };
static std::vector<ListEdit> g_edits;      // the first one is on its way
static int g_editSerial;
static Str g_editNews;                     // what came of those that were asked for together

static void SendEdit() {
    if (g_edits.empty()) return;
    const ListEdit& e = g_edits[0];
    // Without an answer it is not known if it was added, and sending it again could add it twice.
    AskAs(FETCH_EDIT_LIST, g_editSerial, EditListAsk(ToUtf8(e.list), ToUtf8(e.video), e.add), e.tries > 0, true, e.add);
}

static void QueueEdit(const Str& list, const Str& name, const Str& video, bool add) {
    ListEdit e = { list, name, video, add, 0 };
    g_edits.push_back(e);
    Log(add ? L"Adding a video to a playlist" : L"Taking a video out of a playlist");
    Status(add ? L"Adding to " + name + L"..." : L"Removing from " + name + L"...");
    if (g_edits.size() == 1) { g_editSerial++; WhenTokenReady(WAIT_EDIT); }
}

// Takes a video out of the grid. Answers that are on their way count in the old order, so they are dropped.
static void RemoveFromGrid(const Str& id) {
    size_t at = 0;
    while (at < g_videos.size() && g_videos[at].id != id) at++;
    if (at == g_videos.size()) return;
    g_listSerial++;
    g_moreAsked = false;
    FreePicture(&g_videos[at].thumb);
    FreePicture(&g_videos[at].avatar);
    g_videos.erase(g_videos.begin() + at);
    for (size_t i = 0; i < g_videos.size(); i++) {
        if (g_videos[i].thumb.state == PIC_ASKED) g_videos[i].thumb.state = PIC_NONE;
        if (g_videos[i].avatar.state == PIC_ASKED) g_videos[i].avatar.state = PIC_NONE;
    }
    g_listTotal.clear();                   // it counted this one
    if (g_selected >= (int)g_videos.size()) g_selected = g_videos.empty() ? 0 : (int)g_videos.size() - 1;
    LayoutGrid();
    if (g_videos.empty() && !g_more.empty()) { g_moreAsked = true; AskMore(); }
}

// unsure: it may have been done all the same.
static void EndEdit(bool ok, const Str& why, bool unsure = false) {
    ListEdit e = g_edits[0];
    g_edits.erase(g_edits.begin());
    Log(L"Playlist: " + (ok ? Str(L"changed") : L"not changed, " + why));
    if (!g_editNews.empty()) g_editNews += L" ";
    if (ok) g_editNews += (e.add ? L"Added to " : L"Removed from ") + e.name + L".";
    else if (unsure) g_editNews += L"It is not certain that the video was added to " + e.name + L": " + why + L".";
    else g_editNews += (e.add ? L"Not added to " : L"Not removed from ") + e.name + L": " + why + L".";
    if (ok && !e.add && ShownList() == e.list && g_feed == FETCH_NONE) RemoveFromGrid(e.video);
    Status(g_editNews);
    if (g_edits.empty()) g_editNews.clear();
}

static void OnEdited(Fetch* f) {
    if (f->list != g_editSerial || g_edits.empty()) return;
    // A refusal changed nothing, so it is safe to ask again. Removing twice does no harm either.
    bool refused = f->status >= 400 && f->status < 500;
    if (!f->ok && (refused || !g_edits[0].add) && g_edits[0].tries++ == 0) {
        Log(L"The first server did not change the playlist: " + FromUtf8(f->error));
        if (f->status == 401) TokenDrop();
        WhenTokenReady(WAIT_EDIT);
        return;
    }
    bool ok = f->ok && ReadEdited(f->body);
    if (f->ok) Log(L"Answer: " + FromUtf8(AnswerParts(f->body)));
    std::string why = JsonString(JsonGet(JsonGet(f->body.c_str(), "error"), "message"));
    if (!why.empty() && why[why.size() - 1] == '.') why.erase(why.size() - 1);
    EndEdit(ok, ok ? Str() : f->ok ? Str(L"YouTube refused it") : FromUtf8(why.empty() ? f->error : why), !f->status && g_edits[0].add);
    if (!g_edits.empty()) { g_editSerial++; WhenTokenReady(WAIT_EDIT); }
}

// ---------------------------------------------------------------- choosing playlists for a video

enum { IDC_SAVE_LIST = 2000, IDC_SAVE_TEXT };
static HWND g_saveBox;                     // the window, while it is open
static Str g_saveVideo, g_saveTitle;
static std::vector<SaveTo> g_saveTo;
static int g_saveTries, g_saveSerial;

static void AskSaveTo() {
    if (g_saveBox) AskAs(FETCH_SAVE_TO, g_saveSerial, SaveToAsk(ToUtf8(g_saveVideo)), g_saveTries > 0, true);
}

static void SaveBoxText(const Str& s) {
    SetDlgItemTextW(g_saveBox, IDC_SAVE_TEXT, s.c_str());
    ShowWindow(GetDlgItem(g_saveBox, IDC_SAVE_LIST), s.empty() ? SW_SHOW : SW_HIDE);
    ShowWindow(GetDlgItem(g_saveBox, IDC_SAVE_TEXT), s.empty() ? SW_HIDE : SW_SHOW);
    EnableWindow(GetDlgItem(g_saveBox, IDOK), s.empty());
}

static void OnSaveTo(Fetch* f) {
    if (!g_saveBox || f->list != g_saveSerial) return;
    std::vector<SaveTo> all;
    if (!f->ok || !ReadSaveTo(f->body, &all)) {
        Str why = FromUtf8(f->ok ? JsonShape(f->body) : f->error);
        Log(L"No playlists to choose from: " + why);
        if (g_saveTries++ == 0) {
            if (f->status == 401) TokenDrop();
            WhenTokenReady(WAIT_SAVE);
            return;
        }
        SaveBoxText(L"Your playlists could not be read" + (f->ok ? Str(L".") : L": " + why));
        return;
    }
    Log(Num((int)all.size()) + L" playlists to choose from");
    g_saveTo = all;
    if (all.empty()) { SaveBoxText(L"You have no playlists yet."); return; }
    HWND list = GetDlgItem(g_saveBox, IDC_SAVE_LIST);
    for (size_t i = 0; i < all.size(); i++) {
        Str name = Plain(FromUtf8(all[i].title));
        LVITEMW item;
        ZeroMemory(&item, sizeof item);
        item.mask = LVIF_TEXT;
        item.iItem = (int)i;
        item.pszText = &name[0];
        SendMessageW(list, LVM_INSERTITEMW, 0, (LPARAM)&item);
        ListView_SetCheckState(list, i, all[i].has);
    }
    RECT rc;                               // only now is it known if there is a scroll bar
    GetClientRect(list, &rc);
    ListView_SetColumnWidth(list, 0, rc.right);
    SaveBoxText(L"");
    SetFocus(list);
    ListView_SetItemState(list, 0, LVIS_FOCUSED | LVIS_SELECTED, LVIS_FOCUSED | LVIS_SELECTED);
}

static void CreateSaveBox(HWND d) {
    const int left = S(10), w = S(300), h = S(210);
    HDC dc = GetDC(d);
    HGDIOBJ old = SelectObject(dc, g_font);
    int line = TextHeight(dc), y = S(10);
    SelectObject(dc, old);
    ReleaseDC(d, dc);
    OptionControl(d, L"STATIC", g_saveTitle.c_str(), SS_NOPREFIX | SS_ENDELLIPSIS, left, y, w, line + 2, -1);
    y += line + S(8);
    HWND list = OptionControl(d, WC_LISTVIEWW, L"", LVS_REPORT | LVS_NOCOLUMNHEADER | LVS_SINGLESEL | LVS_SHOWSELALWAYS | WS_BORDER | WS_TABSTOP,
                              left, y, w, h, IDC_SAVE_LIST);
    ListView_SetExtendedListViewStyle(list, LVS_EX_CHECKBOXES | LVS_EX_FULLROWSELECT);
    LVCOLUMNW c;
    ZeroMemory(&c, sizeof c);
    c.mask = LVCF_WIDTH;
    c.cx = w - S(4);
    SendMessageW(list, LVM_INSERTCOLUMNW, 0, (LPARAM)&c);
    OptionControl(d, L"STATIC", L"", SS_NOPREFIX, left, y, w, h, IDC_SAVE_TEXT);
    y += h + S(10);
    OptionControl(d, L"BUTTON", L"OK", BS_DEFPUSHBUTTON | WS_TABSTOP, left + w - T(176), y, T(84), S(25), IDOK);
    OptionControl(d, L"BUTTON", L"Cancel", BS_PUSHBUTTON | WS_TABSTOP, left + w - T(84), y, T(84), S(25), IDCANCEL);
    DressButtons(d);
    PlaceDialog(d, w + 2 * left, y + S(25) + S(10));
}

static void SaveChoices(HWND d) {
    HWND list = GetDlgItem(d, IDC_SAVE_LIST);
    for (size_t i = 0; i < g_saveTo.size(); i++) {
        bool on = ListView_GetCheckState(list, i) != 0;
        if (on != g_saveTo[i].has) QueueEdit(FromUtf8(g_saveTo[i].id), Plain(FromUtf8(g_saveTo[i].title)), g_saveVideo, on);
    }
}

static INT_PTR CALLBACK SaveBoxProc(HWND d, UINT m, WPARAM wp, LPARAM lp) {
    Sized as(WINDOW);
    if (LRESULT brush = ControlColor(m, wp, SHADE_FACE)) return brush;
    switch (m) {
    case WM_INITDIALOG:
        SetWindowTextW(d, L"Add to playlist");
        CreateSaveBox(d);
        SendMessageW(d, DM_SETDEFID, IDOK, 0);
        g_saveBox = d;
        g_saveTo.clear();
        g_saveTries = 0;
        g_saveSerial++;
        SaveBoxText(L"Getting your playlists...");
        SetFocus(GetDlgItem(d, IDCANCEL));
        WhenTokenReady(WAIT_SAVE);
        return FALSE;
    case WM_DRAWITEM: return DrawButton((const DRAWITEMSTRUCT*)lp);
    case WM_NOTIFY: {
        // A click on a name does the same as one on the box in front of it.
        const NMHDR* n = (const NMHDR*)lp;
        if (n->idFrom != IDC_SAVE_LIST || (n->code != NM_CLICK && n->code != NM_DBLCLK)) break;
        LVHITTESTINFO hit;
        ZeroMemory(&hit, sizeof hit);
        GetCursorPos(&hit.pt);
        ScreenToClient(n->hwndFrom, &hit.pt);
        int i = ListView_HitTest(n->hwndFrom, &hit);
        if (i >= 0 && !(hit.flags & LVHT_ONITEMSTATEICON)) ListView_SetCheckState(n->hwndFrom, i, !ListView_GetCheckState(n->hwndFrom, i));
        break; }
    case WM_COMMAND:
        if (LOWORD(wp) != IDOK && LOWORD(wp) != IDCANCEL) break;
        if (LOWORD(wp) == IDOK) {
            if (!IsWindowEnabled(GetDlgItem(d, IDOK))) return TRUE;
            SaveChoices(d);
        }
        g_saveBox = NULL;
        g_waiting &= ~WAIT_SAVE;
        EndDialog(d, 0);
        return TRUE;
    }
    return FALSE;
}

static bool SignedInForLists() {
    if (AccountSignedIn()) return true;
    MessageBoxW(g_main, L"You need to be signed in to use playlists.\n\nPress Sign in at the top right.",
                L"TubeXPerience", MB_OK | MB_ICONINFORMATION);
    return false;
}

static void ChoosePlaylists(const Video& v) {
    if (!SignedInForLists()) return;
    g_saveVideo = v.id;
    g_saveTitle = NoEmoji(v.title);
    struct { DLGTEMPLATE t; WORD menu, cls, title; } empty;
    ZeroMemory(&empty, sizeof empty);
    empty.t.style = WS_POPUP | WS_CAPTION | WS_SYSMENU | DS_MODALFRAME;
    DialogBoxIndirectParamW(g_inst, &empty.t, g_main, SaveBoxProc, 0);
}

// There is no key for the account, or it is another account now. Nothing may go out under that one.
static void DropEdits(const Str& why) {
    g_waiting &= ~(WAIT_EDIT | WAIT_SAVE);
    g_editSerial++;
    while (!g_edits.empty()) EndEdit(false, why);
    if (g_saveBox) { g_saveSerial++; SaveBoxText(L"Your playlists could not be read: " + why + L"."); }
}

// ---------------------------------------------------------------- in the right-click menu

enum { MENU_LATER = 20, MENU_REMOVE, MENU_CHOOSE };

static void AddListMenu(HMENU menu) {
    Str shown = ShownList();
    AppendMenuW(menu, MF_SEPARATOR, 0, NULL);
    if (shown == L"" WATCH_LATER) AppendMenuW(menu, MF_STRING, MENU_REMOVE, L"&Remove from Watch later");
    else AppendMenuW(menu, MF_STRING, MENU_LATER, L"Add to &Watch later");
    if (!shown.empty() && shown != L"" WATCH_LATER) AppendMenuW(menu, MF_STRING, MENU_REMOVE, L"&Remove from this playlist");
    AppendMenuW(menu, MF_STRING, MENU_CHOOSE, L"&Add to playlist...");
}

// shown: what ShownList said when the menu was opened.
static void ListMenuPick(int pick, const Video& v, const Str& shown) {
    if (pick == MENU_CHOOSE) ChoosePlaylists(v);
    if (pick == MENU_LATER && SignedInForLists()) QueueEdit(L"" WATCH_LATER, L"Watch later", v.id, true);
    if (pick == MENU_REMOVE && !shown.empty())
        QueueEdit(shown, shown == L"" WATCH_LATER ? Str(L"Watch later") : NoEmoji(g_ch.playlist), v.id, false);
}
