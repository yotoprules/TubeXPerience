// Reads cookies.sqlite of Firefox and its relatives. SQLite itself would make the program a third bigger, and all that
// is needed is to go through one table, so this does only that. The format: https://www.sqlite.org/fileformat2.html
//
// An open browser writes new cookies to a second file first, cookies.sqlite-wal, so both are read. It locks them against
// other copies of SQLite, but not against reading. The files can be damaged or change while they are being read, so
// nothing in them is taken for granted.
#include <windows.h>
#include <shlobj.h>
#include <string.h>
#include "browser.h"

typedef std::wstring Str;

// ---------------------------------------------------------------- the file

static const DWORD MOST_BYTES = 64 << 20;
static const char MAGIC[] = "SQLite format 3";        // with its zero

struct Base {
    std::string file, log;             // log: the second one
    std::vector<const BYTE*> pages;    // the newest copy of each, the first one is at 0
    size_t size, usable;               // of a page
    size_t visits;                     // how many more pages may be looked at, as a damaged file can go in circles
};

struct Value { bool text; long long number; std::string s; };
typedef std::vector<Value> Row;

static DWORD Big(const BYTE* p, int n) { DWORD r = 0; while (n--) r = r << 8 | *p++; return r; }
static DWORD Little(const BYTE* p) { return p[0] | p[1] << 8 | p[2] << 16 | (DWORD)p[3] << 24; }

// Up to 9 bytes, of which all but the last carry 7 bits. False at the end of the data.
static bool Number(const BYTE** p, const BYTE* end, ULONGLONG* n) {
    *n = 0;
    for (int i = 0; i < 9 && *p < end; i++) {
        BYTE b = *(*p)++;
        if (i == 8) { *n = *n << 8 | b; return true; }
        *n = *n << 7 | (b & 127);
        if (!(b & 128)) return true;
    }
    return false;
}

static bool ReadWhole(const Str& path, std::string* to) {
    to->clear();
    HANDLE f = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, NULL, OPEN_EXISTING, 0, NULL);
    if (f == INVALID_HANDLE_VALUE) return false;
    DWORD size = GetFileSize(f, NULL), n = 0;
    bool ok = size <= MOST_BYTES;
    if (ok && size) {
        to->resize(size);
        ok = ReadFile(f, &(*to)[0], size, &n, NULL) != 0;
        to->resize(ok ? n : 0);
    }
    CloseHandle(f);
    return ok;
}

// The sums in the second file go on from one part to the next.
static void AddSum(const BYTE* p, size_t size, bool big, DWORD* a, DWORD* b) {
    for (size_t i = 0; i + 8 <= size; i += 8) {
        *a += (big ? Big(p + i, 4) : Little(p + i)) + *b;
        *b += (big ? Big(p + i + 4, 4) : Little(p + i + 4)) + *a;
    }
}

// Puts the pages of the second file over those of the first, up to the last change that is complete.
static void UseLog(Base* d) {
    const BYTE* w = (const BYTE*)d->log.data();
    size_t all = d->log.size(), step = 24 + d->size;
    if (all < 32 || (Big(w, 4) & ~1u) != 0x377F0682 || Big(w + 8, 4) != d->size) return;
    bool big = w[3] & 1;
    DWORD a = 0, b = 0;
    AddSum(w, 24, big, &a, &b);
    if (a != Big(w + 24, 4) || b != Big(w + 28, 4)) return;
    std::vector<const BYTE*> now = d->pages;
    for (size_t p = 32; p + step <= all; p += step) {
        const BYTE* f = w + p;
        DWORD page = Big(f, 4), whole = Big(f + 4, 4);
        AddSum(f, 8, big, &a, &b);
        AddSum(f + 24, d->size, big, &a, &b);
        // After these there can be older ones, which are no longer meant.
        if (memcmp(f + 8, w + 16, 8) || a != Big(f + 16, 4) || b != Big(f + 20, 4)) return;
        if (!page || page > MOST_BYTES / 512) return;
        if (page > now.size()) now.resize(page, NULL);
        now[page - 1] = f + 24;
        if (whole) { if (whole <= MOST_BYTES / 512) now.resize(whole, NULL); d->pages = now; }
    }
}

static bool OpenBase(const Str& path, Base* d) {
    std::string after;
    for (int i = 0; ; i++) {
        ReadWhole(path + L"-wal", &d->log);
        if (!ReadWhole(path, &d->file)) return false;
        ReadWhole(path + L"-wal", &after);
        // If the browser has just moved the changes from one file to the other, the two do not belong together.
        if (after.compare(0, 32, d->log, 0, 32) == 0 || i == 3) break;
        Sleep(50);
    }
    const BYTE* f = (const BYTE*)d->file.data();
    if (d->file.size() < 512 || !IsCookieBase(d->file)) return false;
    d->size = Big(f + 16, 2);
    if (d->size == 1) d->size = 65536;
    d->usable = d->size - f[20];
    if (d->size < 512 || (d->size & (d->size - 1)) || d->usable < 480) return false;
    for (size_t p = 0; p + d->size <= d->file.size(); p += d->size) d->pages.push_back(f + p);
    UseLog(d);
    f = d->pages.empty() ? NULL : d->pages[0];
    return f && Big(f + 56, 4) <= 1;   // the texts are in UTF-8
}

// ---------------------------------------------------------------- a table

static const BYTE* PageOf(Base* d, DWORD n) {
    if (!n || n > d->pages.size() || !d->visits) return NULL;
    d->visits--;
    return d->pages[n - 1];
}

static bool ReadRow(const std::string& data, Row* row) {
    const BYTE *start = (const BYTE*)data.data(), *end = start + data.size(), *p = start;
    ULONGLONG head, kind;
    if (!Number(&p, end, &head) || head > data.size()) return false;
    const BYTE *names = start + (size_t)head, *v = names;
    while (p < names) {
        if (!Number(&p, names, &kind)) return false;
        static const BYTE SIZES[] = { 0, 1, 2, 3, 4, 6, 8, 8, 0, 0, 0, 0 };
        ULONGLONG size = kind < 12 ? SIZES[kind] : (kind - 12) / 2;
        if (size > (ULONGLONG)(end - v)) return false;
        Value x = { kind >= 13 && (kind & 1), 0, std::string() };
        if (x.text) x.s.assign((const char*)v, (size_t)size);
        else if (kind == 9) x.number = 1;
        else if (kind && kind < 7) {
            ULONGLONG n = v[0] & 128 ? ~0ULL : 0;
            for (int i = 0; i < (int)size; i++) n = n << 8 | v[i];
            x.number = (long long)n;
        }
        row->push_back(x);
        v += (size_t)size;
    }
    return true;
}

// Calls take with each row of the table that starts at this page. False if the file is damaged.
static bool EachRow(Base* d, DWORD root, void (*take)(const Row&, void*), void* to, int depth = 0) {
    const BYTE* page = PageOf(d, root);
    if (!page || depth > 20) return false;
    const BYTE *h = page + (root == 1 ? 100 : 0), *end = page + d->usable;
    bool leaf = h[0] == 13;
    if (!leaf && h[0] != 5) return false;
    const BYTE* at = h + (leaf ? 8 : 12);
    int count = Big(h + 3, 2);
    if (at + 2 * count > end) return false;
    for (int i = 0; i < count; i++) {
        size_t where = Big(at + 2 * i, 2);
        if (where + 4 > d->usable) return false;
        const BYTE* p = page + where;
        if (!leaf) { if (!EachRow(d, Big(p, 4), take, to, depth + 1)) return false; continue; }
        ULONGLONG size, id;
        if (!Number(&p, end, &size) || !Number(&p, end, &id) || size > 1 << 20) return false;
        // What does not fit into the page goes on in others.
        size_t all = (size_t)size, most = d->usable - 35, here = all;
        if (all > most) {
            size_t least = (d->usable - 12) * 32 / 255 - 23;
            here = least + (all - least) % (d->usable - 4);
            if (here > most) here = least;
        }
        if (here + (here < all ? 4 : 0) > (size_t)(end - p)) return false;
        std::string data((const char*)p, here);
        DWORD next = here < all ? Big(p + here, 4) : 0;
        while (data.size() < all) {
            const BYTE* more = PageOf(d, next);
            if (!more) return false;
            size_t n = all - data.size(), fits = d->usable - 4;
            data.append((const char*)more + 4, n < fits ? n : fits);
            next = Big(more, 4);
        }
        Row row;
        if (!ReadRow(data, &row)) return false;
        take(row, to);
    }
    return leaf || EachRow(d, Big(h + 8, 4), take, to, depth + 1);
}

// ---------------------------------------------------------------- the cookies

struct Table { DWORD root; std::string made; };        // made: the command that made it, with the names of the columns

static void TakeTable(const Row& r, void* to) {
    if (r.size() < 5 || r[0].s != "table" || r[1].s != "moz_cookies") return;
    Table* t = (Table*)to;
    t->root = (DWORD)r[3].number;
    t->made = r[4].s;
}

enum Column { NAME, VALUE, HOST, KIND, COLUMNS };      // KIND: of which container, or of a page inside another one
struct Cookies { int at[COLUMNS]; std::vector<std::string> kinds, texts; };

// Their order is not the same in all versions.
static void FindColumns(const std::string& made, int* at) {
    static const char* const NAMES[] = { "name", "value", "host", "originAttributes" };
    for (int i = 0; i < COLUMNS; i++) at[i] = -1;
    size_t p = made.find('(');
    for (int n = 0, deep = 0; p != std::string::npos && p < made.size(); n++) {
        p = made.find_first_not_of(" \t\r\n\"`[", p + 1);
        if (p == std::string::npos) break;
        std::string name = made.substr(p, made.find_first_of(" \t\r\n\"`],)", p) - p);
        for (int i = 0; i < COLUMNS; i++) if (name == NAMES[i]) at[i] = n;
        for (; p < made.size() && (deep || made[p] != ','); p++) deep += made[p] == '(' ? 1 : made[p] == ')' ? -1 : 0;
    }
}

static void TakeCookie(const Row& r, void* to) {
    Cookies* c = (Cookies*)to;
    std::string v[COLUMNS];
    for (int i = 0; i < COLUMNS; i++) if (c->at[i] >= 0 && c->at[i] < (int)r.size()) v[i] = r[c->at[i]].s;
    if (v[HOST] != ".youtube.com" && v[HOST] != "www.youtube.com" && v[HOST] != "youtube.com") return;
    if (v[KIND].find("partitionKey") != std::string::npos || v[KIND].find("privateBrowsingId") != std::string::npos) return;
    if ((v[NAME] + v[VALUE]).find_first_of("\t\r\n") != std::string::npos) return;
    size_t k = 0;
    while (k < c->kinds.size() && c->kinds[k] != v[KIND]) k++;
    if (k == c->kinds.size()) { c->kinds.push_back(v[KIND]); c->texts.push_back(std::string()); }
    c->texts[k] += v[HOST] + "\tTRUE\t/\tTRUE\t0\t" + v[NAME] + "\t" + v[VALUE] + "\n";
}

bool IsCookieBase(const std::string& start) { return start.size() >= sizeof MAGIC && !memcmp(start.data(), MAGIC, sizeof MAGIC); }

static FILETIME ChangedAt(const Str& path) {
    WIN32_FILE_ATTRIBUTE_DATA a[2];
    ZeroMemory(a, sizeof a);
    GetFileAttributesExW(path.c_str(), GetFileExInfoStandard, &a[0]);
    GetFileAttributesExW((path + L"-wal").c_str(), GetFileExInfoStandard, &a[1]);
    return a[CompareFileTime(&a[1].ftLastWriteTime, &a[0].ftLastWriteTime) > 0].ftLastWriteTime;
}

bool ReadCookieBase(const Str& path, std::vector<BrowserSignIn>* to) {
    Base d;
    Table t = { 0, std::string() };
    Cookies c;
    if (!OpenBase(path, &d)) return false;
    d.visits = 2 * d.pages.size();
    if (!EachRow(&d, 1, TakeTable, &t) || !t.root) return false;
    FindColumns(t.made, c.at);
    if (c.at[NAME] < 0 || c.at[VALUE] < 0 || c.at[HOST] < 0) return false;
    if (!EachRow(&d, t.root, TakeCookie, &c)) return false;
    for (size_t i = 0; i < c.kinds.size(); i++) {
        if (c.texts[i].find("\tLOGIN_INFO\t") == std::string::npos) continue;      // it was there without signing in
        BrowserSignIn s;
        size_t id = c.kinds[i].find("userContextId=");
        if (id != std::string::npos)
            for (id += 14; id < c.kinds[i].size() && c.kinds[i][id] >= '0' && c.kinds[i][id] <= '9'; id++) s.profile += (wchar_t)c.kinds[i][id];
        if (!s.profile.empty()) s.profile = L"container " + s.profile;
        s.cookies = c.texts[i];
        s.changed = ChangedAt(path);
        to->push_back(s);
    }
    return true;
}

// ---------------------------------------------------------------- the browsers

static Str Wide(const std::string& s) {
    int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), NULL, 0);
    Str r(n, 0);
    if (n) MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), &r[0], n);
    return r;
}

static std::vector<Str> Folders(const Str& in, const wchar_t* name) {
    std::vector<Str> r;
    WIN32_FIND_DATAW d;
    HANDLE h = FindFirstFileW((in + L"\\" + name).c_str(), &d);
    if (h == INVALID_HANDLE_VALUE) return r;
    do if ((d.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) && d.cFileName[0] != L'.') r.push_back(in + L"\\" + d.cFileName);
    while (FindNextFileW(h, &d));
    FindClose(h);
    return r;
}

static Str Last(const Str& path) { return path.substr(path.rfind(L'\\') + 1); }

// folder: with a profiles.ini in it, which names the folder of each profile.
static int TakeProfiles(const Str& folder, std::vector<BrowserSignIn>* to) {
    std::string ini;
    if (!ReadWhole(folder + L"\\profiles.ini", &ini)) return 0;
    int found = 0;
    std::vector<Str> done;
    for (size_t p = 0; p < ini.size(); ) {
        size_t e = ini.find_first_of("\r\n", p);
        if (e == std::string::npos) e = ini.size();
        std::string line = ini.substr(p, e - p);
        p = e + 1;
        if (line.compare(0, 5, "Path=") != 0 || line.size() < 6) continue;
        Str path = Wide(line.substr(5));
        for (size_t i = 0; i < path.size(); i++) if (path[i] == L'/') path[i] = L'\\';
        if (path.find(L':') == Str::npos && path[0] != L'\\') path = folder + L"\\" + path;
        bool again = false;
        for (size_t i = 0; i < done.size(); i++) again = again || done[i] == path;
        done.push_back(path);
        size_t before = to->size();
        if (again || !ReadCookieBase(path + L"\\cookies.sqlite", to)) continue;
        found++;
        // Most are called like x7k2m9qa.default-release, and the first part tells the user nothing.
        Str name = Last(path);
        size_t dot = name.find(L'.');
        if (dot != Str::npos && dot + 1 < name.size()) name.erase(0, dot + 1);
        for (size_t i = before; i < to->size(); i++) {
            BrowserSignIn& s = (*to)[i];
            s.browser = Last(folder);
            s.profile = s.profile.empty() ? name : name + L", " + s.profile;
        }
    }
    return found;
}

int FindBrowserSignIns(std::vector<BrowserSignIn>* to) {
    wchar_t dir[MAX_PATH];
    int found = 0;
    // Firefox is in Mozilla\Firefox, Mypal in Mypal68, and others have a place like one of these.
    if (SHGetFolderPathW(NULL, CSIDL_APPDATA, NULL, 0, dir) == S_OK) {
        std::vector<Str> a = Folders(dir, L"*");
        for (size_t i = 0; i < a.size(); i++) {
            found += TakeProfiles(a[i], to);
            std::vector<Str> b = Folders(a[i], L"*");
            for (size_t k = 0; k < b.size(); k++) found += TakeProfiles(b[k], to);
        }
    }
    // Firefox from the Microsoft Store has a place of its own.
    if (SHGetFolderPathW(NULL, CSIDL_LOCAL_APPDATA, NULL, 0, dir) == S_OK) {
        std::vector<Str> a = Folders(Str(dir) + L"\\Packages", L"Mozilla.Firefox*");
        for (size_t i = 0; i < a.size(); i++) found += TakeProfiles(a[i] + L"\\LocalCache\\Roaming\\Mozilla\\Firefox", to);
    }
    for (size_t i = 1; i < to->size(); i++)
        for (size_t k = i; k && CompareFileTime(&(*to)[k].changed, &(*to)[k - 1].changed) > 0; k--) std::swap((*to)[k], (*to)[k - 1]);
    return found;
}
