// Finding channels, opening one, and subscribing to it.
// This file knows what to ask and how to read the answers; find.h shows them.
#pragma once
#include <string>
#include <vector>
#include "watch.h"

VideoAsk FindChannelsAsk(const std::string& words);
VideoAsk ChannelAsk(const std::string& id);
// params: what the channel's own button says to send, or empty.
VideoAsk SubscribeAsk(const std::string& id, bool on, const std::string& params);

struct FoundChannel { std::string id, name, info, photo; };     // info: "@name", then how many subscribers
std::vector<FoundChannel> ReadFoundChannels(const std::string& json);

struct ChannelPage {
    std::string name, info, photo;
    SubscribeState sub;
};
// False if the answer is not the page of a channel.
bool ReadChannelPage(const std::string& json, ChannelPage* page);
// The part of the page with the newest videos and their continuation mark, or everything if it has no such part.
std::string ReadChannelVideos(const std::string& json);

// The rest of the page is what the website shows, because the TV app has no tabs and no links.
// Such a request never says who is asking.
Request WebRequest(const VideoAsk& ask, const std::string& country, bool second);

struct ChannelTab { std::string title, params; };
struct ChannelFront {
    std::vector<ChannelTab> tabs;      // only those that we can show
    std::string banner;                // the smallest version of the wide picture, or empty
    std::string description, links;    // links: "patreon.com and 3 more links"
    std::string about;                 // the mark for ReadAbout
};
VideoAsk FrontAsk(const std::string& id);
bool ReadFront(const std::string& json, ChannelFront* front);

struct AboutLink { std::string title, shown, address; };
struct ChannelAbout {
    std::string description, facts;    // facts: country, date and numbers, one per line
    std::vector<AboutLink> links;
};
VideoAsk AboutAsk(const std::string& mark);
bool ReadAbout(const std::string& json, ChannelAbout* about);

VideoAsk TabAsk(const std::string& id, const std::string& params);
VideoAsk PlaylistAsk(const std::string& id);
VideoAsk FurtherAsk(const std::string& mark);  // what comes after either
struct WebItem {
    enum { VIDEO, PLAYLIST } kind;
    std::string id, title, channel, channelId, views, age;
    std::string length;                // "12:34", "Live", or "16 videos" for a playlist. Empty for a Short
    std::string photo;                 // of a playlist
    int startAt = 0, watched = 0;      // where the user stopped, in seconds and in percent, if someone is signed in
    bool isShort = false;
};
// more: the mark for what comes after these, or empty. False if the answer is something else.
bool ReadItems(const std::string& json, std::vector<WebItem>* all, std::string* more);

// Which channel has this name, as in "@name"?
VideoAsk ResolveAsk(const std::string& handle);
std::string ReadResolved(const std::string& json);
// Whose video it is, for lists that do not say. Of several channels it is the first one.
extern const char OWNER_MASK[];
VideoAsk OwnerAsk(const std::string& video);
std::string ReadOwnerId(const std::string& json);
