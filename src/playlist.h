// The user's own playlists, "Watch later" among them: looking into them, adding videos and taking them out.
// This file knows what to ask and how to read the answers; lists.h shows them.
#pragma once
#include <string>
#include <vector>
#include "watch.h"

// Private playlists only open for their owner, so all of this goes out as the account.
#define WATCH_LATER "WL"
// What the parts of these lists are asked for with. Used for whole pages and for further parts.
extern const char* const PLAYLISTS_MASK;       // a page of playlists
extern const char* const PLAYLIST_MASK;        // a playlist, with its videos
extern const char* const LIST_MORE_MASK;       // what comes after either

VideoAsk OwnPlaylistAsk(const std::string& id);
struct OwnPlaylist {
    std::string title, info;       // info: whose it is, how many videos and so on, as YouTube words it
    std::string count;             // the part of it that says "12 videos"
    bool editable;                 // the account can take videos out of it
};
// False if the answer is not a playlist. The videos in it are tiles, which ReadTiles reads.
bool ReadOwnPlaylist(const std::string& json, OwnPlaylist* list);

struct FoundPlaylist { std::string id, title, count, owner, ownerId, photo; };    // count: "12 videos"
std::vector<FoundPlaylist> ReadPlaylists(const std::string& json);
// The mark for what comes after a list of any of these kinds, or empty.
std::string ReadListMore(const std::string& json);

// Which playlists there are, and which of them have this video.
VideoAsk SaveToAsk(const std::string& video);
struct SaveTo { std::string id, title; bool has; };
// False if the answer is something else. No playlists at all is a proper answer.
bool ReadSaveTo(const std::string& json, std::vector<SaveTo>* all);

VideoAsk EditListAsk(const std::string& list, const std::string& video, bool add);
// Whether it was done. An answer without a word on it counts as done, because errors come with a number.
bool ReadEdited(const std::string& json);
