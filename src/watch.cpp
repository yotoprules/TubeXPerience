#include <windows.h>
#include "json.h"
#include "watch.h"

#define REPLIES "detailViewEndpoint.showEngagementPanelEndpoint.engagementPanel.engagementPanelSectionListRenderer." \
    "content.sectionListRenderer.contents.itemSectionRenderer.continuations.reloadContinuationData.continuation"
// YouTube says twice whether the account likes the video: at the button, and apart from it. The second one counts,
// see SUBSCRIBED for the same with subscriptions.
#define LIKE_STATE "transportControls.transportControlsRenderer.buttons.button.likeButtonRenderer(likeStatus,likeStatusEntityKey," \
    "likeCommand,dislikeNavigationEndpoint),frameworkUpdates.entityBatchUpdate.mutations.payload.likeStatusEntity," \
    "responseContext.serviceTrackingParams"
#define COMMENT "commentRenderer(commentId,authorText,authorThumbnail.thumbnails.url,contentText(simpleText,runs.text)," \
    "publishedTimeText,voteCount.simpleText,isLiked,replyCount,pinnedCommentBadge.pinnedCommentBadgeRenderer.label," REPLIES ")"

static std::string Quoted(const std::string& s) {
    std::string r = "\"";
    for (size_t i = 0; i < s.size(); i++) {
        if (s[i] == '\n') { r += "\\n"; continue; }
        if (s[i] == '\t') { r += "\\t"; continue; }
        if (s[i] == '"' || s[i] == '\\') r += '\\';
        if ((unsigned char)s[i] >= 32) r += s[i];
    }
    return r + "\"";
}

VideoAsk WatchAsk(const std::string& video) {
    VideoAsk a;
    a.path = "next";
    a.what = "\"videoId\":" + Quoted(video);
    a.mask = "contents.singleColumnWatchNextResults.pivot.sectionListRenderer" SHELVES ","
        LIKE_STATE ","
        "engagementPanels.engagementPanelSectionListRenderer(panelIdentifier,identifier.tag,"
        "header(engagementPanelTitleHeaderRenderer(contextualInfo,menu.sortFilterSubMenuRenderer.subMenuItems."
        "continuation.reloadContinuationData.continuation),"
        "overlayPanelHeaderRenderer(image.thumbnails.url,title(simpleText,runs.text),subtitle(simpleText,runs.text))),"
        "content(sectionListRenderer.contents.itemSectionRenderer.continuations.reloadContinuationData.continuation,"
        "itemSectionRenderer.contents." SUBSCRIBE_BUTTON ","
        "structuredDescriptionContentRenderer.items(videoDescriptionHeaderRenderer(title(simpleText,runs.text),"
        "views.simpleText,publishDate.simpleText,factoid.factoidRenderer.accessibilityText),"
        "expandableVideoDescriptionBodyRenderer.descriptionBodyText(simpleText,runs.text)))),"
        "contents.singleColumnWatchNextResults.results.results.contents.itemSectionRenderer.contents.videoMetadataRenderer."
        "owner.videoOwnerRenderer(title(simpleText,runs.text),thumbnail.thumbnails.url,subscriberCountText.simpleText,"
        "navigationEndpoint.browseEndpoint.browseId,subscribeButton." SUBSCRIBE_BUTTON "),"
        SUBSCRIBED;
    return a;
}

VideoAsk SimilarAsk(const std::string& more) {
    VideoAsk a;
    a.path = "next";
    a.what = "\"continuation\":" + Quoted(more);
    a.mask = "continuationContents.sectionListContinuation" SHELVES;
    return a;
}

VideoAsk EndAsk(const std::string& video) {
    VideoAsk a;
    a.path = "next";
    a.what = "\"videoId\":" + Quoted(video);
    a.mask = "playerOverlays.playerOverlayRenderer.endScreen.watchNextEndScreenRenderer.results.endScreenVideoRenderer("
        "videoId,title(simpleText,runs.text),shortBylineText.runs(text,navigationEndpoint.browseEndpoint.browseId),"
        "lengthText(simpleText,runs.text),shortViewCountText(simpleText,runs.text),publishedTimeText(simpleText,runs.text))";
    a.web = a.embed = true;
    return a;
}

VideoAsk DescriptionAsk(const std::string& video) {
    VideoAsk a;
    a.path = "player";
    a.what = "\"videoId\":" + Quoted(video);
    a.mask = "videoDetails.shortDescription";      // the whole one, in spite of its name
    a.web = true;
    return a;
}

std::string ReadDescriptionText(const std::string& json) {
    return JsonString(JsonGet(JsonGet(json.c_str(), "videoDetails"), "shortDescription"), true);
}

VideoAsk CommentsAsk(const std::string& mark) {
    VideoAsk a;
    a.path = "next";
    a.what = "\"continuation\":" + Quoted(mark);
    a.mask = "continuationContents.itemSectionContinuation(continuations,contents(" COMMENT
        ",commentThreadRenderer.comment." COMMENT "))";
    return a;
}

VideoAsk LikeStateAsk(const std::string& video) {
    VideoAsk a;
    a.path = "next";
    a.what = "\"videoId\":" + Quoted(video);
    a.mask = LIKE_STATE;
    return a;
}

VideoAsk RateAsk(const std::string& video, Rating rating, const LikeState& state) {
    VideoAsk a;
    a.path = rating == RATE_LIKE ? "like/like" : rating == RATE_DISLIKE ? "like/dislike" : "like/removelike";
    a.what = "\"target\":{\"videoId\":" + Quoted(video) + "}";
    const std::string& params = rating == RATE_LIKE ? state.like : rating == RATE_DISLIKE ? state.dislike : state.remove;
    if (!params.empty())
        a.what += std::string(rating == RATE_LIKE ? ",\"likeParams\":" : rating == RATE_DISLIKE ? ",\"dislikeParams\":" :
                              ",\"removeLikeParams\":") + Quoted(params);
    return a;
}

// The first text of this name in the part of the answer that starts at p, however deep.
static std::string Within(const char* p, const char* name) {
    if (!p) return std::string();
    std::string mark = std::string("\"") + name + "\":";
    const char *end = JsonSkip(p), *at = strstr(p, mark.c_str());
    return at && at < end ? JsonString(JsonBlank(at + mark.size())) : std::string();
}

static bool ReadStatus(const std::string& s, Rating* rating) {
    if (s != "LIKE" && s != "DISLIKE" && s != "INDIFFERENT") return false;
    *rating = s == "LIKE" ? RATE_LIKE : s == "DISLIKE" ? RATE_DISLIKE : RATE_NONE;
    return true;
}

LikeState ReadLikeState(const std::string& json) {
    LikeState l;
    const char* p = json.c_str();
    std::string button, apart, key;
    const char* b = JsonFirst(JsonGet(JsonGet(JsonGet(p, "transportControls"), "transportControlsRenderer"), "buttons"));
    for (; b; b = JsonNext(b)) {
        const char* r = JsonGet(JsonGet(b, "button"), "likeButtonRenderer");
        if (!r) continue;
        button = JsonString(JsonGet(r, "likeStatus"));
        key = JsonString(JsonGet(r, "likeStatusEntityKey"));
        l.like = Within(r, "likeParams");
        l.dislike = Within(r, "dislikeParams");
        l.remove = Within(r, "removeLikeParams");
        break;
    }
    const char* m = JsonFirst(JsonGet(JsonGet(JsonGet(p, "frameworkUpdates"), "entityBatchUpdate"), "mutations"));
    for (; m; m = JsonNext(m)) {
        const char* e = JsonGet(JsonGet(m, "payload"), "likeStatusEntity");
        if (e && (key.empty() || JsonString(JsonGet(e, "key")) == key)) apart = JsonString(JsonGet(e, "likeStatus"));
    }
    l.known = ReadStatus(button, &l.rating);
    if (ReadStatus(apart, &l.rating)) l.known = true;
    l.said = "button " + (button.empty() ? "nothing" : button) + ", apart " + (apart.empty() ? "nothing" : apart);
    return l;
}

// YouTube wants to know what is commented on in the form of a small protobuf message, in Base64.
void Field(std::string* m, int number, const std::string& s) {
    *m += (char)(number << 3 | 2);
    *m += (char)s.size();              // always below 128 here
    *m += s;
}

std::string Base64(const std::string& s) {
    static const char set[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    std::string r;
    for (size_t i = 0; i < s.size(); i += 3) {
        unsigned v = 0;
        for (size_t k = 0; k < 3; k++) v = v << 8 | (i + k < s.size() ? (unsigned char)s[i + k] : 0);
        for (size_t k = 0; k < 4; k++) {
            if (i + k > s.size()) r += "%3D";
            else {
                char c = set[v >> (18 - 6 * k) & 63];
                if (c == '+') r += "%2B"; else if (c == '/') r += "%2F"; else r += c;
            }
        }
    }
    return r;
}

VideoAsk WriteAsk(const std::string& video, const std::string& parent, const std::string& text) {
    std::string m;
    Field(&m, 2, video);
    if (!parent.empty()) Field(&m, 4, parent);
    Field(&m, 5, std::string("\x08\x00", 2));
    m += "\x50\x07";                   // field 10 is 7: written on the page of the video
    VideoAsk a;
    a.path = parent.empty() ? "comment/create_comment" : "comment/create_comment_reply";
    a.what = "\"commentText\":" + Quoted(text) +
             (parent.empty() ? ",\"createCommentParams\":" : ",\"createReplyParams\":") + Quoted(Base64(m));
    return a;
}

static std::string Reload(const char* p) {
    return JsonString(JsonGet(JsonGet(p, "reloadContinuationData"), "continuation"));
}

static std::string Next(const char* list) {
    return JsonString(JsonGet(JsonGet(JsonFirst(JsonGet(list, "continuations")), "nextContinuationData"), "continuation"));
}

// The mark in the first section of a panel.
static std::string PanelMark(const char* panel) {
    const char* s = JsonGet(JsonGet(JsonGet(panel, "content"), "sectionListRenderer"), "contents");
    return Reload(JsonFirst(JsonGet(JsonGet(JsonFirst(s), "itemSectionRenderer"), "continuations")));
}

// The title, the numbers and the description, which are in a panel of their own.
static void ReadDescription(const char* panel, WatchInfo* w) {
    const char* i = JsonFirst(JsonGet(JsonGet(JsonGet(panel, "content"), "structuredDescriptionContentRenderer"), "items"));
    for (; i; i = JsonNext(i)) {
        const char* h = JsonGet(i, "videoDescriptionHeaderRenderer");
        if (h) {
            w->title = JsonText(JsonGet(h, "title"));
            w->views = JsonText(JsonGet(h, "views"));
            w->date = JsonText(JsonGet(h, "publishDate"));
            for (const char* n = JsonFirst(JsonGet(h, "factoid")); n; n = JsonNext(n)) {
                std::string s = JsonString(JsonGet(JsonGet(n, "factoidRenderer"), "accessibilityText"));
                if (s.size() > 5 && s.find(" like") != std::string::npos) w->likes = s;
            }
        }
        const char* b = JsonGet(JsonGet(i, "expandableVideoDescriptionBodyRenderer"), "descriptionBodyText");
        if (b) w->description = JsonText(b, true);
        // YouTube says this of age-restricted videos, but see DescriptionAsk.
        if (w->description.find("description isn't available") < 3 && w->description.size() < 60) w->description.clear();
    }
}

static std::string FirstPhoto(const char* p) {
    return JsonString(JsonGet(JsonFirst(JsonGet(p, "thumbnails")), "url"));
}

static void ReadOwner(const char* p, WatchInfo* w) {
    const char* s = JsonFirst(JsonGet(JsonGet(JsonGet(JsonGet(JsonGet(p, "contents"), "singleColumnWatchNextResults"),
                                                      "results"), "results"), "contents"));
    for (; s; s = JsonNext(s))
        for (const char* i = JsonFirst(JsonGet(JsonGet(s, "itemSectionRenderer"), "contents")); i; i = JsonNext(i)) {
            const char* o = JsonGet(JsonGet(JsonGet(i, "videoMetadataRenderer"), "owner"), "videoOwnerRenderer");
            if (!o) continue;
            Owner n;
            n.name = JsonText(JsonGet(o, "title"));
            n.photo = FirstPhoto(JsonGet(o, "thumbnail"));
            n.subscribers = JsonText(JsonGet(o, "subscriberCountText"));
            n.id = JsonString(JsonGet(JsonGet(JsonGet(o, "navigationEndpoint"), "browseEndpoint"), "browseId"));
            ReadSubscribeButton(JsonGet(JsonGet(o, "subscribeButton"), "subscribeButtonRenderer"), &n.sub);
            w->owners.push_back(n);
            return;
        }
}

// A video of several channels has "A and B" as its owner, without a picture or a channel to go to.
// Each of them has a panel of its own instead, "channel-actions-panel-UC...".
static void ReadOwners(const char* p, WatchInfo* w) {
    static const char mark[] = "channel-actions-panel-";
    if (!w->owners.empty() && !w->owners[0].id.empty()) return;
    std::vector<Owner> all;
    for (const char* e = JsonFirst(JsonGet(p, "engagementPanels")); e; e = JsonNext(e)) {
        const char* panel = JsonGet(e, "engagementPanelSectionListRenderer");
        std::string tag = JsonString(JsonGet(JsonGet(panel, "identifier"), "tag"));
        const char* h = JsonGet(JsonGet(panel, "header"), "overlayPanelHeaderRenderer");
        if (!h || tag.compare(0, sizeof mark - 1, mark) != 0) continue;
        Owner n;
        n.id = tag.substr(sizeof mark - 1);
        n.name = JsonText(JsonGet(h, "title"));
        n.photo = FirstPhoto(JsonGet(h, "image"));
        n.subscribers = JsonText(JsonGet(h, "subtitle"));      // "@name \xC2\xB7 167K subscribers"
        size_t dot = n.subscribers.rfind("\xC2\xB7 ");
        if (dot != std::string::npos) n.subscribers.erase(0, dot + 3);
        const char* c = JsonFirst(JsonGet(JsonGet(JsonGet(panel, "content"), "itemSectionRenderer"), "contents"));
        for (; c; c = JsonNext(c)) ReadSubscribeButton(JsonGet(c, "subscribeButtonRenderer"), &n.sub);
        if (!n.name.empty()) all.push_back(n);
    }
    if (!all.empty()) w->owners.swap(all);
}

WatchInfo ReadWatch(const std::string& json) {
    WatchInfo w;
    const char* p = json.c_str();
    w.like = ReadLikeState(json);
    ReadOwner(p, &w);
    ReadOwners(p, &w);
    for (size_t i = 0; i < w.owners.size(); i++) {
        int state = w.owners[i].id.empty() ? -1 : ReadSubscribed(json, w.owners[i].id);
        if (state >= 0) { w.owners[i].sub.known = true; w.owners[i].sub.subscribed = state == 1; }
    }
    w.more = Next(JsonGet(JsonGet(JsonGet(JsonGet(p, "contents"), "singleColumnWatchNextResults"), "pivot"), "sectionListRenderer"));
    for (const char* e = JsonFirst(JsonGet(p, "engagementPanels")); e; e = JsonNext(e)) {
        const char* panel = JsonGet(e, "engagementPanelSectionListRenderer");
        ReadDescription(panel, &w);
        if (JsonString(JsonGet(panel, "panelIdentifier")) != "comment-item-section") continue;
        const char* h = JsonGet(JsonGet(panel, "header"), "engagementPanelTitleHeaderRenderer");
        w.count = JsonText(JsonGet(h, "contextualInfo"));
        const char* m = JsonFirst(JsonGet(JsonGet(JsonGet(h, "menu"), "sortFilterSubMenuRenderer"), "subMenuItems"));
        if (m) w.top = Reload(JsonGet(m, "continuation"));
        if (m && (m = JsonNext(m)) != NULL) w.newest = Reload(JsonGet(m, "continuation"));
        if (w.top.empty()) w.top = PanelMark(panel);
    }
    return w;
}

std::string ReadSimilarMore(const std::string& json) {
    return Next(JsonGet(JsonGet(json.c_str(), "continuationContents"), "sectionListContinuation"));
}

// Takes the name from the start of an answer. YouTube often leaves out the space after it, which is put in here.
static std::string AnswerTo(const char* content, std::string* text) {
    static const char gap[] = "\xE2\x80\x8B";        // a space without a width, in front of some names
    if (text->compare(0, 3, gap) == 0) text->erase(0, 3);
    if (text->empty() || (*text)[0] != '@') return std::string();
    const char* runs = JsonGet(content, "runs");
    std::string to = JsonString(JsonGet(runs ? JsonFirst(runs) : NULL, "text"));
    if (to.compare(0, 3, gap) == 0) to.erase(0, 3);
    size_t end = to.find_first_of(" \n\t");
    if (end != std::string::npos) to.resize(end);
    if (to.size() < 2) return std::string();
    unsigned char c = to.size() < text->size() ? (*text)[to.size()] : ' ';
    if (((c | 32) >= 'a' && (c | 32) <= 'z') || (c >= '0' && c <= '9') || c > 0xC2) text->insert(to.size(), " ");
    return to;
}

bool ReadComments(const std::string& json, std::vector<CommentText>* all, std::string* next) {
    const char* s = JsonGet(JsonGet(json.c_str(), "continuationContents"), "itemSectionContinuation");
    if (!s) return false;
    *next = Next(s);
    for (const char* i = JsonFirst(JsonGet(s, "contents")); i; i = JsonNext(i)) {
        // Without a thread around it, it is the comment that the replies belong to.
        const char* c = JsonGet(JsonGet(JsonGet(i, "commentThreadRenderer"), "comment"), "commentRenderer");
        if (!c) continue;
        CommentText t;
        t.id = JsonString(JsonGet(c, "commentId"));
        t.name = JsonText(JsonGet(c, "authorText"));
        t.photo = JsonString(JsonGet(JsonFirst(JsonGet(JsonGet(c, "authorThumbnail"), "thumbnails")), "url"));
        t.age = JsonText(JsonGet(c, "publishedTimeText"));
        t.likes = JsonText(JsonGet(c, "voteCount"));
        t.text = JsonText(JsonGet(c, "contentText"), true);
        t.to = AnswerTo(JsonGet(c, "contentText"), &t.text);
        t.badge = JsonText(JsonGet(JsonGet(JsonGet(c, "pinnedCommentBadge"), "pinnedCommentBadgeRenderer"), "label"));
        const char* n = JsonGet(c, "replyCount");
        t.replies = n ? atoi(*n == '"' ? n + 1 : n) : 0;
        const char* liked = JsonGet(c, "isLiked");
        t.liked = liked && *liked == 't';
        t.mark = PanelMark(JsonGet(JsonGet(JsonGet(JsonGet(c, "detailViewEndpoint"), "showEngagementPanelEndpoint"),
                                           "engagementPanel"), "engagementPanelSectionListRenderer"));
        if (!t.id.empty()) all->push_back(t);
    }
    return true;
}

VideoAsk LikeKeyAsk(const std::string& mark) {
    VideoAsk a;
    a.path = "next";
    a.what = "\"continuation\":" + Quoted(mark);
    a.mask = "continuationContents.itemSectionContinuation.contents.commentRenderer(commentId,isLiked,actionButtons)";
    return a;
}

std::string ReadLikeKey(const std::string& json, bool like) {
    // The first entry, which has no thread around it, is the comment itself.
    const char* c = JsonGet(JsonFirst(JsonGet(JsonGet(JsonGet(json.c_str(), "continuationContents"),
                                                     "itemSectionContinuation"), "contents")), "commentRenderer");
    const char* b = JsonGet(JsonGet(JsonGet(JsonGet(c, "actionButtons"), "commentActionButtonsRenderer"),
                                    "likeButton"), "toggleButtonRenderer");
    const char* e = JsonGet(b, like ? "defaultServiceEndpoint" : "toggledServiceEndpoint");
    if (!e) return std::string();
    // The way down to it differs between the two, so it is looked for.
    std::string part(e, JsonSkip(e) - e);
    static const char mark[] = "\"performCommentActionEndpoint\":";
    size_t at = part.find(mark);
    return at == std::string::npos ? std::string() : JsonString(JsonGet(part.c_str() + at + sizeof mark - 1, "action"));
}

VideoAsk CommentLikeAsk(const std::string& key) {
    VideoAsk a;
    a.path = "comment/perform_comment_action";
    a.what = "\"actions\":[" + Quoted(key) + "]";
    return a;
}

bool ReadCommentLiked(const std::string& json) {
    return json.find("\"STATUS_FAILED\"") == std::string::npos;
}

Written ReadWritten(const std::string& json, int status, std::string* id, std::string* reason) {
    const char* p = json.c_str();
    if (status >= 400 && status < 500) {
        *reason = JsonString(JsonGet(JsonGet(p, "error"), "message"));
        return WRITE_REFUSED;
    }
    if (status != 200) return WRITE_UNSURE;    // it may have arrived although no proper answer came back
    const char* r = JsonGet(p, "actionResult");
    std::string result = JsonString(JsonGet(r, "status"));
    static const char mark[] = "\"commentId\":";
    const char* c = strstr(p, mark);
    if (c) *id = JsonString(c + sizeof mark - 1);
    if (result == "STATUS_SUCCEEDED") return WRITTEN;
    if (result.empty()) return id->empty() ? WRITE_UNSURE : WRITTEN;
    *reason = JsonText(JsonGet(r, "feedbackText"));
    return WRITE_REFUSED;
}

static void Keys(const char* p, std::string* all) {
    if (!p || *(p = JsonBlank(p)) != '{') return;
    for (p = JsonBlank(p + 1); *p == '"' && all->size() < 400; ) {
        const char* e = JsonSkipString(p);
        all->append(p + 1, e - p - 2);
        *all += ' ';
        p = JsonBlank(e);
        if (*p != ':') return;
        p = JsonBlank(JsonSkip(JsonBlank(p + 1)));
        if (*p == ',') p = JsonBlank(p + 1);
    }
}

std::string AnswerParts(const std::string& json) {
    std::string all;
    const char* p = json.c_str();
    Keys(p, &all);
    for (const char* a = JsonFirst(JsonGet(p, "actions")); a; a = JsonNext(a)) { all += "/ "; Keys(a, &all); }
    std::string s = JsonString(JsonGet(JsonGet(p, "actionResult"), "status"));
    if (s.empty()) s = JsonString(JsonGet(JsonGet(p, "error"), "status"));
    return s.empty() ? all : all + "= " + s;
}
