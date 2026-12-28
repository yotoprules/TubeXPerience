#include <winsock2.h>
#include <windows.h>
#include <stdlib.h>
#include <string.h>
#include <vector>
#include "net.h"
#include "relay.h"

enum { FIRST_PIECE = 128 << 10, KEPT = 3 };

static CRITICAL_SECTION g_lock;
static std::string g_url, g_first;     // the file being served and how it begins
static long long g_total;              // its length
static int g_turn;                     // grows with every new file, so that old threads stop
static Net* g_idle[KEPT];              // open connections to YouTube, for the next to use
static SOCKET g_listen;
static std::string g_base;             // our address
static HWND g_window;
static UINT g_logMsg, g_soundMsg;
static int g_soundSerial;
static int g_link;                    // counts the links the sound has had
static DWORD g_told;                  // when we reported that the current one is refused, 0 if not

static std::string Number(int n) { char b[16]; wsprintfA(b, "%d", n); return b; }

// For places in files, which can be larger than 2 GB.
static std::string Big(long long n) {
    std::string s;
    do s.insert(s.begin(), (char)('0' + n % 10)); while (n /= 10);
    return s;
}

static void Note(const std::string& s) {
    std::string* m = new std::string(s);
    if (!PostMessageW(g_window, g_logMsg, 0, (LPARAM)m)) delete m;
}

// Collects an answer of any length in a string.
static bool Keep(void* context, int, size_t, const char* data, size_t size) {
    std::string* s = (std::string*)context;
    if (s->size() + size > 16 << 20) return false;
    s->append(data, size);
    return true;
}

// To fetch and decrypt a piece of video at full speed takes a Pentium 4 a few tenths of a second. MPlayer then has too
// little of the processor, leaves out pictures and falls behind, with every piece. So a piece that is not needed yet
// is spread over a longer time there. at: the part of it that is there. A slow connection is not slowed down further.
// Returns for how long it has waited.
static int Spread(DWORD since, double at, int ms) {
    static int processors;
    if (!processors) {
        SYSTEM_INFO si;
        GetSystemInfo(&si);
        processors = si.dwNumberOfProcessors;
    }
    int early = (int)(at * ms) - (int)(GetTickCount() - since);
    if (processors > 2 || early < 10) return 0;
    if (early > 200) early = 200;
    Sleep(early);
    return early;
}

static Net* TakeNet() {
    Net* n = NULL;
    EnterCriticalSection(&g_lock);
    for (int i = 0; i < KEPT && !n; i++) if (g_idle[i]) { n = g_idle[i]; g_idle[i] = NULL; }
    LeaveCriticalSection(&g_lock);
    return n ? n : NetOpen();
}

static void ReturnNet(Net* n) {
    EnterCriticalSection(&g_lock);
    for (int i = 0; i < KEPT && n; i++) if (!g_idle[i]) { g_idle[i] = n; n = NULL; }
    LeaveCriticalSection(&g_lock);
    if (n) NetClose(n);
}

static bool Current(int turn) {
    EnterCriticalSection(&g_lock);
    bool yes = turn == g_turn;
    LeaveCriticalSection(&g_lock);
    return yes;
}

// Asks for url, also at another place if the server says so. *status is 0 when all went well.
static bool Get(Net* n, std::string url, const std::string& headers, bool (*sink)(void*, int, size_t, const char*, size_t),
                void* context, int* status, long long* total = NULL, int* newest = NULL) {
    for (int hops = 0; hops < 4; hops++) {
        size_t slash = url.find('/', 8);
        if (url.compare(0, 8, "https://") != 0 || slash == std::string::npos) { *status = -1; return false; }
        std::string body, error;
        NetAnswer a;
        a.sink = sink;
        a.context = context;
        bool ok = NetGet(n, url.substr(8, slash - 8), url.substr(slash), headers, "", &body, &error, &a);
        *status = ok ? 0 : a.status ? a.status : -1;
        if (newest) *newest = a.newest;
        if (ok) { if (total) *total = a.total; return true; }
        if (a.location.empty()) return false;
        url = a.location;
    }
    return false;
}

// Gets size bytes of the sound from at.
static bool Piece(Net* n, const std::string& url, long long at, int size, std::string* data, long long* total, int* status) {
    data->clear();
    if (!Get(n, url, "Range: bytes=" + Number((int)at) + "-" + Number((int)at + size - 1) + "\r\n", Keep, data, status, total)) return false;
    if (*total) return true;
    *total = (long long)data->size();       // it sent the whole file
    return at == 0;
}

struct Opening { std::string url; HWND window; UINT msg; int serial, turn; };

static DWORD WINAPI OpenThread(void* p) {
    Opening* o = (Opening*)p;
    std::string data;
    long long total = 0;
    int status = -1;
    Net* n = TakeNet();
    DWORD since = GetTickCount();
    while (n && Current(o->turn)) {
        if (Piece(n, o->url, 0, FIRST_PIECE, &data, &total, &status)) break;
        if (GetTickCount() - since > 10000) break;
        Sleep(1000);
    }
    if (n) ReturnNet(n);
    EnterCriticalSection(&g_lock);
    bool current = o->turn == g_turn;
    if (current && !status) { g_url = o->url; g_first.swap(data); g_total = total; g_soundMsg = o->msg; g_soundSerial = o->serial; g_link++; g_told = 0; }
    LeaveCriticalSection(&g_lock);
    if (current) PostMessageW(o->window, o->msg, o->serial, status);
    delete o;
    return 0;
}

void RelayOpen(const std::string& url, HWND window, UINT msg, int serial) {
    EnterCriticalSection(&g_lock);
    int turn = ++g_turn;
    g_url.clear();
    g_first.clear();
    g_total = 0;
    LeaveCriticalSection(&g_lock);
    if (url.empty()) return;
    Opening* o = new Opening;
    o->url = url;
    o->window = window;
    o->msg = msg;
    o->serial = serial;
    o->turn = turn;
    HANDLE th = CreateThread(NULL, 0, OpenThread, o, 0, NULL);
    if (th) CloseHandle(th);
}

static bool SendAll(SOCKET s, const char* p, size_t n) {
    while (n) {
        int r = send(s, p, (int)n, 0);
        if (r <= 0) return false;
        p += r;
        n -= r;
    }
    return true;
}

// Has MPlayer lost interest?
static bool HungUp(SOCKET s) {
    char c;
    u_long there = 0;
    fd_set r;
    timeval none = { 0, 0 };
    FD_ZERO(&r);
    FD_SET(s, &r);
    return select(0, &r, NULL, NULL, &none) > 0 && !ioctlsocket(s, FIONREAD, &there) && !there && recv(s, &c, 1, 0) <= 0;
}

static void Refuse(SOCKET s) {
    static const char no[] = "HTTP/1.1 404 No\r\nContent-Length: 0\r\nConnection: close\r\n\r\n";
    SendAll(s, no, sizeof no - 1);
}

// ---------------------------------------------------------------- video

enum { AHEAD = 2, FETCHERS = 2, SPREAD_MS = 2000, FILM_PART = 10 << 20, LIVE_BEHIND = 3, LIVE_PATIENCE_MS = 20000 };

struct Part { int index; size_t length /* 0: unknown */; std::string data; bool busy, done, failed; };   // about 5 seconds of video
static int g_videoTurn;                        // grows with every new video
static std::string g_listUrl, g_list;          // the playlist, and the one we make of it
static int g_listState;                        // 0 on its way, 1 there, -1 refused
static std::vector<std::string> g_pieces;      // the addresses
static std::vector<Part*> g_held;            // what we have or are fetching
static std::vector<int> g_waiting;             // what MPlayer waits for right now
static int g_want;                             // the last one it asked for
static bool g_mended;                          // this video's pieces need MendPiece
static bool g_described;                       // the log has a line about them
static std::string g_filmUrl;                  // the video if it is one file
static bool g_filmMPlayer;                     // and who plays it
static long long g_filmTotal;                  // its length, 0 if not known yet
static int g_filmOrder;                        // counts the times that MPlayer asked for it. Only the last one matters
static long long g_filmFrom, g_filmAt;         // what it has got since then, in bytes
struct Mark { long long at; double time; };    // a place in the film where a picture begins that needs no other
static std::string g_filmHead;                 // its beginning, until the marks are found in there
static std::vector<Mark> g_filmMarks;          // the last one is the end. Empty if there is no list of them
static bool g_filmRead;                        // we have looked
static std::string g_liveSoundUrl;             // of a live video in pieces, whose picture is g_filmUrl
static int g_liveFirst;                        // the piece that both begin with, 0 if not known yet
static HWND g_filmWindow;
static UINT g_filmMsg;                         // of a live video: 0 after it was posted
static int g_filmLink;                         // as g_link and g_told, for a video that is one file
static DWORD g_filmTold;
static int g_filmSerial;
static HANDLE g_wake;                          // semaphore

static Part* Held(int i) {
    for (size_t k = 0; k < g_held.size(); k++) if (g_held[k]->index == i) return g_held[k];
    return NULL;
}

static bool Waiting(int i) {
    for (size_t k = 0; k < g_waiting.size(); k++) if (g_waiting[k] == i) return true;
    return false;
}

static bool Useful(int i) { return Waiting(i) || (i >= g_want - 1 && i <= g_want + AHEAD); }

// Lets go of what has been played or was skipped. Called with the lock held.
static void DropPieces(bool all) {
    for (size_t k = g_held.size(); k-- > 0; ) {
        if (g_held[k]->busy || (!all && Useful(g_held[k]->index))) continue;
        delete g_held[k];
        g_held.erase(g_held.begin() + k);
    }
}

struct Filling { Part* piece; int turn; size_t have, skip; DWORD since; int waited; };

static bool Fill(void* context, int status, size_t length, const char* data, size_t size) {
    Filling* f = (Filling*)context;
    if (status == 200 && f->skip) {            // it ignored that we already have the beginning
        size_t n = f->skip < size ? f->skip : size;
        f->skip -= n;
        data += n;
        size -= n;
    }
    EnterCriticalSection(&g_lock);
    bool go = f->turn == g_videoTurn && Useful(f->piece->index), ahead = f->piece->index > g_want && !Waiting(f->piece->index);
    double at = 0;
    if (go) {
        f->piece->length = !length ? 0 : status == 206 ? f->have + length : length;
        if (f->piece->length < 16 << 20) f->piece->data.reserve(f->piece->length);
        f->piece->data.append(data, size);
        at = (double)f->piece->data.size() / (f->piece->length ? f->piece->length : 1 << 20);
    }
    LeaveCriticalSection(&g_lock);
    if (go && ahead) f->waited += Spread(f->since, at < 1 ? at : 1, SPREAD_MS);
    return go;
}

static DWORD WINAPI FetchThread(void*) {
    Net* n = NULL;
    for (;;) {
        WaitForSingleObject(g_wake, 1000);
        for (;;) {
            EnterCriticalSection(&g_lock);
            int turn = g_videoTurn, index = -1;
            for (size_t k = 0; k < g_waiting.size() && index < 0; k++) if (!Held(g_waiting[k])) index = g_waiting[k];
            for (int i = g_want; i <= g_want + AHEAD && index < 0; i++)
                if (i < (int)g_pieces.size() && !Held(i)) index = i;
            std::string url;
            Filling f = { NULL, turn, 0, 0, 0, 0 };
            if (index >= 0 && index < (int)g_pieces.size()) {
                DropPieces(false);
                url = g_pieces[index];
                f.piece = new Part;
                f.piece->index = index;
                f.piece->length = 0;
                f.piece->busy = true;
                f.piece->done = f.piece->failed = false;
                g_held.push_back(f.piece);
            }
            LeaveCriticalSection(&g_lock);
            if (!f.piece) break;
            if (!n) n = NetOpen();

            DWORD since = f.since = GetTickCount();
            bool ok = false;
            int status = 0;
            for (int tries = 0; n && !ok && tries < 5; tries++) {
                if (tries) Sleep(300 * tries);
                EnterCriticalSection(&g_lock);
                bool go = turn == g_videoTurn && Useful(index);
                f.have = f.skip = f.piece->data.size();
                LeaveCriticalSection(&g_lock);
                if (!go) break;
                ok = Get(n, url, f.skip ? "Range: bytes=" + Number((int)f.skip) + "-\r\n" : std::string(), Fill, &f, &status);
            }
            EnterCriticalSection(&g_lock);
            f.piece->busy = false;
            if (ok) f.piece->length = f.piece->data.size();
            f.piece->done = ok;
            f.piece->failed = !ok;
            int kb = (int)f.piece->data.size() / 1024;
            bool current = turn == g_videoTurn, useful = Useful(index);
            if (!current || !useful) {                       // skipped meanwhile
                for (size_t k = 0; k < g_held.size(); k++) if (g_held[k] == f.piece) { g_held.erase(g_held.begin() + k); break; }
                delete f.piece;
            }
            LeaveCriticalSection(&g_lock);
            DWORD ms = GetTickCount() - since - f.waited;
            if (current && useful && (!ok || ms > 1500))
                Note("Video piece " + Number(index) + (ok ? " was slow: " : " failed (" + Number(status) + ") after ") +
                     Number(ms) + " ms, " + Number(kb) + " KB");
        }
    }
}

// Reads the playlist and puts our own addresses in it.
static DWORD WINAPI ListThread(void* p) {
    int turn = (int)(INT_PTR)p;
    EnterCriticalSection(&g_lock);
    std::string url = g_listUrl;
    LeaveCriticalSection(&g_lock);
    Net* n = TakeNet();
    std::string text;
    int status = -1;
    DWORD since = GetTickCount();
    while (n) {
        text.clear();
        if (Get(n, url, "", Keep, &text, &status)) break;
        text.clear();
        EnterCriticalSection(&g_lock);
        bool current = turn == g_videoTurn;
        LeaveCriticalSection(&g_lock);
        if (!current || GetTickCount() - since > 8000) break;
        Sleep(700);
    }
    if (n) ReturnNet(n);
    std::string ours;
    std::vector<std::string> pieces;
    // Live videos, and kinds we do not know, go to MPlayer as they are.
    bool plain = text.find("#EXT-X-ENDLIST") != std::string::npos && text.find("#EXT-X-MAP") == std::string::npos &&
                 text.find("#EXT-X-BYTERANGE") == std::string::npos && text.find("#EXT-X-KEY") == std::string::npos;
    for (size_t at = 0; plain && at < text.size(); ) {
        size_t end = text.find('\n', at);
        if (end == std::string::npos) end = text.size();
        size_t last = end;
        while (last > at && (text[last - 1] == '\r' || text[last - 1] == ' ')) last--;
        if (last > at && text[at] == '#') ours.append(text, at, last - at);
        else if (last > at) {
            std::string piece(text, at, last - at);
            if (piece.compare(0, 8, "https://") != 0) { plain = false; break; }
            ours += g_base + "piece/" + Number(turn) + "/" + Number((int)pieces.size()) + ".ts";
            pieces.push_back(piece);
        }
        if (last > at) ours += "\n";
        at = end + 1;
    }
    EnterCriticalSection(&g_lock);
    if (turn == g_videoTurn) {
        g_listState = text.empty() ? -1 : 1;
        if (plain) { g_list.swap(ours); g_pieces.swap(pieces); } else g_list = text;
    }
    int count = (int)g_pieces.size();
    LeaveCriticalSection(&g_lock);
    ReleaseSemaphore(g_wake, FETCHERS, NULL);
    Note("Video list: " + (text.empty() ? "refused (" + Number(status) + ")" : Number(count) + " pieces, " +
         Number((int)text.size() / 1024) + " KB") + " after " + Number(GetTickCount() - since) + " ms");
    return 0;
}

void RelayStopVideo() {
    EnterCriticalSection(&g_lock);
    g_videoTurn++;
    g_listState = -1;
    g_filmUrl.clear();
    g_filmHead.clear();
    g_filmMarks.clear();
    g_filmRead = false;
    g_filmFrom = g_filmAt = 0;
    g_liveSoundUrl.clear();
    g_list.clear();
    g_pieces.clear();
    DropPieces(true);
    LeaveCriticalSection(&g_lock);
}

std::string RelayVideo(const std::string& url) {
    RelayStopVideo();
    if (g_base.empty()) return url;
    EnterCriticalSection(&g_lock);
    g_listUrl = url;
    g_listState = 0;
    g_mended = g_described = false;
    g_want = 0;
    int turn = g_videoTurn;
    LeaveCriticalSection(&g_lock);
    HANDLE th = CreateThread(NULL, 0, ListThread, (void*)(INT_PTR)turn, 0, NULL);
    if (!th) return url;
    CloseHandle(th);
    return g_base + "video/" + Number(turn) + ".m3u8";
}

std::string RelayFilm(const std::string& url, bool mplayer, HWND window, UINT msg, int serial) {
    RelayStopVideo();
    if (g_base.empty()) return url;
    size_t length = url.find("clen=");
    EnterCriticalSection(&g_lock);
    g_filmUrl = url;
    g_filmMPlayer = mplayer;
    g_filmTotal = length == std::string::npos ? 0 : _atoi64(url.c_str() + length + 5);
    g_filmWindow = window;
    g_filmMsg = msg;
    g_filmSerial = serial;
    g_filmLink++;
    g_filmTold = 0;
    int turn = g_videoTurn;
    LeaveCriticalSection(&g_lock);
    return g_base + "film/" + Number(turn) + (url.find("webm") != std::string::npos ? ".webm" : ".mp4");
}

std::string RelayLive(const std::string& video, const std::string& audio, std::string* sound, HWND window, UINT msg, int serial) {
    RelayStopVideo();
    if (g_base.empty()) return "";
    EnterCriticalSection(&g_lock);
    g_filmUrl = video;
    g_liveSoundUrl = audio;
    g_liveFirst = 0;
    g_filmWindow = window;
    g_filmMsg = msg;
    g_filmSerial = serial;
    int turn = g_videoTurn;
    LeaveCriticalSection(&g_lock);
    *sound = g_base + "livesound/" + Number(turn);
    return g_base + "live/" + Number(turn);
}

std::string RelayLiveLists(const std::string& video, const std::string& audio, std::string* sound, HWND window, UINT msg, int serial) {
    std::string at = RelayLive(video, audio, sound, window, msg, serial);
    if (at.empty()) { *sound = audio; return video; }
    sound->replace(sound->find("/livesound/"), 11, "/soundlist/");
    return at.replace(at.find("/live/"), 6, "/livelist/");
}

bool RelayPieceAt(double at, double* from, double* to) {
    static const char mark[] = "#EXTINF:";
    bool found = false;
    double t = 0;
    EnterCriticalSection(&g_lock);
    const char* p = g_pieces.empty() ? NULL : g_list.c_str();
    while (p && !found && (p = strstr(p, mark)) != NULL) {
        p += sizeof mark - 1;
        double length = strtod(p, NULL);
        found = at >= t && at < t + length;
        *from = t;
        *to = t += length;
    }
    LeaveCriticalSection(&g_lock);
    return found;
}

static void ServeList(SOCKET s, int turn) {
    std::string text;
    for (;;) {
        EnterCriticalSection(&g_lock);
        int state = turn == g_videoTurn ? g_listState : -1;
        if (state > 0) text = g_list;
        LeaveCriticalSection(&g_lock);
        if (state > 0) break;
        if (state < 0) { Refuse(s); return; }
        Sleep(10);
    }
    text = "HTTP/1.1 200 OK\r\nContent-Type: application/vnd.apple.mpegurl\r\nContent-Length: " +
           Number((int)text.size()) + "\r\nConnection: close\r\n\r\n" + text;
    SendAll(s, text.data(), text.size());
}

// After a seek MPlayer moves the sound to the time of the first picture it gets. In some videos the
// first pictures of a piece have no time. MPlayer then starts the sound from the beginning, and shows
// pictures that need earlier ones. So we work out the missing times and put them in.
// The pieces are MPEG transport streams: packets of 188 bytes, a picture begins with a PES header.
enum { TS = 188 };
struct Picture { size_t at; int header; bool key; long long time; };    // header: its place in the packet

static bool ReadPicture(const std::string& d, size_t at, Picture* out) {
    const BYTE* p = (const BYTE*)d.data() + at;
    if (p[0] != 0x47 || !(p[1] & 0x40) || !(p[3] & 0x10)) return false;
    int h = 4 + (p[3] & 0x20 ? 1 + p[4] : 0);
    if (h + 9 > TS || p[h] || p[h + 1] || p[h + 2] != 1 || (p[h + 3] & 0xF0) != 0xE0) return false;
    int body = h + 9 + p[h + 8];
    out->at = at;
    out->header = h;
    out->time = -1;
    if (p[h + 7] & 0x80 && h + 14 <= TS) {
        const BYTE* t = p + h + 9;
        out->time = (long long)(t[0] >> 1 & 7) << 30 | t[1] << 22 | (t[2] >> 1) << 15 | t[3] << 7 | t[4] >> 1;
    }
    out->key = (p[3] & 0x20) && p[4] && (p[5] & 0x40);                  // the stream says so itself
    for (int i = body; i + 3 < TS && !out->key; i++)
        if (!p[i] && !p[i + 1] && p[i + 2] == 1) { int kind = p[i + 3] & 31; out->key = kind == 5 || kind == 7; }
    return true;
}

// Puts a time in the header of a picture that has none. That takes 5 bytes more, so the header gets
// a packet of its own, and the packet it was in is filled up.
static std::string WithTime(const std::string& packet, int header, long long time) {
    const BYTE* p = (const BYTE*)packet.data();
    int body = header + 9 + p[header + 8];
    if (body > TS) return packet;
    BYTE a[TS], b[TS];
    memset(a, 0xFF, TS);
    memcpy(a, p, 4);
    a[3] = 0x30 | ((p[3] - 1) & 15);
    int size = 14, start = TS - size;
    a[4] = start - 5;
    a[5] = 0x80 | (p[3] & 0x20 && p[4] ? p[5] & 0x40 : 0);              // the count jumps here; still a place to start
    BYTE* h = a + start;
    memcpy(h, p + header, 7);
    h[7] = 0x80;
    h[8] = 5;
    h[9] = 0x21 | (BYTE)(time >> 29 & 0x0E);
    h[10] = (BYTE)(time >> 22);
    h[11] = (BYTE)(time >> 14) | 1;
    h[12] = (BYTE)(time >> 7);
    h[13] = (BYTE)(time << 1) | 1;
    if (h[4] || h[5]) {                                                 // the length, if it is given
        int n = (h[4] << 8 | h[5]) + 5 - p[header + 8];
        h[4] = (BYTE)(n >> 8);
        h[5] = (BYTE)n;
    }
    std::string out((char*)a, TS);
    if (body == TS) return out;
    memset(b, 0xFF, TS);
    memcpy(b, p, 4);
    b[1] &= ~0x40;
    b[3] |= 0x20;
    int fill = body - 4;                                                // what the old headers took
    b[4] = fill - 1;
    if (p[3] & 0x20 && p[4]) memcpy(b + 5, p + 5, p[4]);                // keeps its clock
    else b[5] = 0;
    memcpy(b + body, p + body, TS - body);
    return out.append((char*)b, TS);
}

// Looks at the beginning of a piece. 1: it is fine, 0: more is needed to tell, -1: it needs MendPiece.
static int CheckPiece(const std::string& d) {
    if (!d.empty() && d[0] != 0x47) return 1;
    for (size_t at = 0; at + TS <= d.size(); at += TS) {
        Picture k;
        if (ReadPicture(d, at, &k)) return k.key && k.time >= 0 ? 1 : -1;
    }
    return 0;
}

// Gives a time to the pictures up to the first one that MPlayer can start with. Returns how many.
static int MendPiece(std::string* d) {
    std::vector<Picture> all;
    int video = -1;
    for (size_t at = 0; at + TS <= d->size(); at += TS) {
        Picture k;
        int stream = ((*d)[at + 1] & 31) << 8 | (BYTE)(*d)[at + 2];
        if ((video >= 0 && stream != video) || !ReadPicture(*d, at, &k)) continue;
        video = stream;
        all.push_back(k);
    }
    // The time from one picture to the next is the smallest difference there is.
    size_t known = all.size();
    long long step = 0, first = -1;
    for (size_t i = 0; i < all.size(); i++) {
        if (all[i].time < 0) continue;
        if (known == all.size()) known = i;
        if (first < 0 || all[i].time < first) first = all[i].time;
        for (size_t k = i + 1; k < all.size() && k < i + 8; k++) {
            long long gap = all[k].time - all[i].time;
            if (gap < 0) gap = -gap;
            if (all[k].time >= 0 && gap && (!step || gap < step)) step = gap;
        }
    }
    if (!step) return 0;
    std::vector<std::string> now;
    size_t last = 0;
    while (last < all.size() && !(all[last].key && all[last].time >= 0)) {
        long long time = all[last].time;
        // Before the first known one: count back from the earliest. After it: from the one before.
        if (time < 0) time = last < known ? first - (long long)(known - last) * step : all[last - 1].time + step;
        if (time < 0) time = 0;
        now.push_back(all[last].time < 0 ? WithTime(d->substr(all[last].at, TS), all[last].header, time) : std::string());
        all[last].time = time;
        last++;
        if (all[last - 1].key) break;
    }
    std::string out;
    size_t at = 0;
    int mended = 0;
    for (size_t i = 0; i < now.size(); i++) {
        if (now[i].empty()) continue;
        out.append(*d, at, all[i].at - at);
        out += now[i];
        at = all[i].at + TS;
        mended++;
    }
    if (!mended) return 0;
    out.append(*d, at, std::string::npos);
    d->swap(out);
    return mended;
}

// One line for the log about how a piece begins: K for a picture to start with, p for another one,
// each with its time in ms after the first, or - if it has none.
static std::string Describe(const std::string& d) {
    std::string out;
    long long first = -1;
    int count = 0, timeless = 0;
    for (size_t at = 0; at + TS <= d.size(); at += TS) {
        Picture k;
        if (!ReadPicture(d, at, &k)) continue;
        if (first < 0) first = k.time;
        if (k.time < 0) timeless++;
        if (count++ < 12) out += std::string(k.key ? " K" : " p") + (k.time < 0 ? std::string("-") : Number((int)((k.time - first) / 90)));
    }
    return Number(count) + " pictures from " + Number(first < 0 ? -1 : (int)(first / 90)) + " ms on, " + Number(timeless) + " without a time:" + out;
}

static void ServePiece(SOCKET s, int turn, int index) {
    EnterCriticalSection(&g_lock);
    bool ok = turn == g_videoTurn && index < (int)g_pieces.size();
    bool jump = false;
    if (ok) {
        jump = !g_described && index > 1 && index != g_want && index != g_want + 1;
        if (jump) g_described = true;
        g_want = index;
        Part* old = Held(index);
        if (old && old->failed) {             // give it another chance
            for (size_t k = 0; k < g_held.size(); k++) if (g_held[k] == old) { g_held.erase(g_held.begin() + k); break; }
            delete old;
        }
        g_waiting.push_back(index);
    }
    LeaveCriticalSection(&g_lock);
    if (!ok) { Refuse(s); return; }
    ReleaseSemaphore(g_wake, FETCHERS, NULL);
    size_t at = 0;
    bool begun = false, chunked = false, checked = false;
    for (;;) {
        std::string data;
        size_t length = 0;
        EnterCriticalSection(&g_lock);
        Part* p = turn == g_videoTurn ? Held(index) : NULL;
        bool gone = turn != g_videoTurn, end = p && (p->done || p->failed), failed = p && p->failed;
        if (jump && p && p->done) { Note("Piece " + Number(index) + ": " + Describe(p->data)); jump = false; }
        if (p && !checked && (end || p->data.size() >= 8 * TS)) {
            int state = CheckPiece(p->data);
            checked = state > 0 || end;
            if (state < 0 && p->done) {
                int n = MendPiece(&p->data);
                p->length = p->data.size();
                if (n && !g_mended) Note("Piece " + Number(index) + " begins with " + Number(n) + " pictures without a time. Mending those.");
                if (n) g_mended = true;
            }
        }
        if (p && checked && p->data.size() > at) { data.assign(p->data, at, std::string::npos); length = p->length; }
        LeaveCriticalSection(&g_lock);
        if (!data.empty()) {
            // MPlayer must be able to tell the end from an error, or it asks for the piece again.
            // YouTube does not give the length of every piece; then we send it in chunks too.
            if (!begun) {
                chunked = !length;
                std::string head = "HTTP/1.1 200 OK\r\nContent-Type: video/mp2t\r\n" +
                                   (chunked ? std::string("Transfer-Encoding: chunked") : "Content-Length: " + Number((int)length)) +
                                   "\r\nConnection: close\r\n\r\n";
                if (!SendAll(s, head.data(), head.size())) break;
                begun = true;
            }
            at += data.size();
            if (chunked) {
                char size[16];
                wsprintfA(size, "%x\r\n", (int)data.size());
                data = size + data + "\r\n";
            }
            if (!SendAll(s, data.data(), data.size())) break;
        } else if (gone || end) {
            if (!begun) Refuse(s);
            else if (chunked && !gone && !failed) SendAll(s, "0\r\n\r\n", 5);
            break;
        } else {
            if (HungUp(s)) break;
            Sleep(10);
        }
    }
    EnterCriticalSection(&g_lock);
    for (size_t k = 0; k < g_waiting.size(); k++) if (g_waiting[k] == index) { g_waiting.erase(g_waiting.begin() + k); break; }
    LeaveCriticalSection(&g_lock);
}

static bool CurrentVideo(int turn) {
    EnterCriticalSection(&g_lock);
    bool yes = turn == g_videoTurn;
    LeaveCriticalSection(&g_lock);
    return yes;
}

// ---------------------------------------------------------------- the port

static volatile LONG g_soundEnds;               // see RelaySoundEnds

// Waits until MPlayer has read the whole answer and hangs up. Newer versions of Windows take in all of the
// sound at once, and MPlayer goes on reading it for minutes. If we ended the connection meanwhile, Windows
// would drop it two minutes later, with everything that had not been read yet.
// MPlayer only knows that the sound is over when we end the connection, so that is done close to the end.
// It knows the length of a piece of video.
// For an MP4 file, it has to be done at once: MPlayer looks at the end of the file before it begins, and while it waits
// there for more than there is, nothing else gets on. Of a short video it has read everything by then.
enum Kind { PIECE, SOUND, FILM };
// now: do it at once. That is also done if there was little to send: MPlayer has read all of it and waits for the end.
// It gives up after 10 seconds, which made short videos with hardly any sound start late. This much never lasts the two
// minutes from above.
enum { LITTLE = 64 << 10 };
static void Finish(SOCKET s, int turn, Kind kind, bool now) {
    bool sound = kind == SOUND;
    while ((sound ? Current(turn) : CurrentVideo(turn)) && !now && (kind == PIECE || !g_soundEnds) && !HungUp(s)) Sleep(200);
    shutdown(s, SD_SEND);
    while (kind != PIECE && (sound ? Current(turn) : CurrentVideo(turn)) && !HungUp(s)) Sleep(200);
    closesocket(s);
}

void RelaySoundEnds(bool ends) { g_soundEnds = ends; }

struct Passing { SOCKET to; int turn; long long at; bool lost, film; int order; };

enum { HEAD_MOST = 512 << 10 };

static unsigned Big32(const std::string& d, size_t at) {
    const BYTE* p = (const BYTE*)d.data() + at;
    return (unsigned)p[0] << 24 | p[1] << 16 | p[2] << 8 | p[3];
}

// An MP4 file from YouTube has a list, "sidx", of how many bytes and how much time each part of about five seconds
// takes. It stands before the pictures. Called with the lock held, whenever more of the beginning is there.
static void ReadMarks() {
    const std::string& d = g_filmHead;
    size_t at = 0;
    while (at + 8 <= d.size()) {
        size_t size = Big32(d, at);
        if (size < 8 || size > HEAD_MOST || d.compare(at + 4, 4, "moof") == 0 || d.compare(at + 4, 4, "mdat") == 0) { g_filmRead = true; break; }
        if (d.compare(at + 4, 4, "sidx") != 0) { at += size; continue; }
        if (at + size > d.size()) return;
        g_filmRead = true;
        size_t p = at + 8, wide = d[p] ? 8 : 4;        // since version 1, two of the numbers have 8 bytes
        if (size < 24 + 2 * wide) break;
        double scale = Big32(d, p + 8), time = 0;
        long long place = (long long)(at + size) + Big32(d, p + 8 + 2 * wide);
        p += 12 + 2 * wide;
        size_t count = Big32(d, p) & 0xFFFF;
        if (scale <= 0 || p + 4 + count * 12 > at + size) break;
        for (size_t i = 0; i <= count; i++) {
            Mark m = { place, time / scale };
            g_filmMarks.push_back(m);
            if (i == count) break;
            place += Big32(d, p + 4 + i * 12) & 0x7FFFFFFF;
            time += Big32(d, p + 8 + i * 12);
        }
        break;
    }
    if (g_filmRead || d.size() >= HEAD_MOST) { g_filmRead = true; std::string().swap(g_filmHead); }
}

// MPlayer has got these bytes of the film.
static void FilmPassed(const Passing& p, const char* data, size_t size) {
    EnterCriticalSection(&g_lock);
    if (p.turn == g_videoTurn && p.order == g_filmOrder) {
        g_filmAt = p.at + size;
        long long have = g_filmHead.size(), more = g_filmAt - have;
        if (g_filmMPlayer && !g_filmRead && p.at <= have && more > 0) {
            g_filmHead.append(data + (size - (size_t)more), (size_t)more);
            ReadMarks();
        }
    }
    LeaveCriticalSection(&g_lock);
}

static double FilmTime(long long at, double length) {
    if (at >= g_filmTotal) return length;
    if (g_filmMarks.size() < 2) return length * at / g_filmTotal;      // about right
    size_t low = 0, high = g_filmMarks.size() - 1;
    if (at <= g_filmMarks[0].at) return 0;
    if (at >= g_filmMarks[high].at) return length;
    while (high - low > 1) {
        size_t mid = (low + high) / 2;
        if (g_filmMarks[mid].at <= at) low = mid; else high = mid;
    }
    const Mark &a = g_filmMarks[low], &b = g_filmMarks[high];
    return b.at > a.at ? a.time + (b.time - a.time) * (at - a.at) / (b.at - a.at) : a.time;
}

bool RelayArrived(double length, double* from, double* to) {
    static const char mark[] = "#EXTINF:";
    bool known = false;
    EnterCriticalSection(&g_lock);
    if (!g_filmUrl.empty()) {
        known = g_filmTotal > 0 && g_filmAt > g_filmFrom;
        if (known) { *from = FilmTime(g_filmFrom, length); *to = FilmTime(g_filmAt, length); }
    } else if (!g_pieces.empty()) {
        // The one that MPlayer asked for last, and those after it that are here.
        int first = g_want, end = first;
        for (Part* p; (p = Held(end)) != NULL && p->done; ) end++;
        double t = 0;
        const char* p = g_list.c_str();
        for (int i = 0; i < end && (p = strstr(p, mark)) != NULL; i++) {
            if (i == first - 1 || !i) *from = t;       // it is still playing the one before
            p += sizeof mark - 1;
            *to = t += strtod(p, NULL);
        }
        known = end > first;
    }
    LeaveCriticalSection(&g_lock);
    return known;
}

// Hands the sound, or a video that is one file, to MPlayer as it arrives. Waits here while MPlayer has enough.
static bool Pass(void* context, int status, size_t, const char* data, size_t size) {
    Passing* p = (Passing*)context;
    if (status != 206) return false;               // the file from its beginning, which is not what we asked for
    if (!(p->film ? CurrentVideo(p->turn) : Current(p->turn)) || !SendAll(p->to, data, size)) { p->lost = true; return false; }
    if (p->film) FilmPassed(*p, data, size);
    p->at += size;
    return true;
}

void RelayRenew(const std::string& url) {
    EnterCriticalSection(&g_lock);
    if (!g_url.empty()) { g_url = url; g_link++; g_told = 0; }
    LeaveCriticalSection(&g_lock);
}

void RelayRenewFilm(const std::string& url) {
    EnterCriticalSection(&g_lock);
    if (!g_filmUrl.empty()) { g_filmUrl = url; g_filmLink++; g_filmTold = 0; }
    LeaveCriticalSection(&g_lock);
}

// The program gets a new link, or restarts MPlayer with other sound. One report for each link is
// enough, however often MPlayer connects. After half a minute without an answer there is another.
static void ReportRefusal(int turn, int link, int status) {
    EnterCriticalSection(&g_lock);
    if (turn == g_turn && link == g_link && (!g_told || GetTickCount() - g_told > 30000)) {
        g_told = GetTickCount() | 1;
        PostMessageW(g_window, g_soundMsg, g_soundSerial, status ? status : -1);
    }
    LeaveCriticalSection(&g_lock);
}

static void ReportFilmRefusal(int turn, int link, int status) {
    EnterCriticalSection(&g_lock);
    if (turn == g_videoTurn && link == g_filmLink && (!g_filmTold || GetTickCount() - g_filmTold > 30000)) {
        g_filmTold = GetTickCount() | 1;
        PostMessageW(g_filmWindow, g_filmMsg, g_filmSerial, status ? status : -1);
    }
    LeaveCriticalSection(&g_lock);
}

// YouTube slows down requests for much more than 10 MB of a video, so it is fetched in parts of that size.
// Returns whether MPlayer has to learn at once that this was all.
static bool ServeFilm(SOCKET s, int turn, bool ranged, long long at) {
    EnterCriticalSection(&g_lock);
    std::string url = turn == g_videoTurn ? g_filmUrl : std::string();
    long long total = g_filmTotal;
    int link = g_filmLink;
    LeaveCriticalSection(&g_lock);
    Net* n = url.empty() ? NULL : TakeNet();
    if (!n) { Refuse(s); return true; }
    int status = 0;
    if (!total) {
        std::string some;
        for (int i = 0; i < 4 && CurrentVideo(turn) && !Piece(n, url, 0, 1024, &some, &total, &status); i++) Sleep(400);
        EnterCriticalSection(&g_lock);
        if (turn == g_videoTurn) g_filmTotal = total;
        LeaveCriticalSection(&g_lock);
    }
    if (at < 0 || (total && at >= total)) { ReturnNet(n); Refuse(s); return true; }
    EnterCriticalSection(&g_lock);
    int order = ++g_filmOrder;
    if (turn == g_videoTurn) g_filmFrom = g_filmAt = at;
    LeaveCriticalSection(&g_lock);
    if (at) Note("Video from " + Number((int)(at >> 10)) + " of " + Number((int)(total >> 10)) + " KB");
    int hold = 256 << 10, tries = 0;
    setsockopt(s, SOL_SOCKET, SO_SNDBUF, (char*)&hold, sizeof hold);
    std::string head = std::string("HTTP/1.1 ") + (ranged ? "206 Partial Content" : "200 OK") + "\r\nContent-Type: video/" +
        (url.find("webm") != std::string::npos ? "webm" : "mp4") + "\r\nAccept-Ranges: bytes\r\nContent-Length: " + Big(total - at) +
        (ranged ? "\r\nContent-Range: bytes " + Big(at) + "-" + Big(total - 1) + "/" + Big(total) : std::string()) + "\r\nConnection: close\r\n\r\n";
    Passing to = { s, turn, at, false, true, order };
    if (total) to.lost = !SendAll(s, head.data(), head.size());
    DWORD since = 0;
    while (total && !to.lost && to.at < total && CurrentVideo(turn) && !HungUp(s)) {
        EnterCriticalSection(&g_lock);
        if (link != g_filmLink && turn == g_videoTurn) { link = g_filmLink; url = g_filmUrl; tries = 0; }
        LeaveCriticalSection(&g_lock);
        long long from = to.at, until = from + FILM_PART - 1;
        // If a part is refused, every other try is for all of the rest.
        std::string part = tries % 2 || until >= total ? std::string() : Big(until);
        Get(n, url, "Range: bytes=" + Big(from) + "-" + part + "\r\n", Pass, &to, &status);
        if (to.lost || to.at >= total) break;
        if (to.at > from) {
            if (tries) Note("The video came after " + Number(tries) + " refusals");
            tries = 0;
            continue;
        }
        if (!tries++) {
            since = GetTickCount();
            Note("The video from " + Number((int)(from >> 10)) + " KB was refused (" + Number(status) + "), trying again");
        }
        // As with the sound: a new link usually works, and the player goes on with what it has until that is here.
        if (tries >= 2 && (status > 0 || GetTickCount() - since > 8000)) ReportFilmRefusal(turn, link, status);
        Sleep(400);
    }
    ReturnNet(n);
    if (total) return g_filmMPlayer || total - at < LITTLE;
    ReportFilmRefusal(turn, link, status);
    Refuse(s);
    return true;
}

// The number of the piece that a live video begins with. Picture and sound must begin with the same one, so
// whichever comes first finds it for both.
static int FirstLivePiece(Net* n, int turn, const std::string& audio, int* status) {
    static volatile LONG asking;
    while (InterlockedExchange(&asking, 1)) Sleep(20);
    EnterCriticalSection(&g_lock);
    int first = turn == g_videoTurn ? g_liveFirst : -1;
    LeaveCriticalSection(&g_lock);
    for (int i = 0; !first && i < 4 && CurrentVideo(turn); i++) {
        std::string some;
        int newest = 0;
        if (i) Sleep(500);
        Get(n, audio, "", Keep, &some, status, NULL, &newest);
        if (newest <= LIVE_BEHIND) continue;
        first = newest - LIVE_BEHIND;
        EnterCriticalSection(&g_lock);
        if (turn == g_videoTurn) g_liveFirst = first;
        LeaveCriticalSection(&g_lock);
        Note("Live video from piece " + Number(first) + " on");
    }
    InterlockedExchange(&asking, 0);
    return first;
}

// Hands on the pieces of a live video as one endless file. Each is a complete file of its own, about five
// seconds long. YouTube answers a request for the next one when that is there.
static void ServeLive(SOCKET s, int turn, bool sound) {
    EnterCriticalSection(&g_lock);
    std::string url = turn != g_videoTurn ? std::string() : sound ? g_liveSoundUrl : g_filmUrl, audio = g_liveSoundUrl;
    LeaveCriticalSection(&g_lock);
    Net* n = url.empty() || audio.empty() ? NULL : TakeNet();
    if (!n) { Refuse(s); return; }
    int status = 0, at = FirstLivePiece(n, turn, audio, &status), tries = 0;
    bool webm = url.find("webm") != std::string::npos, over = false, begun = false;
    DWORD since = GetTickCount();
    std::string head = std::string("HTTP/1.1 200 OK\r\nContent-Type: ") + (sound ? "audio/" : "video/") + (webm ? "webm" : "mp4") +
        "\r\nConnection: close\r\n\r\n";
    while (at > 0 && !over && CurrentVideo(turn) && !HungUp(s)) {
        std::string piece;
        int newest = 0;
        bool ok = Get(n, url + "&sq=" + Number(at), "", Keep, &piece, &status, NULL, &newest);
        if (ok && !piece.empty()) {
            if (tries) Note("Piece " + Number(at) + (sound ? " of the sound" : " of the picture") + " came after " + Number(tries) + " tries");
            // After the first one, only the pictures themselves, or mpv takes the rest for damage.
            size_t from = webm && begun ? piece.find("\x1F\x43\xB6\x75") : 0;
            if (from == std::string::npos) from = 0;
            if (!begun && !SendAll(s, head.data(), head.size())) break;
            if (!SendAll(s, piece.data() + from, piece.size() - from)) break;
            begun = true;
            at++;
            tries = 0;
            since = GetTickCount();
            continue;
        }
        if (!tries++) Note("Piece " + Number(at) + (sound ? " of the sound" : " of the picture") + " did not come (" + Number(status) + "), trying again");
        if (status == 403 && tries >= 3) break;                        // the link has expired
        if (GetTickCount() - since > LIVE_PATIENCE_MS) {
            if (newest <= at) { over = begun; break; }                 // nothing new is made
            at++;                                                      // this one is lost
            tries = 0;
            since = GetTickCount();
        }
        Sleep(500);
    }
    ReturnNet(n);
    if (!over && CurrentVideo(turn) && !HungUp(s)) {
        EnterCriticalSection(&g_lock);
        if (turn == g_videoTurn && g_filmMsg) { PostMessageW(g_filmWindow, g_filmMsg, g_filmSerial, status ? status : -1); g_filmMsg = 0; }
        LeaveCriticalSection(&g_lock);
        while (begun && CurrentVideo(turn) && !HungUp(s)) Sleep(200);  // so that mpv does not think that it is over
    }
    if (!begun) Refuse(s);
    if (over) Note("The live video is over");
}

// A playlist of a live video as it is now.
struct LiveList { int first, seconds /* of a piece */; bool over; std::vector<std::string> pieces; };     // first: the number of the first piece

static bool ReadLiveList(Net* n, const std::string& url, LiveList* list, int* status) {
    static const char mark[] = "#EXT-X-MEDIA-SEQUENCE:";
    std::string text;
    list->pieces.clear();
    if (!Get(n, url, "", Keep, &text, status)) return false;
    size_t at = text.find(mark);
    list->first = at == std::string::npos ? 0 : atoi(text.c_str() + at + sizeof mark - 1);
    size_t length = text.find("#EXT-X-TARGETDURATION:");
    list->seconds = length == std::string::npos ? 5 : atoi(text.c_str() + length + 22);
    list->over = text.find("#EXT-X-ENDLIST") != std::string::npos;
    for (at = text.find("\nhttps://"); at != std::string::npos; at = text.find("\nhttps://", at + 1))
        list->pieces.push_back(text.substr(at + 1, text.find_first_of("\r\n", at + 1) - at - 1));
    return !list->pieces.empty() || list->over;
}

// The number of the piece to begin with: one that both lists have, see FirstLivePiece.
static int FirstListPiece(Net* n, int turn, const std::string& video, const std::string& audio, int* status) {
    static volatile LONG asking;
    while (InterlockedExchange(&asking, 1)) Sleep(20);
    EnterCriticalSection(&g_lock);
    int first = turn == g_videoTurn ? g_liveFirst : -1;
    LeaveCriticalSection(&g_lock);
    for (int i = 0; !first && i < 5 && CurrentVideo(turn); i++) {
        LiveList v, a;
        if (i) Sleep(700);
        if (!ReadLiveList(n, video, &v, status)) continue;
        if (audio.empty()) a = v; else if (!ReadLiveList(n, audio, &a, status)) continue;
        int end = v.first + (int)v.pieces.size(), other = a.first + (int)a.pieces.size();
        // Some have pieces of 2 seconds, and three of those would not last if one comes late.
        first = (other < end ? other : end) - (v.seconds > 0 && v.seconds < 4 ? 12 / v.seconds : (int)LIVE_BEHIND);
        if (first < v.first) first = v.first;
        if (first < a.first) first = a.first;
        EnterCriticalSection(&g_lock);
        if (turn == g_videoTurn) g_liveFirst = first;
        LeaveCriticalSection(&g_lock);
        Note("Live video from piece " + Number(first) + " on");
    }
    InterlockedExchange(&asking, 0);
    return first;
}

struct LivePiece { std::string data; DWORD since; int ms; };

static bool KeepLive(void* context, int status, size_t length, const char* data, size_t size) {
    LivePiece* p = (LivePiece*)context;
    if (!Keep(&p->data, status, length, data, size)) return false;
    if (p->ms && length) Spread(p->since, (double)p->data.size() / length, p->ms);
    return true;
}

// Hands on the pieces that a live playlist gets as one endless stream, and asks for the list again and again.
static void ServeLiveList(SOCKET s, int turn, bool sound) {
    EnterCriticalSection(&g_lock);
    std::string video = turn == g_videoTurn ? g_filmUrl : std::string(), audio = g_liveSoundUrl;
    LeaveCriticalSection(&g_lock);
    Net* n = video.empty() ? NULL : TakeNet();
    if (!n) { Refuse(s); return; }
    const std::string what = sound ? " of the sound" : " of the picture";
    static const char head[] = "HTTP/1.1 200 OK\r\nContent-Type: video/mp2t\r\nConnection: close\r\n\r\n";
    int status = 0, tries = 0, at = FirstListPiece(n, turn, video, audio, &status);
    bool begun = false, over = false, gap = false;
    DWORD since = GetTickCount();
    while (at > 0 && !over && !gap && CurrentVideo(turn) && !HungUp(s) && GetTickCount() - since < LIVE_PATIENCE_MS) {
        LiveList list;
        if (!ReadLiveList(n, sound ? audio : video, &list, &status)) {
            if (!tries++) Note("The list" + what + " did not come (" + Number(status) + "), trying again");
            Sleep(1000);
            continue;
        }
        tries = 0;
        int end = list.first + (int)list.pieces.size();
        if (at >= end) { over = list.over; if (!over) Sleep(1000); continue; }
        gap = at < list.first;
        for (; !gap && at < end && CurrentVideo(turn); at++) {
            // Not the first ones, and not if there are more to catch up with.
            LivePiece piece = { std::string(), GetTickCount(), begun && at == end - 1 ? list.seconds * 400 : 0 };
            bool ok = false;
            for (int i = 0; i < 5 && !ok && CurrentVideo(turn); i++) {
                if (i) Sleep(300 * i);
                piece.data.clear();
                ok = Get(n, list.pieces[at - list.first], "", KeepLive, &piece, &status);
            }
            if (!ok) { gap = true; break; }
            if ((!begun && !SendAll(s, head, sizeof head - 1)) || !SendAll(s, piece.data.data(), piece.data.size())) { ReturnNet(n); return; }
            begun = true;
            since = GetTickCount();
        }
    }
    ReturnNet(n);
    if (!begun) { Refuse(s); return; }
    if (!CurrentVideo(turn) || HungUp(s)) return;
    if (!gap) { Note(over ? "The live video is over" : "Nothing new" + what + " for 20 seconds"); return; }
    Note("Piece " + Number(at) + what + " is not there any more");
    EnterCriticalSection(&g_lock);
    if (turn == g_videoTurn && g_filmMsg) { PostMessageW(g_filmWindow, g_filmMsg, g_filmSerial, 0); g_filmMsg = 0; }
    LeaveCriticalSection(&g_lock);
    while (CurrentVideo(turn) && !HungUp(s)) Sleep(200);               // or MPlayer thinks that it is over
}

static DWORD WINAPI ServeThread(void* p) {
    SOCKET s = (SOCKET)(UINT_PTR)p;
    std::string in;
    char b[2048];
    while (in.find("\r\n\r\n") == std::string::npos && in.size() < 16384) {
        int r = recv(s, b, sizeof b, 0);
        if (r <= 0) { closesocket(s); return 0; }
        in.append(b, r);
    }
    for (size_t i = 0; i < in.size(); i++) if (in[i] >= 'A' && in[i] <= 'Z') in[i] += 32;
    size_t video = in.find("get /video/"), piece = in.find("get /piece/");
    if (video == 0 || piece == 0) {
        int turn = atoi(in.c_str() + 11);
        if (piece == 0) {
            ServePiece(s, turn, atoi(in.c_str() + in.find('/', 11) + 1));
            Finish(s, turn, PIECE, false);
            return 0;
        }
        ServeList(s, turn);
        shutdown(s, SD_SEND);
        closesocket(s);
        return 0;
    }
    if (in.find("get /live/") == 0 || in.find("get /livesound/") == 0) {
        bool sound = in.find("get /livesound/") == 0;
        ServeLive(s, atoi(in.c_str() + (sound ? 15 : 10)), sound);
        shutdown(s, SD_SEND);
        closesocket(s);
        return 0;
    }
    if (in.find("get /livelist/") == 0 || in.find("get /soundlist/") == 0) {
        bool sound = in.find("get /soundlist/") == 0;
        ServeLiveList(s, atoi(in.c_str() + (sound ? 15 : 14)), sound);
        shutdown(s, SD_SEND);
        closesocket(s);
        return 0;
    }
    size_t range = in.find("range: bytes=");
    long long at = range == std::string::npos ? 0 : _atoi64(in.c_str() + range + 13);
    if (in.find("get /film/") == 0) {
        int turn = atoi(in.c_str() + 10);
        bool now = ServeFilm(s, turn, range != std::string::npos, at);
        Finish(s, turn, FILM, now);
        return 0;
    }
    g_soundEnds = 0;

    EnterCriticalSection(&g_lock);
    std::string url = g_url, data;
    long long total = g_total;
    int turn = g_turn;
    bool mp4 = g_first.size() > 8 && g_first.compare(4, 4, "ftyp") == 0;
    if (at < (long long)g_first.size()) data.assign(g_first, (size_t)at, std::string::npos);
    LeaveCriticalSection(&g_lock);

    if (range != std::string::npos) Note("Sound from " + Number((int)(at / 1024)) + " of " + Number((int)(total / 1024)) + " KB");
    if (url.empty() || at < 0 || at >= total) {
        Refuse(s);
        closesocket(s);
        return 0;
    }
    wsprintfA(b, "HTTP/1.1 %s\r\nContent-Type: audio/%s\r\nAccept-Ranges: bytes\r\nContent-Length: %d\r\n"
              "Content-Range: bytes %d-%d/%d\r\nConnection: close\r\n\r\n",
              range == std::string::npos ? "200 OK" : "206 Partial Content", mp4 ? "mp4" : "webm",
              (int)(total - at), (int)at, (int)(total - 1), (int)total);
    // Windows holds about 15 seconds of sound for MPlayer, in case the connection breaks.
    int hold = 256 << 10;
    setsockopt(s, SOL_SOCKET, SO_SNDBUF, (char*)&hold, sizeof hold);
    Passing to = { s, turn, at + (long long)data.size(), false, false, 0 };
    to.lost = !SendAll(s, b, lstrlenA(b)) || !SendAll(s, data.data(), data.size());
    Net* n = to.lost ? NULL : TakeNet();
    int tries = 0, status = 0, link = 0;
    DWORD since = 0;
    while (n && !to.lost && to.at < total && Current(turn) && !HungUp(s)) {
        EnterCriticalSection(&g_lock);
        if (link != g_link && turn == g_turn) { link = g_link; url = g_url; tries = 0; }
        LeaveCriticalSection(&g_lock);
        // All of the rest in one request, as MPlayer itself would ask: YouTube refuses small parts of
        // some videos. If it refuses that, every other try is for a part.
        long long from = to.at, until = from + (1 << 20) - 1;
        std::string part = tries % 2 && until < total ? Number((int)until) : std::string();
        Get(n, url, "Range: bytes=" + Number((int)from) + "-" + part + "\r\n", Pass, &to, &status);
        if (to.lost || to.at >= total) break;
        if (to.at > from) {                                             // it broke off: go on from there
            if (tries) Note("The sound came after " + Number(tries) + " refusals");
            tries = 0;
            continue;
        }
        if (!tries++) {
            since = GetTickCount();
            Note("The sound from " + Number((int)(from / 1024)) + " KB was refused (" + Number(status) + "), trying again");
        }
        // A link that YouTube refuses here stays refused, but a new one usually works. What MPlayer has
        // already lasts for about 8 seconds at the start, so we say it at once and keep trying. If there
        // was no answer at all, the connection may just need a moment.
        if (tries >= 2 && (status > 0 || GetTickCount() - since > 4000)) ReportRefusal(turn, link, status);
        Sleep(400);
    }
    if (n) ReturnNet(n);
    Finish(s, turn, SOUND, mp4 || total - at < LITTLE);
    return 0;
}

static DWORD WINAPI ListenThread(void*) {
    for (;;) {
        SOCKET s = accept(g_listen, NULL, NULL);
        if (s == INVALID_SOCKET) { Sleep(100); continue; }
        HANDLE th = CreateThread(NULL, 0, ServeThread, (void*)(UINT_PTR)s, 0, NULL);
        if (th) CloseHandle(th); else closesocket(s);
    }
}

std::string RelayStart(HWND window, UINT logMsg) {
    WSADATA wd;
    g_window = window;
    g_logMsg = logMsg;
    g_wake = CreateSemaphoreW(NULL, 0, 1000000, NULL);
    InitializeCriticalSection(&g_lock);
    if (WSAStartup(MAKEWORD(2, 2), &wd)) return "";
    g_listen = socket(AF_INET, SOCK_STREAM, 0);
    sockaddr_in a;
    ZeroMemory(&a, sizeof a);
    a.sin_family = AF_INET;
    a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);      // nobody else on the network can connect
    int n = sizeof a;
    if (g_listen == INVALID_SOCKET || bind(g_listen, (sockaddr*)&a, sizeof a) || listen(g_listen, 5) ||
        getsockname(g_listen, (sockaddr*)&a, &n)) return "";
    // MPlayer must not inherit the port, or it would stay open after us.
    SetHandleInformation((HANDLE)g_listen, HANDLE_FLAG_INHERIT, 0);
    HANDLE th = CreateThread(NULL, 0, ListenThread, NULL, 0, NULL);
    if (!th) return "";
    CloseHandle(th);
    for (int i = 0; i < FETCHERS; i++) {
        th = CreateThread(NULL, 0, FetchThread, NULL, 0, NULL);
        if (th) CloseHandle(th);
    }
    g_base = "http://127.0.0.1:" + Number(ntohs(a.sin_port)) + "/";
    return g_base + "sound.webm";
}
