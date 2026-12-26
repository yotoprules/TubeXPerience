#include <windows.h>
#include <stdlib.h>
#include <string.h>
#include "download.h"
#include "mbedtls/sha256.h"

// SourceForge sends a web page instead of the file to anything that calls itself Mozilla.
static const char HEADERS[] = "User-Agent: xp-video-client/1.0\r\nAccept: */*\r\n";

static bool SplitUrl(const std::string& url, std::string* host, std::string* path) {
    if (url.compare(0, 8, "https://") != 0) return false;
    size_t p = url.find('/', 8);
    *host = url.substr(8, p == std::string::npos ? p : p - 8);
    *path = p == std::string::npos ? "/" : url.substr(p);
    for (size_t i = 0; i < host->size(); i++) if ((*host)[i] >= 'A' && (*host)[i] <= 'Z') (*host)[i] += 32;
    for (size_t i = 0; i < url.size(); i++) if ((unsigned char)url[i] <= ' ') return false;
    return !host->empty();
}

// Asks for an address, and for the ones that it leads to.
static bool Follow(Net* n, std::string url, const std::string& extra, std::string* body, std::string* error, NetAnswer* a) {
    for (int i = 0; i < 8; i++) {
        std::string host, path;
        if (!SplitUrl(url, &host, &path)) { *error = "the server sent us to an address that is not secure"; return false; }
        error->clear();
        if (NetGet(n, host, path, HEADERS + extra, "", body, error, a)) return true;
        if (a->status < 301 || a->status > 308 || a->location.empty()) return false;
        url = a->location[0] == '/' ? "https://" + host + a->location : a->location;
    }
    *error = "the server sent us around in circles";
    return false;
}

bool FetchText(Net* n, const std::string& url, std::string* text, std::string* error) {
    NetAnswer a;
    return Follow(n, url, "", text, error, &a);
}

bool LatestRelease(Net* n, const std::string& repo, std::string* tag, std::string* error) {
    std::string url = "https://github.com/" + repo + "/releases/latest", host, path, body;
    for (int i = 0; i < 5; i++) {
        NetAnswer a;
        if (!SplitUrl(url, &host, &path)) break;
        error->clear();
        if (NetGet(n, host, path, HEADERS, "", &body, error, &a)) break;
        if (a.status < 301 || a.status > 308 || a.location.empty()) return false;
        url = a.location[0] == '/' ? "https://" + host + a.location : a.location;
        size_t p = url.find("/releases/tag/");
        if (p == std::string::npos) continue;          // the repository may have a new name
        *tag = url.substr(p + 14);
        for (size_t k = 0; k < tag->size(); k++) {
            char c = (*tag)[k];
            if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '.' || c == '-' || c == '_')) tag->clear();
        }
        if (!tag->empty()) { error->clear(); return true; }     // the redirect counted as an error
        break;
    }
    *error = "GitHub names no newest release";
    return false;
}

std::string ReleaseFile(const std::string& repo, const std::string& tag, const std::string& file) {
    return "https://github.com/" + repo + "/releases/download/" + tag + "/" + file;
}

std::string SumOf(const std::string& list, const std::string& file) {
    for (size_t p = 0; p < list.size(); ) {
        size_t e = list.find('\n', p);
        if (e == std::string::npos) e = list.size();
        std::string line = list.substr(p, e - p);
        p = e + 1;
        while (!line.empty() && (line[line.size() - 1] == '\r' || line[line.size() - 1] == ' ')) line.erase(line.size() - 1);
        size_t s = line.find_first_not_of("0123456789abcdefABCDEF");
        if (s != 64) continue;
        size_t f = line.find_first_not_of(" *", s);
        if (f == std::string::npos || f == s || line.compare(f, std::string::npos, file) != 0) continue;
        line.erase(64);
        for (size_t i = 0; i < 64; i++) if (line[i] >= 'A' && line[i] <= 'F') line[i] += 32;
        return line;
    }
    return std::string();
}

std::string FileSum(const wchar_t* file) {
    static const char hex[] = "0123456789abcdef";
    std::string r;
    HANDLE f = CreateFileW(file, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, FILE_FLAG_SEQUENTIAL_SCAN, NULL);
    if (f == INVALID_HANDLE_VALUE) return r;
    mbedtls_sha256_context c;
    mbedtls_sha256_init(&c);
    mbedtls_sha256_starts_ret(&c, 0);
    static const DWORD SIZE = 65536;
    unsigned char* b = (unsigned char*)malloc(SIZE);
    DWORD n = 0;
    BOOL ok = b != NULL;
    while (ok && (ok = ReadFile(f, b, SIZE, &n, NULL)) && n) mbedtls_sha256_update_ret(&c, b, n);
    unsigned char sum[32];
    mbedtls_sha256_finish_ret(&c, sum);
    mbedtls_sha256_free(&c);
    free(b);
    CloseHandle(f);
    if (ok) for (int i = 0; i < 32; i++) { r += hex[sum[i] >> 4]; r += hex[sum[i] & 15]; }
    return r;
}

struct Target {
    HANDLE f;
    long long done, total;
    NetAnswer* answer;
    DownloadProgress progress;
    void* context;
    bool asked, begun, stopped, full;  // asked: for the rest of the file only
};

static bool Take(void* p, int status, size_t length, const char* data, size_t size) {
    Target* t = (Target*)p;
    if (!t->begun) {
        t->begun = true;
        if (status == 206 && t->asked) t->total = t->answer->total;
        else {                         // the whole file, even if we asked for the rest
            SetFilePointer(t->f, 0, NULL, FILE_BEGIN);
            SetEndOfFile(t->f);
            t->done = 0;
            t->total = length;
        }
    }
    DWORD w = 0;
    if (!WriteFile(t->f, data, (DWORD)size, &w, NULL) || w != size) { t->full = true; return false; }
    t->done += size;
    if (t->progress && !t->progress(t->context, t->done, t->total)) { t->stopped = true; return false; }
    return true;
}

bool Download(Net* n, const std::string& url, const wchar_t* file, const std::string& sha256,
              DownloadProgress progress, void* context, std::string* error) {
    Target t;
    ZeroMemory(&t, sizeof t);
    t.progress = progress;
    t.context = context;
    t.f = CreateFileW(file, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, 0, NULL);
    if (t.f == INVALID_HANDLE_VALUE) { *error = "the folder cannot be written to"; return false; }
    bool ok = false;
    for (int attempt = 0; attempt < 4 && !ok; attempt++) {
        if (attempt) Sleep(1000 * attempt);
        if (progress && !progress(context, t.done, t.total)) { t.stopped = true; break; }
        NetAnswer a;
        a.sink = Take;
        a.context = &t;
        t.answer = &a;
        t.begun = false;
        t.asked = t.done > 0;
        std::string range, body;
        if (t.asked) {
            char b[48];
            wsprintfA(b, "Range: bytes=%lu-\r\n", (unsigned long)t.done);
            range = b;
        }
        // Without a length, an answer that breaks off looks like a complete one. The checksum tells.
        ok = Follow(n, url, range, &body, error, &a);
        if (t.stopped || t.full || (!ok && a.status >= 400 && a.status < 500 && a.status != 408 && a.status != 429)) break;
    }
    CloseHandle(t.f);
    if (t.stopped) *error = "stopped";
    else if (t.full) *error = "the file could not be written. The disk may be full";
    else if (ok && FileSum(file) != sha256) { *error = "the downloaded file is not the one that it should be"; ok = false; }
    if (!ok) DeleteFileW(file);
    return ok;
}

int CompareVersions(const char* a, const char* b) {
    while (*a && (*a < '0' || *a > '9')) a++;
    while (*b && (*b < '0' || *b > '9')) b++;
    for (;;) {
        char *x, *y;
        unsigned long m = strtoul(a, &x, 10), k = strtoul(b, &y, 10);
        if (m != k) return m < k ? -1 : 1;
        a = *x == '.' ? x + 1 : "";
        b = *y == '.' ? y + 1 : "";
        if (!*a && !*b) return 0;
    }
}
