#include <windows.h>
#include "json.h"
#include "playlist.h"

#define TILE_TEXTS "metadata.tileMetadataRenderer(title,lines.lineRenderer.items.lineItemRenderer.text)"
#define LIST_TILE "tileRenderer(contentId,contentType,header.tileHeaderRenderer(thumbnail.thumbnails(url,width)," \
    "thumbnailOverlays.thumbnailOverlayTimeStatusRenderer(text,style))," TILE_TEXTS \
    ",onSelectCommand(browseEndpoint.browseId,watchEndpoint(videoId,playlistId)))"
#define LIST_GRID "(continuations,items." LIST_TILE ")"
#define LIST_AT "contents.tvBrowseRenderer.content.tvSurfaceContentRenderer.content"

const char* const PLAYLISTS_MASK = LIST_AT "(gridRenderer" LIST_GRID ",sectionListRenderer(continuations,contents("
    "gridRenderer" LIST_GRID ",shelfRenderer.content(gridRenderer" LIST_GRID ",horizontalListRenderer" LIST_GRID "))))";
const char* const PLAYLIST_MASK = LIST_AT ".twoColumnRenderer("
    "leftColumn.entityMetadataRenderer(title,bylines.lineRenderer.items.lineItemRenderer.text),"
    "rightColumn.playlistVideoListRenderer(continuations,isEditable,contents." TILES "))";
const char* const LIST_MORE_MASK = "continuationContents(gridContinuation" LIST_GRID
    ",playlistVideoListContinuation(continuations,contents." TILES "))";

static std::string Quoted(const std::string& s) {
    std::string r = "\"";
    for (size_t i = 0; i < s.size(); i++) {
        if (s[i] == '"' || s[i] == '\\') r += '\\';
        if ((unsigned char)s[i] >= 32) r += s[i];
    }
    return r + "\"";
}

static bool Starts(const std::string& s, const char* with) { return s.compare(0, strlen(with), with) == 0; }

static const char* Content(const std::string& json) {
    return JsonGet(JsonGet(JsonGet(JsonGet(JsonGet(json.c_str(), "contents"), "tvBrowseRenderer"), "content"),
                           "tvSurfaceContentRenderer"), "content");
}

VideoAsk OwnPlaylistAsk(const std::string& id) {
    VideoAsk a;
    a.path = "browse";
    a.what = "\"browseId\":" + Quoted("VL" + id);
    a.mask = PLAYLIST_MASK;
    return a;
}

bool ReadOwnPlaylist(const std::string& json, OwnPlaylist* list) {
    const char* columns = JsonGet(Content(json), "twoColumnRenderer");
    const char* videos = JsonGet(JsonGet(columns, "rightColumn"), "playlistVideoListRenderer");
    const char* about = JsonGet(JsonGet(columns, "leftColumn"), "entityMetadataRenderer");
    list->editable = false;
    if (!videos && !about) return false;
    list->title = JsonText(JsonGet(about, "title"));
    for (const char* l = JsonFirst(JsonGet(about, "bylines")); l; l = JsonNext(l)) {
        for (const char* i = JsonFirst(JsonGet(JsonGet(l, "lineRenderer"), "items")); i; i = JsonNext(i)) {
            std::string s = JsonText(JsonGet(JsonGet(i, "lineItemRenderer"), "text"));
            // Between the texts stand dots and hard spaces.
            if (s.find_first_not_of(" \xE2\x80\xA2\xC2\xB7\xA0") == std::string::npos) continue;
            if (!list->info.empty()) list->info += "  \xE2\x80\xA2  ";
            list->info += s;
            if (s[0] >= '0' && s[0] <= '9' && (s.find(" video") != std::string::npos || s.find(" episode") != std::string::npos)) list->count = s;
        }
    }
    const char* e = JsonGet(videos, "isEditable");
    list->editable = e && *e == 't';
    return true;
}

std::vector<FoundPlaylist> ReadPlaylists(const std::string& json) {
    std::vector<FoundPlaylist> all;
    static const char mark[] = "\"tileRenderer\":";
    for (const char* p = json.c_str(); (p = strstr(p, mark)) != NULL; ) {
        p += sizeof mark - 1;
        const char* open = JsonGet(p, "onSelectCommand");
        FoundPlaylist l;
        l.id = JsonString(JsonGet(JsonGet(open, "browseEndpoint"), "browseId"));
        if (Starts(l.id, "VL")) l.id.erase(0, 2);
        else if (JsonString(JsonGet(p, "contentType")) == "TILE_CONTENT_TYPE_PLAYLIST") {
            l.id = JsonString(JsonGet(JsonGet(open, "watchEndpoint"), "playlistId"));
            if (l.id.empty()) l.id = JsonString(JsonGet(p, "contentId"));
            if (Starts(l.id, "VL")) l.id.erase(0, 2);
        } else continue;
        // A mix is made up anew each time and has no page of its own.
        if (l.id.empty() || Starts(l.id, "RD")) continue;
        const char* h = JsonGet(JsonGet(p, "header"), "tileHeaderRenderer");
        int best = 0;
        for (const char* t = JsonFirst(JsonGet(JsonGet(h, "thumbnail"), "thumbnails")); t; t = JsonNext(t)) {
            const char* w = JsonGet(t, "width");
            int width = w ? atoi(w) : 0;       // the smallest that fills the space, or else the largest
            if (best && (best >= 320 ? width < 320 || width > best : width < best)) continue;
            best = width;
            l.photo = JsonString(JsonGet(t, "url"));
        }
        if (Starts(l.photo, "//")) l.photo = "https:" + l.photo;
        for (const char* o = JsonFirst(JsonGet(h, "thumbnailOverlays")); o; o = JsonNext(o)) {
            std::string s = JsonText(JsonGet(JsonGet(o, "thumbnailOverlayTimeStatusRenderer"), "text"));
            if (!s.empty()) l.count = s;
        }
        const char* m = JsonGet(JsonGet(p, "metadata"), "tileMetadataRenderer");
        l.title = JsonText(JsonGet(m, "title"));
        const char* line = JsonFirst(JsonGet(m, "lines"));
        const char* item = JsonGet(JsonGet(JsonFirst(JsonGet(JsonGet(line, "lineRenderer"), "items")), "lineItemRenderer"), "text");
        l.owner = JsonText(item);
        std::string c = JsonString(JsonGet(JsonGet(JsonGet(JsonFirst(JsonGet(item, "runs")), "navigationEndpoint"),
                                                   "browseEndpoint"), "browseId"));
        if (Starts(c, "UC")) l.ownerId = c;
        bool twice = l.title.empty();
        for (size_t i = 0; i < all.size(); i++) if (all[i].id == l.id) twice = true;
        if (!twice) all.push_back(l);
    }
    return all;
}

static std::string Next(const char* list) {
    return JsonString(JsonGet(JsonGet(JsonFirst(JsonGet(list, "continuations")), "nextContinuationData"), "continuation"));
}

std::string ReadListMore(const std::string& json) {
    const char *content = Content(json), *after = JsonGet(json.c_str(), "continuationContents");
    const char* lists[] = { JsonGet(content, "gridRenderer"),
        JsonGet(JsonGet(JsonGet(content, "twoColumnRenderer"), "rightColumn"), "playlistVideoListRenderer"),
        JsonGet(after, "gridContinuation"), JsonGet(after, "playlistVideoListContinuation"),
        JsonGet(content, "sectionListRenderer"), JsonGet(after, "sectionListContinuation") };
    for (size_t i = 0; i < sizeof lists / sizeof *lists; i++) {
        std::string mark = Next(lists[i]);
        if (!mark.empty()) return mark;
    }
    // The grid can also stand in a list of parts.
    for (const char* s = JsonFirst(JsonGet(lists[4], "contents")); s; s = JsonNext(s)) {
        const char* grid = JsonGet(s, "gridRenderer");
        std::string mark = Next(grid ? grid : JsonGet(JsonGet(JsonGet(s, "shelfRenderer"), "content"), "gridRenderer"));
        if (!mark.empty()) return mark;
    }
    return std::string();
}

VideoAsk SaveToAsk(const std::string& video) {
    VideoAsk a;
    a.path = "playlist/get_add_to_playlist";
    a.what = "\"videoIds\":[" + Quoted(video) + "]";
    a.mask = "contents.addToPlaylistRenderer.playlists.playlistAddToOptionRenderer(playlistId,"
        "title(simpleText,runs.text),containsSelectedVideos)";
    return a;
}

bool ReadSaveTo(const std::string& json, std::vector<SaveTo>* all) {
    const char* start = JsonGet(json.c_str(), "contents");
    if (!start) return false;
    static const char mark[] = "\"playlistAddToOptionRenderer\":";
    for (const char* p = start; (p = strstr(p, mark)) != NULL; ) {
        p += sizeof mark - 1;
        SaveTo l;
        l.id = JsonString(JsonGet(p, "playlistId"));
        l.title = JsonText(JsonGet(p, "title"));
        l.has = JsonString(JsonGet(p, "containsSelectedVideos")) == "ALL";
        if (!l.id.empty() && !l.title.empty()) all->push_back(l);
    }
    return true;
}

VideoAsk EditListAsk(const std::string& list, const std::string& video, bool add) {
    VideoAsk a;
    a.path = "browse/edit_playlist";
    a.what = "\"playlistId\":" + Quoted(list) + ",\"actions\":[{" +
        (add ? "\"action\":\"ACTION_ADD_VIDEO\",\"addedVideoId\":" : "\"action\":\"ACTION_REMOVE_VIDEO_BY_VIDEO_ID\",\"removedVideoId\":") +
        Quoted(video) + "}]";
    a.mask = "status";
    return a;
}

bool ReadEdited(const std::string& json) {
    std::string s = JsonString(JsonGet(json.c_str(), "status"));
    return s.empty() || s == "STATUS_SUCCEEDED";
}
