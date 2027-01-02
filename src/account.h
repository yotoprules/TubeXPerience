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

// Small files in the Windows user's own folder, encrypted by Windows for this user.
bool KeepSecret(const wchar_t* file, std::string s);
std::string ReadSecret(const wchar_t* file);
void ForgetSecret(const wchar_t* file);

void AccountLoad();                // reads the sign-in that was kept from last time
bool AccountSignedIn();
// The account can also be reached with nothing but the cookies of the website, see website.h. Then there is no key.
bool AccountByCookies();
void AccountUseCookies();          // from now on, until AccountForget or a sign-in with a code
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
std::string AccountKeyHeader();         // for yt-dlp. Never for the log
void TokenDrop();                  // YouTube did not accept it

// second: the other server and the whole answer, for when the first try brought nothing.
Request ChannelsRequest(bool second);
std::vector<Channel> ReadChannels(const std::string& json);
// A page of the TV app. browse: its name. more: YouTube's mark for the next part of the list, empty for the start.
Request TvPageRequest(const std::string& country, const std::string& browse, const std::string& mask, const std::string& more, bool second);
// The watch history the way the website gets it, but with the sign-in of the app. more: as above.
Request WebHistoryRequest(const std::string& country, const std::string& more);
// Something about one video. Also works without a sign-in, for whatever does not need one.
Request VideoRequest(const std::string& path, const std::string& country, const std::string& what,
                     const std::string& mask, bool second, bool account = true);     // account: say who is asking
// Asks for the addresses that YouTube wants to be told at what is watched. YouTube is picky about who asks for
// a video, so there are several ways, tried in this order. All but the first need sts, the number of its player.
enum { PLAYER_WAYS = 3 };
Request PlayerRequest(const std::string& video, const std::string& country, const std::string& cpn,
                      const std::string& sts, int way);
Request StatsRequest(const std::string& path);         // a message to one of these addresses
Request WebsiteRequest(const std::string& path);       // a public file, without saying who is asking
// The parts of a list of tiles that we use.
#define TILE_MENU "menuRenderer.items.menuNavigationItemRenderer.navigationEndpoint.browseEndpoint.browseId"
#define TILES "tileRenderer(style,header.tileHeaderRenderer.thumbnailOverlays(thumbnailOverlayTimeStatusRenderer(text,style),"  \
    "thumbnailOverlayResumePlaybackRenderer.percentDurationWatched)," \
    "metadata.tileMetadataRenderer(title,lines.lineRenderer.items.lineItemRenderer.text)," \
    "onSelectCommand.watchEndpoint(videoId,startTimeSeconds,playlistId),menu." TILE_MENU ",onLongPressCommand.showMenuCommand.menu." TILE_MENU ")"
#define SHELVES "(continuations,contents.shelfRenderer.content.horizontalListRenderer(continuations,items." TILES "))"

#define SURFACE "tvSurfaceContentRenderer.content"
// What pages.h asks for.
#define HOME_MASK "contents.tvBrowseRenderer.content." SURFACE ".sectionListRenderer" SHELVES
#define HOME_MORE_MASK "continuationContents.sectionListContinuation" SHELVES "," TILE_MORE
#define TILE_MORE "continuationContents.horizontalListContinuation(continuations,items." TILES ")"
// Here some rows have a title and some are grids. The other tabs are the channels, one for each.
#define TITLED "(continuations,contents(shelfRenderer(headerRenderer.shelfHeaderRenderer.avatarLockup.avatarLockupRenderer.title," \
    "content.horizontalListRenderer.items." TILES "),gridRenderer.items." TILES "))"
#define GRID "(continuations,items." TILES ")"
#define SUBSCRIPTIONS_MASK "contents.tvBrowseRenderer.content(tvSecondaryNavRenderer.sections.tvSecondaryNavSectionRenderer." \
    "tabs.tabRenderer.content." SURFACE "(sectionListRenderer" TITLED ",gridRenderer" GRID ")," \
    SURFACE "(sectionListRenderer" TITLED ",gridRenderer" GRID "))"
#define SUBSCRIPTIONS_MORE_MASK "continuationContents(sectionListContinuation" TITLED ",gridContinuation" GRID ")"
// The watch history. It comes as a grid or in rows, see watched.h.
#define GO_ON "continuationItemRenderer.continuationEndpoint.continuationCommand.token"
#define HISTORY_LINE "(continuations,items." TILES ")"
#define HISTORY_GRID "(continuations,items(" TILES "," GO_ON "))"
#define HISTORY_ROWS "(continuations,contents(" GO_ON ",gridRenderer" HISTORY_GRID ",shelfRenderer(endpoint.browseEndpoint.browseId," \
    "content(gridRenderer" HISTORY_GRID ",horizontalListRenderer" HISTORY_LINE "))))"
#define HISTORY_LIST "(gridRenderer" HISTORY_GRID ",sectionListRenderer" HISTORY_ROWS ")"
#define HISTORY_MASK "contents.tvBrowseRenderer.content(" SURFACE HISTORY_LIST \
    ",tvSecondaryNavRenderer.sections.tvSecondaryNavSectionRenderer.tabs.tabRenderer.content." SURFACE HISTORY_LIST ")"
#define HISTORY_MORE_MASK "continuationContents(gridContinuation" HISTORY_GRID ",horizontalListContinuation" HISTORY_LINE \
    ",sectionListContinuation" HISTORY_ROWS ")"

// The kinds of parts in an answer, for the log. Has no names, titles or keys in it.
std::string JsonShape(const std::string& json);
