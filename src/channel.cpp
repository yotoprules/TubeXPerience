#include <windows.h>
#include "json.h"
#include "channel.h"


static std::string Quoted(const std::string& s) {
    std::string r = "\"";
    for (size_t i = 0; i < s.size(); i++) {
        if (s[i] == '"' || s[i] == '\\') r += '\\';
        r += (unsigned char)s[i] < 32 ? ' ' : s[i];
    }
    return r + "\"";
}

VideoAsk FindChannelsAsk(const std::string& words) {
    VideoAsk a;
    a.path = "search";
    a.what = "\"query\":" + Quoted(words) + ",\"params\":\"EgIQAg==\"";      // YouTube's "channels only" filter
    a.mask = "contents.sectionListRenderer.contents.shelfRenderer.content.horizontalListRenderer.items."
        "lockupViewModel(contentId,contentType,contentImage.thumbnailViewModel.image.sources.url,"
        "metadata.lockupMetadataViewModel(title.content,"
        "metadata.contentMetadataViewModel.metadataRows.metadataParts.text.content))";
    return a;
}

VideoAsk ChannelAsk(const std::string& id) {
    VideoAsk a;
    a.path = "browse";
    a.what = "\"browseId\":" + Quoted(id);
    a.mask = "contents.tvBrowseRenderer.content.tvSurfaceContentRenderer("
        "header.channelHeaderRenderer(title(simpleText,runs.text),avatar.thumbnails.url,"
        "subtitle.lineRenderer.items.lineItemRenderer.text(simpleText,runs.text),"
        "buttons." SUBSCRIBE_BUTTON "),"
        "content.sectionListRenderer.contents.shelfRenderer(endpoint.browseEndpoint.params,"
        "content.horizontalListRenderer(continuations," 
        "items.tileRenderer(style,header.tileHeaderRenderer.thumbnailOverlays.thumbnailOverlayTimeStatusRenderer("
        "text(simpleText,runs.text),style),metadata.tileMetadataRenderer(title(simpleText,runs.text),"
        "lines.lineRenderer.items.lineItemRenderer.text(simpleText,runs.text)),"
        "onSelectCommand.watchEndpoint.videoId)))),"
        SUBSCRIBED;
    return a;
}

VideoAsk SubscribeAsk(const std::string& id, bool on, const std::string& params) {
    VideoAsk a;
    a.path = on ? "subscription/subscribe" : "subscription/unsubscribe";
    a.what = "\"channelIds\":[" + Quoted(id) + "],\"params\":" + Quoted(params);
    return a;
}

static std::string Address(std::string url) { return url.compare(0, 2, "//") == 0 ? "https:" + url : url; }

static void Join(std::string* all, const std::string& s) {
    if (s.empty() || s.find_first_not_of(" \xE2\x80\xA2\xC2\xB7\xA0") == std::string::npos) return;
    if (!all->empty()) *all += "  \xE2\x80\xA2  ";
    *all += s;
}

std::vector<FoundChannel> ReadFoundChannels(const std::string& json) {
    std::vector<FoundChannel> all;
    static const char mark[] = "\"lockupViewModel\":";
    for (const char* p = json.c_str(); (p = strstr(p, mark)) != NULL; ) {
        p += sizeof mark - 1;
        if (JsonString(JsonGet(p, "contentType")) != "LOCKUP_CONTENT_TYPE_CHANNEL") continue;
        FoundChannel c;
        c.id = JsonString(JsonGet(p, "contentId"));
        const char* m = JsonGet(JsonGet(p, "metadata"), "lockupMetadataViewModel");
        c.name = JsonString(JsonGet(JsonGet(m, "title"), "content"));
        if (c.id.empty() || c.name.empty()) continue;
        const char* r = JsonFirst(JsonGet(JsonGet(JsonGet(m, "metadata"), "contentMetadataViewModel"), "metadataRows"));
        for (; r; r = JsonNext(r))
            for (const char* t = JsonFirst(JsonGet(r, "metadataParts")); t; t = JsonNext(t))
                Join(&c.info, JsonString(JsonGet(JsonGet(t, "text"), "content")));
        c.photo = Address(JsonString(JsonGet(JsonFirst(JsonGet(JsonGet(JsonGet(JsonGet(p, "contentImage"),
            "thumbnailViewModel"), "image"), "sources")), "url")));
        bool twice = false;
        for (size_t i = 0; i < all.size(); i++) if (all[i].id == c.id) twice = true;
        if (!twice) all.push_back(c);
    }
    return all;
}

void ReadSubscribeButton(const char* p, SubscribeState* state) {
    if (!p) return;
    const char* v = JsonGet(p, "subscribed");
    state->known = v != NULL;
    state->subscribed = v && *v == 't';
    for (const char* e = JsonFirst(JsonGet(p, "serviceEndpoints")); e; e = JsonNext(e)) {
        const char* on = JsonGet(e, "subscribeEndpoint");
        if (!on) on = JsonGet(JsonGet(JsonGet(e, "authDeterminedCommand"), "authenticatedCommand"), "subscribeEndpoint");
        if (on) state->on = JsonString(JsonGet(on, "params"));
        const char* off = JsonGet(e, "unsubscribeEndpoint");
        if (off) state->off = JsonString(JsonGet(off, "params"));
    }
}

int ReadSubscribed(const std::string& json, const std::string& id) {
    // The key of each state is a small protobuf in Base64: 0x12, a length, then the channel's id.
    const char* m = JsonFirst(JsonGet(JsonGet(JsonGet(json.c_str(), "frameworkUpdates"), "entityBatchUpdate"), "mutations"));
    std::string want = std::string("\x12") + (char)id.size() + id;
    for (; m; m = JsonNext(m)) {
        const char* e = JsonGet(JsonGet(m, "payload"), "subscriptionStateEntity");
        const char* v = JsonGet(e, "subscribed");
        if (!e || (v && *v != 't' && *v != 'f')) continue;
        std::string key = JsonString(JsonGet(e, "key")), plain;
        unsigned bits = 0;
        int n = 0;
        for (size_t i = 0; i < key.size() && plain.size() < want.size(); i++) {
            char c = key[i];
            int d = c >= 'A' && c <= 'Z' ? c - 'A' : c >= 'a' && c <= 'z' ? c - 'a' + 26 : c >= '0' && c <= '9' ? c - '0' + 52 :
                    c == '-' || c == '+' ? 62 : c == '_' || c == '/' ? 63 : -1;
            if (d < 0) break;
            bits = bits << 6 | d;
            if ((n += 6) >= 8) { n -= 8; plain += (char)(bits >> n); }
        }
        if (plain == want) return v && *v == 't';
    }
    return -1;
}

static const char* Surface(const std::string& json) {
    return JsonGet(JsonGet(JsonGet(JsonGet(json.c_str(), "contents"), "tvBrowseRenderer"), "content"), "tvSurfaceContentRenderer");
}

bool ReadChannelPage(const std::string& json, ChannelPage* page) {
    const char* h = JsonGet(JsonGet(Surface(json), "header"), "channelHeaderRenderer");
    if (!h) return false;
    page->name = JsonText(JsonGet(h, "title"));
    page->photo = Address(JsonString(JsonGet(JsonFirst(JsonGet(JsonGet(h, "avatar"), "thumbnails")), "url")));
    page->info.clear();
    const char* i = JsonFirst(JsonGet(JsonGet(JsonGet(h, "subtitle"), "lineRenderer"), "items"));
    for (; i; i = JsonNext(i)) Join(&page->info, JsonText(JsonGet(JsonGet(i, "lineItemRenderer"), "text")));
    page->sub = SubscribeState();
    for (const char* b = JsonFirst(JsonGet(h, "buttons")); b; b = JsonNext(b))
        ReadSubscribeButton(JsonGet(b, "subscribeButtonRenderer"), &page->sub);
    return true;
}

std::string ReadChannelVideos(const std::string& json) {
    const char* s = JsonFirst(JsonGet(JsonGet(JsonGet(Surface(json), "content"), "sectionListRenderer"), "contents"));
    for (; s; s = JsonNext(s)) {
        const char* shelf = JsonGet(s, "shelfRenderer");
        std::string params = JsonString(JsonGet(JsonGet(JsonGet(shelf, "endpoint"), "browseEndpoint"), "params"));
        // Base64 of "videos", newest first, of all kinds. Past live streams only differ in the last letters.
        if (params.compare(0, 16, "EgZ2aWRlb3MYAyAA") != 0) continue;
        const char* list = JsonGet(JsonGet(shelf, "content"), "horizontalListRenderer");
        if (list) return std::string(list, JsonSkip(list) - list);
    }
    return json;
}

// ---------------------------------------------------------------- the website's side of a channel

#define MORE "continuationItemRenderer.continuationEndpoint.continuationCommand.token"
#define LOCKUP "lockupViewModel(contentId,contentType,contentImage(thumbnailViewModel.overlays.thumbnailBottomOverlayViewModel." \
    "badges.thumbnailBadgeViewModel.text,collectionThumbnailViewModel.primaryThumbnail.thumbnailViewModel(image.sources.url," \
    "overlays.thumbnailOverlayBadgeViewModel.thumbnailBadges.thumbnailBadgeViewModel.text)),metadata.lockupMetadataViewModel(" \
    "title.content,metadata.contentMetadataViewModel.metadataRows.metadataParts.text(content,commandRuns.onTap." \
    "innertubeCommand.browseEndpoint.browseId)))"
#define RICH_ITEM "richItemRenderer.content(" LOCKUP ",shortsLockupViewModel(onTap.innertubeCommand.reelWatchEndpoint.videoId," \
    "overlayMetadata(primaryText.content,secondaryText.content,secondRow.metadataParts.text.content))," \
    "playlistRenderer(playlistId,title(simpleText,runs.text),thumbnails.thumbnails.url,videoCount))"
#define SECTION "itemSectionRenderer.contents(" LOCKUP ",gridRenderer.items(" LOCKUP "," MORE ")," \
    "shelfRenderer.content.horizontalListRenderer.items." LOCKUP "," MORE ")"

Request WebRequest(const VideoAsk& ask, const std::string& country, bool second) {
    Request r;
    r.host = second ? "www.youtube.com" : "youtubei.googleapis.com";
    r.path = "/youtubei/v1/" + ask.path + "?prettyPrint=false";
    r.json = "{\"context\":{\"client\":{\"clientName\":\"" + std::string(ask.embed ? "WEB_EMBEDDED_PLAYER" : "WEB") +
             "\",\"clientVersion\":\"2.20260708.00.00\",\"hl\":\"en\",\"gl\":\"" + country + "\"}}," + ask.what + "}";
    if (!second) r.headers = "X-Goog-FieldMask: " + ask.mask + "\r\n";
    return r;
}

static VideoAsk Web(const char* path, const std::string& what, const char* mask) {
    VideoAsk a;
    a.path = path;
    a.what = what;
    a.mask = mask;
    a.web = true;
    return a;
}

VideoAsk FrontAsk(const std::string& id) {
    return Web("browse", "\"browseId\":" + Quoted(id),
        "header.pageHeaderRenderer.content.pageHeaderViewModel(attribution.attributionViewModel(text.content,"
        "suffix.content),banner.imageBannerViewModel.image.sources.url,description.descriptionPreviewViewMode"
        "l.rendererContext.commandContext.onTap.innertubeCommand.showEngagementPanelEndpoint.engagementPanel."
        "engagementPanelSectionListRenderer.content.sectionListRenderer.contents.itemSectionRenderer.contents"
        ".continuationItemRenderer.continuationEndpoint.continuationCommand.token),metadata.channelMetadataRe"
        "nderer.description,contents.twoColumnBrowseResultsRenderer.tabs.tabRenderer(title,endpoint.browseEnd"
        "point.params)");
}

VideoAsk AboutAsk(const std::string& mark) {
    return Web("browse", "\"continuation\":" + Quoted(mark),
        "onResponseReceivedEndpoints.appendContinuationItemsAction.continuationItems.aboutChannelRenderer.met"
        "adata.aboutChannelViewModel(description,country,viewCountText,videoCountText,subscriberCountText,joi"
        "nedDateText.content,canonicalChannelUrl,links.channelExternalLinkViewModel(title.content,link.conten"
        "t,link.commandRuns.onTap.innertubeCommand.urlEndpoint.url))");
}

VideoAsk TabAsk(const std::string& id, const std::string& params) {
    return Web("browse", "\"browseId\":" + Quoted(id) + (params.empty() ? "" : ",\"params\":" + Quoted(params)),
        "contents.twoColumnBrowseResultsRenderer.tabs.tabRenderer.content(richGridRenderer.contents(" RICH_ITEM "," MORE "),"
        "sectionListRenderer.contents(" SECTION "," MORE "))");
}

VideoAsk PlaylistAsk(const std::string& id) { return TabAsk("VL" + id, ""); }

VideoAsk FurtherAsk(const std::string& mark) {
    return Web("browse", "\"continuation\":" + Quoted(mark),
        "onResponseReceivedActions.appendContinuationItemsAction.continuationItems(" RICH_ITEM "," LOCKUP "," SECTION "," MORE "),"
        "onResponseReceivedEndpoints.appendContinuationItemsAction.continuationItems(" RICH_ITEM "," LOCKUP "," SECTION "," MORE ")");
}

VideoAsk ResolveAsk(const std::string& handle) {
    return Web("navigation/resolve_url", "\"url\":" + Quoted("https://www.youtube.com/" + handle), "endpoint.browseEndpoint.browseId");
}

std::string ReadResolved(const std::string& json) {
    std::string id = JsonString(JsonGet(JsonGet(JsonGet(json.c_str(), "endpoint"), "browseEndpoint"), "browseId"));
    return id.compare(0, 2, "UC") == 0 ? id : std::string();
}

#define OWNER_AT "contents.twoColumnWatchNextResults.results.results.contents.videoSecondaryInfoRenderer.owner." \
                 "videoOwnerRenderer.navigationEndpoint."
#define PEOPLE_AT "showDialogCommand.panelLoadingStrategy.inlineContent.dialogViewModel.customContent.listViewModel." \
                  "listItems.listItemViewModel.title.commandRuns.onTap.innertubeCommand."
const char OWNER_MASK[] = OWNER_AT "browseEndpoint.browseId," OWNER_AT PEOPLE_AT "browseEndpoint.browseId";

VideoAsk OwnerAsk(const std::string& video) { return Web("next", "\"videoId\":" + Quoted(video), OWNER_MASK); }

// A video of several channels has a list of them in place of the link to the channel.
std::string ReadOwnerId(const std::string& json) {
    const char* c = JsonGet(JsonGet(JsonGet(JsonGet(json.c_str(), "contents"), "twoColumnWatchNextResults"), "results"), "results");
    for (c = JsonFirst(JsonGet(c, "contents")); c; c = JsonNext(c)) {
        const char* o = JsonGet(JsonGet(JsonGet(JsonGet(c, "videoSecondaryInfoRenderer"), "owner"), "videoOwnerRenderer"),
                                "navigationEndpoint");
        const char *b = o ? strstr(o, "\"browseId\":") : NULL, *end = o ? JsonSkip(o) : NULL;
        std::string id = b && end && b < end ? JsonString(b + 11) : std::string();
        if (id.size() == 24 && id.compare(0, 2, "UC") == 0) return id;
    }
    return std::string();
}

// The first string after this name, anywhere from p to end.
static std::string Find(const char* p, const char* end, const char* name) {
    p = p ? strstr(p, name) : NULL;
    return p && p < end ? JsonString(p + strlen(name)) : std::string();
}

static std::string Content(const char* p, const char* key) { return JsonString(JsonGet(JsonGet(p, key), "content")); }

static std::string Trim(const std::string& s) {
    size_t a = s.find_first_not_of(" \n"), b = s.find_last_not_of(" \n");
    return a == std::string::npos ? std::string() : s.substr(a, b - a + 1);
}

bool ReadFront(const std::string& json, ChannelFront* front) {
    static const char* known[] = { "Videos", "Shorts", "Live", "Podcasts", "Courses", "Releases", "Playlists" };
    const char* p = json.c_str();
    const char* h = JsonGet(JsonGet(JsonGet(JsonGet(p, "header"), "pageHeaderRenderer"), "content"), "pageHeaderViewModel");
    const char* t = JsonFirst(JsonGet(JsonGet(JsonGet(p, "contents"), "twoColumnBrowseResultsRenderer"), "tabs"));
    if (!h && !t) return false;
    for (; t; t = JsonNext(t)) {
        const char* r = JsonGet(t, "tabRenderer");
        ChannelTab tab;
        tab.title = JsonString(JsonGet(r, "title"));
        tab.params = JsonString(JsonGet(JsonGet(JsonGet(r, "endpoint"), "browseEndpoint"), "params"));
        for (size_t i = 0; i < sizeof known / sizeof *known; i++)
            if (tab.title == known[i] && !tab.params.empty()) front->tabs.push_back(tab);
    }
    const char* b = JsonGet(JsonGet(h, "banner"), "imageBannerViewModel");
    front->banner = Address(JsonString(JsonGet(JsonFirst(JsonGet(JsonGet(b, "image"), "sources")), "url")));
    front->description = Trim(JsonString(JsonGet(JsonGet(JsonGet(p, "metadata"), "channelMetadataRenderer"), "description"), true));
    const char* a = JsonGet(JsonGet(h, "attribution"), "attributionViewModel");
    front->links = Trim(Content(a, "text"));
    std::string others = Trim(Content(a, "suffix"));
    if (!others.empty()) front->links += (front->links.empty() ? "" : " ") + others;
    const char* d = JsonGet(h, "description");
    if (d) front->about = Find(d, JsonSkip(d), "\"token\":");
    return true;
}

// YouTube sends links by way of a page of its own, which old browsers cannot open.
static std::string Direct(const std::string& url) {
    size_t q = url.find("/redirect?"), p = url.find("&q=");
    if (q == std::string::npos || p == std::string::npos) return url;
    std::string r;
    for (p += 3; p < url.size() && url[p] != '&'; p++) {
        char c = url[p];
        if (c == '%' && p + 2 < url.size()) {
            int v = 0;
            for (int i = 1; i < 3; i++) { char d = url[p + i]; v = v * 16 + (d <= '9' ? d - '0' : (d | 32) - 'a' + 10); }
            c = (char)v;
            p += 2;
        }
        r += c;
    }
    return r;
}

bool ReadAbout(const std::string& json, ChannelAbout* about) {
    static const char mark[] = "\"aboutChannelViewModel\":";
    const char* p = strstr(json.c_str(), mark);
    if (!p) return false;
    p += sizeof mark - 1;
    about->description = Trim(JsonString(JsonGet(p, "description"), true));
    std::string facts[] = { JsonString(JsonGet(p, "canonicalChannelUrl")), JsonString(JsonGet(p, "country")), Content(p, "joinedDateText"),
        JsonString(JsonGet(p, "subscriberCountText")), JsonString(JsonGet(p, "videoCountText")), JsonString(JsonGet(p, "viewCountText")) };
    for (size_t i = 0; i < sizeof facts / sizeof *facts; i++)
        if (!facts[i].empty()) about->facts += (about->facts.empty() ? "" : "\n") + facts[i];
    for (const char* l = JsonFirst(JsonGet(p, "links")); l; l = JsonNext(l)) {
        const char* v = JsonGet(l, "channelExternalLinkViewModel");
        AboutLink k;
        k.title = Content(v, "title");
        k.shown = Content(v, "link");
        const char* link = JsonGet(v, "link");
        if (link) k.address = Direct(Find(link, JsonSkip(link), "\"url\":"));
        if (!k.shown.empty()) about->links.push_back(k);
    }
    return true;
}

static bool Has(const std::string& s, const char* what) { return s.find(what) != std::string::npos; }

static bool ReadLockup(const char* p, WebItem* v) {
    std::string type = JsonString(JsonGet(p, "contentType"));
    v->id = JsonString(JsonGet(p, "contentId"));
    if (v->id.empty()) return false;
    if (type == "LOCKUP_CONTENT_TYPE_VIDEO") v->kind = WebItem::VIDEO;
    else if (Has(type, "PLAYLIST") || Has(type, "PODCAST") || Has(type, "COURSE") || Has(type, "ALBUM")) v->kind = WebItem::PLAYLIST;
    else return false;
    const char* image = JsonGet(p, "contentImage");
    if (image) {
        const char* end = JsonSkip(image);
        // The whole answer has other texts there as well, and none of them is the length.
        const char* badge = strstr(image, "\"thumbnailBadgeViewModel\":");
        if (badge && badge < end) v->length = Find(badge, end, "\"text\":");
        const char* bar = strstr(image, "\"startPercent\":");
        if (bar && bar < end) v->watched = atoi(bar + 15);
        if (v->kind == WebItem::PLAYLIST) v->photo = Address(Find(image, end, "\"url\":"));
    }
    if (v->kind == WebItem::VIDEO) {
        if (v->length == "LIVE") v->length = "Live";
        else if (!v->length.empty() && (v->length[0] < '0' || v->length[0] > '9')) return false;     // has not started yet
    }
    const char* at = JsonGet(JsonGet(JsonGet(JsonGet(JsonGet(JsonGet(p, "rendererContext"), "commandContext"), "onTap"),
                             "innertubeCommand"), "watchEndpoint"), "startTimeSeconds");
    if (at) v->startAt = atoi(*at == '"' ? at + 1 : at);
    const char* m = JsonGet(JsonGet(p, "metadata"), "lockupMetadataViewModel");
    v->title = Content(m, "title");
    const char* r = JsonFirst(JsonGet(JsonGet(JsonGet(m, "metadata"), "contentMetadataViewModel"), "metadataRows"));
    for (; r; r = JsonNext(r)) {
        for (const char* t = JsonFirst(JsonGet(r, "metadataParts")); t; t = JsonNext(t)) {
            const char* text = JsonGet(t, "text");
            std::string s = JsonString(JsonGet(text, "content"));
            if (s.empty() || s.compare(0, 9, "View full") == 0 || s == "Playlist" || s == "Podcast" || s == "Course") continue;
            if (Has(s, " ago") || Has(s, "Updated")) v->age = s;
            else if (Has(s, " view") || Has(s, " watching")) v->views = s;
            else if (v->channel.empty()) { v->channel = s; v->channelId = Find(text, JsonSkip(text), "\"browseId\":"); }
        }
    }
    return !v->title.empty();
}

bool ReadItems(const std::string& json, std::vector<WebItem>* all, std::string* more) {
    static const char big[] = "\"lockupViewModel\":", small[] = "\"shortsLockupViewModel\":",
        course[] = "\"playlistRenderer\":", old[] = "\"videoRenderer\":", next[] = "\"continuationItemRenderer\":";
    const char* start = JsonGet(json.c_str(), "contents");
    if (!start) start = JsonGet(json.c_str(), "onResponseReceivedActions");
    if (!start) start = JsonGet(json.c_str(), "onResponseReceivedEndpoints");
    if (!start) return false;
    const char* end = JsonSkip(start);         // what follows is not part of the list
    for (const char* p = start; (p = strstr(p, big)) != NULL && p < end; ) {
        p += sizeof big - 1;
        WebItem v;
        if (ReadLockup(p, &v)) all->push_back(v);
    }
    for (const char* p = start; (p = strstr(p, old)) != NULL && p < end; ) {      // what lockups were before
        p += sizeof old - 1;
        WebItem v;
        v.kind = WebItem::VIDEO;
        v.id = JsonString(JsonGet(p, "videoId"));
        v.title = JsonText(JsonGet(p, "title"));
        v.length = JsonText(JsonGet(p, "lengthText"));
        v.views = JsonText(JsonGet(p, "shortViewCountText"));
        v.channel = JsonText(JsonGet(p, "longBylineText"));
        const char *by = JsonGet(p, "longBylineText"), *over = JsonGet(p, "thumbnailOverlays");
        if (by) v.channelId = Find(by, JsonSkip(by), "\"browseId\":");
        const char* bar = over ? strstr(over, "\"percentDurationWatched\":") : NULL;
        if (bar && bar < JsonSkip(over)) v.watched = atoi(bar + 25);
        if (!v.id.empty() && !v.title.empty()) all->push_back(v);
    }
    for (const char* p = start; (p = strstr(p, small)) != NULL && p < end; ) {
        p += sizeof small - 1;
        WebItem v;
        v.kind = WebItem::VIDEO;
        v.isShort = true;
        v.id = JsonString(JsonGet(JsonGet(JsonGet(JsonGet(p, "onTap"), "innertubeCommand"), "reelWatchEndpoint"), "videoId"));
        v.title = Content(JsonGet(p, "overlayMetadata"), "primaryText");
        v.views = Content(JsonGet(p, "overlayMetadata"), "secondaryText");
        if (v.views.empty()) {
            const char* row = JsonGet(JsonGet(p, "overlayMetadata"), "secondRow");
            v.views = Content(JsonFirst(JsonGet(row, "metadataParts")), "text");
        }
        if (!v.id.empty()) all->push_back(v);
    }
    for (const char* p = start; (p = strstr(p, course)) != NULL && p < end; ) {
        p += sizeof course - 1;
        WebItem v;
        v.kind = WebItem::PLAYLIST;
        v.id = JsonString(JsonGet(p, "playlistId"));
        v.title = JsonText(JsonGet(p, "title"));
        v.length = JsonString(JsonGet(p, "videoCount"));
        if (!v.length.empty()) v.length += v.length == "1" ? " video" : " videos";
        v.photo = Address(JsonString(JsonGet(JsonFirst(JsonGet(JsonFirst(JsonGet(p, "thumbnails")), "thumbnails")), "url")));
        if (!v.id.empty() && !v.title.empty()) all->push_back(v);
    }
    more->clear();
    for (const char* p = start; (p = strstr(p, next)) != NULL && p < end; ) {
        p += sizeof next - 1;
        *more = Find(p, JsonSkip(p), "\"token\":");
    }
    return true;
}
