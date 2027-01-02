// What stands next to the video: what plays next with the similar videos, comments, the live chat, or what the video is about. Also the like buttons.
// Part of the window, included once, by main.cpp.
// ---------------------------------------------------------------- asking YouTube about a video

enum SideMode { SIDE_NONE, SIDE_COMMENTS, SIDE_INFO, SIDE_CHAT, SIDE_NEXT };
static const Px SIDE_HEAD = { 32 }, SIDE_THUMB = { 168 }, SMALL_AVATAR = { 24 };
enum { MOST_SIMILAR = 100, MOST_COMMENTS = 600, SHORT_LINES = 6 };

// One request, with what is needed to ask again or to know what the answer is for.
struct SideAsk {
    FetchKind kind;
    int serial;
    VideoAsk ask;
    std::string id, url;               // the comment, or the address of the picture
    Str video, text;
    Rating rating;
    bool second, like;                 // like: a comment, or take that back
    int run = 0;                       // of the live chat
    SideAsk() : kind(FETCH_NONE), serial(0), rating(RATE_NONE), second(false), like(false) {}
};

// A comment, or with an empty id the line that brings more replies.
struct Comment {
    std::string id, mark;
    Str name, age, likes, text, badge;
    int replies, depth, y, h, lines;   // lines: how many the text needs
    bool open, asked, whole;           // whole: a long text is shown to its end
    bool liked, liking;                // liking: YouTube has not answered yet
    bool waiting;                      // a reply whose own replies are not here yet
    Picture photo;
    Comment() : replies(0), depth(0), y(0), h(0), lines(0), open(false), asked(false), whole(false),
                liked(false), liking(false), waiting(false), photo(NewPicture("")) {}
};

static int g_sideSerial;               // grows when another video starts, so late answers are ignored
static Str g_sideVideo;                // the video that all of this belongs to
static std::vector<SideAsk*> g_sideQueue;      // waiting for the account's key
static bool g_watchAsked, g_watchHere;
static WatchInfo g_watch;
static Str g_sideError;                // why there is nothing to see
static std::vector<Video> g_similar;       // see queue.h for how the panel shows them
static std::string g_similarMore;
static bool g_similarAsked, g_endAsked;      // g_endAsked: with EndAsk
static bool g_aboutAsked, g_aboutHere;       // the description, with DescriptionAsk
static std::vector<Comment> g_comments;
static std::string g_commentsMore;
static bool g_commentsAsked, g_commentsHere, g_newest;
static Rating g_rated, g_rateWanted;   // what YouTube knows, and what the user wants
static bool g_rateBusy, g_rateTouched;
static LikeState g_likeState;          // the newest that YouTube said about it
static int g_rateChecks;               // how often it was asked whether the rating has arrived
static DWORD g_rateCheckAt;            // when to ask the next time, 0 for not
static bool g_rateSecond;              // the rating went to the other server
static std::string g_replyTo;          // the comment that is being replied to
static Str g_replyName, g_writeNote;
static std::string g_wanted;           // the reply whose own replies the user wants to see
static int g_wantedParts;              // how much more of the list has been asked for because of that
static bool g_writing, g_writeFailed;
static int g_sideScroll, g_sideWheel, g_sideAll, g_sideMeasured;
static int g_textH;                   // of a line of the normal font

static void SideChanged();

// Of the video page, see page.h.
static HWND g_pageList, g_watchHead;
static int g_pageScroll, g_pageComments;       // g_pageComments: where the comments begin
static bool g_pageWhole, g_writeOpen;  // the whole description is shown, the box for a comment is open
static void PageChanged();
static void ScrollPage(int y);
static Glide g_pageGlide = { ScrollPage, &g_pageScroll };
static void SideFailed(SideAsk* a, const Str& why);
static void AskWatch();
static HWND SideChild(const wchar_t* cls, const wchar_t* text, DWORD style, int id, DWORD ex = 0);

#include "info.h"

static void SendAsk(SideAsk* a) {
    Request r = a->ask.site ? WebsiteAsk(a->ask.path, Country(), a->ask.what) :
                a->ask.web ? WebRequest(a->ask, Country(), a->second) :
                VideoRequest(a->ask.path, Country(), a->ask.what, a->ask.mask, a->second);
    Fetch* f = new Fetch;
    f->kind = a->kind;
    f->list = a->serial;
    f->item = 0;
    f->host = r.host;
    f->path = r.path;
    f->headers = r.headers;
    f->json = r.json;
    f->once = a->kind == FETCH_WRITE || a->kind == FETCH_CHAT_SEND;
    f->side = a;
    Ask(f, true);
}

static void SendSide() {
    std::vector<SideAsk*> all;
    all.swap(g_sideQueue);
    for (size_t i = 0; i < all.size(); i++) SendAsk(all[i]);
}

static void QueueSide(SideAsk* a) {
    if (a->ask.web || a->ask.site) { SendAsk(a); return; }        // needs no key
    g_sideQueue.push_back(a);
    if (AccountSignedIn()) WhenTokenReady(WAIT_SIDE); else SendSide();
}

static SideAsk* NewSide(FetchKind kind, const VideoAsk& ask) {
    SideAsk* a = new SideAsk;
    a->kind = kind;
    a->serial = g_sideSerial;
    a->ask = ask;
    a->video = g_sideVideo;
    return a;
}

// There is no key for the account, so whatever waits for one will not happen.
static void DropSide(const Str& why) {
    std::vector<SideAsk*> all;
    all.swap(g_sideQueue);
    for (size_t i = 0; i < all.size(); i++) { SideFailed(all[i], why); delete all[i]; }
}

static void ScrollSide(int y);
static Glide g_sideGlide = { ScrollSide, &g_sideScroll };

#include "chat.h"
#include "queue.h"

// Withdraws the pictures that have not been fetched yet.
static void DropSidePictures() {
    std::string gone;
    EnterCriticalSection(&g_fetchLock);
    for (size_t i = g_fetches.size(); i-- > 0; ) {
        if (g_fetches[i]->kind != FETCH_SIDE_PICTURE) continue;
        gone += g_fetches[i]->side->url + "\n";
        delete g_fetches[i]->side;
        delete g_fetches[i];
        g_fetches.erase(g_fetches.begin() + i);
    }
    LeaveCriticalSection(&g_fetchLock);
    if (gone.empty()) return;
    for (size_t i = 0; i < g_infoOwners.size(); i++) {
        Picture& p = g_infoOwners[i].photo;
        if (p.state == PIC_ASKED && gone.find(p.url + "\n") != std::string::npos) p.state = PIC_NONE;
    }
    for (size_t i = 0; i < g_chat.size() + g_next.size(); i++) {
        Picture& p = i < g_chat.size() ? g_chat[i].photo : g_next[i - g_chat.size()].thumb;
        if (p.state == PIC_ASKED && gone.find(p.url + "\n") != std::string::npos) p.state = PIC_NONE;
    }
    for (size_t i = 0; i < g_comments.size(); i++) {
        Picture& p = g_comments[i].photo;
        if (p.state == PIC_ASKED && gone.find(p.url + "\n") != std::string::npos) p.state = PIC_NONE;
    }
}

static void ClearComments() {
    DropSidePictures();
    for (size_t i = 0; i < g_comments.size(); i++) FreePicture(&g_comments[i].photo);
    g_comments.clear();
    g_commentsMore.clear();
    g_commentsAsked = g_commentsHere = false;
}

// The buttons show only what YouTube has confirmed. While a rating is on its way, its button says "...".
static void ShowRating() {
    Rating sent = g_rateWanted != RATE_NONE ? g_rateWanted : g_rated;
    // YouTube's number has the user's like in it if it was there before.
    double count = g_likeCount + (g_rated == RATE_LIKE) - (g_watch.like.rating == RATE_LIKE);
    SetWindowTextW(g_like, (g_rateBusy && sent == RATE_LIKE ? Str(L"Like ...") :
                            g_likeCount < 0 || count < 0 ? Str(L"Like") : L"Like " + Short(count)).c_str());
    count = g_dislikeCount + (g_rated == RATE_DISLIKE) - (g_watch.like.rating == RATE_DISLIKE);
    SetWindowTextW(g_dislike, (g_rateBusy && sent == RATE_DISLIKE ? Str(L"Dislike ...") :
                               g_dislikeCount < 0 || count < 0 ? Str(L"Dislike") : L"Dislike " + Short(count)).c_str());
    // The button stays down while YouTube answers, and comes up again if the answer is no, see EndRating.
    Rating shown = g_rateBusy ? g_rateWanted : g_rated;
    SendMessageW(g_like, BM_SETCHECK, shown == RATE_LIKE ? BST_CHECKED : BST_UNCHECKED, 0);
    SendMessageW(g_dislike, BM_SETCHECK, shown == RATE_DISLIKE ? BST_CHECKED : BST_UNCHECKED, 0);
}

static void FillSide();

// Forgets the last video. The panel stays open if it is.
static void ResetSide() {
    if (g_sideVideo == g_playId && !g_sideStale) return;
    g_sideStale = false;
    g_sideSerial++;
    g_sideVideo = g_playId;
    ClearComments();
    ClearInfo();
    ResetChat();
    g_similar.clear();
    g_similarMore.clear();
    g_similarAsked = g_endAsked = g_aboutAsked = g_aboutHere = g_watchAsked = g_watchHere = false;
    g_rateBusy = g_rateTouched = g_writing = g_writeFailed = false;
    g_watch = WatchInfo();
    g_likeCount = -1;
    g_rated = g_rateWanted = RATE_NONE;
    g_likeState = LikeState();
    g_rateCheckAt = 0;
    g_sideError.clear();
    g_replyTo.clear();
    g_replyName.clear();
    g_writeNote.clear();
    g_sideScroll = g_pageScroll = 0;
    g_pageWhole = g_writeOpen = false;
    SetWindowTextW(g_write, L"");
    ShowRating();
    FillSide();
    SideChanged();
}

static void AskWatch() {
    if (g_watchAsked || g_sideVideo.empty()) return;
    g_watchAsked = true;
    g_sideError.clear();
    QueueSide(NewSide(FETCH_WATCH, WatchAsk(ToUtf8(g_sideVideo))));
}

static void AskComments(const std::string& mark) {
    if (g_commentsAsked || mark.empty()) return;
    g_commentsAsked = true;
    g_sideError.clear();
    QueueSide(NewSide(FETCH_COMMENTS, CommentsAsk(mark)));
}

static void AskReplies(size_t i) {
    Comment& c = g_comments[i];
    if (c.asked || c.mark.empty()) return;
    c.asked = true;
    SideAsk* a = NewSide(FETCH_REPLIES, CommentsAsk(c.mark));
    a->id = c.mark;                    // finds the place again, wherever it has moved to by then
    QueueSide(a);
}

// Gets what the open panel needs and does not have yet.
static void FillSide() {
    if (g_sideMode == SIDE_NONE && !PageOn()) return;
    if (PageOn() && !g_started && !g_ended) return;    // the video comes first, and SideTick calls this again
    AskWatch();
    if ((g_sideMode == SIDE_COMMENTS || PageOn()) && g_watchHere && !g_commentsHere) AskComments(g_newest ? g_watch.newest : g_watch.top);
}

// Called every second. What the like buttons show is only asked for once the video runs, because
// before that an old processor has enough to do. After an error it is up to the user to try again.
static void CheckRating();

static void SideTick() {
    if (g_rateCheckAt && (int)(GetTickCount() - g_rateCheckAt) >= 0) CheckRating();
    if (!g_started || !g_playerView) return;
    if (g_sideError.empty()) { AskWatch(); if (PageOn()) FillSide(); }
    ChatTick();
}

// ---------------------------------------------------------------- like and dislike

// For the log: whether YouTube took the answer to be for a signed-in user. Says nothing about who.
static Str SignedInText(const std::string& json) {
    const char* p = strstr(json.c_str(), "\"logged_in\"");
    p = p ? strstr(p, "\"value\"") : NULL;
    p = p ? strpbrk(p + 7, "01") : NULL;
    return p ? Str(*p == '1' ? L", signed in" : L", NOT signed in") : Str();
}

static bool NeedSignIn(const wchar_t* what) {
    if (AccountSignedIn()) return false;
    MessageBoxW(g_main, (Str(L"You need to be signed in to ") + what + L".\n\nPress " + (g_toolsShown ? L"" : L"Back, then ") + L"Sign in at the top right.").c_str(),
                L"TubeXPerience", MB_OK | MB_ICONINFORMATION);
    return true;
}

// A rating takes two steps, because YouTube also answers "OK" to some that it then does not keep: it is sent, and then
// YouTube is asked what it has. If it has something else after a few seconds, the rating goes to the other server once.
static void SendRating() {
    g_rateChecks = 0;
    g_rateCheckAt = 0;
    SideAsk* a = NewSide(FETCH_RATE, RateAsk(ToUtf8(g_sideVideo), g_rateWanted, g_likeState));
    a->rating = g_rateWanted;
    a->second = g_rateSecond;
    QueueSide(a);
}

static void CheckRating() {
    g_rateCheckAt = 0;
    if (!g_rateBusy) return;
    g_rateChecks++;
    SideAsk* a = NewSide(FETCH_RATED, LikeStateAsk(ToUtf8(g_sideVideo)));
    a->rating = g_rateWanted;
    QueueSide(a);
}

static void PressRating(Rating r) {
    if (NeedSignIn(L"like or dislike videos") || g_sideVideo.empty()) { ShowRating(); return; }
    if (g_rateBusy) { ShowRating(); Status(L"Your last rating is still on its way to YouTube..."); return; }
    g_rateBusy = g_rateTouched = true;
    g_rateSecond = false;
    g_rateWanted = g_rated == r ? RATE_NONE : r;
    ShowRating();
    Status(L"Sending your rating to YouTube...");
    SendRating();
}

static void EndRating(const Str& news) {
    g_rateBusy = false;
    g_rateCheckAt = 0;
    g_rateWanted = g_rated;
    ShowRating();
    Status(news);
}

// The answer to a rating.
static void OnRated(SideAsk* a, bool ok, const Str& why) {
    if (!ok) Log(L"Rating: " + why);
    if (a->serial != g_sideSerial || !g_rateBusy) return;
    if (ok) CheckRating(); else EndRating(L"YouTube did not take the rating: " + why);
}

// The answer to what YouTube has now. ok: there was one.
static void OnRatingChecked(SideAsk* a, bool ok, const std::string& json) {
    if (a->serial != g_sideSerial || !g_rateBusy) return;
    LikeState now;
    if (ok) now = ReadLikeState(json);
    Log(L"Rating, check " + Num(g_rateChecks) + L": " + (ok ? FromUtf8(now.said) + SignedInText(json) : Str(L"no answer")));
    if (now.known) { g_likeState = now; g_rated = now.rating; }
    if (now.known && now.rating == a->rating) {
        Str name = Plain(FromUtf8(AccountChannel().name)), who = name.empty() ? Str() : L", as " + name;
        EndRating(g_rated == RATE_LIKE ? L"You like this video" + who + L"." :
                  g_rated == RATE_DISLIKE ? L"You dislike this video" + who + L"." : Str(L"Your rating was removed."));
        return;
    }
    if (g_rateChecks < 3) { g_rateCheckAt = (GetTickCount() + (g_rateChecks == 1 ? 1500 : 4000)) | 1; return; }
    if (!g_rateSecond) {
        Log(L"Rating: not kept, sending it to the other server");
        g_rateSecond = true;
        SendRating();
        return;
    }
    EndRating(now.known ? L"YouTube answered, but did not keep your rating." : L"YouTube did not confirm your rating.");
}

// ---------------------------------------------------------------- writing

static void ShowWriting() {
    bool reply = !g_replyTo.empty(), can = AccountSignedIn() && g_commentsHere;
    Str s;
    if (!g_writeNote.empty()) s = g_writeNote;
    else if (!AccountSignedIn()) s = L"To write comments, sign in first.";
    else if (reply) s = L"Reply to " + g_replyName;
    else {
        Str name = Plain(FromUtf8(AccountChannel().name));
        s = name.empty() ? Str(L"Add a comment") : L"Add a comment as " + name;
    }
    SetWindowTextW(g_writeText, s.c_str());
    SetWindowTextW(g_send, g_writing ? L"Sending..." : reply ? L"Reply" : L"Comment");
    EnableWindow(g_send, can && !g_writing);
    EnableWindow(g_write, can && !g_writing);
    ShowWindow(g_noReply, (reply || PageOn()) && !g_writing && (g_writeOpen || g_sideMode == SIDE_COMMENTS) ? SW_SHOW : SW_HIDE);
}

// Replies to replies. YouTube only gives one list with all replies to a comment, the oldest first. Asked
// for the replies to a reply, it sends that reply alone. So they are found by the name that they start
// with, and shown below the reply that they answer. Without a name they stay below the comment.

static size_t ThreadEnd(size_t top) {
    size_t end = top + 1;
    while (end < g_comments.size() && g_comments[end].depth) end++;
    return end;
}

static void PlaceReply(size_t top, Comment c, const Str& to) {
    size_t end = ThreadEnd(top), at = end, parent = 0;
    if (g_comments[end - 1].id.empty()) at--;             // the line that asks for more stays the last
    for (size_t i = top + 1; i < at && !to.empty(); i++)
        if (g_comments[i].name == to && (!parent || g_comments[i].replies || !g_comments[parent].replies)) parent = i;
    c.depth = 1;
    if (parent) {
        c.depth = g_comments[parent].depth + 1;
        for (at = parent + 1; at < end && g_comments[at].depth >= c.depth; ) at++;
    }
    g_comments.insert(g_comments.begin() + at, c);
}

// Which replies still get a button for their own replies: those that have some further down the list.
static void MarkWaiting(size_t top) {
    size_t end = ThreadEnd(top);
    bool more = g_comments[end - 1].id.empty();
    for (size_t i = top + 1; i < end; i++) {
        Comment& c = g_comments[i];
        c.waiting = more && c.replies > 0 && !(i + 1 < end && g_comments[i + 1].depth > c.depth);
        if (c.id == g_wanted && !c.waiting) g_wanted.clear();
    }
}

static void WantReplies(size_t i) {
    size_t more = i;
    while (more < g_comments.size() && !g_comments[more].id.empty()) more++;
    if (more == g_comments.size()) return;
    g_wantedParts = g_wanted == g_comments[i].id ? g_wantedParts + 1 : 1;
    g_wanted = g_comments[i].id;
    AskReplies(more);
}

static void OpenWriting(bool on);       // see page.h
static void ReplyTo(size_t i) {
    const Comment& c = g_comments[i];
    if (g_writing) return;
    size_t dot = c.id.find('.');       // YouTube puts replies to replies under the comment itself
    g_replyTo = c.id.substr(0, dot);
    g_replyName = c.name;
    g_writeNote.clear();
    if (dot != std::string::npos && WindowText(g_write).empty() && !c.name.empty()) {
        SetWindowTextW(g_write, (c.name + L" ").c_str());
        SendMessageW(g_write, EM_SETSEL, c.name.size() + 1, c.name.size() + 1);
    }
    if (PageOn()) OpenWriting(true);
    ShowWriting();
    SetFocus(g_write);
}

static void CancelReply() {
    if (PageOn()) OpenWriting(false);
    g_replyTo.clear();
    g_replyName.clear();
    g_writeNote.clear();
    ShowWriting();
}

static void SendComment() {
    if (g_writing || !AccountSignedIn()) return;
    Str typed = WindowText(g_write), text;
    for (size_t i = 0; i < typed.size(); i++) if (typed[i] != L'\r') text += typed[i];
    size_t a = text.find_first_not_of(L" \n\t"), b = text.find_last_not_of(L" \n\t");
    if (a == Str::npos) { SetFocus(g_write); return; }
    text = text.substr(a, b - a + 1);
    g_writing = true;
    g_writeNote = L"Sending...";
    SideAsk* s = NewSide(FETCH_WRITE, WriteAsk(ToUtf8(g_sideVideo), g_replyTo, ToUtf8(text)));
    s->id = g_replyTo;
    s->text = text;
    Log(g_replyTo.empty() ? L"Sending a comment" : L"Sending a reply");      // never what it says
    ShowWriting();
    QueueSide(s);
    SetFocus(g_video);
}

static void OnWritten(SideAsk* a, Written w, const std::string& id, const Str& why) {
    Sized as(CONTENT);
    if (a->serial != g_sideSerial) {
        Status(w == WRITTEN ? L"Your comment on the last video was posted." : L"Your comment on the last video was not confirmed by YouTube.");
        return;
    }
    g_writing = false;
    if (w == WRITE_REFUSED) g_writeNote = L"Not posted: " + (why.empty() ? Str(L"YouTube refused it") : why);
    if (w == WRITE_UNSURE) g_writeNote = L"Not confirmed. Look under Newest first before you resend.";
    if (w != WRITTEN) { Status(g_writeNote); ShowWriting(); return; }

    // It is shown right away, because YouTube takes a while to list it.
    Comment c;
    c.id = id.empty() ? "?" : id;
    Str name = Plain(FromUtf8(AccountChannel().name));
    c.name = name.empty() ? Str(L"You") : name;
    c.age = L"just now";
    c.text = Rich(a->text);
    c.photo = NewPicture(SizedUrl(AccountChannel().photo, AVATAR));
    size_t at = 0;
    while (at < g_comments.size() && g_comments[at].id != a->id) at++;
    bool reply = !a->id.empty() && at < g_comments.size();
    if (reply) {
        PlaceReply(at, c, a->text[0] == L'@' ? a->text.substr(0, a->text.find_first_of(L" \n\t")) : Str());
        MarkWaiting(at);
    } else g_comments.insert(g_comments.begin(), c);
    SetWindowTextW(g_write, L"");
    g_replyTo.clear();
    g_replyName.clear();
    g_writeNote = reply ? L"Your reply was posted." : L"Your comment was posted.";
    if (PageOn()) { Status(g_writeNote); OpenWriting(false); }
    ShowWriting();
    g_sideMeasured = 0;
    if (!reply) g_sideScroll = 0;
    SideChanged();
}

// ---------------------------------------------------------------- liking comments

// Something about the comments looks different now, but nothing has moved.
static void CommentsAgain();

static Comment* FindComment(const std::string& id) {
    for (size_t i = 0; i < g_comments.size(); i++) if (g_comments[i].id == id) return &g_comments[i];
    return NULL;
}

// Shows it as liked or not. YouTube shortens large numbers, so only small ones change.
static void ShowCommentLike(Comment* c, bool like) {
    if (c->liked == like) return;
    c->liked = like;
    if (c->likes.find_first_not_of(L"0123456789") == Str::npos) {
        int n = _wtoi(c->likes.c_str()) + (like ? 1 : -1);
        c->likes = n > 0 && n < 1000 ? Num(n) : n > 0 ? c->likes : Str();
    }
    CommentsAgain();
}

static void PressCommentLike(size_t i) {
    Comment& c = g_comments[i];
    if (c.liking) return;
    c.liking = true;
    SideAsk* a = NewSide(FETCH_LIKE_KEY, LikeKeyAsk(c.mark));
    a->id = c.id;
    a->like = !c.liked;
    ShowCommentLike(&c, a->like);
    QueueSide(a);
}

static void OnCommentLiked(SideAsk* a, bool ok, const Str& why) {
    Log(L"Like of a comment: " + (ok ? Str(L"accepted") : why));
    if (a->serial != g_sideSerial) return;
    Comment* c = FindComment(a->id);
    if (c) c->liking = false;
    if (ok) return;
    if (c) ShowCommentLike(c, !a->like);
    Status(L"YouTube did not take the like: " + why);
}

// ---------------------------------------------------------------- answers

// A picture for all the places that show it: people often comment more than once.
static void WantSide();
static void OnSidePicture(Fetch* f) {
    bool again = false;
    std::vector<Picture*> all;
    for (size_t i = 0; i < g_next.size(); i++) all.push_back(&g_next[i].thumb);
    for (size_t i = 0; i < g_comments.size(); i++) all.push_back(&g_comments[i].photo);
    for (size_t i = 0; i < g_infoOwners.size(); i++) all.push_back(&g_infoOwners[i].photo);
    for (size_t i = 0; i < g_chat.size(); i++) {
        if (g_chat[i].photo.url != f->side->url) continue;
        all.push_back(&g_chat[i].photo);
        InvalidateChat(g_chat[i].y, g_chat[i].y + g_chat[i].h);
    }
    for (size_t i = 0; i < all.size(); i++) {
        if (all[i]->state != PIC_ASKED || all[i]->url != f->side->url) continue;
        if (f->ok) { all[i]->data = f->body; all[i]->state = PIC_HERE; }
        else if (f->status == 404 && NextUrl(&all[i]->url)) { all[i]->state = PIC_NONE; again = true; }
        else all[i]->state = ++all[i]->tries < 2 ? PIC_NONE : PIC_FAILED;
    }
    if (again) WantSide();
    if (g_sideMode != SIDE_CHAT) DrawAgain(&g_sideGlide, g_sideList, NULL);
    if (PageOn()) { CommentsAgain(); InvalidateRect(g_watchHead, NULL, FALSE); }
}

static void AddSimilar(const std::string& json) {
    static const char mark[] = "\"tileRenderer\":";
    for (const char* p = json.c_str(); (p = strstr(p, mark)) != NULL && g_similar.size() < MOST_SIMILAR; ) {
        p += sizeof mark - 1;
        Video v;
        if (!ReadTile(p, &v) || v.id == g_sideVideo) continue;
        bool have = false;
        for (size_t i = 0; i < g_similar.size(); i++) if (g_similar[i].id == v.id) have = true;
        if (!have) g_similar.push_back(v);
    }
}

// The same from the answer to EndAsk. Live videos have no length there.
static void AddEnd(const std::string& json) {
    static const char mark[] = "\"endScreenVideoRenderer\":";
    for (const char* p = json.c_str(); (p = strstr(p, mark)) != NULL; ) {
        p += sizeof mark - 1;
        Video v = NewVideo(FromUtf8(JsonString(JsonGet(p, "videoId"))));
        const char* by = JsonFirst(JsonGet(JsonGet(p, "shortBylineText"), "runs"));
        v.title = Rich(FromUtf8(JsonText(JsonGet(p, "title"))));
        v.channel = Rich(FromUtf8(JsonString(JsonGet(by, "text"))));
        v.channelId = JsonString(JsonGet(JsonGet(JsonGet(by, "navigationEndpoint"), "browseEndpoint"), "browseId"));
        v.avatar = NewPicture("");
        v.duration = FromUtf8(JsonText(JsonGet(p, "lengthText")));
        v.views = FromUtf8(JsonText(JsonGet(p, "shortViewCountText")));
        v.age = FromUtf8(JsonText(JsonGet(p, "publishedTimeText")));
        bool have = v.id.empty() || v.id == g_sideVideo;
        for (size_t i = 0; i < g_similar.size(); i++) if (g_similar[i].id == v.id) have = true;
        if (!have) g_similar.push_back(v);
    }
}

// A number as YouTube words it, such as "1,234 likes", "19 million likes" or "1.2M views". Below 0 if it is none.
static double ReadCount(const std::string& s) {
    double n = 0, part = 0;
    size_t i = 0;
    for (; i < s.size() && ((s[i] >= '0' && s[i] <= '9') || s[i] == ',' || (s[i] == '.' && !part)); i++) {
        if (s[i] == '.') part = 1;
        else if (s[i] != ',') { n = n * 10 + (s[i] - '0'); part *= 10; }
    }
    if (!i || s[0] == ',' || s[0] == '.') return -1;
    if (part) n /= part;
    if (i < s.size() && s[i] == ' ') i++;
    std::string unit = s.substr(i, s.find(' ', i) - i);
    return unit == "thousand" || unit == "K" ? n * 1e3 : unit == "million" || unit == "M" ? n * 1e6 :
           unit == "billion" || unit == "B" ? n * 1e9 : n;
}

// What yt-dlp did not find out. For the user's own account, it asks as a TV and gets neither title nor numbers.
static void FillTitle() {
    if (!g_noTitle || g_watch.title.empty()) return;
    g_playTitle = Plain(FromUtf8(g_watch.title));
    if (g_playerView) SetWindowTextW(g_main, (g_playTitle + L" - TubeXPerience").c_str());
}

static void FillGaps() {
    FillTitle();
    if (g_likeCount < 0) g_likeCount = ReadCount(g_watch.likes);
    if (g_views.empty()) {
        double n = ReadCount(g_watch.views);
        if (n >= 0) { g_views = Short(n) + L" views"; ShowInfo(); }
    }
}

// Emoji that are newer than our pictures are left out, and then there can be nothing left.
static Str CommentRich(const Str& s) {
    Str r = Rich(s + L"|");
    r.erase(r.size() - 1);
    return s.empty() || r.find_first_not_of(L" \n") != Str::npos ? r : Str(L"(emoji)");
}

static Comment MakeComment(const CommentText& t, int depth) {
    Sized as(CONTENT);
    Comment c;
    c.id = t.id;
    c.mark = t.mark;
    c.name = Plain(FromUtf8(t.name));
    c.age = FromUtf8(t.age);
    c.likes = FromUtf8(t.likes);
    if (c.likes == L"0") c.likes.clear();
    c.text = CommentRich(FromUtf8(t.text));
    c.badge = Plain(FromUtf8(t.badge));
    c.replies = t.replies;
    c.liked = t.liked;
    c.depth = depth;
    c.photo = NewPicture(SizedUrl(t.photo, AVATAR));
    return c;
}

static bool HaveComment(const std::string& id) {
    for (size_t i = 0; i < g_comments.size(); i++) if (g_comments[i].id == id) return true;
    return false;
}

static void OnReplies(SideAsk* a, const std::string& json) {
    size_t at = 0;
    while (at < g_comments.size() && !(g_comments[at].asked && g_comments[at].mark == a->id)) at++;
    if (at == g_comments.size()) return;
    std::vector<CommentText> all;
    std::string next;
    ReadComments(json, &all, &next);
    Log(Num((int)all.size()) + L" replies");
    Comment& c = g_comments[at];
    c.asked = false;
    if (c.id.empty()) {                // the line that asked for more
        g_comments.erase(g_comments.begin() + at);
        do at--; while (at && g_comments[at].depth);       // back to the comment; this line is never the first
    } else c.open = true;
    for (size_t i = 0; i < all.size(); i++)
        if (!HaveComment(all[i].id)) PlaceReply(at, MakeComment(all[i], 1), Plain(FromUtf8(all[i].to)));
    if (!next.empty() && !all.empty()) {
        Comment more;
        more.mark = next;
        more.depth = 1;
        g_comments.insert(g_comments.begin() + ThreadEnd(at), more);
    }
    MarkWaiting(at);
    for (size_t i = at + 1, end = ThreadEnd(at); i < end && !g_wanted.empty(); i++)
        if (g_comments[i].id == g_wanted) {
            // Some answers don't say whom they answer, and then this would go on through the whole list.
            if (g_wantedParts < 4) WantReplies(i); else g_wanted.clear();
        }
}

static void CloseReplies(size_t i) {
    size_t end = i + 1;
    while (end < g_comments.size() && g_comments[end].depth > g_comments[i].depth) FreePicture(&g_comments[end++].photo);
    g_comments.erase(g_comments.begin() + i + 1, g_comments.begin() + end);
    g_comments[i].open = false;
    g_sideMeasured = 0;
    SideChanged();
}

static void SideFailed(SideAsk* a, const Str& why) {
    if (a->kind == FETCH_CHAT_SEND || a->kind == FETCH_CHAT_PASS) { ChatNotSent(a, L"Not sent: " + why); return; }
    if (a->kind == FETCH_RATE) { OnRated(a, false, why); return; }
    if (a->kind == FETCH_RATED) { OnRatingChecked(a, false, ""); return; }
    if (a->kind == FETCH_LIKE_KEY || a->kind == FETCH_COMMENT_LIKE) { OnCommentLiked(a, false, why); return; }
    if (a->kind == FETCH_WRITE) { Log(L"The comment was not sent: " + why); OnWritten(a, WRITE_REFUSED, "", why); return; }
    if (a->serial != g_sideSerial) return;
    Log(L"No answer about the video: " + why);
    g_sideError = L"YouTube did not answer: " + why;
    if (a->kind == FETCH_WATCH) g_watchAsked = false;
    if (a->kind == FETCH_SIMILAR) { g_similarMore.clear(); g_similarAsked = g_endAsked = false; }
    if (a->kind == FETCH_DESCRIPTION) g_aboutAsked = false;
    if (a->kind == FETCH_COMMENTS) { g_commentsMore.clear(); g_commentsAsked = false; }
    if (a->kind == FETCH_REPLIES) g_wanted.clear();
    if (a->kind == FETCH_REPLIES)
        for (size_t i = 0; i < g_comments.size(); i++) if (g_comments[i].mark == a->id) g_comments[i].asked = false;
    SideChanged();
}

static void OnSideAnswer(Fetch* f) {
    SideAsk* a = f->side;
    if (a->kind == FETCH_SIDE_PICTURE) { OnSidePicture(f); return; }
    if (a->kind == FETCH_CHAT_SEND) { OnChatSent(f); return; }
    if (a->kind == FETCH_CHAT_PASS) { OnChatPass(f); return; }
    if (a->kind == FETCH_CHAT || a->kind == FETCH_CHAT_MARK) {
        if (a->serial == g_sideSerial) { if (a->kind == FETCH_CHAT) OnChatPart(f); else OnChatMark(f); }
        return;
    }
    bool reads = a->kind < FETCH_RATE;
    if (reads && a->serial != g_sideSerial) return;
    // Once more, with a new key or from the other server. After a refusal nothing was written, and
    // rating twice changes nothing, so that is safe. A comment without an answer is not repeated.
    bool refused = f->status >= 400 && f->status < 500;
    if (!f->ok && !a->second && ((refused && (f->status == 401 || !reads)) || a->kind == FETCH_RATE || a->kind >= FETCH_LIKE_KEY)) {
        if (f->status == 401) TokenDrop();
        if (!reads) Log(L"Not accepted (" + Num(f->status) + L"), asking the other server: " + FromUtf8(AnswerParts(f->body)));
        SideAsk* again = new SideAsk(*a);
        again->second = true;
        QueueSide(again);
        return;
    }
    if (a->kind == FETCH_WRITE) {
        std::string id, reason;
        Written w = ReadWritten(f->body, f->status, &id, &reason);
        Log(Str(w == WRITTEN ? L"Posted" : w == WRITE_REFUSED ? L"Not posted" : L"No confirmation that it was posted") +
            L" (" + Num(f->status) + L"): " + FromUtf8(AnswerParts(f->body)));
        OnWritten(a, w, id, FromUtf8(reason));
        return;
    }
    if (a->kind == FETCH_RATE) {
        if (f->ok) Log(L"Rating: answered (" + Num(f->status) + (a->ask.what.find("Params\"") != std::string::npos ? L", with params): " : L", without params): ") +
                       FromUtf8(AnswerParts(f->body)) + SignedInText(f->body));
        OnRated(a, f->ok, FromUtf8(f->error));
        return;
    }
    if (a->kind == FETCH_RATED) { OnRatingChecked(a, f->ok, f->body); return; }
    if (a->kind == FETCH_LIKE_KEY) {
        std::string key = f->ok ? ReadLikeKey(f->body, a->like) : "";
        if (key.empty()) {
            if (f->ok) Log(L"No key to like it with: " + FromUtf8(JsonShape(f->body)));
            OnCommentLiked(a, false, f->ok ? Str(L"it offers no like for this comment") : FromUtf8(f->error));
            return;
        }
        SideAsk* next = new SideAsk(*a);
        next->kind = FETCH_COMMENT_LIKE;
        next->ask = CommentLikeAsk(key);
        next->second = false;
        QueueSide(next);
        return;
    }
    if (a->kind == FETCH_COMMENT_LIKE) {
        bool ok = f->ok && ReadCommentLiked(f->body);
        if (!ok) Log(L"The answer: " + FromUtf8(AnswerParts(f->body)));
        OnCommentLiked(a, ok, f->ok ? Str(L"it was refused") : FromUtf8(f->error));
        return;
    }

    bool good = f->ok;
    Str size = L", " + Num((int)f->body.size() / 1024) + L" KB";
    if (good && a->kind == FETCH_WATCH) {
        AddSimilar(f->body);
        g_watch = ReadWatch(f->body);
        good = !g_similar.empty() || !g_watch.top.empty() || !g_watch.title.empty();
        if (good) {
            g_watchHere = true;
            FillInfo();
            g_similarMore = g_watch.more;
            if (!g_rateTouched) {      // else what was asked for after the click is newer
                g_likeState = g_watch.like;
                g_rated = g_rateWanted = g_likeState.rating;
            }
            FillGaps();
            ShowRating();
            Log(Num((int)g_similar.size()) + L" similar videos" + (g_watch.top.empty() ? L", no comments" : L", has comments") +
                (g_watch.title.empty() ? L", no description" : L"") + size);
            if (AccountSignedIn()) Log(L"Your rating: " + FromUtf8(g_watch.like.said) + SignedInText(f->body));
        }
    } else if (good && a->kind == FETCH_SIMILAR) {
        size_t before = g_similar.size();
        if (a->ask.embed) AddEnd(f->body); else AddSimilar(f->body);
        g_similarMore = g_similar.size() > before ? ReadSimilarMore(f->body) : "";
        g_similarAsked = false;
        Log(Num((int)(g_similar.size() - before)) + L" more similar videos" + size);
    } else if (good && a->kind == FETCH_DESCRIPTION) {
        g_watch.description = ReadDescriptionText(f->body);
        g_aboutHere = true;
        g_infoWidth = 0;               // to be laid out again
        Log((g_watch.description.empty() ? L"No description" : L"The description came separately") + size);
    } else if (good && a->kind == FETCH_COMMENTS) {
        std::vector<CommentText> all;
        std::string next;
        good = ReadComments(f->body, &all, &next);
        if (good) {
            for (size_t i = 0; i < all.size(); i++) if (!HaveComment(all[i].id)) g_comments.push_back(MakeComment(all[i], 0));
            g_commentsMore = all.empty() ? "" : next;
            g_commentsHere = true;
            g_commentsAsked = false;
            Log(Num((int)all.size()) + L" comments" + size);
        }
    } else if (good) OnReplies(a, f->body);
    if (!good) {
        if (f->ok) Log(L"An unexpected answer: " + FromUtf8(JsonShape(f->body)));
        if (!a->second) {
            SideAsk* again = new SideAsk(*a);
            again->second = true;
            QueueSide(again);
            return;
        }
        SideFailed(a, f->ok ? Str(L"it sent something unexpected") : FromUtf8(f->error));
        return;
    }
    g_sideMeasured = 0;
    FillSide();
    SideChanged();
}

static void OnSide(Fetch* f) {
    OnSideAnswer(f);
    delete f->side;
    delete f;
}

// ---------------------------------------------------------------- the panel

static int SideWidth() { RECT rc; GetClientRect(g_sideList, &rc); return rc.right; }

// Up next: the text is beside the picture, which is smaller in a narrow panel. Only if the zoom leaves too little room
// for both is the text below it.
static bool Stacked() { return SideWidth() < S(24) + S(78) + S(106); }
static int SideThumbW() {
    int room = SideWidth() - (Stacked() ? S(16) : S(24) + S(SideWidth() < S(310) ? 106 : 120));
    return SIDE_THUMB < room || room < S(40) ? (int)SIDE_THUMB : room;
}
static int SideThumbH() { return SideThumbW() * 9 / 16; }
static int TitleLines() { return Stacked() ? 2 : 3; }

// Where the text begins, counted from the top left corner of a row.
static POINT SideText() {
    POINT p = { S(8), SideThumbH() + S(5) }, beside = { S(8) + SideThumbW() + S(8), 0 };
    return Stacked() ? p : beside;
}

static bool WithReply(const Comment& c) { return AccountSignedIn() && c.id != "?"; }
static bool WithLike(const Comment& c) { return AccountSignedIn() && !c.id.empty() && !c.mark.empty(); }

struct CommentParts { RECT photo, name, text, more, likes, like, reply, replies; };
static Str RepliesText(const Comment& c) {
    if (c.asked || (!c.id.empty() && c.id == g_wanted)) return L"Loading...";
    if (c.id.empty()) return L"Show more replies";
    if (c.open) return L"Hide replies";
    return c.replies == 1 ? Str(L"1 reply") : c.replies > 1 ? Num(c.replies) + L" replies" : Str(L"Replies");
}

static bool HasReplies(const Comment& c) { return c.id.empty() || c.open || (c.depth ? c.waiting : c.replies > 0 && !c.mark.empty()); }

// Emoji are a little higher than a line of small text.
static int CommentLine(const Comment& c) { return g_textH < EMOJI_LINE && HasEmoji(c.text) ? (int)EMOJI_LINE : g_textH; }

// Where the parts of a comment are, counted from its top left corner. Needs the lines to be counted.
static CommentParts PartsOf(HDC dc, const Comment& c, int w) {
    CommentParts p;
    ZeroMemory(&p, sizeof p);
    int a = c.depth ? (int)SMALL_AVATAR : (int)AVATAR, x = S(8) + (c.depth ? S(44) + (c.depth - 1) * S(16) : 0), y = S(8);
    if (c.depth > 3) x = S(8) + S(44) + S(32);
    SetRect(&p.photo, x, y, x + a, y + a);
    x += a + S(10);
    int right = w - S(8);
    SIZE s;
    SelectObject(dc, g_font);
    if (!c.id.empty()) {
        if (!c.badge.empty()) y += g_lineH;
        SetRect(&p.name, x, y, right, y + g_lineH);
        y += g_lineH + S(2);
        int lines = !c.whole && c.lines > SHORT_LINES + 1 ? SHORT_LINES : c.lines;
        SetRect(&p.text, x, y, right, y + lines * CommentLine(c));
        y += lines * CommentLine(c) + S(3);
        if (lines < c.lines) {
            SetRect(&p.more, x, y, x + S(80), y + g_lineH);
            y += g_lineH + S(2);
        }
    } else SetRect(&p.photo, 0, 0, 0, 0);
    int at = x;
    if (!c.likes.empty()) {
        Str t = c.likes + (c.likes == L"1" ? L" like" : L" likes");
        GetTextExtentPoint32W(dc, t.c_str(), (int)t.size(), &s);
        SetRect(&p.likes, at, y, at + s.cx, y + g_lineH);
        at += s.cx + S(14);
    }
    SelectObject(dc, g_bold);
    if (WithLike(c)) {
        GetTextExtentPoint32W(dc, L"Liked", 5, &s);
        SetRect(&p.like, at, y, at + s.cx, y + g_lineH);
        if (!c.liked) GetTextExtentPoint32W(dc, L"Like", 4, &s);
        at += s.cx + S(14);
    }
    if (!c.id.empty() && WithReply(c)) {
        GetTextExtentPoint32W(dc, L"Reply", 5, &s);
        SetRect(&p.reply, at, y, at + s.cx, y + g_lineH);
        at += s.cx + S(14);
    }
    if (HasReplies(c)) {
        Str t = RepliesText(c);
        GetTextExtentPoint32W(dc, t.c_str(), (int)t.size(), &s);
        SetRect(&p.replies, at, y, at + s.cx, y + g_lineH);
    }
    return p;
}

static int PartsBottom(const CommentParts& p) {
    int b = p.photo.bottom;
    const RECT* r[] = { &p.text, &p.more, &p.likes, &p.like, &p.reply, &p.replies };
    for (int i = 0; i < 6; i++) if (r[i]->bottom > b) b = r[i]->bottom;
    return b + S(8);
}

// The lines of the title and three below them, or the picture, whichever is higher.
static int SimilarRow() {
    int text = SideText().y + (TitleLines() + 3) * (g_textHigh + 1) + S(8), picture = SideThumbH() + S(10);
    return text > picture ? text : picture;
}

// Works out how high the comments are in a window, and where each of them is. Returns how high all are together. The
// texts are only measured again if the width has changed.
static int MeasureComments(HWND window, int w) {
    Sized as(CONTENT);
    static int measuredWidth, all;
    if (g_sideMeasured && measuredWidth == w) return all;
    HDC dc = GetDC(window);
    int state = SaveDC(dc), y = 0;
    SelectObject(dc, g_font);
    for (size_t i = 0; i < g_comments.size(); i++) {
        Comment& c = g_comments[i];
        if (!c.id.empty() && (!c.lines || measuredWidth != w)) {
            CommentParts p = PartsOf(dc, c, w);
            RECT r = { 0, 0, p.name.right - p.name.left, 0 };
            SelectObject(dc, g_font);
            g_textH = TextHeight(dc);
            int line = CommentLine(c);
            if (HasEmoji(c.text)) DrawRich(dc, c.text, &r, DT_WORDBREAK | DT_CALCRECT, line);
            else DrawTextW(dc, c.text.c_str(), -1, &r, DT_WORDBREAK | DT_NOPREFIX | DT_EDITCONTROL | DT_CALCRECT);
            c.lines = (r.bottom + line - 1) / line;
            if (c.lines < 1) c.lines = 1;
        }
        c.y = y;
        c.h = PartsBottom(PartsOf(dc, c, w));
        y += c.h;
    }
    RestoreDC(dc, state);
    ReleaseDC(window, dc);
    measuredWidth = w;
    g_sideMeasured = 1;
    return all = y;
}

static void MeasureSide() {
    Sized as(CONTENT);
    int w = SideWidth();
    static int thumb;
    if (ShowsNext() && thumb != SideThumbW()) {
        thumb = SideThumbW();
        for (size_t i = 0; i < g_next.size(); i++) FreePicture(&g_next[i].thumb);
    }
    if (ShowsNext()) { FillNext(); g_sideAll = S(8) + (int)g_next.size() * SimilarRow(); return; }
    if (g_sideMode == SIDE_INFO) { g_sideAll = MeasureInfo(w); return; }
    if (g_sideMode == SIDE_CHAT) { g_sideAll = w < S(100) ? 0 : MeasureChat(w); return; }
    if (g_sideMode != SIDE_COMMENTS || w < S(100)) { g_sideAll = 0; return; }
    g_sideAll = MeasureComments(g_sideList, w);
}

static void WantSidePicture(Picture* p) {
    size_t slash = p->url.find('/', 8);
    if (p->state != PIC_NONE) return;
    if (p->url.compare(0, 8, "https://") != 0 || slash == std::string::npos) { p->state = PIC_FAILED; return; }
    p->state = PIC_ASKED;
    // Someone who comments twice needs one picture only.
    for (size_t i = 0; i < g_comments.size() + g_chat.size(); i++) {
        Picture* o = i < g_comments.size() ? &g_comments[i].photo : &g_chat[i - g_comments.size()].photo;
        if (o == p || o->url != p->url) continue;
        if (o->state == PIC_ASKED) return;
        if (o->state == PIC_HERE) { p->data = o->data; p->state = PIC_HERE; return; }
    }
    SideAsk* a = NewSide(FETCH_SIDE_PICTURE, VideoAsk());
    a->url = p->url;
    Fetch* f = new Fetch;
    f->kind = FETCH_SIDE_PICTURE;
    f->list = g_sideSerial;
    f->item = 0;
    f->host = p->url.substr(8, slash - 8);
    f->path = p->url.substr(slash);
    f->side = a;
    Ask(f, false);
}

// Fetches what is on screen or just below, and lets go of unpacked pictures that are far away.
static void WantPagePictures();
static void WantPanel();
static void WantSide() {
    if (!g_playerView || (g_sideMode == SIDE_NONE && !PageOn())) return;
    DropSidePictures();
    WantPagePictures();
    WantPanel();
}

// The same for the comments alone. top: what of them is at the upper edge of the window, which is high.
static void WantComments(int top, int high, int all) {
    Sized as(CONTENT);
    int bottom = top + high, soon = bottom + (g_smooth ? S(360) : S(120));
    for (size_t i = 0; i < g_comments.size(); i++) {
        Comment& c = g_comments[i];
        if (c.y + c.h < top - high || c.y > bottom + high) FreePicture(&c.photo);
        if (c.y + c.h >= top && c.y < soon && !c.id.empty()) WantSidePicture(&c.photo);
    }
    if (bottom + S(200) > all && !g_commentsMore.empty() && g_comments.size() < MOST_COMMENTS) AskComments(g_commentsMore);
}

static void WantPanel() {
    Sized as(CONTENT);
    if (g_sideMode == SIDE_NONE) return;
    RECT rc;
    GetClientRect(g_sideList, &rc);
    int top = g_sideScroll, bottom = g_sideScroll + rc.bottom, soon = bottom + (g_smooth ? S(360) : S(120));
    if (g_smooth) SetTimer(g_sideList, TIMER_AHEAD, 30, NULL);
    if (ShowsNext()) {
        for (size_t i = 0; i < g_next.size(); i++) {
            int y = S(8) + (int)i * SimilarRow();
            if (y + SideThumbH() < top - rc.bottom || y > bottom + rc.bottom) FreePicture(&g_next[i].thumb);
            if (y + SideThumbH() >= top && y < soon) WantSidePicture(&g_next[i].thumb);
        }
        if (InList()) return;
        if (bottom + S(200) > g_sideAll && !g_similarMore.empty() && !g_similarAsked && g_similar.size() < MOST_SIMILAR) {
            g_similarAsked = true;
            QueueSide(NewSide(FETCH_SIMILAR, SimilarAsk(g_similarMore)));
        }
        AskEnd();
        return;
    }
    if (g_sideMode == SIDE_INFO) {
        for (size_t i = 0; g_watchHere && i < g_infoOwners.size(); i++) WantSidePicture(&g_infoOwners[i].photo);
        if (g_watchHere && g_watch.description.empty() && !g_aboutAsked && g_sideError.empty()) {
            g_aboutAsked = true;
            QueueSide(NewSide(FETCH_DESCRIPTION, DescriptionAsk(ToUtf8(g_sideVideo))));
        }
        return;
    }
    if (g_sideMode == SIDE_CHAT) {
        for (size_t i = 0; i < g_chat.size(); i++) {
            ChatLine& l = g_chat[i];
            if (l.y + l.h < top - rc.bottom || l.y > bottom + rc.bottom) FreePicture(&l.photo);
            if (l.y + l.h < top || l.y >= bottom || l.name.empty() || l.photo.state != PIC_NONE) continue;
            WantSidePicture(&l.photo);
            if (l.photo.state == PIC_HERE) InvalidateChat(l.y, l.y + l.h);     // taken from another message
        }
        return;
    }
    WantComments(top, rc.bottom, g_sideAll);
}

static void DrawSide(HDC dc, HDC mem, const RECT& c);
static void DrawPage(HDC dc, HDC mem, const RECT& c);          // see page.h

// Unpacks the pictures that are about to come into view, see UnpackAhead.
static void SideAhead() {
    Sized as(CONTENT);
    KillTimer(g_sideList, TIMER_AHEAD);
    if (!(g_smooth || g_refit) || !g_sideList || (!ShowsNext() && g_sideMode != SIDE_COMMENTS)) return;
    RECT rc;
    GetClientRect(g_sideList, &rc);
    int top = g_sideScroll - S(300), bottom = g_sideScroll + rc.bottom + S(400);
    bool similar = ShowsNext();
    for (size_t i = 0; i < (similar ? g_next.size() : g_comments.size()); i++) {
        int y = similar ? S(8) + (int)i * SimilarRow() : g_comments[i].y, h = similar ? SideThumbH() : g_comments[i].h;
        Picture* p = similar ? &g_next[i].thumb : &g_comments[i].photo;
        int a = !similar && g_comments[i].depth ? (int)SMALL_AVATAR : (int)AVATAR;
        if (y + h < top || y > bottom || p->state != PIC_HERE || Fits(p, similar ? SideThumbW() : a)) continue;
        bool here = similar ? Unpacked(p, SideThumbW(), SideThumbH(), S(6), ColorOf(SHADE_PAGE))
                            : Unpacked(p, a, a, a / 2, ColorOf(SHADE_PAGE));
        if (!here && !g_unpacked) return;
        if (!here || !p->grey) continue;
        p->grey = false;
        RECT r = { 0, y - g_sideScroll, rc.right, y + h - g_sideScroll };
        RedrawPart(&g_sideGlide, g_sideList, r, BrushOf(SHADE_PAGE), DrawSide);
    }
}

// The same for the comments on the page.
static void PageAhead() {
    Sized as(CONTENT);
    KillTimer(g_pageList, TIMER_AHEAD);
    if (!(g_smooth || g_refit) || !PageOn()) return;
    RECT rc;
    GetClientRect(g_pageList, &rc);
    int top = g_pageScroll - g_pageComments - S(300), bottom = top + rc.bottom + S(700);
    for (size_t i = 0; i < g_comments.size(); i++) {
        Comment& c = g_comments[i];
        int a = c.depth ? (int)SMALL_AVATAR : (int)AVATAR;
        if (c.y + c.h < top || c.y > bottom || c.photo.state != PIC_HERE || Fits(&c.photo, a)) continue;
        bool here = Unpacked(&c.photo, a, a, a / 2, ColorOf(SHADE_PAGE));
        if (!here && !g_unpacked) return;
        if (!here || !c.photo.grey) continue;
        c.photo.grey = false;
        RECT r = { 0, c.y + g_pageComments - g_pageScroll, rc.right, c.y + c.h + g_pageComments - g_pageScroll };
        RedrawPart(&g_pageGlide, g_pageList, r, BrushOf(SHADE_PAGE), DrawPage);
    }
}

static void OnUnpacked(Unpacking* u) {
    g_unpacking = false;
    g_unpacked = u;
    g_spent.unpack += u->took;
    g_spent.unpacked++;
    for (int i = 0; i < 2 && !g_unpacking; i++) {      // the second time for those before the one that was ready
        if (!g_playerView) UnpackAhead(); else { SideAhead(); if (!g_unpacking) PageAhead(); }
        if (!g_unpacked) continue;
        DeleteObject(g_unpacked->bitmap);      // its picture has gone in the meantime
        delete g_unpacked;
        g_unpacked = NULL;
    }
}

// Room below the last entry for the line that says what is going on. The chat only has one now and then.
static int SideRoom() { return g_sideMode == SIDE_CHAT && g_sideError.empty() && ChatPanelNote().empty() ? S(4) : S(44); }

static void DrawSide(HDC dc, HDC mem, const RECT& c);

static void ScrollSide(int y) {
    Sized as(CONTENT);
    RECT rc;
    GetClientRect(g_sideList, &rc);
    int all = g_sideAll + SideRoom();
    if (y > all - rc.bottom) y = all - rc.bottom;
    if (y < 0) y = 0;
    SCROLLINFO si;
    ZeroMemory(&si, sizeof si);
    si.cbSize = sizeof si;
    si.fMask = SIF_RANGE | SIF_PAGE | SIF_POS | SIF_DISABLENOSCROLL;
    si.nMax = all - 1;
    si.nPage = rc.bottom;
    si.nPos = y;
    SetBar(&g_sideGlide, g_sideList, si);
    int d = g_sideScroll - y;
    if (d) UpdateWindow(g_sideList);      // what is still to be drawn would not move along
    DrawAhead(g_sideList, &g_sideGlide, y, BrushOf(SHADE_PAGE), DrawSide);
    g_sideScroll = y;
    ChatScrolled((g_sideGlide.on ? g_sideGlide.to : y) >= all - rc.bottom - S(12));
    LONGLONG start = Micros();
    if (d) MoveRows(g_sideList, d, g_sideGlide.on);
    g_spent.move += (int)(Micros() - start);
    // On the way it is enough to ask for pictures now and then.
    if (!g_sideGlide.on || y / S(60) != (y + d) / S(60)) WantSide();
    if (d) UpdateWindow(g_sideList);
}

// Moves the panel from where it is, or is on its way to.
static void SideBy(int d) {
    Sized as(CONTENT);
    RECT rc;
    GetClientRect(g_sideList, &rc);
    GlideTo(&g_sideGlide, GlideEnd(g_sideGlide) + d, g_sideAll + SideRoom() - rc.bottom);
}

// The contents, the width or the kind of the panel are new.
static void SideChanged() {
    Sized as(CONTENT);
    PageChanged();
    if (!g_side || g_sideMode == SIDE_NONE) return;
    Str title = g_sideMode == SIDE_INFO ? L"About this video" :
                g_sideMode == SIDE_CHAT ? L"Live chat" : ShowsNext() ? L"Up next" : L"Comments";
    if (g_sideMode == SIDE_COMMENTS && !g_watch.count.empty()) title += L"  (" + FromUtf8(g_watch.count) + L")";
    SetWindowTextW(g_sideTitle, title.c_str());
    EnableWindow(g_sort, !g_watch.newest.empty() && !g_commentsAsked);
    ShowWriting();
    ShowChatWriting();
    ShowInfoButtons();
    MeasureSide();
    ScrollSide(g_sideMode == SIDE_CHAT && g_chatFollow ? g_sideAll : g_sideScroll);
    DrawAgain(&g_sideGlide, g_sideList, NULL);
}

// Puts what is needed for writing at the bottom of the panel. Returns how much room it takes.
static int LayoutWriting(int x, int w, int bottom) {
    int all = High(16) + S(88), top = bottom - all;
    MoveWindow(g_writeText, x + T(10), top + S(5), w - T(20), High(16), TRUE);
    MoveWindow(g_write, x + T(8), bottom - S(81), w - T(16), S(50), TRUE);
    MoveWindow(g_send, x + w - T(100), bottom - S(28), T(92), S(23), TRUE);
    MoveWindow(g_noReply, x + w - T(184), bottom - S(28), T(80), S(23), TRUE);
    return all;
}

static void LayoutSide(int x, int y, int w, int h) {
    bool comments = g_sideMode == SIDE_COMMENTS, chat = g_sideMode == SIDE_CHAT;
    MoveWindow(g_side, x, y, w, h, TRUE);
    MoveWindow(g_sideTitle, T(10), S(9) - (High(18) - S(18)) / 2, w - (comments || chat || ShowsNext() ? T(154) : T(50)), High(18), TRUE);
    MoveWindow(g_sort, w - T(140), S(5), T(102), S(23), TRUE);
    MoveWindow(g_chatAllButton, w - T(144), S(5), T(106), S(23), TRUE);
    MoveWindow(g_playNext, w - T(140), S(5), T(102), S(23), TRUE);
    MoveWindow(g_playOn, T(10), SIDE_HEAD, w - T(20), High(16) + S(4), TRUE);
    HWND n[] = { g_playNext, g_playOn };
    for (int i = 0; i < 2; i++) ShowWindow(n[i], ShowsNext() ? SW_SHOW : SW_HIDE);
    MoveWindow(g_sideClose, w - T(32), S(5), T(24), S(23), TRUE);
    int top = SIDE_HEAD + (ShowsNext() ? High(16) + S(8) : 0);
    if (comments) h -= LayoutWriting(0, w, h);
    if (chat) h -= LayoutChat(w, h);
    HWND t[] = { g_chatText, g_chatWrite, g_chatSend, g_chatAllButton };
    for (int i = 0; i < 4; i++) ShowWindow(t[i], chat ? SW_SHOW : SW_HIDE);
    if (g_sideMode == SIDE_INFO) top += LayoutInfoButtons(top, w);
    for (int i = 0; i < INFO_BUTTONS; i++) ShowWindow(g_infoTools[i], g_sideMode == SIDE_INFO ? SW_SHOW : SW_HIDE);
    ShowWindow(g_sort, comments ? SW_SHOW : SW_HIDE);
    if (!PageOn()) {
        HWND c[] = { g_writeText, g_write, g_send };
        for (int i = 0; i < 3; i++) ShowWindow(c[i], comments ? SW_SHOW : SW_HIDE);
        if (!comments) ShowWindow(g_noReply, SW_HIDE);
    }
    MoveWindow(g_sideList, 0, top, w, h - top, TRUE);
    PlaceChatNote();
}

// The chat takes the place of the comments, or the other way around.
static void SetSideMode(int mode) {
    StopChat();
    g_sideMode = mode;
    g_sideScroll = 0;
    g_sideMeasured = 0;
    g_sideError.clear();
    if (mode == SIDE_CHAT) StartChat();
    Layout();
    SideChanged();
}

// The buttons show which panel is open.
static void MarkPanels() {
    SendMessageW(g_commentsButton, BM_SETCHECK, g_sideMode == SIDE_COMMENTS || g_sideMode == SIDE_CHAT ? BST_CHECKED : BST_UNCHECKED, 0);
    SendMessageW(g_nextButton, BM_SETCHECK, g_sideMode == SIDE_NEXT ? BST_CHECKED : BST_UNCHECKED, 0);
    SendMessageW(g_infoButton, BM_SETCHECK, g_sideMode == SIDE_INFO ? BST_CHECKED : BST_UNCHECKED, 0);
}

static void OpenSide(int mode) {
    if (g_sideMode == mode) mode = SIDE_NONE;
    CardLeave(g_sideList);             // it must have drawn itself before it is a picture that slides
    g_moveSide.again = g_moveSide.on && mode != SIDE_NONE;
    if (!g_animate || !g_playerView) g_panelSlide.on = g_sideLeaving = false;
    else if (!g_sideMode != !mode) { g_sideLeaving = !mode; SlideTo(&g_panelSlide, mode != SIDE_NONE); }
    g_sideMode = mode;
    MarkPanels();
    g_sideScroll = 0;
    g_sideMeasured = 0;
    if (mode == SIDE_NONE) {
        FreeOwnerPhotos();
        DropSidePictures();
        for (size_t i = 0; i < g_next.size(); i++) FreePicture(&g_next[i].thumb);
        if (!PageOn()) for (size_t i = 0; i < g_comments.size(); i++) FreePicture(&g_comments[i].photo);
    }
    if (mode == SIDE_CHAT) StartChat(); else StopChat();
    FillSide();
    Layout();
    SideChanged();
    if (g_playerView) {
        SetFocus(g_video);
        SetTimer(g_main, TIMER_REDRAW, 700, NULL);   // MPlayer needs a moment to follow the new size
    }
}

static void PressSort() {
    if (g_commentsAsked || g_watch.newest.empty()) return;
    g_newest = !g_newest;
    SendMessageW(g_sort, BM_SETCHECK, g_newest ? BST_CHECKED : BST_UNCHECKED, 0);
    ClearComments();
    g_sideScroll = 0;
    if (PageOn()) g_pageScroll = 0;
    g_sideMeasured = 0;
    FillSide();
    SideChanged();
}

// What is said below the comments, or instead of them.
static Str CommentsNote() {
    if (!g_sideError.empty()) return g_sideError + L"  Click here to try again.";
    if (g_watchHere && g_watch.top.empty() && !g_chatWhy.empty()) return g_chatWhy;
    if (g_watchHere && g_watch.top.empty()) return L"This video has no comments, or they are turned off.";
    if (!g_commentsHere || g_commentsAsked) return L"Loading...";
    return g_comments.empty() ? Str(L"No comments yet.") : Str();
}

// What is said below the last entry, or instead of the entries.
static Str SideNote() {
    if (ShowsNext()) return NextNote();
    if (!g_sideError.empty()) return g_sideError + L"  Click here to try again.";
    if (g_sideMode == SIDE_INFO) {
        if (!g_watchHere) return L"Loading...";
        if (g_watch.description.empty() && g_aboutAsked && !g_aboutHere) return L"Loading...";
        return g_watch.description.empty() ? Str(L"This video has no description.") : Str();
    }
    if (g_sideMode == SIDE_CHAT) return ChatPanelNote();
    return CommentsNote();
}

// Where a video from the queue has its Remove, counted from the top of its row.
static RECT RemoveSpot() {
    POINT t = SideText();
    RECT r = { t.x, t.y + (TitleLines() + 2) * g_lineH, t.x + S(60), t.y + (TitleLines() + 3) * g_lineH };
    return r;
}

static void DrawSimilar(HDC dc, HDC mem, int i, int y, int w) {
    Video& v = g_next[i];
    int row = y;
    DrawPicture(dc, mem, &v.thumb, S(8), y, SideThumbW(), SideThumbH(), S(6), ColorOf(SHADE_PAGE), g_sideGlide.on || Refits(&v.thumb, SideThumbW()));
    if (!v.duration.empty()) DrawLength(dc, v.duration, S(8) + SideThumbW(), y + SideThumbH() - (WatchedPercent(v) ? S(4) : 0));
    DrawWatched(dc, v, S(8), y + SideThumbH(), SideThumbW());
    int x = SideText().x, room = w - x - S(6);
    y += SideText().y;
    SetTextColor(dc, ColorOf(SHADE_TEXT));
    SelectObject(dc, g_bold);
    int lines = (WrappedHeight(dc, v.title, room) + g_lineH - 2) / (g_lineH - 1);
    lines = lines < 1 ? 1 : lines > TitleLines() ? TitleLines() : lines;
    Text(dc, v.title, x, y, room, lines * g_lineH, DT_WORDBREAK | DT_EDITCONTROL);
    y += lines * g_lineH + S(2);
    SelectObject(dc, g_font);
    SetTextColor(dc, ColorOf(SHADE_GREY));
    Text(dc, v.channel, x, y, room, g_lineH, DT_SINGLELINE);
    bool queued = (size_t)i < g_nextQueued;
    Text(dc, queued ? Str(L"In the queue") : InList() ? g_listName : v.views, x, y + g_lineH, room, g_lineH, DT_SINGLELINE);
    if (queued) {
        RECT r = RemoveSpot();
        SelectObject(dc, g_bold);
        SetTextColor(dc, ColorOf(SHADE_LINK));
        Text(dc, L"Remove", r.left, row + r.top, r.right - r.left, r.bottom - r.top, DT_SINGLELINE);
    } else if (!InList()) Text(dc, v.age, x, y + 2 * g_lineH, room, g_lineH, DT_SINGLELINE);
}

static void DrawPart(HDC dc, const Str& s, const RECT& r, HFONT font, COLORREF color, UINT flags = DT_SINGLELINE) {
    SelectObject(dc, font);
    SetTextColor(dc, color);
    Text(dc, s, r.left, r.top, r.right - r.left, r.bottom - r.top, flags);
}

static void DrawComment(HDC dc, HDC mem, Comment& c, int y, int w) {
    CommentParts p = PartsOf(dc, c, w);
    RECT* all[] = { &p.photo, &p.name, &p.text, &p.more, &p.likes, &p.like, &p.reply, &p.replies };
    for (int i = 0; i < 8; i++) OffsetRect(all[i], 0, y);
    COLORREF dark = ColorOf(SHADE_TEXT), grey = ColorOf(SHADE_GREY), link = ColorOf(SHADE_LINK);
    if (!c.id.empty()) {
        int a = p.photo.right - p.photo.left;
        DrawPicture(dc, mem, &c.photo, p.photo.left, p.photo.top, a, a, a / 2, ColorOf(SHADE_PAGE), g_sideGlide.on || g_pageGlide.on || Refits(&c.photo, a));
        if (!c.badge.empty()) {
            RECT b = p.name;
            OffsetRect(&b, 0, -g_lineH);
            DrawPart(dc, c.badge, b, g_font, grey);
        }
        SelectObject(dc, g_font);
        SIZE age, name;
        GetTextExtentPoint32W(dc, c.age.c_str(), (int)c.age.size(), &age);
        SelectObject(dc, g_bold);
        GetTextExtentPoint32W(dc, c.name.c_str(), (int)c.name.size(), &name);
        RECT n = p.name;
        if (n.left + name.cx + S(8) + age.cx < n.right) n.right = n.left + name.cx + S(2); else n.right -= age.cx + S(8);
        DrawPart(dc, c.name, n, g_bold, dark);
        n.left = n.right + S(6);
        n.right = p.name.right;
        DrawPart(dc, c.age, n, g_font, grey);
        // Every line must be drawn at the height that it was given room for.
        SelectObject(dc, g_font);
        SetTextColor(dc, dark);
        RECT t = p.text;
        if (HasEmoji(c.text)) {
            SaveDC(dc);                // a shortened text ends with the last line that has room
            IntersectClipRect(dc, t.left, t.top, t.right, t.bottom);
            DrawRich(dc, c.text, &t, DT_WORDBREAK, CommentLine(c));
            RestoreDC(dc, -1);
        } else DrawTextW(dc, c.text.c_str(), -1, &t, DT_WORDBREAK | DT_NOPREFIX | DT_EDITCONTROL);
        if (p.more.bottom > p.more.top) DrawPart(dc, L"Read more", p.more, g_bold, grey);
        if (!c.likes.empty()) DrawPart(dc, c.likes + (c.likes == L"1" ? L" like" : L" likes"), p.likes, g_font, grey);
        if (p.like.right) DrawPart(dc, c.liked ? L"Liked" : L"Like", p.like, g_bold, c.liked ? link : grey);
        if (p.reply.right) DrawPart(dc, L"Reply", p.reply, g_bold, grey);
    }
    if (p.replies.right) DrawPart(dc, RepliesText(c), p.replies, g_bold, link);
}

static void DrawSide(HDC dc, HDC mem, const RECT& c) {
    int width = SideWidth();
    if (ShowsNext()) {
        for (int i = 0; i < (int)g_next.size(); i++) {
            int y = S(8) + i * SimilarRow() - g_sideScroll;
            if (y < c.bottom && y + SimilarRow() > c.top) DrawSimilar(dc, mem, i, y, width);
        }
    } else if (g_sideMode == SIDE_INFO) DrawInfo(dc, mem, width, c, -g_sideScroll);
    else if (g_sideMode == SIDE_CHAT) for (size_t i = 0; i < g_chat.size(); i++) {
        int y = g_chat[i].y - g_sideScroll;
        if (y < c.bottom && y + g_chat[i].h > c.top) DrawChatLine(dc, mem, g_chat[i], y, width);
    }
    else for (size_t i = 0; i < g_comments.size(); i++) {
        Comment& k = g_comments[i];
        int y = k.y - g_sideScroll;
        if (y < c.bottom && y + k.h > c.top) DrawComment(dc, mem, k, y, width);
    }
    SelectObject(dc, g_font);
    SetTextColor(dc, ColorOf(SHADE_GREY));
    Text(dc, SideNote(), S(10), g_sideAll - g_sideScroll + S(6), width - S(20), S(60), DT_WORDBREAK);
}

static bool SideGoes() { return g_sideMode == SIDE_NONE && g_sideLeaving; }

static void PaintSide() {
    if (g_sideMode == SIDE_NONE) ValidateRect(g_sideList, NULL);      // it is sliding out, with what was in it
    else PaintList(g_sideList, &g_sideGlide, BrushOf(SHADE_PAGE), DrawSide);
}

// Finds what is at a point of the comments, counted from the first one. See SideAt.
static bool CommentsAt(HWND window, int x, int y, int w, bool press) {
    for (size_t i = 0; i < g_comments.size(); i++) {
        Comment& c = g_comments[i];
        if (y < c.y || y >= c.y + c.h) continue;
        HDC dc = GetDC(window);
        int state = SaveDC(dc);
        CommentParts p = PartsOf(dc, c, w);
        SIZE nameWidth;
        SelectObject(dc, g_bold);
        GetTextExtentPoint32W(dc, c.name.c_str(), (int)c.name.size(), &nameWidth);
        RestoreDC(dc, state);
        ReleaseDC(window, dc);
        POINT at = { x, y - c.y };
        // The name is all that YouTube says about who wrote it.
        RECT name = p.name;
        if (name.left + nameWidth.cx < name.right) name.right = name.left + nameWidth.cx;
        if (c.name.size() > 1 && c.name[0] == L'@' && (PtInRect(&p.photo, at) || PtInRect(&name, at))) {
            if (press) OpenChannelByHandle(c.name);
            return true;
        }
        if (PtInRect(&p.more, at)) {
            if (press) { c.whole = true; g_sideMeasured = 0; SideChanged(); }
            return true;
        }
        if (PtInRect(&p.like, at)) { if (press) PressCommentLike(i); return true; }
        if (PtInRect(&p.reply, at)) { if (press) ReplyTo(i); return true; }
        if (PtInRect(&p.replies, at)) {
            if (press && c.open) CloseReplies(i);
            else if (press) { if (c.waiting) WantReplies(i); else AskReplies(i); CommentsAgain(); }
            return true;
        }
        return false;
    }
    return false;
}

#include "page.h"

static void CommentsAgain() {
    DrawAgain(&g_sideGlide, g_sideList, NULL);
    if (PageOn()) DrawAgain(&g_pageGlide, g_pageList, NULL);
}

// Finds what is at a point, and does what a click there does if press is set. False if nothing is there.
static bool SideAt(int x, int y, bool press) {
    Sized as(CONTENT);
    y += g_sideScroll;
    if (y >= g_sideAll) {
        if (g_sideError.empty() || (ShowsNext() && InList())) return false;
        if (press) {
            g_sideError.clear();
            if (ShowsNext() && g_watchHere) g_similarMore = g_watch.more;
            if (g_sideMode == SIDE_COMMENTS && g_commentsHere) { ClearComments(); g_sideMeasured = 0; }
            if (g_sideMode == SIDE_CHAT) StartChat();
            if (g_chatMark.empty() && g_chatWhy.empty()) g_chatAsked = false;      // the next tick asks
            FillSide();
            SideChanged();
        }
        return true;
    }
    if (g_sideMode == SIDE_CHAT) return false;     // the messages move, so a click would often hit the wrong one
    if (g_sideMode == SIDE_INFO) return InfoAt(x, y, press);
    if (ShowsNext()) {
        int row = SimilarRow(), i = (y - S(8)) / row;
        if (y < S(8) || i >= (int)g_next.size()) return false;
        RECT r = RemoveSpot();
        POINT at = { x, (y - S(8)) % row };
        Str id = g_next[i].id;                     // the list is made anew by both
        bool remove = (size_t)i < g_nextQueued && PtInRect(&r, at);
        if (!remove && at.y >= row - S(10)) return false;
        if (press) { if (remove) Unqueue(id); else PlayFromPanel(id); }
        return true;
    }
    return CommentsAt(g_sideList, x, y, SideWidth(), press);
}

static LRESULT CALLBACK SideListProc(HWND h, UINT m, WPARAM wp, LPARAM lp) {
    Sized as(CONTENT);
    if (!g_sideList) return DefWindowProcW(h, m, wp, lp);
    RECT rc;
    GetClientRect(h, &rc);
    switch (m) {
    case WM_PAINT: PaintSide(); return 0;
    case WM_ERASEBKGND: return 1;
    case WM_SIZE: SideChanged(); return 0;
    case WM_TIMER:
        if (wp == TIMER_AHEAD) { CardPrepare(g_sideList); SideAhead(); }
        if (wp == TIMER_CHAT) ChatTimer();
        return 0;
    case WM_VSCROLL:
        switch (LOWORD(wp)) {
        case SB_LINEUP: SideBy(-S(40)); break;
        case SB_LINEDOWN: SideBy(S(40)); break;
        case SB_PAGEUP: SideBy(S(40) - rc.bottom); break;
        case SB_PAGEDOWN: SideBy(rc.bottom - S(40)); break;
        case SB_THUMBTRACK: case SB_THUMBPOSITION: ScrollSide(BarTrack(h)); break;
        }
        return 0;
    case WM_MOUSEWHEEL:
        SideBy(WheelWay(&g_sideWheel, wp, S(90)));
        return 0;
    case WM_SETCURSOR:
        if (LOWORD(lp) == HTCLIENT) {
            POINT p;
            GetCursorPos(&p);
            ScreenToClient(h, &p);
            // Some touchpad drivers only scroll a window that has the keyboard and a scroll bar. The keys that are
            // for the video work from here too, see HandleKey.
            if (GetFocus() == g_video) SetFocus(h);
            SetCursor(LoadCursorW(NULL, (LPCWSTR)(SideAt(p.x, p.y, false) ? IDC_HAND : IDC_ARROW)));
            return TRUE;
        }
        break;
    case WM_CONTEXTMENU: {
        POINT p = { GET_X_LPARAM(lp), GET_Y_LPARAM(lp) }, c = p;
        ScreenToClient(h, &c);
        int row = SimilarRow(), y = c.y + g_sideScroll - S(8), i = y / row;
        if (lp != -1 && ShowsNext() && y >= 0 && i < (int)g_next.size() && y % row < SideThumbH())
            VideoMenu(g_next[i], p);
        return 0; }
    case WM_LBUTTONDOWN:
        SetFocus(g_video);             // so that the keys go on working for the video
        SideAt(GET_X_LPARAM(lp), GET_Y_LPARAM(lp), true);
        return 0;
    }
    return DefWindowProcW(h, m, wp, lp);
}

static LRESULT CALLBACK SideProc(HWND h, UINT m, WPARAM wp, LPARAM lp) {
    Sized as(WINDOW);
    if (m == WM_COMMAND || m == WM_DRAWITEM) return SendMessageW(g_main, m, wp, lp);
    if (m == WM_TIMER && wp == TIMER_COPIED) {
        KillTimer(h, TIMER_COPIED);
        SetWindowTextW(g_infoTools[1], L"Copy link");
        PageChanged();
        return 0;
    }
    if (LRESULT brush = ControlColor(m, wp, SHADE_PAGE)) return brush;
    if (m == WM_CTLCOLORSTATIC && (HWND)lp != g_write) {
        SetBkColor((HDC)wp, RGB(255, 255, 255));
        return (LRESULT)GetStockObject(WHITE_BRUSH);
    }
    return DefWindowProcW(h, m, wp, lp);
}

// Whether the video page has Up next beside it is remembered.
static void KeepNext() {
    if (!PageOn() || (g_sideMode != SIDE_NONE) == g_pageNext) return;
    g_pageNext = g_sideMode != SIDE_NONE;
    WritePrivateProfileStringW(L"Window", L"UpNext", g_pageNext ? L"1" : L"0", g_ini.c_str());
}

static void SetBigVideo(bool on);      // see controls.h
static void PressMute();

static bool SideCommand(int id) {
    switch (id) {
    case IDC_LIKE: PressRating(RATE_LIKE); break;
    case IDC_DISLIKE: PressRating(RATE_DISLIKE); break;
    case IDC_COMMENTS: OpenSide(g_chatMark.empty() ? SIDE_COMMENTS : SIDE_CHAT); KeepNext(); return true;
    case IDC_ABOUT: OpenSide(SIDE_INFO); return true;
    case IDC_NEXT: OpenSide(SIDE_NEXT); KeepNext(); return true;
    case IDC_PLAY_NEXT: PressNext(); break;
    case IDC_PLAY_ON: PressPlayOn(); break;
    case IDC_SIDECLOSE: OpenSide(SIDE_NONE); KeepNext(); return true;
    case IDC_PREVIOUS: PressPrevious(); break;
    case IDC_LARGE: SetBigVideo(!g_bigVideo); break;
    case IDC_MUTE: PressMute(); break;
    case IDC_EARLY: SeekTo(g_pos - 10); break;
    case IDC_LATE: SeekTo(g_pos + 10); break;
    case IDC_SORT: PressSort(); break;
    case IDC_SEND: SendComment(); return true;
    case IDC_NOREPLY: CancelReply(); return true;
    case IDC_CHAT_SEND: SendChat(); return true;
    case IDC_CHAT_ALL: PressChatAll(); break;
    case IDC_CHAT_NEW: ToNewestChat(); break;
    case IDC_INFO_SUBSCRIBE: PressInfoSubscribe(); break;
    case IDC_INFO_COPY: CopyInfoLink(); break;
    case IDC_INFO_SAVE: SaveInfoVideo(); break;
    default: return false;
    }
    SetFocus(g_video);
    return true;
}

static bool OverSide(POINT p) {
    HWND at = WindowFromPoint(p);
    return at != g_write && (at == g_side || IsChild(g_side, at));
}

// The page, and what stands around the video on it.
static bool OverPage(POINT p) {
    HWND at = WindowFromPoint(p);
    return at == g_pageList || at == g_watchHead || at == g_headSubscribe;
}

// The wheel scrolls the panel when the pointer is on it. The drivers of old touchpads do not turn a wheel but send
// the messages of one, or of a scroll bar, to the window that has the keyboard, and do not always say where the
// pointer is. So the message loop calls this for the wheel, and the video and the window for whatever reaches them.
static bool SideScrolls(UINT m, WPARAM wp, LPARAM lp) {
    if (!g_playerView || (g_sideMode == SIDE_NONE && !PageOn())) return false;
    POINT p = { GET_X_LPARAM(lp), GET_Y_LPARAM(lp) }, now;
    if (m == WM_VSCROLL && lp) return false;           // from a control, not from a driver
    if (PageOn() && ((m == WM_MOUSEWHEEL && OverPage(p)) || (GetCursorPos(&now) && OverPage(now)))) {
        SendMessageW(g_pageList, m, wp, lp);
        return true;
    }
    if (g_sideMode == SIDE_NONE) return false;
    if (!(m == WM_MOUSEWHEEL && OverSide(p)) && !(GetCursorPos(&now) && OverSide(now))) return false;
    SendMessageW(g_sideList, m, wp, lp);
    return true;
}

static HWND SideChild(const wchar_t* cls, const wchar_t* text, DWORD style, int id, DWORD ex) {
    HWND h = CreateWindowExW(ex, cls, text, WS_CHILD | WS_CLIPSIBLINGS | style, 0, 0, 10, 10, g_side,
                             (HMENU)(INT_PTR)id, g_inst, NULL);
    SendMessageW(h, WM_SETFONT, (WPARAM)g_font, FALSE);
    return h;
}

static void CreateSide() {
    WNDCLASSW wc;
    ZeroMemory(&wc, sizeof wc);
    wc.hInstance = g_inst;
    wc.hCursor = LoadCursorW(NULL, (LPCWSTR)IDC_ARROW);
    wc.lpfnWndProc = SideProc;
    wc.lpszClassName = L"TxpSide";
    wc.hbrBackground = (HBRUSH)GetStockObject(WHITE_BRUSH);
    RegisterClassW(&wc);
    wc.lpfnWndProc = SideListProc;
    wc.lpszClassName = L"TxpSideList";
    wc.hbrBackground = NULL;
    RegisterClassW(&wc);

    DWORD push = BS_CHECKBOX | BS_PUSHLIKE | WS_TABSTOP;
    g_like = Child(L"BUTTON", L"Like", push, IDC_LIKE);
    g_dislike = Child(L"BUTTON", L"Dislike", push, IDC_DISLIKE);
    g_commentsButton = Child(L"BUTTON", L"Comments", push, IDC_COMMENTS);
    g_downloadButton = Child(L"BUTTON", L"Download", WS_TABSTOP, IDC_DOWNLOAD);
    g_nextButton = Child(L"BUTTON", L"Up next", push, IDC_NEXT);
    g_infoButton = Child(L"BUTTON", L"Info", push, IDC_ABOUT);
    g_side = Child(L"TxpSide", L"", WS_CLIPCHILDREN, 0, WS_EX_CONTROLPARENT);
    g_sideTitle = SideChild(L"STATIC", L"", WS_VISIBLE | SS_LEFTNOWORDWRAP | SS_NOPREFIX, 0);
    SendMessageW(g_sideTitle, WM_SETFONT, (WPARAM)g_bold, FALSE);
    g_sort = SideChild(L"BUTTON", L"Newest first", push, IDC_SORT);
    g_playNext = SideChild(L"BUTTON", L"Next video", WS_TABSTOP, IDC_PLAY_NEXT);
    MakePlayOn();
    g_sideClose = SideChild(L"BUTTON", L"X", WS_VISIBLE | WS_TABSTOP, IDC_SIDECLOSE);
    g_writeText = SideChild(L"STATIC", L"", SS_LEFTNOWORDWRAP | SS_ENDELLIPSIS | SS_NOPREFIX, 0);
    g_write = SideChild(L"EDIT", L"", WS_TABSTOP | WS_VSCROLL | ES_MULTILINE | ES_AUTOVSCROLL | ES_WANTRETURN, IDC_WRITE, WS_EX_CLIENTEDGE);
    SendMessageW(g_write, EM_LIMITTEXT, 9000, 0);
    g_noReply = SideChild(L"BUTTON", L"Cancel", WS_TABSTOP, IDC_NOREPLY);
    g_send = SideChild(L"BUTTON", L"Comment", WS_TABSTOP, IDC_SEND);
    g_infoTools[0] = SideChild(L"BUTTON", L"Subscribe", WS_TABSTOP, IDC_INFO_SUBSCRIBE);
    g_infoTools[1] = SideChild(L"BUTTON", L"Copy link", WS_TABSTOP, IDC_INFO_COPY);
    g_infoTools[2] = SideChild(L"BUTTON", L"Add to playlist", WS_TABSTOP, IDC_INFO_SAVE);
    g_chatText = SideChild(L"STATIC", L"", SS_LEFTNOWORDWRAP | SS_ENDELLIPSIS | SS_NOPREFIX, 0);
    g_chatWrite = SideChild(L"EDIT", L"", WS_TABSTOP | ES_AUTOHSCROLL, IDC_CHAT_WRITE, WS_EX_CLIENTEDGE);
    SendMessageW(g_chatWrite, EM_LIMITTEXT, 200, 0);       // YouTube takes no more
    g_chatSend = SideChild(L"BUTTON", L"Send", WS_TABSTOP, IDC_CHAT_SEND);
    g_chatNew = SideChild(L"BUTTON", L"Newest messages", WS_TABSTOP, IDC_CHAT_NEW);
    g_chatAllButton = SideChild(L"BUTTON", L"All messages", push, IDC_CHAT_ALL);
    g_sideList = SideChild(L"TxpSideList", L"", WS_VISIBLE | WS_VSCROLL, 0);
    CreatePage();
}
