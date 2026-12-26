// Signing in the way a TV does: YouTube gives a code, the user types it in on another device.
// This file knows what to ask and how to read the answers; main.cpp sends the requests.
#pragma once
#include <string>
#include <vector>

struct Request { std::string host, path, headers, json; };

// One Google account can have several YouTube channels, each with recommendations of its own.
struct Channel {
    std::string name, photo;
    std::string page;              // YouTube's number for an extra channel, empty for the main one
    bool selected;
    Channel() : selected(false) {}
};

void AccountLoad();                // reads the sign-in that was kept from last time
bool AccountSignedIn();
bool AccountKeep(const Channel& c);    // uses this channel from now on. False if it could not be saved
const Channel& AccountChannel();
void AccountForget();              // signs out on this PC

struct SignInCode { std::string code, address; int seconds, interval; };
Request CodeRequest();
bool ReadCode(const std::string& json, SignInCode* c);

enum TokenAnswer { TOKEN_OK, TOKEN_WAIT, TOKEN_SLOWER, TOKEN_REFUSED, TOKEN_EXPIRED, TOKEN_FAILED };
Request PollRequest();             // asks if the user has typed in the code
Request TokenRequest();            // asks for the next key, each works for an hour
TokenAnswer ReadToken(const std::string& json, bool polling, std::string* error);
bool TokenFresh();
void TokenDrop();                  // YouTube did not accept it

// second: the other server and the whole answer, for when the first try brought nothing.
Request ChannelsRequest(bool second);
std::vector<Channel> ReadChannels(const std::string& json);
// more: YouTube's mark for the next part of the list, empty for the start.
Request TvHomeRequest(const std::string& country, const std::string& more, bool second);
// Something about one video. Also works without a sign-in, for whatever does not need one.
Request VideoRequest(const std::string& path, const std::string& country, const std::string& what,
                     const std::string& mask, bool second, bool account = true);     // account: say who is asking
// The parts of a list of tiles that we use.
#define TILE_MENU "menuRenderer.items.menuNavigationItemRenderer.navigationEndpoint.browseEndpoint.browseId"
#define TILES "tileRenderer(style,header.tileHeaderRenderer.thumbnailOverlays.thumbnailOverlayTimeStatusRenderer(text,style)," \
    "metadata.tileMetadataRenderer(title,lines.lineRenderer.items.lineItemRenderer.text)," \
    "onSelectCommand.watchEndpoint.videoId,menu." TILE_MENU ",onLongPressCommand.showMenuCommand.menu." TILE_MENU ")"
#define SHELVES "(continuations,contents.shelfRenderer.content.horizontalListRenderer(continuations,items." TILES "))"

// The kinds of parts in an answer, for the log. Has no names, titles or keys in it.
std::string JsonShape(const std::string& json);
