#include <windows.h>
#include <wincrypt.h>
#include "json.h"
#include "website.h"

#define ORIGIN "https://www.youtube.com"

static std::string g_cookies;

// ---------------------------------------------------------------- the cookies

static std::string CookieValue(const char* name) {
    std::string all = "; " + g_cookies + ";", key = std::string("; ") + name + "=";
    size_t p = all.find(key);
    if (p == std::string::npos) return std::string();
    p += key.size();
    return all.substr(p, all.find(';', p) - p);
}

static void AddCookie(std::string* all, const std::string& name, const std::string& value) {
    if (name.empty()) return;
    for (size_t i = 0; i < name.size(); i++) if ((unsigned char)name[i] <= 32 || (unsigned char)name[i] > 126 || strchr("=;,\"", name[i])) return;
    for (size_t i = 0; i < value.size(); i++) if ((unsigned char)value[i] <= 32 || (unsigned char)value[i] > 126 || value[i] == ';') return;
    if (("; " + *all).find("; " + name + "=") != std::string::npos) return;
    if (!all->empty()) *all += "; ";
    *all += name + "=" + value;
}

static bool YouTubes(std::string domain) {
    if (!domain.empty() && domain[0] == '.') domain.erase(0, 1);
    return domain == "youtube.com" || domain == "www.youtube.com";
}

// One cookie in each line: domain, for all below it, path, https only, end, name, value, with tabs between them.
// The file can hold those of every website, and only YouTube's are taken.
static std::string FromFile(const std::string& text) {
    std::string all;
    for (size_t p = 0; p < text.size(); ) {
        size_t e = text.find_first_of("\r\n", p);
        if (e == std::string::npos) e = text.size();
        std::string line = text.substr(p, e - p), part[7];
        p = e + 1;
        if (line.compare(0, 10, "#HttpOnly_") == 0) line.erase(0, 10);
        int n = 0;
        for (size_t a = 0; n < 7; n++) {
            size_t b = line.find('\t', a);
            part[n] = line.substr(a, b == std::string::npos ? b : b - a);
            if (b == std::string::npos) { n++; break; }
            a = b + 1;
        }
        if (n == 7 && YouTubes(part[0])) AddCookie(&all, part[5], part[6]);
    }
    return all;
}

static std::string FromLine(const std::string& text) {
    std::string all;
    size_t p = text.find_first_not_of(" \t\r\n");
    if (p == std::string::npos) return all;
    if (!_strnicmp(text.c_str() + p, "cookie:", 7)) p += 7;
    while (p < text.size()) {
        size_t e = text.find(';', p);
        if (e == std::string::npos) e = text.size();
        size_t a = text.find_first_not_of(" \t\r\n", p), q = text.find('=', p), z = text.find_last_not_of(" \t\r\n", e - 1);
        if (a < e && q < e && z != std::string::npos && z >= q) AddCookie(&all, text.substr(a, q - a), text.substr(q + 1, z - q));
        p = e + 1;
    }
    return all;
}

void WebsiteLoad() { g_cookies = ReadSecret(L"website.dat"); }
bool WebsiteSignedIn() { return !g_cookies.empty(); }
const std::string& WebsiteCookieLine() { return g_cookies; }

void WebsiteForget() {
    g_cookies.clear();
    ForgetSecret(L"website.dat");
}

bool WebsiteKeep(const std::string& text, std::string* why) {
    std::string before = g_cookies, now = text.find('\t') != std::string::npos ? FromFile(text) : FromLine(text);
    if (now.empty()) { *why = "There are no YouTube cookies in it."; return false; }
    g_cookies = now;
    // Without the first, the website treats a browser as signed out. The others are what the proof is made from.
    if (CookieValue("LOGIN_INFO").empty() || (CookieValue("SAPISID").empty() && CookieValue("__Secure-3PAPISID").empty())) {
        *why = "These cookies are not from a browser that is signed in at youtube.com.";
        g_cookies = before;
        return false;
    }
    if (!KeepSecret(L"website.dat", now)) {
        *why = "Windows could not save them.";
        g_cookies = before;
        return false;
    }
    return true;
}

// ---------------------------------------------------------------- asking as the website

static std::string Sha1(const std::string& s) {
    HCRYPTPROV p = 0;
    HCRYPTHASH h = 0;
    BYTE b[20];
    DWORD n = sizeof b;
    std::string r;
    if (CryptAcquireContextW(&p, NULL, NULL, PROV_RSA_FULL, CRYPT_VERIFYCONTEXT)) {
        if (CryptCreateHash(p, CALG_SHA1, 0, 0, &h)) {
            if (CryptHashData(h, (const BYTE*)s.data(), (DWORD)s.size(), 0) && CryptGetHashParam(h, HP_HASHVAL, b, &n, 0))
                for (DWORD i = 0; i < n; i++) { r += "0123456789abcdef"[b[i] >> 4]; r += "0123456789abcdef"[b[i] & 15]; }
            CryptDestroyHash(h);
        }
        CryptReleaseContext(p, 0);
    }
    return r;
}

static std::string Proof(const char* scheme, const std::string& id) {
    if (id.empty()) return std::string();
    FILETIME ft;
    GetSystemTimeAsFileTime(&ft);
    char now[24];
    wsprintfA(now, "%lu", (DWORD)((((ULONGLONG)ft.dwHighDateTime << 32 | ft.dwLowDateTime) - 116444736000000000ULL) / 10000000));
    return std::string(" ") + scheme + " " + now + "_" + Sha1(std::string(now) + " " + id + " " ORIGIN);
}

std::string WebsiteHeaders() {
    if (g_cookies.empty()) return std::string();
    std::string third = CookieValue("__Secure-3PAPISID"), id = CookieValue("SAPISID");
    return "Cookie: " + g_cookies + "\r\nAuthorization:" + Proof("SAPISIDHASH", id.empty() ? third : id) +
        Proof("SAPISID1PHASH", CookieValue("__Secure-1PAPISID")) + Proof("SAPISID3PHASH", third) +
        "\r\nOrigin: " ORIGIN "\r\nX-Origin: " ORIGIN "\r\nReferer: " ORIGIN "/\r\nX-Goog-AuthUser: 0\r\n";
}

Request WebsiteAsk(const std::string& path, const std::string& country, const std::string& what, bool channel) {
    static const char version[] = "2.20260708.00.00";
    Request r;
    r.host = "www.youtube.com";
    r.path = "/youtubei/v1/" + path + "?prettyPrint=false";
    r.headers = WebsiteHeaders() + "User-Agent: Mozilla/5.0 (Windows NT 10.0; Win64; x64; rv:140.0) Gecko/20100101 Firefox/140.0\r\n"
        "X-YouTube-Client-Name: 1\r\nX-YouTube-Client-Version: " + version + "\r\n";
    std::string page = channel ? AccountChannel().page : std::string(), user;
    if (!page.empty() && page.find_first_not_of("0123456789") == std::string::npos) {
        r.headers += "X-Goog-PageId: " + page + "\r\n";
        user = ",\"user\":{\"onBehalfOfUser\":\"" + page + "\"}";
    }
    r.json = std::string("{\"context\":{\"client\":{\"clientName\":\"WEB\",\"clientVersion\":\"") + version + "\",\"hl\":\"en\",\"gl\":\"" +
             country + "\"}" + user + "}" + (what.empty() ? "" : ",") + what + "}";
    return r;
}

bool WebsiteLoggedOut(const std::string& json) {
    const char* p = JsonGet(JsonGet(JsonGet(json.c_str(), "responseContext"), "mainAppWebResponseContext"), "loggedOut");
    return p && *p == 't';
}

Request WebsiteCheckRequest(const std::string& country) { return WebsiteAsk("account/account_menu", country, ""); }

std::string ReadWebsiteName(const std::string& json) {
    static const char mark[] = "\"activeAccountHeaderRenderer\":";
    const char* p = strstr(json.c_str(), mark);
    return p ? JsonText(JsonGet(p + sizeof mark - 1, "accountName")) : std::string();
}
