// The third kind of panel next to the video: what it is, whose it is, and its description.
// Part of the window, included once, by side.h.
// ---------------------------------------------------------------- about the video

static const Px INFO_LEFT = { 12 }, INFO_PHOTO = { 36 };

// The description is laid out line by line, as its author wrote it. A line without links is one
// piece, which Windows breaks. One with links consists of many, about one for each word.
enum PieceKind { PIECE_TEXT, PIECE_WEB, PIECE_VIDEO, PIECE_TIME };
struct InfoPiece {
    PieceKind kind;
    Str text, target;                  // target: the address, the video, or the second as a number
    RECT at;                           // counted from the top of the panel's contents
};

struct InfoOwner {
    Str name, subs;
    std::string id;
    Picture photo;
    RECT at;
};

static std::vector<InfoOwner> g_infoOwners;
static std::vector<InfoPiece> g_infoPieces;
static Str g_infoTitle, g_infoLine;
static bool g_infoBare;                 // without the title and the channel, which the page has above the video
static int g_infoTitleH, g_infoLineY, g_infoLineH, g_infoWidth;      // g_infoWidth: 0 if it must be laid out again

static void FreeOwnerPhotos() { for (size_t i = 0; i < g_infoOwners.size(); i++) FreePicture(&g_infoOwners[i].photo); }

static void ClearInfo() {
    FreeOwnerPhotos();
    g_infoOwners.clear();
    g_infoPieces.clear();
    g_infoTitle.clear();
    g_infoLine.clear();
    g_infoWidth = 0;
}

static void JoinInfo(Str* all, const std::string& s) {
    if (s.empty()) return;
    if (!all->empty()) *all += L"  \x2022  ";
    *all += Plain(FromUtf8(s));
}

// YouTube has answered.
static void FillInfo() {
    g_infoTitle = g_watch.title.empty() ? g_playTitle : Rich(FromUtf8(g_watch.title));
    g_infoLine.clear();
    JoinInfo(&g_infoLine, g_watch.views);
    JoinInfo(&g_infoLine, g_watch.date);
    JoinInfo(&g_infoLine, g_watch.likes);
    FreeOwnerPhotos();
    g_infoOwners.clear();
    for (size_t i = 0; i < g_watch.owners.size(); i++) {
        const Owner& from = g_watch.owners[i];
        InfoOwner o;
        o.name = Rich(FromUtf8(from.name));
        o.subs = Plain(FromUtf8(from.subscribers));
        o.id = from.id;
        o.photo = NewPicture(SizedUrl(from.photo, Larger(INFO_PHOTO.normal)));
        SetRectEmpty(&o.at);
        g_infoOwners.push_back(o);
    }
    g_infoWidth = 0;
}

// The photo of the channel is also above the video, which the zoom does not make larger.
static void FitUnpacked(Picture* p, int w) {
    BITMAP b;
    if (p->bitmap && GetObjectW(p->bitmap, sizeof b, &b) && b.bmWidth != w) FreePicture(p);
}

static int PieceWidth(HDC dc, const Str& s) {
    if (HasEmoji(s)) {
        RECT r = { 0, 0, 30000, 0 };
        DrawRich(dc, s, &r, DT_SINGLELINE | DT_CALCRECT, 1);
        return r.right;
    }
    SIZE size;
    GetTextExtentPoint32W(dc, s.c_str(), (int)s.size(), &size);
    return size.cx;
}

static bool Digit(const Str& s, size_t i) { return i < s.size() && s[i] >= L'0' && s[i] <= L'9'; }

// A time in the video, such as 1:02:03, that starts here. Returns where it ends, or 0.
static size_t TimeAt(const Str& s, size_t i, int* seconds) {
    if (!Digit(s, i) || (i && (Digit(s, i - 1) || s[i - 1] == L':' || s[i - 1] == L'.'))) return 0;
    int v = 0, parts = 0;
    size_t e = i;
    for (;; e++) {
        int n = 0, digits = 0;
        for (; Digit(s, e) && digits < 4; e++, digits++) n = n * 10 + (s[e] - L'0');
        if (digits > (parts ? 2 : 3) || (parts && (digits != 2 || n > 59))) return 0;
        v = v * 60 + n;
        parts++;
        if (e >= s.size() || s[e] != L':' || !Digit(s, e + 1)) break;
    }
    if (parts < 2 || parts > 3) return 0;
    *seconds = v;
    return e;
}

static size_t WebAt(const Str& s, size_t i) {
    if (s.compare(i, 7, L"http://") != 0 && s.compare(i, 8, L"https://") != 0) return 0;
    size_t e = i;
    while (e < s.size() && s[e] > 32 && s[e] < 127 && !wcschr(L"\"<>", s[e])) e++;
    while (e > i && wcschr(L".,;:!?'", s[e - 1])) e--;
    if (e > i && s[e - 1] == L')' && s.find(L'(', i) >= e) e--;
    return e - i > 10 ? e : 0;
}

// Puts one piece on the line, or on the next one if it has no room there. Cuts what is longer than a line.
static void PutPiece(HDC dc, InfoPiece p, int* x, int* y, int right, int lineH) {
    for (;;) {
        Str bare = p.text;
        while (!bare.empty() && bare[bare.size() - 1] == L' ') bare.erase(bare.size() - 1);
        if (*x + PieceWidth(dc, bare) <= right) {
            int w = PieceWidth(dc, p.text);
            SetRect(&p.at, *x, *y, *x + w, *y + lineH);
            g_infoPieces.push_back(p);
            *x += w;
            return;
        }
        if (*x > INFO_LEFT) { *x = INFO_LEFT; *y += lineH; continue; }
        size_t n = bare.size();
        while (n > 1 && PieceWidth(dc, bare.substr(0, n)) > right - INFO_LEFT) n -= n > 200 ? 100 : 1;
        if (n > 1 && bare[n - 1] >= 0xD800 && bare[n - 1] < 0xDC00) n--;
        InfoPiece part = p;
        part.text = bare.substr(0, n);
        SetRect(&part.at, *x, *y, right, *y + lineH);
        g_infoPieces.push_back(part);
        if (n >= p.text.size()) return;
        p.text = p.text.substr(n);
        *y += lineH;
    }
}

static int PutLine(HDC dc, const Str& s, int y, int right) {
    int lineH = g_textH < EMOJI_LINE && HasEmoji(s) ? (int)EMOJI_LINE : g_textH, seconds;
    std::vector<InfoPiece> links;      // and the text in front of each
    size_t from = 0;
    for (size_t i = 0; i < s.size(); ) {
        InfoPiece p;
        p.kind = PIECE_WEB;
        size_t e = WebAt(s, i);
        if (e) {
            p.target = VideoIdFromLink(s.substr(i, e - i));
            if (!p.target.empty()) p.kind = PIECE_VIDEO; else p.target = s.substr(i, e - i);
        } else if ((e = TimeAt(s, i, &seconds)) != 0 && (g_length <= 0 || seconds < g_length)) {
            p.kind = PIECE_TIME;
            p.target = Num(seconds);
        } else { i++; continue; }
        InfoPiece before;
        before.kind = PIECE_TEXT;
        before.text = s.substr(from, i - from);
        p.text = s.substr(i, e - i);
        links.push_back(before);
        links.push_back(p);
        from = i = e;
    }
    if (links.empty()) {
        InfoPiece p;
        p.kind = PIECE_TEXT;
        p.text = s;
        RECT r = { 0, 0, right - INFO_LEFT, 0 };
        if (s.empty()) r.bottom = lineH;
        else if (HasEmoji(s)) DrawRich(dc, s, &r, DT_WORDBREAK | DT_CALCRECT, lineH);
        else DrawTextW(dc, s.c_str(), -1, &r, DT_WORDBREAK | DT_NOPREFIX | DT_EDITCONTROL | DT_CALCRECT);
        SetRect(&p.at, INFO_LEFT, y, right, y + r.bottom);
        g_infoPieces.push_back(p);
        return p.at.bottom;
    }
    InfoPiece rest;
    rest.kind = PIECE_TEXT;
    rest.text = s.substr(from);
    links.push_back(rest);
    int x = INFO_LEFT;
    for (size_t i = 0; i < links.size(); i++) {
        if (links[i].kind != PIECE_TEXT) { PutPiece(dc, links[i], &x, &y, right, lineH); continue; }
        const Str& t = links[i].text;
        for (size_t a = 0; a < t.size(); ) {
            size_t b = a;
            while (b < t.size() && t[b] != L' ') b++;
            while (b < t.size() && t[b] == L' ') b++;
            InfoPiece word;
            word.kind = PIECE_TEXT;
            word.text = t.substr(a, b - a);
            PutPiece(dc, word, &x, &y, right, lineH);
            a = b;
        }
    }
    return y + lineH;
}

// Works out where everything is. Returns how high it all is.
static int MeasureInfo(int w) {
    if (!g_watchHere) return 0;
    static int height;
    if (g_infoWidth == w && g_infoBare == PageOn()) return height;
    HDC dc = GetDC(g_sideList);
    int state = SaveDC(dc), right = w - S(10), room = right - INFO_LEFT, y = S(6);
    SelectObject(dc, g_bold);
    g_infoBare = PageOn();
    g_infoTitleH = g_infoBare ? 0 : WrappedHeight(dc, g_infoTitle, room);
    if (!g_infoBare) y += g_infoTitleH + S(6);
    SelectObject(dc, g_font);
    g_textH = TextHeight(dc);
    g_infoLineY = y;
    g_infoLineH = g_infoLine.empty() ? 0 : WrappedHeight(dc, g_infoLine, room);
    y += g_infoLineH + S(10);
    if (g_infoBare) y -= S(4) + S(6);
    for (size_t i = 0; i < g_infoOwners.size(); i++) {
        SetRectEmpty(&g_infoOwners[i].at);
        if (g_infoBare) continue;
        SetRect(&g_infoOwners[i].at, INFO_LEFT, y, right, y + INFO_PHOTO);
        y += INFO_PHOTO + S(8);
    }
    y += S(6);
    g_infoPieces.clear();
    Str all = FromUtf8(g_watch.description);
    for (size_t a = 0; a < all.size(); ) {
        size_t b = all.find(L'\n', a);
        if (b == Str::npos) b = all.size();
        Str line = all.substr(a, b - a);
        if (!line.empty() && line[line.size() - 1] == L'\r') line.erase(line.size() - 1);
        y = PutLine(dc, Rich(line), y, right);
        a = b + 1;
    }
    RestoreDC(dc, state);
    ReleaseDC(g_sideList, dc);
    g_infoWidth = w;
    return height = y;
}

// up: where its top is in the window.
static void DrawInfo(HDC dc, HDC mem, int w, const RECT& clip, int up) {
    if (!g_watchHere) return;
    int room = w - S(10) - INFO_LEFT;
    COLORREF dark = ColorOf(SHADE_TEXT), grey = ColorOf(SHADE_GREY), link = ColorOf(SHADE_LINK);
    SelectObject(dc, g_bold);
    SetTextColor(dc, dark);
    if (!g_infoBare) Text(dc, g_infoTitle, INFO_LEFT, S(6) + up, room, g_infoTitleH, DT_WORDBREAK);
    SelectObject(dc, g_font);
    SetTextColor(dc, grey);
    Text(dc, g_infoLine, INFO_LEFT, g_infoLineY + up, room, g_infoLineH, DT_WORDBREAK);
    for (size_t i = 0; i < g_infoOwners.size() && !g_infoBare; i++) {
        InfoOwner& o = g_infoOwners[i];
        int x = INFO_LEFT + INFO_PHOTO + S(10), y = o.at.top + up;
        if (y + INFO_PHOTO <= clip.top || y >= clip.bottom) continue;
        FitUnpacked(&o.photo, INFO_PHOTO);
        DrawPicture(dc, mem, &o.photo, INFO_LEFT, y, INFO_PHOTO, INFO_PHOTO, INFO_PHOTO / 2);
        int top = y + (INFO_PHOTO - (o.subs.empty() ? 1 : 2) * g_lineH) / 2;
        SelectObject(dc, g_font);
        SetTextColor(dc, grey);
        Text(dc, o.subs, x, top + g_lineH, w - S(10) - x, g_lineH, DT_SINGLELINE);
        SelectObject(dc, g_bold);
        SetTextColor(dc, o.id.empty() ? dark : link);
        Text(dc, o.name, x, top, w - S(10) - x, g_lineH, DT_SINGLELINE);
    }
    SelectObject(dc, g_font);
    for (size_t i = 0; i < g_infoPieces.size(); i++) {
        const InfoPiece& p = g_infoPieces[i];
        RECT r = p.at;
        OffsetRect(&r, 0, up);
        if (r.bottom <= clip.top || r.top >= clip.bottom || p.text.empty()) continue;
        SetTextColor(dc, p.kind == PIECE_TEXT ? dark : link);
        int lineH = g_textH < EMOJI_LINE && HasEmoji(p.text) ? (int)EMOJI_LINE : g_textH;
        if (HasEmoji(p.text)) DrawRich(dc, p.text, &r, DT_WORDBREAK, lineH);
        else DrawTextW(dc, p.text.c_str(), -1, &r, DT_WORDBREAK | DT_NOPREFIX | DT_EDITCONTROL | DT_NOCLIP);
    }
}

// y is counted from the top of the contents. See SideAt.
static bool InfoAt(int x, int y, bool press) {
    if (!g_watchHere) return false;
    POINT at = { x, y };
    for (size_t i = 0; i < g_infoOwners.size(); i++) {
        if (!PtInRect(&g_infoOwners[i].at, at) || g_infoOwners[i].id.empty()) continue;
        if (!press) return true;
        InfoOwner o = g_infoOwners[i];         // the list is emptied by leaving the video
        OpenChannelById(FromUtf8(o.id), o.name);
        return true;
    }
    for (size_t i = 0; i < g_infoPieces.size(); i++) {
        if (g_infoPieces[i].kind == PIECE_TEXT || !PtInRect(&g_infoPieces[i].at, at)) continue;
        if (!press) return true;
        InfoPiece p = g_infoPieces[i];         // the list is emptied by playing
        if (p.kind == PIECE_TIME) SeekTo(_wtoi(p.target.c_str()));
        else if (p.kind == PIECE_VIDEO) Play(p.target, L"YouTube video");
        else if ((INT_PTR)ShellExecuteW(g_main, L"open", p.target.c_str(), NULL, NULL, SW_SHOWNORMAL) <= 32)
            Status(L"Windows has no browser for this link.");
        return true;
    }
    return false;
}

// ---------------------------------------------------------------- the buttons above it

// These are further down in the program.
static void CopyText(const Str& s);
static Str VideoLink(const Str& id);
static void ChoosePlaylists(const Video& v);
static bool SubscribeBusy();
static void ChangeSubscription(const Str& id, const Str& name, const SubscribeState& state);

enum { INFO_BUTTONS = 3 };
static HWND g_infoTools[INFO_BUTTONS];     // Subscribe, Copy link, Add to playlist

// The channels of this video that can be subscribed to. Usually one, but several can make a video together.
static std::vector<size_t> InfoChannels() {
    std::vector<size_t> all;
    for (size_t i = 0; g_watchHere && i < g_watch.owners.size(); i++) if (!g_watch.owners[i].id.empty()) all.push_back(i);
    return all;
}

static void ShowInfoButtons() {
    std::vector<size_t> all = InfoChannels();
    bool on = all.size() == 1 && AccountSignedIn() && g_watch.owners[all[0]].sub.subscribed;
    HWND both[] = { g_infoTools[0], g_headSubscribe };
    for (int i = 0; i < 2; i++) {
        SetWindowTextW(both[i], SubscribeBusy() ? L"Wait..." : all.size() > 1 ? L"Subscribe..." : on ? L"Unsubscribe" : L"Subscribe");
        EnableWindow(both[i], !all.empty() && !SubscribeBusy());
    }
}

static void PressInfoSubscribe() {
    std::vector<size_t> all = InfoChannels();
    if (all.empty()) return;
    size_t pick = 0;
    if (all.size() > 1) {
        // A menu of the channels, in which those that the user is subscribed to have a check mark.
        HMENU menu = CreatePopupMenu();
        for (size_t i = 0; i < all.size(); i++) {
            const Owner& o = g_watch.owners[all[i]];
            Str name = NoEmoji(Rich(FromUtf8(o.name))), shown;
            for (size_t k = 0; k < name.size(); k++) shown += name[k] == L'&' ? Str(L"&&") : Str(1, name[k]);
            AppendMenuW(menu, MF_STRING | (AccountSignedIn() && o.sub.subscribed ? MF_CHECKED : 0), i + 1, shown.c_str());
        }
        RECT r;
        GetWindowRect(PageOn() ? g_headSubscribe : g_infoTools[0], &r);
        int serial = g_sideSerial;
        pick = TrackPopupMenu(menu, TPM_RETURNCMD | TPM_NONOTIFY, r.left, r.bottom, 0, g_main, NULL);
        DestroyMenu(menu);
        if (!pick || serial != g_sideSerial) return;   // or another video has started meanwhile
        pick--;
    }
    if (all[pick] >= g_watch.owners.size()) return;
    Owner o = g_watch.owners[all[pick]];
    ChangeSubscription(FromUtf8(o.id), NoEmoji(Rich(FromUtf8(o.name))), o.sub);
}

static void CopyInfoLink() {
    CopyText(VideoLink(g_sideVideo));
    SetWindowTextW(g_infoTools[1], L"Copied");         // the status bar is not there in full screen
    SetTimer(g_side, TIMER_COPIED, 1500, NULL);
}

static void SaveInfoVideo() {
    Video v = NewVideo(g_sideVideo);
    v.title = g_infoTitle.empty() ? g_playTitle : g_infoTitle;
    ChoosePlaylists(v);
}

// Puts them in a row at the top. Returns how much room they take.
static int LayoutInfoButtons(int y, int w) {
    const int wide[] = { 104, 90, 128 };
    int all = T(wide[0] + wide[1] + wide[2]) + S(12), room = w - S(16), x = S(8);
    for (int i = 0; i < INFO_BUTTONS; i++) {
        int b = T(wide[i]);
        if (all > room) b = MulDiv(b, room - S(12), all - S(12));
        MoveWindow(g_infoTools[i], x, y, b, S(23), TRUE);
        x += b + S(6);
    }
    return S(30);
}
