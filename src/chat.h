// The live chat, which takes the place of the comments while a video is live. Part of side.h.
//
// YouTube is asked every few seconds what is new. The messages are then shown one after the other until
// the next answer is due, so that they come steadily and an old PC never has to draw many at once.
// It only runs while the panel is open.

enum { TIMER_CHAT = 60, CHAT_STEP = 250, CHAT_PAUSE = 3000, MOST_CHAT = 200, MOST_CHAT_READING = 600, CHAT_TRIES = 6 };

struct ChatLine {
    std::string id, author;
    Str name, text, note, shown;       // shown: the text after some spaces, which leave room for the name
    ChatWho who;
    bool paid, gone;
    COLORREF back, ink;
    Picture photo;
    int y, h, nameWidth;               // h is 0 until it was measured
};

static bool g_chatAsked;               // whether this video has a chat
static std::string g_chatMark;         // YouTube's mark for it, empty if it has none
static Str g_chatWhy;                  // YouTube's words for why not
static std::vector<ChatLine> g_chat;
static std::vector<ChatEvent> g_chatWaiting;   // have come, but are not shown yet
static std::string g_chatNext;         // the mark to go on with
static int g_chatRun;                  // grows with every start, so late answers are ignored
static bool g_chatOn, g_chatBusy, g_chatHere, g_chatOver, g_chatAll;
static int g_chatFails;
static DWORD g_chatDue;                // when to ask again
static bool g_chatFollow = true;       // the newest message is in view, and stays so
static bool g_chatSending;
static bool g_chatWeb;                 // YouTube wants its website's sign-in, and there is none that works
static std::string g_chatPass;         // for writing with that sign-in
static Str g_chatNote;                 // about what the user wrote

static int SideWidth();
static void DropSidePictures();
static void SideBy(int d);
static void WantSide();
static Str CommentRich(const Str& s);
static void SetSideMode(int mode);
static void CopyText(const Str& s);
static void OpenWeb(const Str& address);

// ---------------------------------------------------------------- the messages

static void ClearChat() {
    DropSidePictures();
    for (size_t i = 0; i < g_chat.size(); i++) FreePicture(&g_chat[i].photo);
    g_chat.clear();
    g_chatWaiting.clear();
}

static COLORREF FromHex(unsigned c) { return RGB(c >> 16 & 255, c >> 8 & 255, c & 255); }

static ChatLine MakeChatLine(const ChatText& t) {
    Sized as(CONTENT);
    ChatLine l;
    l.id = t.id;
    l.author = t.author;
    l.name = t.name.empty() ? Str() : Plain(FromUtf8(t.name));
    while (!l.name.empty() && l.name[l.name.size() - 1] == L' ') l.name.erase(l.name.size() - 1);
    l.text = CommentRich(FromUtf8(t.text));
    l.note = Rich(FromUtf8(t.note));
    l.who = t.who;
    l.paid = t.paid;
    l.back = FromHex(t.back);
    l.ink = FromHex(t.ink);
    l.gone = false;
    l.photo = NewPicture(SizedUrl(t.photo, SMALL_AVATAR));
    l.y = l.h = l.nameWidth = 0;
    return l;
}

static size_t FindChat(const std::string& id) {
    size_t i = 0;
    while (i < g_chat.size() && g_chat[i].id != id) i++;
    return i;
}

static void RemoveChat(ChatLine* l) {
    l->gone = true;
    l->paid = false;
    l->note.clear();
    l->text = L"Message removed";
    l->h = 0;
}

static int ChatLineHeight(HDC dc, const Str& s) {
    int h = TextHeight(dc);
    return h < EMOJI_LINE && HasEmoji(s) ? (int)EMOJI_LINE : h;
}

// Where the text of a message begins and ends.
static int ChatLeft(const ChatLine& l) { return l.name.empty() ? S(10) : S(10) + SMALL_AVATAR + S(8); }
static int ChatRoom(const ChatLine& l, int w) { return w - S(10) - ChatLeft(l); }

static void MeasureChatLine(HDC dc, ChatLine* l, int w) {
    int room = ChatRoom(*l, w);
    SIZE name = { 0, 0 }, spaces;
    SelectObject(dc, g_bold);
    if (!l->name.empty()) GetTextExtentPoint32W(dc, l->name.c_str(), (int)l->name.size(), &name);
    l->nameWidth = name.cx < room ? name.cx : room;
    SelectObject(dc, g_font);
    GetTextExtentPoint32W(dc, Str(100, L' ').c_str(), 100, &spaces);       // one alone can be measured as too narrow
    l->shown = Str(l->name.empty() ? 0 : (l->nameWidth + S(6)) * 100 / spaces.cx + 1, L' ') + l->text;
    RECT r = { 0, 0, room, 0 };
    DrawRich(dc, l->shown, &r, DT_WORDBREAK | DT_CALCRECT, ChatLineHeight(dc, l->shown));
    int text = r.bottom + (l->note.empty() ? 0 : g_lineH) + S(3);
    l->h = (l->name.empty() || text > SMALL_AVATAR ? text : (int)SMALL_AVATAR) + S(8);
}

static int MeasureChat(int w) {
    Sized as(CONTENT);
    static int measuredWidth;
    HDC dc = GetDC(g_sideList);
    int state = SaveDC(dc), y = S(4);
    for (size_t i = 0; i < g_chat.size(); i++) {
        ChatLine& l = g_chat[i];
        if (!l.h || !g_sideMeasured || measuredWidth != w) MeasureChatLine(dc, &l, w);
        l.y = y;
        y += l.h;
    }
    RestoreDC(dc, state);
    ReleaseDC(g_sideList, dc);
    measuredWidth = w;
    g_sideMeasured = 1;
    return y;
}

static void DrawChatLine(HDC dc, HDC mem, ChatLine& l, int y, int w) {
    int x = ChatLeft(l), room = ChatRoom(l, w), a = SMALL_AVATAR;
    COLORREF dark = ColorOf(SHADE_TEXT), grey = ColorOf(SHADE_GREY), back = ColorOf(SHADE_PAGE);
    COLORREF name = l.who == CHAT_MODERATOR ? ColorOf(SHADE_LINK) : l.who == CHAT_MEMBER ? ColorOf(SHADE_SIGNED) : grey;
    if (l.paid) {
        RECT r = { S(4), y + S(1), w - S(4), y + l.h - S(1) };
        SetDCBrushColor(dc, l.back);
        FillRect(dc, &r, (HBRUSH)GetStockObject(DC_BRUSH));
        back = l.back;
        dark = name = grey = l.ink;
    }
    if (!l.name.empty()) DrawPicture(dc, mem, &l.photo, S(10), y + S(4), a, a, a / 2, back);
    y += S(7);
    SelectObject(dc, g_bold);
    if (!l.note.empty()) {
        SetTextColor(dc, l.paid ? l.ink : name);
        Text(dc, l.note, x, y, room, g_lineH, DT_SINGLELINE);
        y += g_lineH;
    }
    SelectObject(dc, g_font);
    int line = ChatLineHeight(dc, l.shown);
    RECT t = { x, y, x + room, y + l.h };
    SetTextColor(dc, l.gone || l.name.empty() ? grey : dark);
    DrawRich(dc, l.shown, &t, DT_WORDBREAK, line);
    if (l.name.empty()) return;
    SelectObject(dc, g_bold);
    int high = TextHeight(dc);
    y += (line - high) / 2;
    if (l.who == CHAT_OWNER && !l.paid) {          // in yellow, as YouTube does
        RECT r = { x - S(2), y, x + l.nameWidth + S(2), y + high };
        SetDCBrushColor(dc, RGB(255, 214, 0));
        FillRect(dc, &r, (HBRUSH)GetStockObject(DC_BRUSH));
        name = RGB(15, 15, 15);
    }
    SetTextColor(dc, name);
    // A little wider than measured, or a name that just fits could get dots at its end.
    Text(dc, l.name, x, y, l.nameWidth < room ? l.nameWidth + S(2) : room, high, DT_SINGLELINE);
}

static void InvalidateChat(int top, int bottom) {
    Sized as(CONTENT);
    RECT r = { 0, top - g_sideScroll, SideWidth(), bottom - g_sideScroll };
    DrawAgain(&g_sideGlide, g_sideList, &r);
}

// Takes the first messages off the list. What is in view stays where it is.
static void TrimChat() {
    Sized as(CONTENT);
    size_t n = g_chat.size(), most = g_chatFollow ? MOST_CHAT : MOST_CHAT_READING;
    if (n < most + 20) return;
    n -= most;
    int off = g_chat[n].y - g_chat[0].y;
    for (size_t i = 0; i < n; i++) FreePicture(&g_chat[i].photo);
    g_chat.erase(g_chat.begin(), g_chat.begin() + n);
    bool gliding = g_sideGlide.on && g_sideGlide.at == g_sideScroll;
    g_sideScroll -= off;
    if (gliding) { g_sideGlide.at -= off; g_sideGlide.to -= off; g_sideGlide.x -= off; }
    if (g_sideScroll < 0) { g_sideScroll = 0; g_sideGlide.on = false; DrawAgain(&g_sideGlide, g_sideList, NULL); }
    g_sideAll = MeasureChat(SideWidth());
}

static void ToNewestChat() { SideBy(g_sideAll); }

// Shows the first so many of those that are waiting.
static void ShowChat(size_t n) {
    Sized as(CONTENT);
    if (!n) return;
    int was = g_sideAll;
    bool old = false, follow = g_chatFollow;       // old: something that is already there has changed
    for (size_t k = 0; k < n; k++) {
        const ChatEvent& e = g_chatWaiting[k];
        size_t at = FindChat(e.kind == CHAT_ADD ? e.text.id : e.id);
        if (e.kind == CHAT_ADD) {
            if (at == g_chat.size()) g_chat.push_back(MakeChatLine(e.text));
        } else if (e.kind == CHAT_REMOVE_AUTHOR) {
            for (size_t i = 0; i < g_chat.size(); i++)
                if (g_chat[i].author == e.id && !g_chat[i].gone) { RemoveChat(&g_chat[i]); old = true; }
        } else if (at < g_chat.size()) {
            if (e.kind == CHAT_REMOVE) RemoveChat(&g_chat[at]);
            else { FreePicture(&g_chat[at].photo); g_chat[at] = MakeChatLine(e.text); }
            old = true;
        }
    }
    g_chatWaiting.erase(g_chatWaiting.begin(), g_chatWaiting.begin() + n);
    g_sideAll = MeasureChat(SideWidth());
    if (old) DrawAgain(&g_sideGlide, g_sideList, NULL); else InvalidateChat(was, g_sideAll + S(100));
    TrimChat();
    if (follow) ToNewestChat(); else ScrollSide(g_sideScroll);
    WantSide();
}

// ---------------------------------------------------------------- asking

static void StopChat() {
    if (!g_chatOn) return;
    KillTimer(g_sideList, TIMER_CHAT);
    g_chatOn = false;
    g_chatRun++;
    ClearChat();
}

static void StartChat() {
    StopChat();
    if (g_chatMark.empty()) return;
    g_chatOn = true;
    g_chatBusy = g_chatHere = g_chatOver = false;
    g_chatFollow = true;
    g_chatFails = 0;
    g_chatRun++;
    g_chatNext.clear();
    g_chatDue = GetTickCount();
    g_sideScroll = 0;
    SetTimer(g_sideList, TIMER_CHAT, CHAT_STEP, NULL);
}

static void AskChat() {
    std::string mark = !g_chatNext.empty() ? g_chatNext : g_chatAll ? AllChatMark(g_chatMark) : g_chatMark;
    SideAsk* a = NewSide(FETCH_CHAT, ChatAsk(mark));
    a->run = g_chatRun;
    a->second = g_chatFails % 2 != 0;
    g_chatBusy = true;
    QueueSide(a);
}

static void ChatTimer() {
    if (g_sideMode != SIDE_CHAT || !g_playerView) { StopChat(); return; }
    if (IsIconic(g_main)) return;
    int left = (int)(g_chatDue - GetTickCount());
    size_t n = g_chatWaiting.size();
    ShowChat(left > CHAT_STEP && !g_chatBusy ? (n * CHAT_STEP + left - 1) / left : n);
    if (left <= 0 && !g_chatBusy && !g_chatOver && g_sideError.empty()) AskChat();
}

// Called every second while the video runs.
static void ChatTick() {
    if (!g_live || g_chatAsked || g_sideVideo.empty()) return;
    g_chatAsked = true;
    QueueSide(NewSide(FETCH_CHAT_MARK, ChatMarkAsk(ToUtf8(g_sideVideo))));
}

static void OnChatMark(Fetch* f) {
    SideAsk* a = f->side;
    if (!f->ok && !a->second) {
        SideAsk* again = new SideAsk(*a);
        again->second = true;
        QueueSide(again);
        return;
    }
    std::string why;
    if (f->ok) g_chatMark = ReadChatMark(f->body, &why);
    g_chatWhy = FromUtf8(why);
    Log(!f->ok ? L"No answer about the live chat: " + FromUtf8(f->error) : g_chatMark.empty() ? Str(L"No live chat") : Str(L"Has a live chat"));
    if (g_chatMark.empty()) { SideChanged(); return; }
    SetWindowTextW(g_commentsButton, L"Live chat");
    if (PageOn()) Layout();            // its button comes into the bar
    if (g_sideMode == SIDE_COMMENTS) SetSideMode(SIDE_CHAT);
}

static void OnChatPart(Fetch* f) {
    if (f->side->run != g_chatRun) return;
    g_chatBusy = false;
    ChatPart part;
    bool good = f->ok && ReadChat(f->body, &part), started = g_chatNext.empty();
    // Without a mark for what comes next the chat is over, or the last mark was too old. The first one tells.
    if (good && part.next.empty() && !started) good = false;
    if (!good) {
        g_chatFails++;
        Log(L"No answer from the live chat: " + (f->ok ? FromUtf8(JsonShape(f->body)) : FromUtf8(f->error)));
        g_chatNext.clear();
        g_chatDue = GetTickCount() + (CHAT_PAUSE << (g_chatFails < 3 ? g_chatFails : 3));
        if (g_chatFails < CHAT_TRIES) return;
        g_sideError = L"The live chat does not answer.";
        SideChanged();
        return;
    }
    g_chatFails = 0;
    g_chatNext = part.next;
    g_chatOver = part.next.empty();
    g_chatDue = GetTickCount() + CHAT_PAUSE;
    g_chatWaiting.insert(g_chatWaiting.end(), part.events.begin(), part.events.end());
    if (g_chatHere && !g_chatOver) return;
    Log(g_chatOver ? Str(L"The live chat is over") : Num((int)part.events.size()) + L" chat messages, " + Num((int)f->body.size() / 1024) + L" KB");
    g_chatHere = true;
    ShowChat(g_chatWaiting.size());
    SideChanged();
}

static void PressChatAll() {
    g_chatAll = !g_chatAll;
    SendMessageW(g_chatAllButton, BM_SETCHECK, g_chatAll ? BST_CHECKED : BST_UNCHECKED, 0);
    g_sideError.clear();
    StartChat();
    SideChanged();
}

// ---------------------------------------------------------------- writing

// The button to the newest message takes room from the line of text, but only while it is there.
static void PlaceChatNote() {
    Sized as(WINDOW);
    RECT rc, line;
    GetClientRect(g_side, &rc);
    GetWindowRect(g_chatText, &line);
    MapWindowPoints(NULL, g_side, (POINT*)&line, 2);
    bool jump = g_sideMode == SIDE_CHAT && !g_chatFollow;
    MoveWindow(g_chatText, line.left, line.top, rc.right - T(20) - (jump ? T(136) : 0), line.bottom - line.top, TRUE);
    ShowWindow(g_chatNew, jump ? SW_SHOW : SW_HIDE);
}

static void ShowChatWriting() {
    Str name = Plain(FromUtf8(AccountChannel().name));
    Str s = !g_chatNote.empty() ? g_chatNote : !AccountSignedIn() ? Str(L"To chat, sign in first.") :
            name.empty() ? Str(L"Write in the chat") : L"Write as " + name;
    SetWindowTextW(g_chatText, s.c_str());
    SetWindowTextW(g_chatSend, g_chatSending ? L"Sending..." : g_chatWeb ? L"Set up..." : L"Send");
    bool can = AccountSignedIn() && g_chatHere && !g_chatOver;
    EnableWindow(g_chatSend, can && !g_chatSending);
    EnableWindow(g_chatWrite, can);
    // Not disabled while it is on its way, or the next key would no longer go here.
    SendMessageW(g_chatWrite, EM_SETREADONLY, g_chatSending, 0);
    PlaceChatNote();
}

// Called whenever the list is scrolled. end: it is at its end, or on the way there.
static void ChatScrolled(bool end) {
    if (g_sideMode != SIDE_CHAT || end == g_chatFollow) return;
    g_chatFollow = end;
    PlaceChatNote();
}

static Str ChatDraft() {
    Str text = WindowText(g_chatWrite);
    size_t a = text.find_first_not_of(L" \t"), b = text.find_last_not_of(L" \t");
    return a == Str::npos ? Str() : text.substr(a, b - a + 1);
}

// The website's own page for only the chat. The text goes along on the clipboard.
static bool ChatHasPage() { return g_sideMode == SIDE_CHAT && g_chatHere && !g_chatOver; }
static void ChatInBrowser() {
    Str text = ChatDraft();
    if (!text.empty()) CopyText(text);
    OpenWeb(L"https://www.youtube.com/live_chat?is_popout=1&v=" + g_sideVideo);
}

static void PostChat() {
    std::string owner = g_watch.owners.empty() ? std::string() : g_watch.owners[0].id;
    Log(L"Sending a chat message" + Str(WebsiteSignedIn() ? L" as the website" : L""));    // never what it says
    QueueSide(NewSide(FETCH_CHAT_SEND, ChatSendAsk(ToUtf8(g_sideVideo), g_chatMark, owner, ToUtf8(ChatDraft()), WebsiteSignedIn(), g_chatPass)));
}

static void SendChat() {
    if (g_chatSending || !AccountSignedIn() || !g_chatHere || g_chatOver) return;
    if (g_chatWeb) { OpenCookies(); return; }
    SetFocus(g_chatWrite);
    if (ChatDraft().empty()) return;
    g_chatSending = true;
    g_chatNote.clear();
    if (WebsiteSignedIn() && g_chatPass.empty()) QueueSide(NewSide(FETCH_CHAT_PASS, ChatPassAsk(g_chatMark)));
    else PostChat();
    ShowChatWriting();
}

static void ChatNotSent(const SideAsk* a, const Str& note) {
    if (a->serial != g_sideSerial) { Status(note); return; }
    g_chatSending = false;
    g_chatNote = note;
    Status(note);                      // there is more room for it
    ShowChatWriting();
}

// The cookies have run out, or the user ended that session.
static bool WebsiteEnded(const Fetch* f) {
    if (!f->side->ask.site || (f->status != 401 && !(f->ok && WebsiteLoggedOut(f->body)))) return false;
    Log(L"The website sign-in no longer works (" + Num(f->status) + L")");
    if (f->side->serial == g_sideSerial) g_chatWeb = true;
    ChatNotSent(f->side, L"Not sent: the website sign-in has ended.");
    return true;
}

static void OnChatPass(Fetch* f) {
    SideAsk* a = f->side;
    if (a->serial != g_sideSerial || WebsiteEnded(f)) return;
    if (!f->status) { ChatNotSent(a, L"Not sent: " + FromUtf8(f->error)); return; }
    std::string why;
    g_chatPass = ReadChatPass(f->body, &why);
    Log(L"Chat pass (" + Num(f->status) + L"): " + (!g_chatPass.empty() ? L"here" : !why.empty() ? L"YouTube says why not" : L"none, making one"));
    if (g_chatPass.empty() && !why.empty()) { ChatNotSent(a, L"Not sent: " + FromUtf8(why)); return; }
    PostChat();
}

// The sign-in of the website is new, or was removed.
static void WebsiteChanged() {
    g_chatWeb = false;
    g_chatPass.clear();
    g_chatNote.clear();
    ShowChatWriting();
}

static void OnChatSent(Fetch* f) {
    SideAsk* a = f->side;
    if (WebsiteEnded(f)) return;
    // After a refusal nothing was written, so it can go to the other server, with a new key if that was
    // the reason. Without an answer it may have been written, and is not repeated.
    if (f->status >= 400 && f->status < 500 && !a->second && !a->ask.site) {
        if (f->status == 401) TokenDrop();
        Log(L"Not accepted (" + Num(f->status) + L"), asking the other server: " + FromUtf8(AnswerParts(f->body)));
        SideAsk* again = new SideAsk(*a);
        again->second = true;
        QueueSide(again);
        return;
    }
    ChatEvent e;
    e.kind = CHAT_ADD;
    std::string reason;
    Written w = ReadChatSent(f->body, f->status, &e.text, &reason);
    Log(Str(w == WRITTEN ? L"Chat message sent" : w == WRITE_REFUSED || w == WRITE_ELSEWHERE ? L"Chat message not sent" : L"No confirmation that the chat message was sent") +
        L" (" + Num(f->status) + L"): " + FromUtf8(AnswerParts(f->body)));
    if (w == WRITE_ELSEWHERE && a->ask.site) { ChatNotSent(a, L"Not sent: YouTube does not let you chat here."); return; }
    if (w == WRITE_ELSEWHERE) {
        if (a->serial == g_sideSerial) g_chatWeb = true;
        ChatNotSent(a, L"Not sent: this needs the website sign-in.");
        Status(L"Not sent. YouTube refuses chat messages from a sign-in with a code. Press Set up to use the sign-in of its website.");
        return;
    }
    if (w == WRITE_REFUSED) { ChatNotSent(a, L"Not sent: " + (reason.empty() ? Str(L"YouTube refused it") : FromUtf8(reason))); return; }
    if (w == WRITE_UNSURE) { ChatNotSent(a, L"Not confirmed. See if it shows up before you resend."); return; }
    if (a->serial != g_sideSerial) return;
    g_chatSending = false;
    SetWindowTextW(g_chatWrite, L"");
    ShowChatWriting();
    if (!g_chatOn) return;
    g_chatWaiting.push_back(e);        // it also comes with the next answer, and is then not shown again
    ShowChat(g_chatWaiting.size());
    ToNewestChat();
}

// ---------------------------------------------------------------- the panel

// For another video, or the same one with another account.
static void ResetChat() {
    StopChat();
    g_chatAsked = g_chatSending = g_chatWeb = false;
    g_chatPass.clear();
    g_chatMark.clear();
    g_chatWhy.clear();
    g_chatNote.clear();
    SetWindowTextW(g_chatWrite, L"");
    SetWindowTextW(g_commentsButton, L"Comments");
    if (g_sideMode == SIDE_CHAT) SetSideMode(SIDE_COMMENTS);
}

static Str ChatPanelNote() {
    if (!g_chatHere) return L"Loading...";
    if (g_chatOver) return L"The live chat has ended.";
    return g_chat.empty() ? Str(L"No messages yet.") : Str();
}

// Puts what is needed for writing at the bottom of the panel. Returns how much room it takes.
static int LayoutChat(int w, int bottom) {
    int line = High(16) + S(4), all = line + S(40), top = bottom - all, jump = T(132);
    MoveWindow(g_chatText, T(10), top + S(7), w - T(20), High(16), TRUE);
    MoveWindow(g_chatNew, w - T(8) - jump, top + S(4), jump, line, TRUE);
    MoveWindow(g_chatWrite, T(8), bottom - S(31), w - T(100), S(23), TRUE);
    MoveWindow(g_chatSend, w - T(88), bottom - S(31), T(80), S(23), TRUE);
    return all;
}
