#include <windows.h>
#include <wincrypt.h>
#include <shlobj.h>
#include "json.h"
#include "account.h"
#include "website.h"

// What YouTube's own TV app says it is. These are in the script that it sends to every TV.
#define CLIENT_ID "861556708454-d6dlm3lh05idd8npek18k6be8ba3oc68.apps.googleusercontent.com"
#define CLIENT_SECRET "SboVhoG9s0rNafixCSGGKXAT"

static std::string g_refresh;      // stays valid until the user takes it back, and is kept on disk
static std::string g_access;       // made from it, works for an hour, never written anywhere
static DWORD g_accessTime, g_accessLife;
static std::string g_device;       // the hidden half of the code
static Channel g_channel;
static bool g_cookiesOnly;        // g_refresh is empty then

// ---------------------------------------------------------------- keeping the sign-in

// In the Windows user's own folder and not next to the program, because that folder gets shared,
// copied and replaced by newer versions.
static std::wstring KeepFile(const wchar_t* name, bool create) {
    wchar_t p[MAX_PATH];
    if (SHGetFolderPathW(NULL, CSIDL_APPDATA, NULL, 0, p) != S_OK) return std::wstring();
    std::wstring dir = std::wstring(p) + L"\\TubeXPerience";
    if (create) CreateDirectoryW(dir.c_str(), NULL);
    return dir + L"\\" + name;
}

static std::string OneLine(std::string s) {
    for (size_t i = 0; i < s.size(); i++) if ((unsigned char)s[i] < 32) s[i] = ' ';
    return s;
}

// Windows encrypts it, so that only this Windows user on this PC can read it.
bool KeepSecret(const wchar_t* file, std::string s) {
    DATA_BLOB in = { (DWORD)s.size(), (BYTE*)&s[0] }, out = { 0, NULL };
    if (!CryptProtectData(&in, L"TubeXPerience", NULL, NULL, NULL, CRYPTPROTECT_UI_FORBIDDEN, &out)) return false;
    std::wstring name = KeepFile(file, true), fresh = name + L".new";
    HANDLE f = CreateFileW(fresh.c_str(), GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, 0, NULL);
    DWORD n = 0;
    bool ok = f != INVALID_HANDLE_VALUE && WriteFile(f, out.pbData, out.cbData, &n, NULL) && n == out.cbData;
    if (f != INVALID_HANDLE_VALUE) CloseHandle(f);
    LocalFree(out.pbData);
    return ok && MoveFileExW(fresh.c_str(), name.c_str(), MOVEFILE_REPLACE_EXISTING);
}

std::string ReadSecret(const wchar_t* file) {
    std::string b, s;
    HANDLE f = CreateFileW(KeepFile(file, false).c_str(), GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
    if (f == INVALID_HANDLE_VALUE) return s;
    DWORD size = GetFileSize(f, NULL), n = 0;
    if (size && size < 1 << 20) {
        b.resize(size);
        if (!ReadFile(f, &b[0], size, &n, NULL)) n = 0;
    }
    CloseHandle(f);
    DATA_BLOB in = { n, (BYTE*)&b[0] }, out = { 0, NULL };
    if (!n || !CryptUnprotectData(&in, NULL, NULL, NULL, NULL, CRYPTPROTECT_UI_FORBIDDEN, &out)) return s;
    s.assign((char*)out.pbData, out.cbData);
    LocalFree(out.pbData);
    return s;
}

void ForgetSecret(const wchar_t* file) { DeleteFileW(KeepFile(file, false).c_str()); }

static bool Save() {
    return KeepSecret(L"account.dat", (g_cookiesOnly ? "2\n" : "1\n") + OneLine(g_refresh) + "\n" + OneLine(g_channel.name) + "\n" +
                      OneLine(g_channel.photo) + "\n" + OneLine(g_channel.page) + "\n");
}

void AccountLoad() {
    std::string s = ReadSecret(L"account.dat"), line[5];
    size_t p = 0;
    for (int i = 0; i < 5; i++) {
        size_t e = s.find('\n', p);
        if (e == std::string::npos) return;
        line[i] = s.substr(p, e - p);
        p = e + 1;
    }
    if (line[0] != "1" && line[0] != "2") return;
    g_cookiesOnly = line[0] == "2";
    g_refresh = line[1];
    g_channel.name = line[2];
    g_channel.photo = line[3];
    g_channel.page = line[4];
}

bool AccountByCookies() { return g_cookiesOnly && WebsiteSignedIn(); }
bool AccountSignedIn() { return !g_refresh.empty() || AccountByCookies(); }

void AccountUseCookies() {
    AccountForget();
    g_cookiesOnly = true;
}
const Channel& AccountChannel() { return g_channel; }

bool AccountKeep(const Channel& c) {
    g_channel = c;
    return Save();
}

// The key is only thrown away here. Telling Google to cancel it could also sign out other
// devices, because to Google they are all the same TV app.
void AccountForget() {
    g_refresh.clear();
    g_access.clear();
    g_device.clear();
    g_cookiesOnly = false;
    g_channel = Channel();
    ForgetSecret(L"account.dat");
}

// ---------------------------------------------------------------- codes and keys

static std::string Quoted(const std::string& s) {
    std::string r = "\"";
    for (size_t i = 0; i < s.size(); i++) {
        if (s[i] == '"' || s[i] == '\\') r += '\\';
        if ((unsigned char)s[i] >= 32) r += s[i];
    }
    return r + "\"";
}

static int Number(const char* p) { return p ? atoi(*p == '"' ? p + 1 : p) : 0; }

static Request GoogleRequest(const char* path, const std::string& json) {
    Request r;
    r.host = "oauth2.googleapis.com";
    r.path = path;
    r.json = "{\"client_id\":\"" CLIENT_ID "\"," + json + "}";
    return r;
}

Request CodeRequest() {
    GUID g;
    char id[40] = "0";
    if (CoCreateGuid(&g) == S_OK)
        wsprintfA(id, "%08lx-%04x-%04x-%02x%02x-%02x%02x%02x%02x%02x%02x", g.Data1, g.Data2, g.Data3, g.Data4[0],
                  g.Data4[1], g.Data4[2], g.Data4[3], g.Data4[4], g.Data4[5], g.Data4[6], g.Data4[7]);
    return GoogleRequest("/device/code", std::string("\"device_id\":\"") + id + "\",\"model_name\":\"ytlr::\","
        "\"scope\":\"http://gdata.youtube.com https://www.googleapis.com/auth/youtube-paid-content\"");
}

bool ReadCode(const std::string& json, SignInCode* c) {
    const char* p = json.c_str();
    g_device = JsonString(JsonGet(p, "device_code"));
    c->code = JsonString(JsonGet(p, "user_code"));
    c->address = JsonString(JsonGet(p, "verification_url"));
    c->seconds = Number(JsonGet(p, "expires_in"));
    c->interval = Number(JsonGet(p, "interval"));
    if (c->interval < 5) c->interval = 5;
    size_t at = c->address.find("://");
    if (at != std::string::npos) c->address.erase(0, at + 3);
    if (c->address.compare(0, 4, "www.") == 0) c->address.erase(0, 4);
    return !g_device.empty() && !c->code.empty() && !c->address.empty() && c->seconds > 0;
}

Request PollRequest() {
    return GoogleRequest("/token", "\"client_secret\":\"" CLIENT_SECRET "\",\"code\":" + Quoted(g_device) +
                         ",\"grant_type\":\"http://oauth.net/grant_type/device/1.0\"");
}

Request TokenRequest() {
    return GoogleRequest("/token", "\"client_secret\":\"" CLIENT_SECRET "\",\"refresh_token\":" + Quoted(g_refresh) +
                         ",\"grant_type\":\"refresh_token\"");
}

TokenAnswer ReadToken(const std::string& json, bool polling, std::string* error) {
    const char* p = json.c_str();
    std::string access = JsonString(JsonGet(p, "access_token")), refresh = JsonString(JsonGet(p, "refresh_token"));
    if (!access.empty() && (!polling || !refresh.empty())) {
        g_access = OneLine(access);
        g_accessTime = GetTickCount();
        g_accessLife = Number(JsonGet(p, "expires_in"));
        if (!refresh.empty() && refresh != g_refresh) {
            g_refresh = refresh;
            if (!polling) Save();
        }
        if (polling) { g_device.clear(); g_cookiesOnly = false; }
        return TOKEN_OK;
    }
    *error = OneLine(JsonString(JsonGet(p, "error")));
    if (*error == "authorization_pending") return TOKEN_WAIT;
    if (*error == "slow_down") return TOKEN_SLOWER;
    if (*error == "access_denied") return TOKEN_REFUSED;
    // The same word means "code too old" while signing in and "signed out by Google" later on.
    if (*error == "expired_token" || *error == "invalid_grant") return TOKEN_EXPIRED;
    return TOKEN_FAILED;
}

// Counts with Windows' running time, because the clock of an old PC may be wrong.
bool TokenFresh() {
    if (AccountByCookies()) return true;
    return !g_access.empty() && (GetTickCount() - g_accessTime) / 1000 + 300 < g_accessLife;
}

std::string AccountKeyHeader() { return "Authorization:Bearer " + g_access; }

void TokenDrop() { g_access.clear(); }

// ---------------------------------------------------------------- asking YouTube as a TV

static Request TvRequest(const char* path, const std::string& country, const std::string& what, bool page, bool second,
                         bool account = true) {
    Request r;
    // Cookies are for the website's own address only. It takes them from a TV too.
    bool cookies = account && AccountByCookies();
    r.host = second || cookies ? "www.youtube.com" : "youtubei.googleapis.com";
    r.path = std::string("/youtubei/v1/") + path + "?prettyPrint=false";
    if (cookies) r.headers = WebsiteHeaders();
    else if (account && AccountSignedIn()) r.headers = "Authorization: Bearer " + g_access + "\r\n";
    r.headers += "User-Agent: Mozilla/5.0 (Linux armeabi-v7a; Android 7.1.2; Fire OS 6.0) Cobalt/22.lts.3.306369-gold "
        "(unlike Gecko) v8/8.8.278.8-jit gles Starboard/13, Amazon_ATV_mediatek8695_2019/NS6294 "
        "(Amazon, AFTMM, Wireless) com.amazon.firetv.youtube/22.3.r2.v66.0\r\n";
    if (!cookies) r.headers += "Referer: https://www.youtube.com/tv\r\n";
    if (page && account && !g_channel.page.empty()) r.headers += "X-Goog-PageId: " + OneLine(g_channel.page) + "\r\n";
    r.json = "{\"context\":{\"client\":{\"clientName\":\"TVHTML5\",\"clientVersion\":\"7.20260901.15.00\","
        "\"tvAppInfo\":{\"appQuality\":\"TV_APP_QUALITY_FULL_ANIMATION\",\"zylonLeftNav\":true},"
        "\"hl\":\"en\",\"gl\":\"" + country + "\"}}," + what + "}";
    return r;
}

Request ChannelsRequest(bool second) {
    // As the website, because its answer also says if the cookies have run out.
    if (AccountByCookies()) return second ? WebsiteCheckRequest("US") : WebsiteAsk("account/accounts_list", "US", "", false);
    return TvRequest("account/accounts_list", "US", "\"accountReadMask\":{\"returnOwner\":true,"
        "\"returnBrandAccounts\":true,\"returnPersonaAccounts\":false}", false, second);
}

std::vector<Channel> ReadChannels(const std::string& json) {
    std::vector<Channel> all;
    for (const char* p = json.c_str(); (p = strstr(p, "\"accountItem\":")) != NULL; ) {
        p += 14;
        Channel c;
        c.name = JsonText(JsonGet(p, "accountName"));
        const char* no = JsonGet(p, "isDisabled");
        const char* own = JsonGet(p, "hasChannel");
        if (c.name.empty() || (no && *no == 't') || (own && *own == 'f')) continue;
        for (const char* t = JsonFirst(JsonGet(JsonGet(p, "accountPhoto"), "thumbnails")); t; t = JsonNext(t))
            c.photo = JsonString(JsonGet(t, "url"));
        if (c.photo.compare(0, 2, "//") == 0) c.photo = "https:" + c.photo;
        const char* now = JsonGet(p, "isSelected");
        c.selected = now && *now == 't';
        const char* t = JsonFirst(JsonGet(JsonGet(JsonGet(p, "serviceEndpoint"), "selectActiveIdentityEndpoint"), "supportedTokens"));
        for (; t; t = JsonNext(t)) {
            std::string id = JsonString(JsonGet(JsonGet(t, "pageIdToken"), "pageId"));
            if (!id.empty()) c.page = id;
        }
        all.push_back(c);
    }
    // The website's menu only has the channel that it was asked for.
    static const char mark[] = "\"activeAccountHeaderRenderer\":";
    const char* p = all.empty() ? strstr(json.c_str(), mark) : NULL;
    if (p) {
        p += sizeof mark - 1;
        Channel c;
        c.name = JsonText(JsonGet(p, "accountName"));
        c.page = g_channel.page;
        c.selected = true;
        for (const char* t = JsonFirst(JsonGet(JsonGet(p, "accountPhoto"), "thumbnails")); t; t = JsonNext(t))
            c.photo = JsonString(JsonGet(t, "url"));
        if (!c.name.empty()) all.push_back(c);
    }
    return all;
}

Request TvPageRequest(const std::string& country, const std::string& browse, const std::string& mask, const std::string& more, bool second) {
    Request r = TvRequest("browse", country, more.empty() ? "\"browseId\":" + Quoted(browse) : "\"continuation\":" + Quoted(more), true, second);
    if (!second) r.headers += "X-Goog-FieldMask: " + mask + "\r\n";
    return r;
}

#define WORDS "(simpleText,runs.text)"
#define WEB_HISTORY "(itemSectionRenderer.contents(" GO_ON ",lockupViewModel(contentId,contentType,contentImage.thumbnailViewModel." \
    "overlays.thumbnailBottomOverlayViewModel(progressBar.thumbnailOverlayProgressBarViewModel.startPercent," \
    "badges.thumbnailBadgeViewModel.text),metadata.lockupMetadataViewModel(title.content,metadata.contentMetadataViewModel." \
    "metadataRows.metadataParts.text(content,commandRuns.onTap.innertubeCommand.browseEndpoint.browseId))," \
    "rendererContext.commandContext.onTap.innertubeCommand.watchEndpoint.startTimeSeconds)," \
    "videoRenderer(videoId,title" WORDS ",lengthText" WORDS ",shortViewCountText" WORDS ",longBylineText.runs(text," \
    "navigationEndpoint.browseEndpoint.browseId),thumbnailOverlays.thumbnailOverlayResumePlaybackRenderer." \
    "percentDurationWatched))," GO_ON ")"

Request WebHistoryRequest(const std::string& country, const std::string& more) {
    Request r;
    r.host = "youtubei.googleapis.com";
    r.path = "/youtubei/v1/browse?prettyPrint=false";
    r.headers = "Authorization: Bearer " + g_access + "\r\n";
    if (!g_channel.page.empty()) r.headers += "X-Goog-PageId: " + OneLine(g_channel.page) + "\r\n";
    r.headers += "X-Goog-FieldMask: responseContext.mainAppWebResponseContext.loggedOut," +
        std::string(more.empty() ? "contents.twoColumnBrowseResultsRenderer.tabs.tabRenderer.content.sectionListRenderer.contents" WEB_HISTORY :
                    "onResponseReceivedActions.appendContinuationItemsAction.continuationItems" WEB_HISTORY) + "\r\n";
    r.json = "{\"context\":{\"client\":{\"clientName\":\"WEB\",\"clientVersion\":\"2.20260708.00.00\",\"hl\":\"en\",\"gl\":\"" + country +
             "\"}}," + (more.empty() ? "\"browseId\":\"FEhistory\"" : "\"continuation\":" + Quoted(more)) + "}";
    return r;
}

Request VideoRequest(const std::string& path, const std::string& country, const std::string& what,
                     const std::string& mask, bool second, bool account) {
    Request r = TvRequest(path.c_str(), country, what, true, second, account);
    if (!second && !mask.empty()) r.headers += "X-Goog-FieldMask: " + mask + "\r\n";
    return r;
}

static void Swap(std::string* s, const char* from, const char* to) {
    size_t p = s->find(from);
    if (p != std::string::npos) s->replace(p, strlen(from), to);
}

Request PlayerRequest(const std::string& video, const std::string& country, const std::string& cpn,
                      const std::string& sts, int way) {
    std::string what = "\"racyCheckOk\":true,\"contentCheckOk\":true,";
    if (way) what += "\"playbackContext\":{\"contentPlaybackContext\":{\"html5Preference\":\"HTML5_PREF_WANTS\","
        "\"signatureTimestamp\":" + sts + "}},";
    what += "\"videoId\":" + Quoted(video) + ",\"cpn\":" + Quoted(cpn);
    Request r = VideoRequest("player", country, what, "playabilityStatus(status,reason),"
        "playbackTracking(videostatsPlaybackUrl.baseUrl,videostatsWatchtimeUrl.baseUrl)", way == 2, true);
    if (way == 2) {                    // as an older TV, the way yt-dlp and SmartTube ask when the new one is refused
        Swap(&r.json, "\"7.20260901.15.00\"", "\"5.20260901\"");
        size_t a = r.headers.find("User-Agent: "), e = r.headers.find("\r\n", a);
        r.headers.replace(a, e - a, "User-Agent: Mozilla/5.0 (DirectFB; Linux x86_64) Cobalt/4.13031-qa (unlike Gecko) Starboard/1");
    }
    return r;
}

Request StatsRequest(const std::string& path) {
    Request r = TvRequest("", "US", "", true, true);
    r.path = path;
    r.json.clear();
    return r;
}

Request WebsiteRequest(const std::string& path) {
    Request r;
    r.host = "www.youtube.com";
    r.path = path;
    r.headers = "User-Agent: Mozilla/5.0 (Windows NT 10.0; Win64; x64) AppleWebKit/537.36 (KHTML, like Gecko) Chrome/140.0.0.0 Safari/537.36\r\n";
    return r;
}

std::string JsonShape(const std::string& json) {
    std::string all;
    int kinds = 0;
    for (const char* p = json.c_str(); *p && kinds < 40; ) {
        if (*p != '"') { p++; continue; }
        const char* e = JsonSkipString(p);
        std::string word(p, e - p);
        p = e;
        if (*JsonBlank(p) != ':' || word.size() < 10 || word.size() > 60) continue;
        if (word.find("Renderer\"") == std::string::npos && word.find("ViewModel\"") == std::string::npos &&
            word.find("Continuation\"") == std::string::npos) continue;
        if (all.find(word) != std::string::npos) continue;
        all += word + " ";
        kinds++;
    }
    return all.empty() ? "nothing" : all;
}
