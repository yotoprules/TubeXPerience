// TubeXPerience: YouTube search and playback for Windows XP SP3 and newer.
// yt-dlp finds the videos and the stream links, MPlayer or mpv plays them in our window.
#include <windows.h>
#include <windowsx.h>
#include <commctrl.h>
#include <commdlg.h>
#include <gdiplus.h>
#include <shlobj.h>
#include <uxtheme.h>
#include <vssym32.h>
#include <stdlib.h>
#include <math.h>
#include <dwmapi.h>
#include <string>
#include <vector>
#include "json.h"
#include "net.h"
#include "relay.h"
#include "account.h"
#include "watch.h"
#include "livechat.h"
#include "website.h"
#include "browser.h"
#include "playlist.h"
#include "resource.h"
#include "channel.h"
#include "download.h"
#include "unpack.h"
#include "crypto.h"

typedef std::wstring Str;

// GCC's C++ runtime library calls functions that XP does not have, so we do not link it.
// These are the only pieces of it that string and vector need.
__attribute__((noinline)) void* operator new(size_t n) { void* p = malloc(n ? n : 1); if (!p) ExitProcess(3); return p; }
__attribute__((noinline)) void operator delete(void* p) noexcept { free(p); }
__attribute__((noinline)) void operator delete(void* p, size_t) noexcept { free(p); }
namespace std {
void __throw_length_error(const char*) { ExitProcess(3); }
void __throw_logic_error(const char*) { ExitProcess(3); }
void __throw_out_of_range_fmt(const char*, ...) { ExitProcess(3); }
void __throw_bad_alloc() { ExitProcess(3); }
void __throw_bad_array_new_length() { ExitProcess(3); }
template class basic_string<char>;
template class basic_string<wchar_t>;
}

enum { IDC_QUERY = 100, IDC_SEARCH, IDC_LIST, IDC_STATUS, IDC_BACK, IDC_PAUSE,
       IDC_SEEK, IDC_TIME, IDC_VOLUME, IDC_FULL, IDC_QUALITY, IDC_HOME,
       IDC_ACCOUNT, IDC_SIGNIN, IDC_CODE, IDC_LIKE, IDC_DISLIKE, IDC_COMMENTS,
       IDC_SIDECLOSE, IDC_SORT, IDC_WRITE, IDC_SEND, IDC_NOREPLY,
       IDC_CHAT_WRITE, IDC_CHAT_SEND, IDC_CHAT_ALL, IDC_CHAT_NEW,
       IDC_INFO_SUBSCRIBE, IDC_INFO_COPY, IDC_INFO_SAVE,
       IDC_FIND, IDC_SUBSCRIBE, IDC_ABOUT, IDC_OPTIONS, IDC_DOWNLOAD, IDC_NEXT, IDC_PLAY_NEXT, IDC_PLAY_ON,
       IDC_SUBTITLES, IDC_PREVIOUS, IDC_LARGE, IDC_MUTE, IDC_EARLY, IDC_LATE };
enum { WM_YTDLP_LINE = WM_APP + 1, WM_YTDLP_EXIT, WM_PLAYER_LINE, WM_PLAYER_EXIT, WM_FETCHED, WM_SOUND_READY, WM_RELAY_LOG,
       WM_UPDATE, WM_FILM_REFUSED, WM_FRAME, WM_UNPACKED,
       WM_SAVING_LINE, WM_SAVING_EXIT, WM_SUGGESTED, WM_MEDIA };
enum { TIMER_TICK = 1, TIMER_MOUSE, TIMER_REDRAW, TIMER_POLL, TIMER_SKIP, TIMER_COPIED };
enum Job { JOB_NONE, JOB_SEARCH, JOB_LINKS, JOB_RENEW };   // the last gets new links for what is playing

enum PictureState { PIC_NONE, PIC_ASKED, PIC_HERE, PIC_FAILED };
// A picture is kept the way it came, as a small JPEG. It is only unpacked while it is on screen.
struct Picture { std::string url, data; PictureState state; int tries; HBITMAP bitmap;
                 bool grey = false; };     // drawn without the picture, because it was not unpacked yet
// In a list of channels, title and channel are the name and the line below it, and thumb is its picture.
struct Video { Str id, duration, channel, title, views, age; Picture thumb, avatar; bool isChannel = false;
    std::string channelId;     // empty if the list did not say
    bool isPlaylist = false;
    int startAt = 0, watched = 0;      // where YouTube says the user stopped, in seconds and in percent
    DWORD listed = 0;          // when it said so
    bool face = false; };     // the channel picture comes by way of faces.h

// The streams that YouTube offers, by yt-dlp format number. H.264 comes over HLS, the others as one file.
// Of AV1 there is only one for each height, at 30 or 60 fps.
struct Format { const wchar_t* id; int height, fps /* 0: the video says */; wchar_t codec; };
static const Format FORMATS[] = {
    { L"269", 144, 30, L'h' }, { L"229", 240, 30, L'h' }, { L"230", 360, 30, L'h' }, { L"231", 480, 30, L'h' },
    { L"232", 720, 30, L'h' }, { L"311", 720, 60, L'h' }, { L"270", 1080, 30, L'h' }, { L"312", 1080, 60, L'h' },
    // The same with the sound in it, for live videos: there is nothing that could get out of step.
    { L"91", 144, 30, L'b' }, { L"92", 240, 30, L'b' }, { L"93", 360, 30, L'b' }, { L"94", 480, 30, L'b' },
    { L"95", 720, 30, L'b' }, { L"300", 720, 60, L'b' }, { L"96", 1080, 30, L'b' }, { L"301", 1080, 60, L'b' },
    { L"278", 144, 30, L'v' }, { L"242", 240, 30, L'v' }, { L"243", 360, 30, L'v' }, { L"244", 480, 30, L'v' },
    { L"247", 720, 30, L'v' }, { L"302", 720, 60, L'v' }, { L"248", 1080, 30, L'v' }, { L"303", 1080, 60, L'v' },
    { L"271", 1440, 30, L'v' }, { L"308", 1440, 60, L'v' }, { L"313", 2160, 30, L'v' }, { L"315", 2160, 60, L'v' },
    { L"394", 144, 30, L'a' }, { L"395", 240, 30, L'a' }, { L"396", 360, 30, L'a' }, { L"397", 480, 30, L'a' },
    { L"398", 720, 0, L'a' }, { L"399", 1080, 0, L'a' }, { L"400", 1440, 0, L'a' }, { L"401", 2160, 0, L'a' },
    // H.264 as one large file. MPlayer gets these, see FileFirst. For mpv they are only used where YouTube offers no
    // HLS, see restricted.h.
    { L"160", 144, 30, L'f' }, { L"133", 240, 30, L'f' }, { L"134", 360, 30, L'f' }, { L"135", 480, 30, L'f' },
    { L"136", 720, 30, L'f' }, { L"298", 720, 60, L'f' }, { L"137", 1080, 30, L'f' }, { L"299", 1080, 60, L'f' },
};
enum { FORMAT_COUNT = sizeof FORMATS / sizeof FORMATS[0] };
struct Sound { int format; Str url, info; };
// codec: h, v or a as in FORMATS, and h for b and f too. sound: what the stream has as sound itself, if it is one of
// those. file: H.264 as one large file.
struct Stream { Str name, url, info, sound; int width, height, fps; wchar_t codec; bool file; int tall = 0; };     // tall: height is the one in the name

// Passes a program's output to the window line by line.
struct Reader { HANDLE pipe; int serial; UINT lineMsg, exitMsg; };

static HINSTANCE g_inst;
#include "scale.h"
// YouTube's medium thumbnails are 320 x 180. At 100% they are never shown larger than that, so this is what is fetched.
// With more than 100%, it is a larger one, see SizedUrl. How large they are in the grid follows from the width of the
// window, see LayoutGrid.
static const Px THUMB_W = { 320 }, AVATAR = { 36 }, GAP = { 8 };
static int g_thumbW = 320, g_thumbH = 180;
static const Px SIDE_WIDTH = { 360 }, PHOTO = { 28 };       // PHOTO: of the account
static HWND g_main, g_home, g_query, g_search, g_list, g_video, g_status;
static HWND g_account, g_signButton, g_codeView;
static HWND g_quality, g_bar, g_back, g_pause, g_seek, g_time, g_volume, g_full;
static HWND g_like, g_dislike, g_commentsButton, g_infoButton, g_downloadButton, g_nextButton;      // see side.h for all of these
static HWND g_side, g_sideTitle, g_sideClose, g_sort, g_writeText, g_write, g_send, g_noReply, g_sideList, g_playNext;
static HWND g_subButton, g_subs;        // the lines themselves are in a window of their own, see subtitles.h
static HWND g_chatText, g_chatWrite, g_chatSend, g_chatNew, g_chatAllButton;        // see chat.h
static bool g_sideStale;           // the account has changed since
static int g_sideMode;             // what is next to the video, 0 for nothing
static bool g_sideHidden;          // but the window is too narrow for it
static bool g_bigVideo;            // the video has all the room, and its description and comments are in the panel
static bool g_pageNext = true;     // the video page has Up next beside it
static Str g_dir, g_ini, g_log;
static std::vector<Video> g_videos;

// yt-dlp takes long to start on an old PC, so one copy is always started ahead of time.
// It loads, then waits on its input for the one address we want it to look up.
static int g_ytSerial;             // the copy we listen to; older ones are ignored
static HANDLE g_ytIn;              // input of a copy that has not been given its address yet
static Job g_job;                  // what the current copy is working on
static DWORD g_ytLaunched, g_busySince;
static bool g_ytReady;
static std::vector<Stream> g_offered;   // what the current video offers
static std::vector<Stream> g_streams;   // one of these for each resolution, lowest first
static bool g_doubtful;                 // YouTube may refuse what it offers over HLS, because the video is new
static Str g_picked;                    // the resolution picked for this video only
static int g_stream;                    // the one that is playing
static std::vector<Sound> g_sounds;     // what it offers for sound
static int g_sound;                     // the one that is playing, -1 for none
static bool g_liveGap;                  // MPlayer cannot go on with the live video and has to start again
static Str g_liveSound;                 // the link to it, if the picture can come in pieces
static Str g_relay;                     // the address where MPlayer gets sound through us
static int g_soundSerial;
static bool g_relayed;                  // the current sound goes through there
static Str g_playId, g_views;
static double g_likeCount = -1;         // of the video that is playing, below 0 if not known
static double g_dislikeCount = -1;      // an estimate, see extras.h
static int g_resume;                    // where to start once we have them
static int g_attempts;                  // how often we have asked for this video's links
static int g_renewals;                  // how often we have asked for a new link for its sound or picture
static DWORD g_renewedAt;
static Str g_newSound, g_newFilm;       // those links. One that was not needed is kept until it is
static bool g_soundWaits, g_filmWaits;  // which of them YouTube has refused
static int g_filmWaiting;               // g_filmSerial of that picture: the user can pick another meanwhile
static Str g_ytError;
// Why YouTube did not give the video to a stranger, as yt-dlp says.
struct Refusal {
    bool age, robot, oldCookies;   // age-restricted, "confirm you're not a bot", cookies that have run out
    bool now;                      // one of the first two was said by the last answer, not only by an earlier one
};
static Refusal g_refusal;
// Who the video that is playing was asked for as: nobody, or the user, with one of the two sign-ins.
enum Via { VIA_NOBODY, VIA_CODE, VIA_WEBSITE };
static Via g_via;
static int g_viaTried;             // the ways that YouTube was asked in for this video, 1 << Via for each
static bool g_keyWait;             // g_job waits for a key of the account, see restricted.h
static Str g_busyText;

static bool g_barShown;            // full screen only: the controls are over the video
static bool g_sideLeaving;         // the panel is closed, but still sliding out of sight
static int g_barWidth;
static DWORD g_barSeen, g_mouseMoved;
static POINT g_mouse;
static bool g_hideCursor;
static int g_held;                     // programs that are being replaced right now, see updates.h
static Str g_opusPlayer;           // MPlayer copy that can play Opus, if we have one
static bool g_playerView, g_fullscreen, g_started, g_paused, g_live, g_dragging;
static HANDLE g_playerProc, g_playerJob, g_playerIn;
static int g_playerSerial, g_length, g_pos;
static double g_speed = 1;            // how fast the video plays, see speed.h. Always 1 for live videos
static Str g_playTitle, g_playChannel;
static bool g_goingOn;                 // the next video starts from queue.h, not from a click
static bool g_noTitle;                 // yt-dlp does not know it, see FillTitle
static bool g_ended;               // the video is over but stays open, see OnPlayerExit
static bool g_noPicture;           // MPlayer could not set up the graphics card for this video
static bool g_noTexture;           // and not because of the video's size
struct LineKind { std::string text; int count; };
static std::vector<LineKind> g_lineKinds;      // how often the player has said what, see WorthLogging
static int g_filmRefusals;             // how often YouTube has refused the file of this video
static int g_filmSerial;
static bool g_overlayRefused;      // DirectDraw works, but not with an overlay for this video
static bool g_shrink;              // so from now on large videos are made smaller first
static int g_picture;              // how MPlayer shows the picture, see PICTURES
static int g_pictureFrom;          // where in the video it was tried
static bool g_pictureKept;         // it works and is in the ini
static Str g_card;                 // the name of the graphics card
static WINDOWPLACEMENT g_place = { sizeof(WINDOWPLACEMENT), 0, 0, {0,0}, {0,0}, {0,0,0,0} };
static WNDPROC g_seekProc;
static CRITICAL_SECTION g_startLock;
static bool g_asked;               // a time_pos question is waiting for its answer
static DWORD g_askedAt;

// The video page, see page.h: everything about the video is around it.
static bool PageOn() { return g_playerView && !g_bigVideo && !g_fullscreen; }

// ---------------------------------------------------------------- helpers

static Str FromUtf8(const std::string& s) {
    if (s.empty()) return Str();
    int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), NULL, 0);
    Str w(n, 0);
    MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), &w[0], n);
    return w;
}

static std::string ToUtf8(const Str& w) {
    if (w.empty()) return std::string();
    int n = WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), NULL, 0, NULL, NULL);
    std::string s(n, 0);
    WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), &s[0], n, NULL, NULL);
    return s;
}

static std::string Num8(int n) { char b[16]; wsprintfA(b, "%d", n); return b; }
static Str Num(int n) { wchar_t b[16]; wsprintfW(b, L"%d", n); return b; }

static Str Clock(int s) {
    wchar_t b[32];
    if (s < 0) s = 0;
    if (s >= 3600) wsprintfW(b, L"%d:%02d:%02d", s / 3600, s / 60 % 60, s % 60);
    else wsprintfW(b, L"%d:%02d", s / 60, s % 60);
    return b;
}

static Str WindowText(HWND h) {
    int n = GetWindowTextLengthW(h);
    std::vector<wchar_t> b(n + 1);
    GetWindowTextW(h, &b[0], n + 1);
    return &b[0];
}

static bool Exists(const Str& p) {
    DWORD a = GetFileAttributesW(p.c_str());
    return a != INVALID_FILE_ATTRIBUTES && !(a & FILE_ATTRIBUTE_DIRECTORY);
}

static Str Ini(const wchar_t* sec, const wchar_t* key, const wchar_t* def) {
    wchar_t b[2048];
    GetPrivateProfileStringW(sec, key, def, b, 2048, g_ini.c_str());
    return b[0] ? b : def;
}

// Quotes one argument the way the Microsoft C runtime (and Python) unquotes it.
static Str Quote(const Str& a) {
    Str r = L"\"";
    size_t slashes = 0;
    for (size_t i = 0; i < a.size(); i++) {
        if (a[i] == L'\\') { slashes++; continue; }
        if (a[i] == L'"') r.append(slashes * 2 + 1, L'\\');
        else r.append(slashes, L'\\');
        slashes = 0;
        r += a[i];
    }
    r.append(slashes * 2, L'\\');
    return r + L"\"";
}

static std::vector<Str> Split(const Str& s, wchar_t sep) {
    std::vector<Str> v;
    size_t p = 0;
    for (;;) {
        size_t q = s.find(sep, p);
        v.push_back(s.substr(p, q == Str::npos ? q : q - p));
        if (q == Str::npos) return v;
        p = q + 1;
    }
}

// Stream links carry the user's IP address, so they never reach the log.
static void Log(Str s) {
    static bool full;
    if (full) return;
    size_t p = 0;
    while ((p = s.find(L"http", p)) != Str::npos) {
        size_t e = s.find_first_of(L" \"'\r\n", p);
        s.replace(p, e == Str::npos ? Str::npos : e - p, L"<link>");
        p += 6;
    }
    SYSTEMTIME t;
    GetLocalTime(&t);
    wchar_t b[32];
    wsprintfW(b, L"%02d:%02d:%02d ", t.wHour, t.wMinute, t.wSecond);
    std::string line = ToUtf8(b + s + L"\r\n");
    HANDLE f = CreateFileW(g_log.c_str(), GENERIC_WRITE, FILE_SHARE_READ, NULL, OPEN_ALWAYS, 0, NULL);
    if (f == INVALID_HANDLE_VALUE) return;
    DWORD size = SetFilePointer(f, 0, NULL, FILE_END);
    full = size != INVALID_SET_FILE_POINTER && size > 4 << 20;
    if (full) line = ToUtf8(Str(b) + L"This log is full, nothing more is written until the next start\r\n");
    DWORD n;
    WriteFile(f, line.data(), (DWORD)line.size(), &n, NULL);
    CloseHandle(f);
}

#include "crash.h"

static Str Since(DWORD start) {
    DWORD t = (GetTickCount() - start) / 100;
    return Num(t / 10) + L"." + Num(t % 10) + L" s";
}

static void Status(const Str& s) {
    static Str shown;
    if (s == shown && !s.empty()) return;        // or the bar would be drawn again for nothing
    shown = s;
    SendMessageW(g_status, SB_SETTEXTW, 0, (LPARAM)s.c_str());
}

static Str LastErrorText(DWORD e) {
    wchar_t b[512] = L"";
    FormatMessageW(FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_IGNORE_INSERTS, NULL, e, 0, b, 512, NULL);
    return b;
}

#include "theme.h"
#include "card.h"
#include "smooth.h"
#include "options.h"

// ---------------------------------------------------------------- child processes

static HANDLE NewKillJob() {
    HANDLE j = CreateJobObjectW(NULL, NULL);
    JOBOBJECT_EXTENDED_LIMIT_INFORMATION li;
    ZeroMemory(&li, sizeof li);
    li.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
    if (j) SetInformationJobObject(j, JobObjectExtendedLimitInformation, &li, sizeof li);
    return j;
}

// Starts a hidden program with its output on a pipe. If inWrite is set, its input is a pipe too.
static bool Start(const Str& cmd, const Str& dir, HANDLE job, HANDLE* outRead, HANDLE* inWrite,
                  HANDLE* proc, DWORD* err) {
    SECURITY_ATTRIBUTES sa = { sizeof sa, NULL, TRUE };
    HANDLE outR = NULL, outW = NULL, inR = NULL, inW = NULL;
    EnterCriticalSection(&g_startLock);   // inheritable handles must not leak into another child
    CreatePipe(&outR, &outW, &sa, 0);
    SetHandleInformation(outR, HANDLE_FLAG_INHERIT, 0);
    if (inWrite) {
        CreatePipe(&inR, &inW, &sa, 64 << 10);     // room for a whole sign-in, see restricted.h
        SetHandleInformation(inW, HANDLE_FLAG_INHERIT, 0);
        DWORD mode = PIPE_NOWAIT;         // a stalled MPlayer must never freeze our window
        SetNamedPipeHandleState(inW, &mode, NULL, NULL);
    } else {
        inR = CreateFileW(L"NUL", GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, &sa, OPEN_EXISTING, 0, NULL);
    }
    STARTUPINFOW si;
    ZeroMemory(&si, sizeof si);
    si.cb = sizeof si;
    si.dwFlags = STARTF_USESTDHANDLES;
    si.hStdInput = inR;
    si.hStdOutput = si.hStdError = outW;
    PROCESS_INFORMATION pi;
    std::vector<wchar_t> buf(cmd.begin(), cmd.end());
    buf.push_back(0);
    BOOL ok = CreateProcessW(NULL, &buf[0], NULL, NULL, TRUE, CREATE_NO_WINDOW | CREATE_SUSPENDED,
                             NULL, dir.c_str(), &si, &pi);
    *err = ok ? 0 : GetLastError();
    CloseHandle(outW);
    CloseHandle(inR);
    LeaveCriticalSection(&g_startLock);
    if (!ok) {
        CloseHandle(outR);
        if (inW) CloseHandle(inW);
        return false;
    }
    if (job) AssignProcessToJobObject(job, pi.hProcess);
    ResumeThread(pi.hThread);
    CloseHandle(pi.hThread);
    *outRead = outR;
    if (inWrite) *inWrite = inW;
    if (proc) *proc = pi.hProcess; else CloseHandle(pi.hProcess);
    return true;
}

static DWORD WINAPI ReadThread(void* p) {
    Reader* t = (Reader*)p;
    std::string line;
    char b[1024];
    DWORD n;
    while (ReadFile(t->pipe, b, sizeof b, &n, NULL) && n) {
        for (DWORD i = 0; i < n; i++) {
            if (b[i] != '\n' && b[i] != '\r') { line += b[i]; continue; }
            if (line.empty()) continue;
            std::string* m = new std::string(line);
            if (!PostMessageW(g_main, t->lineMsg, t->serial, (LPARAM)m)) delete m;
            line.clear();
        }
    }
    CloseHandle(t->pipe);
    PostMessageW(g_main, t->exitMsg, t->serial, 0);
    delete t;
    return 0;
}

static void StartReader(HANDLE pipe, int serial, UINT lineMsg, UINT exitMsg) {
    Reader* t = new Reader;
    t->pipe = pipe;
    t->serial = serial;
    t->lineMsg = lineMsg;
    t->exitMsg = exitMsg;
    HANDLE th = CreateThread(NULL, 0, ReadThread, t, 0, NULL);
    if (th) CloseHandle(th);
}

#include "ytdlp.h"

// Finds a program from the ini file or next to us. Empty if it is not there. A yt-dlp that is made for
// another Windows does not count, and *unfit gets the first of these.
static Str ToolHere(const wchar_t* key, const std::vector<Str>& guesses, Str* unfit = NULL) {
    Str p = Ini(L"Paths", key, L"");
    if (!p.empty() && p.find(L':') == Str::npos && p[0] != L'\\') p = g_dir + p;
    bool yt = !lstrcmpW(key, L"YtDlp");
    for (size_t i = 0; i <= guesses.size(); i++) {
        if (i) p = guesses[i - 1];
        if (p.empty() || !Exists(p)) continue;
        if (!yt || YtDlpFits(p)) return p;
        if (unfit && unfit->empty()) *unfit = p;
    }
    return Str();
}

static bool ToolOnItsWay(int tool);    // see updates.h for these
static void FetchTool(int tool);

// The same, but lets the user download it or show where it is. tool: its number in updates.h
static Str FindTool(const wchar_t* key, const std::vector<Str>& guesses, const wchar_t* name, int tool) {
    if (ToolOnItsWay(tool)) return Str();
    Str unfit, p = ToolHere(key, guesses, &unfit);
    if (!p.empty()) return p;
    Str msg = (unfit.empty() ? Str(name) + L" was not found.\n\n" :
               L"The yt-dlp in this folder is made for another version of Windows and does not work on this one.\n\n") +
        L"Yes:\tdownload it now into the TubeXPerience folder\nNo:\tshow TubeXPerience where it is\nCancel:\tdo nothing";
    int answer = MessageBoxW(g_main, msg.c_str(), L"TubeXPerience", MB_YESNOCANCEL | MB_ICONINFORMATION);     // plays the Asterisk sound
    if (answer == IDYES) { FetchTool(tool); ToolOnItsWay(tool); return Str(); }
    Status(Str(name) + L" is needed for searching and playing.");
    if (answer != IDNO) return Str();
    wchar_t file[MAX_PATH] = L"";
    OPENFILENAMEW of;
    ZeroMemory(&of, sizeof of);
    of.lStructSize = sizeof of;
    of.hwndOwner = g_main;
    of.lpstrFilter = L"Programs (*.exe)\0*.exe\0";
    of.lpstrFile = file;
    of.nMaxFile = MAX_PATH;
    of.lpstrTitle = name;
    of.Flags = OFN_FILEMUSTEXIST | OFN_HIDEREADONLY | OFN_NOCHANGEDIR;
    if (!GetOpenFileNameW(&of)) return Str();
    if (tool == 1 && !YtDlpFits(file)) {
        MessageBoxW(g_main, (Str(L"This yt-dlp does not work on this Windows. The right one is ") + FromUtf8(RightYtDlp().file) +
            L" from github.com/" + FromUtf8(RightYtDlp().repo) + L"/releases.").c_str(), L"TubeXPerience", MB_OK | MB_ICONWARNING);
        return Str();
    }
    WritePrivateProfileStringW(L"Paths", key, file, g_ini.c_str());
    return file;
}

static Str FindYtDlp() { return FindTool(L"YtDlp", YtDlpGuesses(), L"yt-dlp.exe", 1); }

static std::vector<Str> MPlayerGuesses() {
    std::vector<Str> g;
    g.push_back(g_dir + L"mplayer\\mplayer.exe");      // where updates.h puts it
    g.push_back(g_dir + L"mplayer.exe");
    g.push_back(L"C:\\mplayer\\mplayer.exe");
    return g;
}

static Str FindMPlayer() { return FindTool(L"MPlayer", MPlayerGuesses(), L"mplayer.exe", 2); }

// MPlayer needs a few things changed to play Opus next to YouTube's video. We make a copy of
// mplayer.exe with these bytes changed. The original file is never touched.
// 1. Its own Matroska reader does not know Opus. Its libavformat reader does, but gives up on
//    every file that has no use for extension_picky, which the video needs. In demux_lavf.c
//    that is "invalid++". Adding 0 instead leaves just the warning.
// 2. When seeking, matroskadec.c goes to the next index entry, and Opus streams have one every
//    ten seconds or so, so the sound ran seconds ahead of the picture. With the flags
//    BACKWARD | ANY it goes to the entry before and skips to the exact time.
// 3. After a seek the sound can start a moment before the first picture is there. MPlayer then drops
//    that picture for being late, measures the next against the time before the seek, and takes seconds
//    to get back in sync. In check_framedrop, "osd_function != OSD_PAUSE" becomes
//    "startup_decode_retry == 0", so nothing is dropped until the first picture has been shown.
struct Patch { int count, size; BYTE find[32]; int at, len; BYTE put[6]; };
static const Patch PATCHES[] = {
    { 1, 13, { 0xC7,0x04,0x24,0x08,0,0,0, 0x83,0x44,0x24,0x20,0x01, 0xE8 }, 11, 1, { 0 } },
    // mov eax,[flags]  ->  push 5; pop eax; nop
    { 2, 28, { 0x8B,0x44,0x24,0x50, 0x89,0x34,0x24, 0x89,0x44,0x24,0x0C, 0x8B,0x44,0x24,0x14, 0x89,0x44,0x24,0x04,
               0x8B,0x44,0x24,0x18, 0x89,0x44,0x24,0x08, 0xE8 }, 0, 4, { 0x6A,0x05,0x58,0x90 } },
    // jne  ->  jmp
    { 1, 16, { 0xF6,0x44,0x24,0x50,0x04, 0x75,0x6B, 0x89,0xD7, 0x89,0xC1, 0xBD,0x01,0,0,0 }, 5, 1, { 0xEB } },
    // cmp [mpctx.osd_function],2; je  ->  cmp [mpctx.startup_decode_retry],0; jne
    { 1, 12, { 0x83,0x3D,0xE4,0x40,0x38,0x02,0x02, 0x74,0x1D, 0x83,0xC2,0x01 }, 2, 6, { 0x3C,0x41,0x38,0x02,0x00,0x75 } },
};
enum { PATCH_COUNT = sizeof PATCHES / sizeof *PATCHES };
// Where a seek starts showing the picture. FFmpeg skips a good first picture if it is before the wanted
// time, and stops skipping at any picture that has no time. MPlayer then begins in the middle, grey,
// with the sound at 0:00. Now the picture starts at the first complete one of the piece, whatever its
// time, and the sound is found by time as before. In hls_read_packet, from the check of pkt->dts on:
//     if (!(seek_flags & AVSEEK_FLAG_ANY)) { if (pkt->flags & AV_PKT_FLAG_KEY) accept; else skip; }
//     if (pkt->dts == AV_NOPTS_VALUE || pkt->dts (as time) >= seek_timestamp) accept; else skip;
// The four bytes after 0xE8 are the distance to av_rescale_rnd, which is 18 bytes nearer afterwards.
enum { SEEK_SIZE = 137, SEEK_CALL = 96, SEEK_CALL_NOW = 114 };
static const BYTE SEEK_OLD[SEEK_SIZE] = {
    0x8B,0x5F,0x14,0x8B,0x4F,0x10,0x89,0xDA,0x89,0xC8,0x81,0xC2,0x00,0x00,0x00,0x80,0x09,0xD0,0x74,0x75,
    0x8B,0xAE,0x84,0x21,0x00,0x00,0xB8,0x90,0x5F,0x01,0x00,0x31,0xD2,0x85,0xED,0x75,0x13,0x8B,0x86,0xEC,
    0x10,0x00,0x00,0x8B,0x57,0x20,0x8B,0x40,0x1C,0x8B,0x04,0x90,0x8B,0x40,0x18,0x99,0x89,0x0C,0x24,0x89,
    0x5C,0x24,0x04,0xC7,0x44,0x24,0x18,0x02,0x00,0x00,0x00,0x89,0x44,0x24,0x10,0x89,0x54,0x24,0x14,0xC7,
    0x44,0x24,0x08,0x40,0x42,0x0F,0x00,0xC7,0x44,0x24,0x0C,0x00,0x00,0x00,0x00,0xE8,0x00,0x00,0x00,0x00,
    0x8B,0x4C,0x24,0x28,0x8B,0x5C,0x24,0x2C,0x39,0xC8,0x19,0xDA,0x0F,0x8C,0xBB,0xFE,0xFF,0xFF,0xF6,0x86,
    0xD0,0x21,0x00,0x00,0x04,0x75,0x0A,0xF6,0x47,0x24,0x01,0x0F,0x84,0xA8,0xFE,0xFF,0xFF };
static const BYTE SEEK_NEW[SEEK_SIZE] = {
    0xF6,0x86,0xD0,0x21,0x00,0x00,0x04,0x75,0x0B,0xF6,0x47,0x24,0x01,0x75,0x7A,0xE9,0x1D,0xFF,0xFF,0xFF,
    0x8B,0x5F,0x14,0x8B,0x4F,0x10,0x8D,0x93,0x00,0x00,0x00,0x80,0x89,0xC8,0x09,0xD0,0x74,0x63,0x8B,0xAE,
    0x84,0x21,0x00,0x00,0xB8,0x90,0x5F,0x01,0x00,0x31,0xD2,0x85,0xED,0x75,0x13,0x8B,0x86,0xEC,0x10,0x00,
    0x00,0x8B,0x57,0x20,0x8B,0x40,0x1C,0x8B,0x04,0x90,0x8B,0x40,0x18,0x99,0x89,0x0C,0x24,0x89,0x5C,0x24,
    0x04,0xC7,0x44,0x24,0x18,0x02,0x00,0x00,0x00,0x89,0x44,0x24,0x10,0x89,0x54,0x24,0x14,0xC7,0x44,0x24,
    0x08,0x40,0x42,0x0F,0x00,0xC7,0x44,0x24,0x0C,0x00,0x00,0x00,0x00,0xE8,0x00,0x00,0x00,0x00,0x8B,0x4C,
    0x24,0x28,0x8B,0x5C,0x24,0x2C,0x39,0xC8,0x19,0xDA,0x0F,0x8C,0xA9,0xFE,0xFF,0xFF,0x90 };

struct Change { DWORD at, len; BYTE put[SEEK_SIZE]; };

static bool FindPatches(const BYTE* d, DWORD n, std::vector<Change>* out) {
    if (n < 64) return false;
    for (int i = 0; i < PATCH_COUNT; i++) {
        const Patch& k = PATCHES[i];
        int hits = 0;
        const BYTE* end = d + n - 64;
        for (const BYTE* p = d; p < end; p++) {
            p = (const BYTE*)memchr(p, k.find[0], end - p);
            if (!p) break;
            if (memcmp(p, k.find, k.size)) continue;
            if (i == 0 && (p[17] != 0xEB || p[18] != 0x99)) continue;
            Change c = { (DWORD)(p - d) + k.at, (DWORD)k.len, { 0 } };
            memcpy(c.put, k.put, k.len);
            out->push_back(c);
            hits++;
        }
        if (hits != k.count) return false;
    }
    int hits = 0;
    for (const BYTE* p = d, *end = d + n - SEEK_SIZE; n > SEEK_SIZE && p < end; p++) {
        p = (const BYTE*)memchr(p, SEEK_OLD[0], end - p);
        if (!p) break;
        const int after = SEEK_CALL + 4;
        if (memcmp(p, SEEK_OLD, SEEK_CALL) || memcmp(p + after, SEEK_OLD + after, SEEK_SIZE - after)) continue;
        Change c = { (DWORD)(p - d), SEEK_SIZE, { 0 } };
        int distance;
        memcpy(&distance, p + SEEK_CALL, 4);
        distance -= SEEK_CALL_NOW - SEEK_CALL;
        memcpy(c.put, SEEK_NEW, SEEK_SIZE);
        memcpy(c.put + SEEK_CALL_NOW, &distance, 4);
        out->push_back(c);
        hits++;
    }
    return hits == 1;
}

static void PrepareOpus() {
    // Not only for Opus: without the other changes, seeking goes wrong with every sound.
    Str src = ToolHere(L"MPlayer", MPlayerGuesses());
    if (src.empty()) return;
    Str dir = src.substr(0, src.find_last_of(L'\\') + 1), dst = dir + L"mplayer-opus4.exe";

    WIN32_FILE_ATTRIBUTE_DATA a, b;
    ZeroMemory(&a, sizeof a);
    GetFileAttributesExW(src.c_str(), GetFileExInfoStandard, &a);
    if (GetFileAttributesExW(dst.c_str(), GetFileExInfoStandard, &b) && a.nFileSizeLow == b.nFileSizeLow &&
        CompareFileTime(&a.ftLastWriteTime, &b.ftLastWriteTime) == 0) {
        g_opusPlayer = dst;
        return;
    }
    Status(L"Preparing MPlayer for Opus (only this once)...");
    UpdateWindow(g_main);
    std::vector<Change> changes;
    bool ok = false;
    HANDLE f = CreateFileW(src.c_str(), GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
    if (f != INVALID_HANDLE_VALUE) {
        HANDLE m = CreateFileMappingW(f, NULL, PAGE_READONLY, 0, 0, NULL);
        const BYTE* d = m ? (const BYTE*)MapViewOfFile(m, FILE_MAP_READ, 0, 0, 0) : NULL;
        if (d) { ok = FindPatches(d, a.nFileSizeLow, &changes); UnmapViewOfFile(d); }
        if (m) CloseHandle(m);
        CloseHandle(f);
    }
    if (!ok) { Log(L"This MPlayer is not one that can be prepared for Opus, using AAC"); return; }
    // The date is set last, so a half-made copy is never taken for a good one.
    ok = CopyFileW(src.c_str(), dst.c_str(), FALSE);
    if (ok) {
        SetFileAttributesW(dst.c_str(), FILE_ATTRIBUTE_NORMAL);
        f = CreateFileW(dst.c_str(), GENERIC_WRITE, 0, NULL, OPEN_EXISTING, 0, NULL);
        ok = f != INVALID_HANDLE_VALUE;
        if (ok) {
            FILETIME now;
            GetSystemTimeAsFileTime(&now);
            for (size_t i = 0; ok && i < changes.size(); i++) {
                DWORD n = 0, len = changes[i].len;
                SetFilePointer(f, changes[i].at, NULL, FILE_BEGIN);
                ok = WriteFile(f, changes[i].put, len, &n, NULL) && n == len;
            }
            ok = ok && SetFileTime(f, NULL, NULL, &a.ftLastWriteTime);
            if (!ok) SetFileTime(f, NULL, NULL, &now);
            CloseHandle(f);
        }
        if (!ok) DeleteFileW(dst.c_str());
    }
    if (!ok) { Log(L"Could not write " + dst + L", using AAC"); return; }
    Log(L"Made " + dst);
    DeleteFileW((dir + L"mplayer-opus.exe").c_str());   // the copies that earlier versions made
    DeleteFileW((dir + L"mplayer-opus2.exe").c_str());
    DeleteFileW((dir + L"mplayer-opus3.exe").c_str());
    g_opusPlayer = dst;
}

// "251,234" becomes "ba[format_id^=251],ba[format_id^=234]". Only digits get through.
static Str AudioFormats() {
    std::vector<Str> v = Split(Ini(L"Playback", L"Audio", L"251,234,233"), L',');
    Str r;
    for (size_t i = 0; i < v.size(); i++) {
        if (g_opusPlayer.empty() && MpvHere().empty() && v[i].find(L"251") != Str::npos) continue;
        Str n;
        for (size_t k = 0; k < v[i].size(); k++) if (v[i][k] >= L'0' && v[i][k] <= L'9') n += v[i][k];
        if (n.empty()) continue;
        if (!r.empty()) r += L",";
        r += L"ba[format_id^=" + n + L"]";
    }
    return r.empty() ? Str(L"ba[format_id^=234],ba[format_id^=233]") : r;
}

// What yt-dlp is asked for in every case. The same options serve searches and videos.
// Of a video that is less than two days old, yt-dlp would download a bit of every HLS format to see whether YouTube
// refuses it. With all that we ask for, that took a Pentium 4 ten seconds. The last field tells us instead that it
// would have, see DropDoubtful.
static Str YtDlpOptions() {
    Str f;
    for (int i = 0; i < FORMAT_COUNT; i++) {
        wchar_t c = FORMATS[i].codec;
        f += Str(c == L'b' ? L"b[format_id^=" : L"bv[format_id^=") + FORMATS[i].id + (c == L'h' || c == L'b' ? L"]," : L"][protocol=https],");
    }
    f += AudioFormats() + L",ba[format_id=140][protocol=https],ba[format_id=139][protocol=https],b[height<=480]";
    // Every format of a video is printed on a line of its own, then DONE. A search prints
    // its results the same way, then LIST.
    // Without --simulate, yt-dlp would download it all after answering.
    // --write-subs only makes it pick one address for each language. For SUBS see subtitles.h.
    return Str(L" --ignore-config --encoding utf-8 --flat-playlist --no-playlist --simulate --no-check-formats --write-subs --sub-langs all,-live_chat --sub-format srv1 -f ") + Quote(f) +
        L" --print \"@@%(id)s\t%(duration|0)d\t%(live_status|)s\t%(channel,uploader|)s\t%(title)s\t%(format_id|)s\t%(url|)s\t"
        L"%(vcodec|)s\t%(acodec|)s\t%(width|0)s\t%(height|0)s\t%(fps|0)s\t%(tbr,abr|0)s\t%(asr|0)s\t%(audio_channels|0)s\t"
        L"%(view_count|)s\t%(like_count|)s\t%(protocol|)s\t%(__needs_testing|)s\""
        L" --print \"pre_process:@@C%(chapters|)j\""         // before the others, and only once
        L" --print \"after_video:@@SUBS\t%(requested_subtitles|{})j\t%(automatic_captions|{}).2000j\""
        L" --print \"after_video:@@DONE\" --print \"playlist:@@LIST\"";
}

// Starts the waiting copy of yt-dlp, if there is none.
static bool WarmYtDlp(bool ask) {
    if (g_ytIn) return true;
    if (!ask && (g_held || ToolHere(L"YtDlp", YtDlpGuesses()).empty())) return false;
    Str exe = FindYtDlp();
    if (exe.empty()) return false;     // the status line says why
    int n = _wtoi(Ini(L"Search", L"Results", L"20").c_str());
    if (n < 1 || n > 100) n = 20;
    Str cmd = Quote(exe) + YtDlpOptions() + L" --extractor-args \"youtube:player_client=visionos;formats=incomplete\" -I 1:" +
        Num(n) + L" -a -";
    HANDLE out;
    DWORD err;
    g_ytSerial++;
    g_ytReady = false;
    g_ytLaunched = GetTickCount();
    Log(cmd);
    if (!Start(cmd, g_dir, NULL, &out, &g_ytIn, NULL, &err)) {
        g_ytIn = NULL;
        Status(L"yt-dlp did not start: " + LastErrorText(err));
        return false;
    }
    StartReader(out, g_ytSerial, WM_YTDLP_LINE, WM_YTDLP_EXIT);
    return true;
}

// Lets go of the current copy. It is not killed: the single-file yt-dlp.exe would leave
// 30 MB behind in the Temp folder. Without input or listener it ends by itself.
static void DropYtDlp() {
    g_ytSerial++;
    g_job = JOB_NONE;
    g_keyWait = false;
    g_busyText.clear();
    if (g_ytIn) { CloseHandle(g_ytIn); g_ytIn = NULL; }
}

static bool AskAsUser(Job job, const Str& busy);       // see restricted.h
static void KeyIsHere();
static void NoKeyToPlay(const Str& why);
static bool RunYtDlp(Job job, const Str& address, const Str& busy) {
    if (g_via && job != JOB_SEARCH) return AskAsUser(job, busy);
    if (g_job != JOB_NONE) DropYtDlp();
    if (!WarmYtDlp(true)) return false;
    std::string line = ToUtf8(address) + "\n";
    DWORD n;
    WriteFile(g_ytIn, line.data(), (DWORD)line.size(), &n, NULL);
    CloseHandle(g_ytIn);
    g_ytIn = NULL;
    g_job = job;
    g_ytError.clear();
    g_refusal = Refusal();
    g_viaTried = 0;
    g_busySince = GetTickCount();
    g_busyText = busy;
    Status(busy + L"...");
    Log(busy + (g_ytReady ? L": yt-dlp was ready" : L": yt-dlp is still loading"));
    return true;
}

#include "mpv.h"
#include "speed.h"
#include "waiting.h"

// ---------------------------------------------------------------- player

static void Layout();
static void StopSlides();              // see animate.h
static Slide g_barSlide = { 160 }, g_panelSlide = { 200 };
static HWND g_pane;
static Slide g_paneSlide = { 200 };    // the task pane, see pane.h. While it leaves, it still has its room, as the panel at the right
static void WantPictures();
static void FreePictures();
static void CancelFeed();
static void CloseSound();
static bool LookUpAgain(int most);
static void CancelSignIn();
static void ResetSide();
static void ShowRating();
static Str NoEmoji(const Str& s);
static void OpenSide(int mode);
static bool SideScrolls(UINT m, WPARAM wp, LPARAM lp);
static void ExtrasNewVideo();          // see extras.h for these
static bool DislikesOn();
static void SponsorSought();
static void SponsorUserSeek(double to);
static void SponsorAt(double now);
static void OpenChannelById(const Str& id, const Str& name);
static int ResumePosition();           // see history.h for these
static void CheckResume();
static Str PlayingText();
static void KeepPosition();
static void HistoryAt(double now);
static void HistoryPaused();
static void HistoryEnd();
static bool BufferAnswered(const std::string& line);       // see seekbar.h for these
static void ReadChapters(const std::string& json);
static void SeekBarNewPlayer();
static void SeekBarNewVideo();
static void QueuePlays(const Str& id, const Str& title);      // see queue.h for these
static void LeaveList();
static bool GoOnByItself();
static bool StaysOpen();
static bool HasNext();
static void GiveUp(const Str& why);
static void SubsNewVideo();            // see subtitles.h for these
static void OnTracks(const std::string& line);
static void SubsAt(double now);
static void SubsHold();
static void SubsTick();
static void SubsChanged();
static void MediaTick();               // see media.h
static void TellToolbar(bool always = false, bool closing = false);        // see taskbar.h

static void MpvGaveUp(bool broken);
static void PlayerCmd(const Str& s) {
    if (g_mpv) { MpvCommand(s); return; }
    if (!g_playerIn) return;
    std::string a = ToUtf8(s + L"\n");
    DWORD n;
    WriteFile(g_playerIn, a.data(), (DWORD)a.size(), &n, NULL);
}

static Str g_playing;                  // the resolution that the player got

// For the log: how much work the video was. 100% is one whole processor.
static void LogPlayerWork() {
    FILETIME made, ended, kernel, user, now;
    if (!g_started || !g_playerProc || !GetProcessTimes(g_playerProc, &made, &ended, &kernel, &user)) return;
    GetSystemTimeAsFileTime(&now);
    LONGLONG t[4];
    const FILETIME* f[4] = { &made, &kernel, &user, WaitForSingleObject(g_playerProc, 0) == WAIT_OBJECT_0 ? &ended : &now };
    for (int i = 0; i < 4; i++) t[i] = (LONGLONG)f[i]->dwHighDateTime << 32 | f[i]->dwLowDateTime;
    int ms = (int)((t[3] - t[0]) / 10000);
    if (ms < 5000) return;
    Log(L"The player ran for " + Num(ms / 1000) + L" s and used " + Num((int)((t[1] + t[2]) / 100 / ms)) + L"% of a processor, for " +
        g_playing + L" up to " + Clock(g_pos));
}

static void StopPlayer() {
    KeepPosition();
    LogPlayerWork();
    g_playerSerial++;
    if (g_playerIn) { CloseHandle(g_playerIn); g_playerIn = NULL; }
    if (g_playerJob) { TerminateJobObject(g_playerJob, 0); CloseHandle(g_playerJob); g_playerJob = NULL; }
    if (g_playerProc) { TerminateProcess(g_playerProc, 0); CloseHandle(g_playerProc); g_playerProc = NULL; }
    g_started = g_paused = g_dragging = g_asked = g_ended = g_idle = false;
    g_pos = 0;
}

static int g_timeWide;                 // see controls.h
static int TimeWide();
static void ShowTime() {
    Str s = Clock(g_pos);
    if (g_live) s = L"Live";
    else if (g_length > 0) s += L" / " + Clock(g_length);
    if (WindowText(g_time) == s) return;
    SetWindowTextW(g_time, s.c_str());
    if (g_playerView && TimeWide() != g_timeWide) Layout();        // the length is known now
}

// Tells the relay when the sound is nearly over. If the picture stands still, MPlayer may be waiting for
// more sound than there is, and then it must hear about the end too.
static void SoundEndTick() {
    static int last;
    static DWORD moved;
    DWORD now = GetTickCount();
    if (!g_started || g_paused || g_pos != last) { last = g_pos; moved = now; }
    RelaySoundEnds(g_length <= 0 || g_pos >= g_length - 20 || now - moved > 5000);
}

static HWND g_largeButton;             // see controls.h
static void HideTip();                 // see icons.h
static void PaneCheck();               // see pane.h
static void SideChanged();             // see side.h
static void PageLeaves();              // see controls.h
static void PageComes();
#include "fade.h"

static void SwitchFullscreen(bool on) {
    if (on == g_fullscreen) return;
    PageLeaves();
    g_fullscreen = on;
    g_barShown = g_barSlide.on = false;
    SetWindowTextW(g_full, on ? L"Exit" : L"Full screen");
    LONG style = GetWindowLongW(g_main, GWL_STYLE);
    if (on) {
        GetWindowPlacement(g_main, &g_place);
        MONITORINFO mi = { sizeof mi, {0,0,0,0}, {0,0,0,0}, 0 };
        GetMonitorInfoW(MonitorFromWindow(g_main, MONITOR_DEFAULTTONEAREST), &mi);
        SetWindowLongW(g_main, GWL_STYLE, style & ~WS_OVERLAPPEDWINDOW);
        SetWindowPos(g_main, HWND_TOP, mi.rcMonitor.left, mi.rcMonitor.top,
                     mi.rcMonitor.right - mi.rcMonitor.left, mi.rcMonitor.bottom - mi.rcMonitor.top,
                     SWP_FRAMECHANGED);
    } else {
        SetWindowLongW(g_main, GWL_STYLE, style | WS_OVERLAPPEDWINDOW);
        SetWindowPlacement(g_main, &g_place);
        SetWindowPos(g_main, NULL, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_FRAMECHANGED);
    }
    PageComes();
    Layout();
    SideChanged();
    SetTimer(g_main, TIMER_REDRAW, 700, NULL);   // MPlayer needs a moment to follow the new size
}

static void ShowPlayerView(bool on) {
    if (!on) { SwitchFullscreen(false); EndFade(); }
    HideTip();
    if (!on) PageLeaves();
    bool came = on && !g_playerView;
    g_playerView = on;
    if (came) PageComes();
    if (!on) StopSlides();
    if (on) SetTimer(g_main, TIMER_MOUSE, 100, NULL); else KillTimer(g_main, TIMER_MOUSE);
    g_hideCursor = false;
    if (on) {                          // MPlayer needs the memory more
        FreePictures();
        SetProcessWorkingSetSize(GetCurrentProcess(), (SIZE_T)-1, (SIZE_T)-1);
    }
    Layout();
    if (came) SideChanged();
    RingTick();
    SubsTick();
    WantPictures();
    PaneCheck();
    SetWindowTextW(g_main, on ? (g_playTitle + L" - TubeXPerience").c_str() : L"TubeXPerience");
    SetFocus(on ? g_video : g_list);
    MediaTick();
    TellToolbar();
}

static void EnablePlayerControls(bool on) {
    EnableWindow(g_pause, on);
    EnableWindow(g_seek, on && !g_live && g_length > 0);
}

static void BackToResults(const Str& status) {
    if (g_job != JOB_NONE) DropYtDlp();
    g_busyText.clear();
    HistoryEnd();
    CloseSound();
    StopPlayer();
    if (!g_relay.empty()) RelayStopVideo();
    LeaveList();
    if (g_sideMode) OpenSide(g_sideMode);         // closes it
    ShowPlayerView(false);
    Status(status);
    WarmYtDlp(false);
}

// Something other than the video is wanted now.
static void LeaveVideo() { if (g_playerView) BackToResults(L""); }

// The right end of the status bar has the zoom, and says what is playing. What is said at the left keeps at least a
// third of the bar.
static Str g_playingInfo;
static int g_zoomPart = 1;             // which part of the bar has the zoom, see zoom.h
static int ZoomWide() {
    HDC dc = GetDC(g_status);
    HGDIOBJ old = SelectObject(dc, g_font);
    SIZE size;
    GetTextExtentPoint32W(dc, L"100%", 4, &size);
    SelectObject(dc, old);
    ReleaseDC(g_status, dc);
    return S(23) + size.cx + S(10) + S(17);
}

static void SplitStatus() {
    Sized as(WINDOW);
    static Str shown;
    static int was[2];
    Str s = g_playerView ? g_playingInfo : Str();
    RECT rc;
    GetClientRect(g_status, &rc);
    HDC dc = GetDC(g_status);
    HGDIOBJ old = SelectObject(dc, (HFONT)SendMessageW(g_status, WM_GETFONT, 0, 0));
    SIZE size;
    int zoom = rc.right - ZoomWide() - S(28);      // with room for the corner that changes the size of the window
    for (;;) {                         // without the last parts, if there is no room for all of them
        GetTextExtentPoint32W(dc, s.c_str(), (int)s.size(), &size);
        size_t cut = s.rfind(L"   |   ");
        if (size.cx + S(16) <= zoom - rc.right / 3 || cut == Str::npos) break;
        s.erase(cut);
    }
    SelectObject(dc, old);
    ReleaseDC(g_status, dc);
    int left = zoom - size.cx - S(16);
    if (left < rc.right / 3) left = rc.right / 3;
    int ends[3] = { s.empty() ? zoom : left, s.empty() ? -1 : zoom, -1 }, part = s.empty() ? 1 : 2;
    bool other = part != g_zoomPart || ends[0] != was[0] || ends[1] != was[1];
    g_zoomPart = part;                 // it is drawn at once
    if (other) {
        SendMessageW(g_status, SB_SETPARTS, part + 1, (LPARAM)ends);
        SendMessageW(g_status, SB_SETTEXTW, part | SBT_OWNERDRAW, 0);
    }
    // Two tabs in front move a text to the right.
    if (!s.empty() && (s != shown || other)) SendMessageW(g_status, SB_SETTEXTW, 1, (LPARAM)(L"\t\t" + s).c_str());
    shown = s;
    was[0] = ends[0];
    was[1] = ends[1];
}

static void ShowInfo() {
    Str s = g_streams.empty() ? Str() : g_streams[g_stream].info;
    if (!g_hardware.empty() && !s.empty()) s += L", decoded by the graphics card";
    if (g_sound >= 0 && !g_streams.empty() && g_streams[g_stream].height && g_streams[g_stream].sound.empty()) s += L"   |   " + g_sounds[g_sound].info;
    if (!g_views.empty()) s += L"   |   " + g_views;
    if (s == g_playingInfo) return;
    g_playingInfo = s;
    SplitStatus();
}

// How MPlayer can show the picture. Its own config file asks for Direct3D. Some old graphics cards, such as the SiS M650,
// say that they can do it and then refuse, and MPlayer tries again at every picture and never gives up. DirectDraw comes
// next: it lets the graphics card enlarge the picture, as Direct3D does. What works is kept together with the name of the
// graphics card, because the folder may move to another PC.
static const wchar_t* const PICTURES[] = { L"", L"directx", L"directx:noaccel", L"gl" };
enum { PICTURE_COUNT = sizeof PICTURES / sizeof *PICTURES, OVERLAY = 1 };
// With an overlay the graphics card also converts the colors, which saves an old processor a lot of work. But the
// SiS M650 made one 640 pixels wide and refused 854. So wide videos are made to fit first: cut to a width that can be
// divided by 16, or else made smaller. Only if that does not help either, that video is shown another way.
enum { FIT_NONE, FIT_CUT, FIT_SMALLER, FIT_NEVER };
static int g_fit, g_fitWidth;          // for videos that are at least this wide
enum { FIT_WIDTH = 720 };              // DVDs are as wide, so every overlay should do that

static int FitFor(const Stream& st) { return g_picture == OVERLAY && g_fit && st.width >= g_fitWidth ? g_fit : FIT_NONE; }
static int PictureFor(const Stream& st) { return FitFor(st) == FIT_NEVER ? OVERLAY + 1 : g_picture; }

// The overlay was refused. Says whether there is something left to try with it.
static bool FitMore(const Stream& st) {
    if (g_picture != OVERLAY || FitFor(st) == FIT_NEVER) return false;
    int next = FitFor(st) + 1;
    if (next == FIT_CUT && !(st.width & 15)) next++;
    if (next == FIT_SMALLER && st.width <= FIT_WIDTH) next++;
    g_fit = next;
    g_fitWidth = st.width;
    return true;
}

// As "way fit width card". 0.21's first test build had another name for it, and could keep a slow way without need.
static Str PictureText() {
    if (!g_picture) return Str();
    bool fit = g_fit && g_fit != FIT_NEVER;       // that could also come from another program that has the overlay now
    return Str(PICTURES[g_picture]) + L" " + Num(fit ? g_fit : 0) + L" " + Num(fit ? g_fitWidth : 0) + L" " + g_card;
}

static void ReadPicture() {
    std::vector<Str> kept = Split(Ini(L"Playback", L"VideoOutput", L""), L' ');
    if (kept.size() < 4) return;
    for (int i = 1; i < PICTURE_COUNT; i++) if (kept[0] == PICTURES[i]) g_picture = i;
    g_fit = _wtoi(kept[1].c_str());
    g_fitWidth = _wtoi(kept[2].c_str());
    if (g_fit < 0 || g_fit >= FIT_NEVER) g_fit = 0;
    if (PictureText() != Ini(L"Playback", L"VideoOutput", L"")) g_picture = g_fit = 0;     // another graphics card
    g_pictureKept = g_picture != 0;
}

static void KeepPicture() {
    g_pictureKept = true;
    WritePrivateProfileStringW(L"Playback", L"PictureOutput", NULL, g_ini.c_str());
    Str now = PictureText();
    if (Ini(L"Playback", L"VideoOutput", L"") == now) return;
    WritePrivateProfileStringW(L"Playback", L"VideoOutput", now.empty() ? NULL : now.c_str(), g_ini.c_str());
}

static void StartPlayer(int from) {
    if (g_live) from = 0;              // it begins where it is now
    g_liveGap = false;
    // mpv where it can run. MPlayer stands in for it if that is all there is.
    Str exe = MpvToUse();
    bool mpv = !exe.empty() || (MpvPossible() && !g_mpvFailed && ToolHere(L"MPlayer", MPlayerGuesses()).empty());
    if (exe.empty()) exe = mpv ? FindTool(L"Mpv", MpvGuesses(), L"mpv.exe", 8) : g_opusPlayer.empty() || g_held ? FindMPlayer() : g_opusPlayer;
    if (exe.empty()) {
        BackToResults(mpv ? L"mpv.exe is needed for playing." : L"mplayer.exe is needed for playing.");
        ToolOnItsWay(mpv ? 8 : 2);     // then the status line says that instead
        return;
    }
    StopPlayer();
    g_mpv = mpv;
    g_hardware.clear();
    g_pos = from;
    SeekBarNewPlayer();
    SubsAt(from);
    if (!from) SponsorUserSeek(0);
    const Stream& st = g_streams[g_stream];
    g_playing = st.name;
    Log(L"Playing " + st.name + (from ? L" from " + Clock(from) : Str()));
    Str options = Ini(L"Playback", L"MPlayerOptions",
        L"-cache 8192 -cache-min 5 -framedrop -lavdopts skiploopfilter=all:fast:threads=2 "
        L"-lavfdopts o=extension_picky=0");
    size_t skip = options.find(L"skiploopfilter=all");
    if (skip != Str::npos && !OptionOn(L"FastPicture")) options.replace(skip, 18, L"skiploopfilter=default");
    if (st.file) {                     // only HLS knows this option, and MPlayer refuses the file because of it
        size_t picky = options.find(L"-lavfdopts o=extension_picky=0");
        if (picky != Str::npos) options.erase(picky, 30);
        options += L" -demuxer lavf";
    }
    // The Intel 845G does not take the picture as it comes, and to convert it in the best way costs a Pentium 4 a third
    // of all its work. The quick way looks the same, but is worse at making a picture smaller.
    Str quick = g_shrink && st.width > 1280 ? Str() : Str(L" -sws 0");
    Str cmd = Quote(exe) + quick + L" " + options +
        L" -slave -quiet -osdlevel 0 -softvol -volume " + Num((int)SendMessageW(g_volume, TBM_GETPOS, 0, 0)) +
        L" -wid " + Num((int)(INT_PTR)g_video);
    if (!g_opusPlayer.empty()) cmd += L" -audio-demuxer lavf";
    // When the video arrives late, most often after a seek, MPlayer skips pictures and is out of sync
    // afterwards. It closes that gap by a tenth of each picture's time, which takes seconds. This lets
    // it go up to 20 ms for each picture. Only for our copy: without the change to check_framedrop
    // MPlayer would run away from the sound after a seek.
    if (!g_opusPlayer.empty() && !g_live) cmd += L" -mc 0.02";
    cmd += SpeedOptions();
    if (from > 0) cmd += L" -ss " + Num(from);
    // MPlayer asks the graphics card for a buffer as large as the video, and old ones refuse that
    // for 1080p. With -xy the buffer is no wider than the screen. If that is not enough either,
    // the picture is made smaller before it gets to the card.
    int screen = GetSystemMetrics(SM_CXSCREEN);
    // DirectDraw paints the window in this color, by default bright green, and it can be seen above and below the picture.
    // The message level is for the log: only then it says why the graphics card refused.
    if (g_picture) cmd += Str(L" -msglevel vo=6 -colorkey 0x000010 -vo ") + PICTURES[PictureFor(st)];
    if (FitFor(st) == FIT_CUT) cmd += L" -vf crop=" + Num(st.width & ~15) + L":" + Num(st.height);
    else if (FitFor(st) == FIT_SMALLER) cmd += L" -vf scale=" + Num(FIT_WIDTH) + L":" + Num((st.height * FIT_WIDTH / st.width + 2) & ~3);
    else if (g_shrink && st.width > 1280) cmd += L" -vf scale=1280:-2";
    if (st.width > screen) cmd += L" -xy " + Num(screen);
    // No -audiofile-cache: with it, MPlayer can hang after the second seek.
    Str sound = !st.sound.empty() ? Str() : g_relayed ? g_relay : g_sound >= 0 ? g_sounds[g_sound].url : Str();
    Str video = st.url;
    if (st.codec != L'h' && g_live) {
        std::string pieces;
        video = FromUtf8(RelayLive(ToUtf8(st.url), ToUtf8(g_liveSound), &pieces, g_main, WM_FILM_REFUSED, ++g_filmSerial));
        sound = FromUtf8(pieces);
    } else if (st.codec != L'h' || st.file) video = FromUtf8(RelayFilm(ToUtf8(st.url), !g_mpv, g_main, WM_FILM_REFUSED, ++g_filmSerial));
    else if (st.height && !g_live && !g_relay.empty()) video = FromUtf8(RelayVideo(ToUtf8(st.url)));
    else if (g_live && !g_mpv) {               // mpv follows a live playlist by itself
        std::string pieces;
        video = FromUtf8(RelayLiveLists(ToUtf8(st.url), ToUtf8(sound), &pieces, g_main, WM_FILM_REFUSED, ++g_filmSerial));
        if (!sound.empty()) sound = FromUtf8(pieces);
        // The cache is counted in bytes, and a small picture would take half a minute to fill it.
        cmd += L" -demuxer lavf -cache 2048 -cache-min 2";
    }
    if (!g_mpv && !sound.empty() && st.height) cmd += L" -audiofile " + Quote(sound);
    if (g_mpv) {
        cmd = Quote(exe) + L" " + MpvOptions() + MpvNoBox(exe) + L" --wid=" + Num((int)(INT_PTR)g_video) +
            L" --volume=" + Num((int)SendMessageW(g_volume, TBM_GETPOS, 0, 0)) + SpeedOptions();
        if (from > 0) cmd += L" --start=" + Num(from);
        if (!sound.empty()) cmd += L" " + Quote(L"--audio-file=" + sound);
    }
    cmd += L" " + Quote(video);
    Log(cmd);

    HANDLE out;
    DWORD err;
    g_playerJob = NewKillJob();
    if (!Start(cmd, exe.substr(0, exe.find_last_of(L'\\') + 1), g_playerJob, &out, &g_playerIn, &g_playerProc, &err)) {
        if (g_mpv) { Log(L"mpv did not start: " + LastErrorText(err)); MpvGaveUp(true); return; }
        BackToResults(L"MPlayer did not start: " + LastErrorText(err));
        return;
    }
    if (g_mpv) MpvConnect();
    StartReader(out, g_playerSerial, WM_PLAYER_LINE, WM_PLAYER_EXIT);
    g_noPicture = g_noTexture = g_overlayRefused = false;
    g_lineKinds.clear();
    ShowInfo();
    g_busySince = GetTickCount();
    g_busyText = L"Buffering";
    Status(L"Buffering...");
}

static void ChangeQuality() {
    int i = (int)SendMessageW(g_quality, CB_GETCURSEL, 0, 0);
    if (i < 0 || i >= (int)g_streams.size() || i == g_stream) return;
    g_stream = i;
    g_picked = g_streams[i].name;
    if (OptionOn(L"RememberResolution"))
        WritePrivateProfileStringW(L"Playback", L"Resolution", g_picked.c_str(), g_ini.c_str());
    EnablePlayerControls(false);
    SetWindowTextW(g_pause, L"Pause");
    StartPlayer(g_pos);
}

static void TogglePause() {
    // From the beginning, or a live video from where it is now.
    if (g_ended || (g_paused && g_liveGap)) {
        SetWindowTextW(g_pause, L"Pause");
        EnableWindow(g_pause, FALSE);
        g_resume = 0;
        StartPlayer(0);
        return;
    }
    if (!g_started) return;
    SubsHold();
    g_paused = !g_paused;
    NotStuck();
    PlayerCmd(L"pause");
    SetWindowTextW(g_pause, g_paused ? L"Play" : L"Pause");
    Status(g_paused ? L"Paused" : L"Playing");
    if (g_paused) { KeepPosition(); HistoryPaused(); }
    TellToolbar();
}

// MPlayer hangs when it has to start in the last piece of a video, so long ones stop before that.
static int LastSeek() { return g_length - (g_length > 30 ? 10 : 2); }

// While MPlayer waits for data it throws away what it is told, also this. So the first answer after it has to be near.
static double g_target = -1;           // below 0 if there is nothing to check
static void SeekPlayer(double to, bool again = false) {
    g_target = g_mpv || again ? -1 : to;
    int tenths = (int)(to * 10);
    g_pos = tenths / 10;
    MayWait(true);
    SubsAt(to);
    SponsorSought();
    PlayerCmd(L"pausing_keep seek " + Num(g_pos) + L"." + Num(tenths % 10) + L" 2");
    SendMessageW(g_seek, TBM_SETPOS, TRUE, g_pos);
    ShowTime();
    RingTick();
}

static void SeekTo(int s) {
    if (!g_started || g_live || g_length <= 0) return;
    if (s > LastSeek()) s = LastSeek();
    if (s < 0) s = 0;
    SponsorUserSeek(s);
    SeekPlayer(s);
}

static void SetVolume(int v) {
    v = v < 0 ? 0 : v > 100 ? 100 : v;
    SendMessageW(g_volume, TBM_SETPOS, TRUE, v);
    PlayerCmd(L"pausing_keep volume " + Num(v) + L" 1");
}

static void ChooseStreams();
static void ListQualities();

// Goes on with H.264.
static void UseH264(const wchar_t* why) {
    Log(L"Using H.264");
    int from = g_pos ? g_pos : g_resume;
    ChooseStreams();
    if (g_streams.empty()) { GiveUp(why); return; }
    ListQualities();
    EnablePlayerControls(false);
    SetWindowTextW(g_pause, L"Pause");
    StartPlayer(from);
}

// broken: it is not about this video. Then the user is asked for MPlayer if that is not there.
static void MpvGaveUp(bool broken) {
    const wchar_t* why = L"mpv could not play this video. Details are in the logs folder.";
    if (!broken && g_streams[g_stream].codec != L'h') { g_filmRefusals = 2; UseH264(why); return; }
    if (!broken && ToolHere(L"MPlayer", MPlayerGuesses()).empty()) { BackToResults(why); return; }
    g_mpvFailed = true;
    UseH264(why);
}

// The player can say the same for every picture. Lines that differ only in their numbers count as the same.
static bool WorthLogging(const std::string& raw) {
    if (raw.find("Scanning file ") != std::string::npos) return false;     // hundreds of fonts, at the very first start
    std::string kind;
    for (size_t i = 0; i < raw.size() && kind.size() < 60; i++)
        if (raw[i] < '0' || raw[i] > '9') kind += raw[i];
    size_t k = 0;
    while (k < g_lineKinds.size() && g_lineKinds[k].text != kind) k++;
    if (k == g_lineKinds.size()) {
        if (k > 200) { g_lineKinds.clear(); k = 0; }
        LineKind fresh = { kind, 0 };
        g_lineKinds.push_back(fresh);
    }
    int n = ++g_lineKinds[k].count;
    if (n == 40) Log(L"The next line comes again and again, from here on it is only logged at every 1000th time");
    return n <= 40 || n % 1000 == 0;
}

// Direct3D or whatever was asked for does not work here. Tries the next way, and gives up after the last one.
static void PictureRefused() {
    if (g_mpv) return;
    const Stream& st = g_streams[g_stream];
    if (g_overlayRefused && FitMore(st)) {
        g_pictureKept = false;
        g_pictureFrom = g_pos;
        Log(L"The graphics card refused an overlay of this size, " + Str(g_fit == FIT_CUT ? L"trying again a little narrower" :
            g_fit == FIT_SMALLER ? L"trying again with a smaller picture" : L"showing this video without one"));
        StartPlayer(g_pos);
        return;
    }
    if (g_picture == OVERLAY && FitFor(st) == FIT_NEVER) g_picture++;       // that one was tried just now
    if (g_picture + 1 >= PICTURE_COUNT) {
        g_picture = 0;                 // so that the next video tries them all again
        KeepPicture();
        BackToResults(L"The graphics card cannot show videos. A newer driver for it may help. Details are in the logs folder.");
        return;
    }
    g_picture++;
    g_pictureKept = false;
    Log(Str(L"The graphics card refused, trying again with -vo ") + PICTURES[g_picture]);
    g_pictureFrom = g_pos;
    StartPlayer(g_pos);
}

static void OnPlayerLine(const std::string& raw) {
    Str s = FromUtf8(raw);
    if (SeekAnswered(raw) || BufferAnswered(raw) || SpeedAnswered(raw)) return;
    if (raw.compare(0, 4, "ANS_") == 0) g_asked = false;
    if (raw.compare(0, 13, "ANS_time_pos=") == 0) {
        double now = strtod(raw.c_str() + 13, NULL);
        if (!TimeAnswered(now)) return;
        double to = g_target;
        g_target = -1;
        if (to >= 0 && (now < to - 15 || now > to + 15)) {
            Log(L"MPlayer did not go to " + Clock((int)to) + L", telling it again");
            SeekPlayer(to, true);
            return;
        }
        g_pos = (int)now;
        if (!g_dragging) SendMessageW(g_seek, TBM_SETPOS, TRUE, g_pos);
        ShowTime();
        if (g_picture && !g_pictureKept && !g_mpv && now > g_pictureFrom + 3) KeepPicture();
        HistoryAt(now);
        SponsorAt(now);
        SubsAt(now);
        return;
    }
    if (raw.compare(0, 13, "ANS_hardware=") == 0) {
        g_hardware = s.substr(13);
        Log(g_hardware.empty() ? Str(L"mpv decodes on the processor") : L"mpv decodes on the graphics card: " + g_hardware);
        ShowInfo();
        return;
    }
    if (raw.compare(0, 4, "ANS_") == 0 || raw.compare(0, 11, "Cache fill:") == 0) return;
    // Of the sound of live videos it says this for every block, about 40 times a second. The sound is right.
    if (raw.compare(0, 5, "[aac ") == 0) return;
    if (raw == "MPV_IDLE" || raw == "MPV_RUNS") { g_idle = raw == "MPV_IDLE"; g_idleAt = GetTickCount(); if (!g_idle) g_moving = true; return; }
    if (raw == "MPV_SILENT") { Log(L"mpv does not answer"); MpvGaveUp(true); return; }
    if (g_mpv && !MpvNews(s)) return;
    if (WorthLogging(raw)) Log((g_mpv ? L"mpv: " : L"mplayer: ") + s);
    if (raw.find("Allocating OSD texture") != std::string::npos) g_noTexture = true;
    if (raw.find("can't use overlay mode") != std::string::npos) g_overlayRefused = true;
    // The first one for when Direct3D or DirectDraw is there but not usable, the second for when it is not there at all.
    if (raw.find("Cannot initialize video driver") != std::string::npos ||
        raw.find("Error opening/initializing the selected video_out") != std::string::npos ||
        raw.find("video_out device is incompatible") != std::string::npos) {
        g_noPicture = true;
        // That texture has the size of the window, so a smaller picture does not help there.
        if (!g_noTexture && !g_overlayRefused && !g_shrink && g_streams[g_stream].width > 1280) {
            g_shrink = true;
            Log(L"The graphics card refused this size, trying again with a smaller picture");
            StartPlayer(g_pos);
            return;
        }
        PictureRefused();
        return;
    }
    if (raw.find("Starting playback") != std::string::npos) {
        g_started = true;
        MayWait(false);
        g_target = -1;
        if (g_mpv) NotStuck();         // it says this when it moves
        g_attempts = 1;
        g_busyText.clear();
        EnablePlayerControls(true);
        Log((g_mpv ? L"mpv" : L"MPlayer") + Str(L" started playing after ") + Since(g_busySince));
        if (g_mpv) {                   // the volume may have been changed before it could hear us
            PlayerCmd(L"volume " + Num((int)SendMessageW(g_volume, TBM_GETPOS, 0, 0)));
            PlayerCmd(L"hardware");
            MpvFit();                  // the same for its size
        }
        SpeedStarted();
        Status(PlayingText());
        TellToolbar();
    }
}

static void OnPlayerExit() {
    bool played = g_started;
    g_busyText.clear();
    if (g_noPicture) {
        BackToResults(L"The graphics card cannot show " + g_streams[g_stream].name + L". Please choose a lower resolution.");
        return;
    }
    if (!played && g_mpv && g_attempts > 1) { MpvGaveUp(g_mpvSerial != g_playerSerial); return; }
    if (!played && LookUpAgain(3)) return;
    if (played && GoOnByItself()) return;
    if (played && (((g_sideMode || PageOn()) && !g_live) || StaysOpen())) {      // someone may still be reading or writing comments
        Str title = g_playTitle;
        HistoryEnd();
        StopPlayer();
        g_ended = true;
        EnableWindow(g_seek, FALSE);
        SetWindowTextW(g_pause, L"Replay");
        Status(L"Finished: " + title + (HasNext() ? L". Press N for the next video." : L""));
        return;
    }
    if (played) BackToResults(L"Finished: " + g_playTitle);
    else GiveUp(L"MPlayer could not play this video. Details are in the logs folder.");
}

// ---------------------------------------------------------------- search and links

// Returns the 11-character video id if the text is a YouTube link, else nothing.
static Str VideoIdFromLink(const Str& s) {
    if (s.find(L"youtu") == Str::npos || s.find(L' ') != Str::npos) return Str();
    static const wchar_t* marks[] = { L"v=", L"youtu.be/", L"/shorts/", L"/live/", L"/embed/" };
    for (int i = 0; i < 5; i++) {
        size_t p = s.find(marks[i]);
        if (p == Str::npos) continue;
        Str id = s.substr(p + lstrlenW(marks[i]), 11);
        if (id.size() == 11 && id.find_first_not_of(
                L"abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-_") == Str::npos) return id;
    }
    return Str();
}

static bool LookUp() {
    StopPlayer();
    CloseSound();
    g_offered.clear();
    g_streams.clear();
    g_sounds.clear();
    g_sound = -1;
    g_doubtful = false;
    g_attempts++;
    g_newSound.clear();
    g_newFilm.clear();
    return RunYtDlp(JOB_LINKS, L"https://www.youtube.com/watch?v=" + g_playId, L"Getting the video");
}

// YouTube now and then hands out links that it then refuses. New ones usually work.
static bool LookUpAgain(int most) {
    if (g_attempts >= most) return false;
    Log(L"Asking for new links");
    if (g_pos) g_resume = g_pos;       // 0 if MPlayer had not started yet
    return LookUp();
}

static void Play(const Str& id, const Str& title) {
    if (!g_goingOn) NavSound();
    HistoryEnd();                      // of the video that was playing until now
    g_playId = id;
    QueuePlays(id, title);
    g_picked.clear();
    ResetSide();
    ExtrasNewVideo();
    SeekBarNewVideo();
    SubsNewVideo();
    g_attempts = g_renewals = g_filmRefusals = 0;
    g_via = VIA_NOBODY;
    g_viaTried = 0;
    g_mpvFailed = false;
    g_resume = ResumePosition();
    g_views.clear();
    ShowInfo();
    CancelSignIn();
    CancelFeed();
    g_playTitle = NoEmoji(title);
    g_playChannel.clear();
    g_noTitle = false;
    g_length = 0;
    g_live = false;
    g_liveSound.clear();
    if (!LookUp()) return;
    ShowInfo();
    SetWindowTextW(g_pause, L"Pause");
    SendMessageW(g_seek, TBM_SETPOS, TRUE, 0);
    ShowTime();
    SendMessageW(g_quality, CB_RESETCONTENT, 0, 0);
    EnableWindow(g_quality, FALSE);
    EnablePlayerControls(false);
    ShowPlayerView(true);
}

// ---------------------------------------------------------------- YouTube's lists and pictures

enum FetchKind { FETCH_NONE, FETCH_HOME, FETCH_SEARCH, FETCH_THUMB, FETCH_AVATAR,
                 FETCH_TV_HOME, FETCH_MORE,     // the start page of someone who is signed in
                 FETCH_FIND, FETCH_CHANNEL, FETCH_TAB, FETCH_WEB_MORE, FETCH_SUBSCRIBE,     // channels, see find.h
                 FETCH_EDIT_LIST, FETCH_SAVE_TO,        // changes to playlists, see lists.h
                 // These belong to the channel that is open.
                 FETCH_FRONT, FETCH_ABOUT, FETCH_HEAD_PHOTO, FETCH_BANNER, FETCH_RESOLVE,
                 FETCH_FACE,                    // the address of a channel picture, see faces.h
                 FETCH_TRACKING, FETCH_TELL, FETCH_STS,         // the watch history, see history.h
                 FETCH_SPONSORS, FETCH_DISLIKES,        // from outside YouTube, see extras.h
                 FETCH_SUBTITLES,
                 FETCH_POSTER,                  // the picture for Windows, see media.h
                 // These belong to the account and not to a list.
                 FETCH_CODE, FETCH_POLL, FETCH_TOKEN, FETCH_CHANNELS, FETCH_PHOTO, FETCH_WEBSITE,
                 // These belong to the video that is playing, see side.h.
                 FETCH_WATCH, FETCH_SIMILAR, FETCH_DESCRIPTION, FETCH_COMMENTS, FETCH_REPLIES, FETCH_SIDE_PICTURE,
                 FETCH_RATED, FETCH_RATE, FETCH_WRITE,
                 FETCH_LIKE_KEY, FETCH_COMMENT_LIKE,
                 FETCH_CHAT_MARK, FETCH_CHAT, FETCH_CHAT_PASS, FETCH_CHAT_SEND };       // the live chat, see chat.h

// One request to YouTube. A few threads work through them and post them back when done.
struct Fetch {
    FetchKind kind;
    int list, item;                    // which list it was for, and which video in it
    std::string host, path, headers, json, body, error;
    int status;                        // the server's number, 0 if it did not answer
    bool ok;
    bool once = false;                 // must not be sent twice
    struct SideAsk* side = NULL;       // what it was about, for the last group above
};

static void ShowList();
static void RedrawItem(int i);
static void LayoutGrid();
enum { WAIT_HOME = 1, WAIT_MORE = 2, WAIT_CHANNELS = 4, WAIT_SIDE = 8,
       WAIT_CHANNEL = 16, WAIT_SUBSCRIBE = 32, WAIT_HISTORY = 64,
       WAIT_EDIT = 256, WAIT_SAVE = 512, WAIT_PLAY = 1024, WAIT_SAVING = 2048 };
static void WhenTokenReady(int what);
static void SaveVideo(const Str& id, const Str& title);     // see saving.h for these
static bool SavingUsesYtDlp();
static int SavingsRunning();
static void SavingKeyHere();
static void SavingNoKey(const Str& why);
static void OnAccountFetched(Fetch* f);
static void SendSide();
static void SendHistory();
static void HistoryNoKey();
static void DropHistory();
static void OnHistory(Fetch* f);
static int WatchedPercent(const Video& v);
static void TakeListed(const Video& v);
static void DropSide(const Str& why);
static void OnSide(Fetch* f);
static void OnTvHome(Fetch* f);
static void OnPoster(Fetch* f);
static void OnMore(Fetch* f);
static void AskMore();
static void OpenChannel(const Video& from);
static void OpenPage(int page);          // see pages.h for these
static void SetPage(int page);
static const wchar_t* PageBusy();
static void CloseChannel();
static void ShowSubscribe();
static void AskChannelPage(bool account);
static void SendSubscribe();
static void DropSubscribe(const Str& why);
static void OnFound(Fetch* f);
static void OnChannelPage(Fetch* f);
static void OnTab(Fetch* f);
static void OnWebMore(Fetch* f);
static void OnChannelFetched(Fetch* f);
static Str ListText();
static Str CountText();
static void OpenOwnPlaylist(const Video& from);      // see lists.h for these
static void AskOwnPlaylist();
static void SendEdit();
static void AskSaveTo();
static void DropEdits(const Str& why);
static void OnEdited(Fetch* f);
static void OnSaveTo(Fetch* f);
static Str ShownList();
static int MostVideos();
static void AddListMenu(HMENU menu);
static void ListMenuPick(int pick, const Video& v, const Str& shown);
static int MeasureHead();
static void DrawHead(HDC dc, HDC mem);
static bool HeadAt(int x, int y, bool press);
static void VideoMenu(const Video& from, POINT at);
static void OpenVideo(const Video& v);
static void OpenPlaylist(const Video& from);
static void OpenChannelByHandle(const Str& handle);
static void OpenChannelByVideo(const Str& video, const Str& name);
static void OnSubscribed(Fetch* f);
static void OnExtra(Fetch* f);
static void OnSubtitles(Fetch* f);
static void DrawChannel(HDC dc, HDC mem, Video& v, const RECT& r);
static bool g_channelOpen;             // the list is that of one channel
static std::string FilterParams();       // see search.h for these
static bool Filtered();
static bool IsFilter(HWND h);
static void ShowFilters();
static void HideSuggestions();
static std::string Percent(const std::string& s);
static int g_homeTries;
static void OpenCookies();               // see cookies.h for these
static void OnWebsiteChecked(Fetch* f);
static void WebsiteChanged();            // see chat.h for these
static bool ChatHasPage();
static void ChatInBrowser();
static bool g_signing;                 // the code is on screen, or on its way

enum { FETCH_THREADS = 3, MOST_VIDEOS = 400, MOST_IN_LIST = 5000,        // a playlist is as long as YouTube lets it be
       KEEP_AROUND = MOST_VIDEOS };    // so many videos before and after those on screen keep their pictures
static std::vector<Fetch*> g_fetches;  // waiting, the next one first
static CRITICAL_SECTION g_fetchLock;
static HANDLE g_fetchCount;            // semaphore: one for each that is waiting
static int g_listSerial;               // grows with every new list, so late answers are ignored
static FetchKind g_feed;               // the list that is being fetched, if any
static Str g_searchText;
static bool g_searched;                // the list was searched for, not opened with Home
enum { FILTER_DATE, FILTER_LENGTH, FILTER_ORDER, FILTER_COUNT };
struct Filters { int pick[FILTER_COUNT] = {}; };   // lines of FILTERS, see search.h
static Filters g_filters;              // what the list was searched with
static bool g_forVideos;               // it was searched for videos, not for channels
static bool g_typing;                  // the text in the search box is newer than the last search
static std::vector<std::string> g_more;     // YouTube's marks for what comes after this list
static bool g_moreAsked, g_moreWeb;    // moreWeb: the mark is the website's, see find.h
static Str g_listTotal;                // "240 videos", if YouTube said how long the whole list is
static Str g_notice;                   // what the user must know about the list that is coming

static DWORD WINAPI FetchThread(void*) {
    Net* net = NetOpen();
    for (;;) {
        WaitForSingleObject(g_fetchCount, INFINITE);
        Fetch* f = NULL;
        EnterCriticalSection(&g_fetchLock);
        if (!g_fetches.empty()) { f = g_fetches[0]; g_fetches.erase(g_fetches.begin()); }
        LeaveCriticalSection(&g_fetchLock);
        if (!f) continue;              // it was withdrawn
        NetAnswer answer;
        answer.once = f->once;
        f->error = "Windows has no network";
        f->ok = net && NetGet(net, f->host, f->path, f->headers, f->json, &f->body, &f->error, &answer);
        f->status = answer.status;
        if (!PostMessageW(g_main, WM_FETCHED, 0, (LPARAM)f)) delete f;
    }
}

static void StartFetching() {
    InitializeCriticalSection(&g_fetchLock);
    g_fetchCount = CreateSemaphoreW(NULL, 0, 0x7FFFFFFF, NULL);
    for (int i = 0; i < FETCH_THREADS; i++) {
        HANDLE th = CreateThread(NULL, 0, FetchThread, NULL, 0, NULL);
        if (th) CloseHandle(th);
    }
}

static void Ask(Fetch* f, bool first) {
    f->ok = false;
    f->status = 0;
    EnterCriticalSection(&g_fetchLock);
    g_fetches.insert(first ? g_fetches.begin() : g_fetches.end(), f);
    LeaveCriticalSection(&g_fetchLock);
    ReleaseSemaphore(g_fetchCount, 1, NULL);
}

static void ClearVideos() {
    g_listTotal.clear();
    g_listSerial++;
    FreePictures();
    g_videos.clear();
    ShowList();
}

static std::string Country() {
    wchar_t country[9] = L"US";
    GetLocaleInfoW(LOCALE_USER_DEFAULT, LOCALE_SISO3166CTRYNAME, country, 9);
    return ToUtf8(country);
}

// Empties the window for a new list.
static void BeginList(FetchKind kind) {
    if (g_job != JOB_NONE) DropYtDlp();
    ClearVideos();
    CloseChannel();
    ShowFilters();
    g_more.clear();
    g_moreAsked = g_moreWeb = false;
    g_feed = kind;
    g_busySince = GetTickCount();
    g_busyText = kind == FETCH_SEARCH ? L"Searching" : kind == FETCH_FIND ? L"Searching for channels" :
                 kind == FETCH_TV_HOME ? PageBusy() : L"Getting recommended videos";
    Status(g_busyText + L"...");
    Log(g_busyText + (kind == FETCH_TV_HOME ? L" for the account" : L""));
}

// Asks YouTube for a list. Neither request says who is asking: there is no sign-in and no cookie.
static void AskList(FetchKind kind, const std::string& what) {
    BeginList(kind);
    bool home = kind == FETCH_HOME;
    Fetch* f = new Fetch;
    f->kind = kind;
    f->list = g_listSerial;
    f->item = 0;
    f->host = "youtubei.googleapis.com";
    f->path = home ? "/youtubei/v1/browse?prettyPrint=false" : "/youtubei/v1/search?prettyPrint=false";
    // Without a sign-in, the website and the phone apps get an empty start page. The app for
    // VR headsets still gets real recommendations, so we ask the way it does.
    f->json = std::string("{\"context\":{\"client\":{\"clientName\":\"") + (home ? "ANDROID_VR" : "WEB") +
        "\",\"clientVersion\":\"" + (home ? "1.65.10" : "2.20260708.00.00") + "\",\"hl\":\"en\",\"gl\":\"" +
        Country() + "\"}}," + what + "}";
    // Leaves out all we do not show. That makes the answer 5 to 30 times smaller.
    f->headers = home ?
        "X-Goog-FieldMask: contents.singleColumnBrowseResultsRenderer.tabs.tabRenderer.content.sectionListRenderer."
        "contents.shelfRenderer.content.verticalListRenderer.items.compactVideoRenderer(videoId,title,"
        "shortBylineText.runs(text,navigationEndpoint.browseEndpoint.browseId),lengthText,shortViewCountText,publishedTimeText,channelThumbnail,"
        "badges.metadataBadgeRenderer.style)\r\n" :
        "X-Goog-FieldMask: contents.twoColumnSearchResultsRenderer.primaryContents.sectionListRenderer."
        "contents.itemSectionRenderer.contents.videoRenderer(videoId,title,ownerText.runs(text,"
        "navigationEndpoint.browseEndpoint.browseId),lengthText,"
        "shortViewCountText,publishedTimeText,channelThumbnailSupportedRenderers."
        "channelThumbnailWithLinkRenderer.thumbnail,badges.metadataBadgeRenderer.style)\r\n";
    Ask(f, true);
}

static void CancelFeed() {
    if (g_feed == FETCH_NONE) return;
    g_feed = FETCH_NONE;
    g_listSerial++;
    g_busyText.clear();
}

static void OpenPublicHome(const Str& notice) {
    g_searched = false;
    g_notice = notice;
    AskList(FETCH_HOME, "\"browseId\":\"FEwhat_to_watch\"");
}

static void OpenHome() {
    CancelSignIn();
    g_searched = false;
    g_notice.clear();
    if (!AccountSignedIn()) { OpenPublicHome(L""); return; }
    OpenPage(0);
}

static void SearchAgain();
static void Search() {
    Str q = WindowText(g_query);
    size_t a = q.find_first_not_of(L" \t"), b = q.find_last_not_of(L" \t");
    if (a == Str::npos) return;
    q = q.substr(a, b - a + 1);
    Str id = VideoIdFromLink(q);
    HideSuggestions();
    g_typing = false;
    if (!id.empty()) { Play(id, q); return; }
    LeaveVideo();
    // They stay for another search from the results, where they are in view.
    if (!g_searched || !g_forVideos) g_filters = Filters();
    g_searchText = q;
    SearchAgain();
}

// Searches for g_searchText with g_filters.
static void SearchAgain() {
    NavSound();
    CancelSignIn();
    g_notice.clear();
    g_searched = g_forVideos = true;
    SetPage(-1);
    std::string u = ToUtf8(g_searchText), e;
    for (size_t i = 0; i < u.size(); i++) {
        if (u[i] == '"' || u[i] == '\\') e += '\\';
        e += (BYTE)u[i] < 32 ? ' ' : u[i];
    }
    AskList(FETCH_SEARCH, "\"query\":\"" + e + "\",\"params\":\"" + FilterParams() + "\"");
}

// The way without us talking to YouTube: slower, and without channel pictures.
static void SearchWithYtDlp() {
    // Percent-encoded, so it survives whatever code page yt-dlp reads its input in.
    RunYtDlp(JOB_SEARCH, L"https://www.youtube.com/results?search_query=" + FromUtf8(Percent(ToUtf8(g_searchText)) + "&sp=" + FilterParams()),
             L"Searching with yt-dlp");
}

// XP's fonts have no emoji and no "fancy" letters, and would show boxes. The letters become plain ones.
static Str Plain(const Str& s) {
    Str r;
    for (size_t i = 0; i < s.size(); i++) {
        wchar_t c = s[i];
        if (c >= 0xD800 && c < 0xDC00 && i + 1 < s.size()) {
            unsigned u = 0x10000 + ((c & 0x3FF) << 10) + (s[++i] & 0x3FF);
            if (u >= 0x1D400 && u < 0x1D6A4) { u = (u - 0x1D400) % 52; r += (wchar_t)(u < 26 ? L'A' + u : L'a' + u - 26); }
            else if (u >= 0x1D7CE && u < 0x1D800) r += (wchar_t)(L'0' + (u - 0x1D7CE) % 10);
            else if (u >= 0x20000 && u < 0x30000) { r += c; r += s[i]; }   // rare Chinese characters
            continue;
        }
        if (c == 0xFE0F || c == 0x200D || (c >= 0x2600 && c < 0x27C0) || (c >= 0x200B && c <= 0x200F)) continue;
        if (c == L' ' && (r.empty() || r[r.size() - 1] == L' ')) continue;
        r += c;
    }
    return r.empty() ? s : r;
}

#include "emoji.h"

// 1234567 becomes 1.2M, the way YouTube writes it.
static Str Short(double n) {
    static const wchar_t* units[] = { L"", L"K", L"M", L"B" };
    int u = 0;
    while (n >= 999.5 && u < 3) { n /= 1000; u++; }
    int tenths = (int)(n * 10);
    if (u && tenths < 100 && tenths % 10) return Num(tenths / 10) + L"." + Num(tenths % 10) + units[u];
    return Num((int)n) + units[u];
}

static Picture NewPicture(const std::string& url) {
    Picture p;
    p.url = url;
    p.state = url.empty() ? PIC_FAILED : PIC_NONE;
    p.tries = 0;
    p.bitmap = NULL;
    return p;
}

static Video NewVideo(const Str& id) {
    Sized as(CONTENT);
    Video v;
    v.id = id;
    v.listed = GetTickCount();
    v.thumb = NewPicture(SizedUrl("https://i.ytimg.com/vi/" + ToUtf8(id) + "/mqdefault.jpg", THUMB_W));
    return v;
}

static bool HaveVideo(const Str& id) {
    for (size_t i = 0; i < g_videos.size(); i++) if (g_videos[i].id == id) return true;
    return false;
}

// Takes every video out of an answer, wherever YouTube has put it.
static void ReadVideos(const std::string& json) {
    Sized as(CONTENT);
    static const char* names[] = { "\"compactVideoRenderer\":", "\"videoRenderer\":" };
    for (int k = 0; k < 2; k++) {
        const char* p = json.c_str();
        while ((p = strstr(p, names[k])) != NULL) {
            p += strlen(names[k]);
            Str id = FromUtf8(JsonString(JsonGet(p, "videoId")));
            if (id.empty() || HaveVideo(id)) continue;
            Video v = NewVideo(id);
            v.title = Rich(FromUtf8(JsonText(JsonGet(p, "title"))));
            const char* by = JsonGet(p, "ownerText");
            if (!by) by = JsonGet(p, "shortBylineText");
            v.channel = Rich(FromUtf8(JsonText(by)));
            v.channelId = JsonString(JsonGet(JsonGet(JsonGet(JsonFirst(JsonGet(by, "runs")), "navigationEndpoint"),
                                                     "browseEndpoint"), "browseId"));
            v.duration = FromUtf8(JsonText(JsonGet(p, "lengthText")));
            v.views = FromUtf8(JsonText(JsonGet(p, "shortViewCountText")));
            v.age = FromUtf8(JsonText(JsonGet(p, "publishedTimeText")));
            for (const char* b = JsonFirst(JsonGet(p, "badges")); b; b = JsonNext(b))
                if (JsonString(JsonGet(JsonGet(b, "metadataBadgeRenderer"), "style")).find("LIVE_NOW") != std::string::npos)
                    v.duration = L"Live";
            if (v.duration.empty()) continue;       // has not started yet
            const char* t = JsonGet(p, "channelThumbnail");
            if (!t) t = JsonGet(JsonGet(JsonGet(p, "channelThumbnailSupportedRenderers"),
                                        "channelThumbnailWithLinkRenderer"), "thumbnail");
            std::string url = JsonString(JsonGet(JsonFirst(JsonGet(t, "thumbnails")), "url"));
            v.avatar = NewPicture(SizedUrl(url, AVATAR));
            g_videos.push_back(v);
        }
    }
}

#include "faces.h"

static void OnFetched(Fetch* f) {
    if (f->kind >= FETCH_WATCH) { OnSide(f); return; }
    if (f->kind >= FETCH_CODE) { OnAccountFetched(f); delete f; return; }
    if (f->kind == FETCH_SPONSORS || f->kind == FETCH_DISLIKES) { OnExtra(f); delete f; return; }
    if (f->kind == FETCH_SUBTITLES) { OnSubtitles(f); delete f; return; }
    if (f->kind == FETCH_POSTER) { OnPoster(f); delete f; return; }
    if (f->kind == FETCH_TRACKING || f->kind == FETCH_TELL || f->kind == FETCH_STS) { OnHistory(f); delete f; return; }
    if (f->kind == FETCH_FACE) { OnFace(f); delete f; return; }
    if (f->kind == FETCH_SUBSCRIBE) { OnSubscribed(f); delete f; return; }
    if (f->kind == FETCH_EDIT_LIST) { OnEdited(f); delete f; return; }
    if (f->kind == FETCH_SAVE_TO) { OnSaveTo(f); delete f; return; }
    if (f->kind >= FETCH_FRONT && f->kind <= FETCH_RESOLVE) { OnChannelFetched(f); delete f; return; }
    bool list = f->kind == FETCH_HOME || f->kind == FETCH_SEARCH;
    if (f->list != g_listSerial) { delete f; return; }
    if (f->kind == FETCH_TV_HOME) { OnTvHome(f); delete f; return; }
    if (f->kind == FETCH_MORE) { OnMore(f); delete f; return; }
    if (f->kind == FETCH_FIND) { OnFound(f); delete f; return; }
    if (f->kind == FETCH_CHANNEL) { OnChannelPage(f); delete f; return; }
    if (f->kind == FETCH_TAB) { OnTab(f); delete f; return; }
    if (f->kind == FETCH_WEB_MORE) { OnWebMore(f); delete f; return; }
    if (!list) {
        Picture& p = f->kind == FETCH_THUMB ? g_videos[f->item].thumb : g_videos[f->item].avatar;
        if (p.url.size() < f->path.size() || p.url.compare(p.url.size() - f->path.size(), f->path.size(), f->path) != 0) {
            delete f;                  // it was asked for before a zoom, and another size is needed now
            WantPictures();
            return;
        }
        if (f->ok) { p.data.swap(f->body); p.state = PIC_HERE; }
        else if (f->status == 404 && NextUrl(&p.url)) p.state = PIC_NONE;
        else {
            p.state = ++p.tries < 2 ? PIC_NONE : PIC_FAILED;
            static int logged;
            if (logged++ < 5) Log(L"Picture: " + FromUtf8(f->error));
        }
        if (f->kind == FETCH_AVATAR && g_videos[f->item].face) OnFacePicture(g_videos[f->item], f->ok);
        if (!f->ok) WantPictures();
        // It is unpacked in the background, and only then drawn.
        if (f->ok && g_smooth && !g_playerView && !g_videos[f->item].isChannel) SetTimer(g_list, TIMER_AHEAD, 1, NULL);
        else RedrawItem(f->item);
        delete f;
        return;
    }
    g_feed = FETCH_NONE;
    g_busyText.clear();
    if (f->ok) ReadVideos(f->body);
    Str error = f->ok ? Str() : FromUtf8(f->error);
    Log(f->ok ? Num((int)g_videos.size()) + L" videos after " + Since(g_busySince) + L", " +
                Num((int)f->body.size() / 1024) + L" KB" : L"Failed after " + Since(g_busySince) + L": " + error);
    if (g_videos.empty() && f->kind == FETCH_SEARCH && !f->ok) SearchWithYtDlp();
    else if (g_videos.empty()) {
        Status(f->kind == FETCH_SEARCH ? Str(Filtered() ? L"Nothing found with these filters." : L"Nothing found.") :
               L"No recommendations" + (error.empty() ? Str() : L": " + error) + L". You can still search.");
    } else {
        Status(g_notice + (f->kind == FETCH_HOME ? Str(L"Recommended videos. ") : Str()) + Num((int)g_videos.size()) +
               L" videos, found in " + Since(g_busySince) + L".");
        ShowList();
    }
    delete f;
}

static HWND Child(const wchar_t* cls, const wchar_t* text, DWORD style, int id, DWORD ex = 0) {
    HWND h = CreateWindowExW(ex, cls, text, WS_CHILD | WS_CLIPSIBLINGS | style, 0, 0, 10, 10, g_main,
                             (HMENU)(INT_PTR)id, g_inst, NULL);
    SendMessageW(h, WM_SETFONT, (WPARAM)g_font, FALSE);
    return h;
}

static int g_movesLast;                // the slide is over, and what takes the place is being laid out below the picture.
                                       // 2: what is on the screen stays until that picture goes, see LastLayout
static UINT Still() { return g_movesLast == 2 ? SWP_NOREDRAW | SWP_NOCOPYBITS : 0; }

// For what Layout puts somewhere, shows or hides.
static void PutAt(HWND h, int x, int y, int w, int high) { SetWindowPos(h, NULL, x, y, w, high, SWP_NOZORDER | SWP_NOACTIVATE | Still()); }

static void Show(HWND h, bool on) {
    if (!Still()) { ShowWindow(h, on ? SW_SHOW : SW_HIDE); return; }
    if (on == !!(GetWindowLongW(h, GWL_STYLE) & WS_VISIBLE)) return;
    SetWindowPos(h, NULL, 0, 0, 0, 0, (on ? SWP_SHOWWINDOW : SWP_HIDEWINDOW) | SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE | Still());
}

// ---------------------------------------------------------------- the grid of videos

static int g_scroll, g_selected, g_columns = 1, g_wheel, g_pressed = -1;
static int g_lineH, g_itemH;
static int g_headH;                    // what stands above the videos of a channel, see HeadPass

static int Rows() { return ((int)g_videos.size() + g_columns - 1) / g_columns; }

static RECT ItemRect(int i) {
    Sized as(CONTENT);
    RECT rc;
    GetClientRect(g_list, &rc);
    int gap = (rc.right - g_columns * g_thumbW) / (g_columns + 1);
    int x = gap + i % g_columns * (g_thumbW + gap), y = g_headH + GAP + i / g_columns * g_itemH - g_scroll;
    RECT r = { x, y, x + g_thumbW, y + g_itemH };
    return r;
}

// The videos from *first up to, but not including, *last are in the rows between top and bottom, as seen in the window.
// A list can have thousands, so whatever happens often must not go over all of them.
static void ItemsBetween(int top, int bottom, int* first, int* last) {
    Sized as(CONTENT);
    *first = *last = 0;
    if (!g_itemH) return;
    int start = g_headH + GAP - g_scroll, n = (int)g_videos.size();
    if (bottom <= start) return;
    *first = top <= start ? 0 : (top - start) / g_itemH * g_columns;
    *last = ((bottom - 1 - start) / g_itemH + 1) * g_columns;
    if (*last > n) *last = n;
}

static void ScrollTo(int y);
static void BandsChanged(const RECT* r);
static Glide g_glide = { ScrollTo, &g_scroll, BandsChanged };

static void PaneCheck();                // see pane.h
static void RedrawItem(int i) {
    Sized as(CONTENT);
    PaneCheck();
    RECT r = ItemRect(i);
    InflateRect(&r, S(4), S(4));
    DrawAgain(&g_glide, g_list, &r);
}

// Whether the top and the bottom eighth of a picture are black.
static bool HasBars(Gdiplus::GpImage* image, UINT w, UINT h) {
    for (UINT i = 0; i < 24; i++) {
        Gdiplus::ARGB c = 0;
        UINT y = i % 2 ? h / 16 : h - 1 - h / 16;
        if (Gdiplus::DllExports::GdipBitmapGetPixel((Gdiplus::GpBitmap*)image, w * (i + 1) / 26, y, &c) != Gdiplus::Ok) return false;
        if ((c >> 16 & 255) > 24 || (c >> 8 & 255) > 24 || (c & 255) > 24) return false;
    }
    return true;
}

// Gives a picture of 24 bits round corners, with the color of what is behind it.
static void RoundCorners(BYTE* bits, int w, int h, int round, COLORREF back) {
    int line = (w * 3 + 3) & ~3;
    BYTE color[3] = { GetBValue(back), GetGValue(back), GetRValue(back) };
    for (int y = 0; y < round; y++) for (int x = 0; x < round; x++) {
        int in = 0;                    // how many of 8 x 8 points are inside
        for (int k = 0; k < 64; k++) {
            int dx = 16 * (round - x) - 2 * (k % 8) - 1, dy = 16 * (round - y) - 2 * (k / 8) - 1;
            if (dx * dx + dy * dy <= 256 * round * round) in++;
        }
        if (in == 64) continue;
        BYTE* p[] = { bits + y * line + x * 3, bits + y * line + (w - 1 - x) * 3,
                      bits + (h - 1 - y) * line + x * 3, bits + (h - 1 - y) * line + (w - 1 - x) * 3 };
        for (int i = 0; i < 4; i++) for (int c = 0; c < 3; c++) p[i][c] = (BYTE)((p[i][c] * in + color[c] * (64 - in) + 32) / 64);
    }
}

// Makes a picture up to three times smaller, each new dot being the average of what it covers. This is several times
// faster than GDI+. False if it is not meant for this picture.
static bool Shrink(Gdiplus::GpImage* image, int iw, int ih, BYTE* to, int w, int h) {
    using namespace Gdiplus;
    if (iw <= w || ih <= h || iw > 3 * w || ih > 3 * h || iw > 1920 || w > 640) return false;
    int from = (iw * 3 + 3) & ~3, line = (w * 3 + 3) & ~3;
    BYTE* all = (BYTE*)malloc(from * ih);
    unsigned* sums = (unsigned*)malloc(w * 3 * sizeof(unsigned));
    Rect whole(0, 0, iw, ih);
    BitmapData d;
    d.Width = iw;
    d.Height = ih;
    d.Stride = from;
    d.PixelFormat = PixelFormat24bppRGB;
    d.Scan0 = all;
    d.Reserved = 0;
    bool ok = all && sums && DllExports::GdipBitmapLockBits((GpBitmap*)image, &whole, ImageLockModeRead | ImageLockModeUserInputBuf, PixelFormat24bppRGB, &d) == Ok;
    if (ok) {
        DllExports::GdipBitmapUnlockBits((GpBitmap*)image, &d);
        // Places in the old picture, in 256ths of a dot
        int stepX = iw * 256 / w, stepY = ih * 256 / h;
        unsigned area = (unsigned)stepX * (unsigned)stepY;       // what all the weights below are together
        unsigned scale = (unsigned)(((ULONGLONG)1 << 32) / area);
        for (int y = 0; y < h; y++) {
            ZeroMemory(sums, w * 3 * sizeof(unsigned));
            int top = y * stepY, bottom = top + stepY;
            for (int v = top >> 8; v << 8 < bottom && v < ih; v++) {
                int a = v << 8 > top ? v << 8 : top, b = (v + 1) << 8 < bottom ? (v + 1) << 8 : bottom;
                unsigned high = (unsigned)(b - a);
                const BYTE* row = all + v * from;
                unsigned* sum = sums;
                for (int x = 0, left = 0; x < w; x++, sum += 3, left += stepX) {
                    int right = left + stepX;
                    for (int u = left >> 8; u << 8 < right && u < iw; u++) {
                        int l = u << 8 > left ? u << 8 : left, r = (u + 1) << 8 < right ? (u + 1) << 8 : right;
                        unsigned much = (unsigned)(r - l) * high;
                        const BYTE* p = row + u * 3;
                        sum[0] += p[0] * much;
                        sum[1] += p[1] * much;
                        sum[2] += p[2] * much;
                    }
                }
            }
            BYTE* p = to + y * line;
            for (int x = 0; x < w * 3; x++) {
                unsigned v = (unsigned)(((ULONGLONG)sums[x] * scale + 0x80000000u) >> 32);
                p[x] = (BYTE)(v > 255 ? 255 : v);
            }
        }
    }
    free(sums);
    free(all);
    return ok;
}

// Unpacks a picture and gives it round corners, with the color of what is behind it.
static HBITMAP Unpack(const std::string& data, int w, int h, int round, COLORREF back) {
    using namespace Gdiplus;
    using namespace Gdiplus::DllExports;
    HGLOBAL mem = GlobalAlloc(GMEM_MOVEABLE, data.size());
    if (!mem) return NULL;
    memcpy(GlobalLock(mem), data.data(), data.size());
    GlobalUnlock(mem);
    IStream* stream;
    if (CreateStreamOnHGlobal(mem, TRUE, &stream) != S_OK) { GlobalFree(mem); return NULL; }
    GpImage* image = NULL;
    HBITMAP bmp = NULL;
    if (GdipLoadImageFromStream(stream, &image) == Ok) {
        UINT iw = 0, ih = 0;
        GdipGetImageWidth(image, &iw);
        GdipGetImageHeight(image, &ih);
        BITMAPINFO bi;
        ZeroMemory(&bi, sizeof bi);
        bi.bmiHeader.biSize = sizeof bi.bmiHeader;
        bi.bmiHeader.biWidth = w;
        bi.bmiHeader.biHeight = -h;
        bi.bmiHeader.biPlanes = 1;
        bi.bmiHeader.biBitCount = 24;
        // The 480 x 360 thumbnails have black bars above and below, except those of old videos in 4:3.
        // The bars are left out, and the others get theirs at the sides, as in the thumbnails that are 16:9.
        REAL cut = 0, side = 0;
        if (iw && ih && iw * 3 == ih * 4 && w * 9 >= h * 15) {
            if (HasBars(image, iw, ih)) cut = (REAL)(ih - iw * 9.0 / 16) / 2;
            else side = (REAL)(w - h * 4.0 / 3) / 2;
        }
        void* bits;
        bmp = CreateDIBSection(NULL, &bi, DIB_RGB_COLORS, &bits, NULL, 0);
        // At 100% the pictures come in the right size, or a little larger. Then GDI+ does not have to scale them, which
        // saves an old PC a lot.
        bool ready = bmp && !round && !cut && !side && Shrink(image, iw, ih, (BYTE*)bits, w, h);
        if (bmp && !ready && (int)iw == w && (int)ih == h && round * 2 <= w && round * 2 <= h) {
            Rect all(0, 0, w, h);
            BitmapData to;
            to.Width = w;
            to.Height = h;
            to.Stride = (w * 3 + 3) & ~3;
            to.PixelFormat = PixelFormat24bppRGB;
            to.Scan0 = bits;
            to.Reserved = 0;
            if (GdipBitmapLockBits((GpBitmap*)image, &all, ImageLockModeRead | ImageLockModeUserInputBuf, PixelFormat24bppRGB, &to) == Ok) {
                GdipBitmapUnlockBits((GpBitmap*)image, &to);
                RoundCorners((BYTE*)bits, w, h, round, back);
                ready = true;
            }
        }
        if (bmp && iw && ih && !ready) {
            HDC dc = CreateCompatibleDC(NULL);
            HGDIOBJ old = SelectObject(dc, bmp);
            RECT all = { 0, 0, w, h };
            SetDCBrushColor(dc, back);
            FillRect(dc, &all, (HBRUSH)GetStockObject(DC_BRUSH));
            GpGraphics* g = NULL;
            GpTexture* brush = NULL;
            GpPath* path = NULL;
            GdipCreateFromHDC(dc, &g);
            GdipSetSmoothingMode(g, SmoothingModeAntiAlias);
            GdipSetPixelOffsetMode(g, PixelOffsetModeHalf);
            GdipCreateTexture(image, WrapModeTileFlipXY, &brush);
            if (side) GdipTranslateTextureTransform(brush, side, 0, MatrixOrderPrepend);
            GdipScaleTextureTransform(brush, (w - 2 * side) / iw, h / (ih - 2 * cut), MatrixOrderPrepend);
            if (cut) GdipTranslateTextureTransform(brush, 0, -cut, MatrixOrderPrepend);
            GdipCreatePath(FillModeAlternate, &path);
            REAL d = (REAL)round * 2;
            if (!round) GdipAddPathRectangle(path, 0, 0, (REAL)w, (REAL)h);
            else GdipAddPathArc(path, 0, 0, d, d, 180, 90);
            if (round) GdipAddPathArc(path, w - d, 0, d, d, 270, 90);
            if (round) GdipAddPathArc(path, w - d, h - d, d, d, 0, 90);
            if (round) GdipAddPathArc(path, 0, h - d, d, d, 90, 90);
            GdipClosePathFigure(path);
            GdipFillPath(g, brush, path);
            if (side) {                // over the edges, where the picture would repeat itself
                HRGN shape = CreateRoundRectRgn(0, 0, w + 1, h + 1, round * 2, round * 2);
                RECT l = { 0, 0, (int)(side + 0.5f), h }, r = { w - l.right, 0, w, h };
                GdipFlush(g, FlushIntentionSync);
                SelectClipRgn(dc, shape);
                FillRect(dc, &l, (HBRUSH)GetStockObject(BLACK_BRUSH));
                FillRect(dc, &r, (HBRUSH)GetStockObject(BLACK_BRUSH));
                SelectClipRgn(dc, NULL);
                DeleteObject(shape);
            }
            GdipDeletePath(path);
            GdipDeleteBrush(brush);
            GdipDeleteGraphics(g);
            SelectObject(dc, old);
            DeleteDC(dc);
        }
        GdipDisposeImage(image);
    }
    stream->Release();
    return bmp;
}

static void FreePicture(Picture* p) { if (p->bitmap) { DeleteObject(p->bitmap); p->bitmap = NULL; } }

// After a zoom, a picture still has its last size, and is drawn larger or smaller until it is unpacked again.
static bool g_refit;                   // the lists have such pictures
static bool Fits(const Picture* p, int w) {
    BITMAP b;
    return p->bitmap && GetObjectW(p->bitmap, sizeof b, &b) && b.bmWidth == w;
}

static void UnpackPicture(Picture* p, int w, int h, int round, COLORREF back) {
    if (p->state != PIC_HERE || Fits(p, w)) return;
    FreePicture(p);
    p->bitmap = Unpack(p->data, w, h, round, back);
    if (!p->bitmap) p->state = PIC_FAILED;
}

// Lets go of the JPEG too. It is fetched again when it is needed.
static void ForgetPicture(Picture* p) {
    if (p->state != PIC_HERE) return;
    std::string().swap(p->data);
    p->state = PIC_NONE;
}

static void FreePictures() {
    for (size_t i = 0; i < g_videos.size(); i++) { FreePicture(&g_videos[i].thumb); FreePicture(&g_videos[i].avatar); }
}

// Unpacking a picture takes long enough on an old PC to be seen as a stop in the middle of smooth scrolling.
// So a thread does it in advance, one picture at a time, for the rows around those that are visible. A picture
// that is needed on the way before it is ready is grey at first.
struct Unpacking { std::string data; int w, h, round; COLORREF back; HBITMAP bitmap; int took; };
static Unpacking* g_unpacked;          // ready, but it does not know which picture it belongs to
static bool g_unpacking;               // the thread is at work, or its answer is on the way

static DWORD WINAPI UnpackThread(void* p) {
    Unpacking* u = (Unpacking*)p;
    LONGLONG start = Micros();
    u->bitmap = Unpack(u->data, u->w, u->h, u->round, u->back);
    u->took = (int)(Micros() - start);
    if (!PostMessageW(g_main, WM_UNPACKED, 0, (LPARAM)u)) { DeleteObject(u->bitmap); delete u; }
    return 0;
}

// True if the picture is the one that is ready, and has it now. Otherwise the thread starts on it, if it is free.
static bool Unpacked(Picture* p, int w, int h, int round, COLORREF back) {
    if (g_unpacked) {
        Unpacking* u = g_unpacked;
        if (u->w != w || u->h != h || u->round != round || u->back != back || u->data != p->data) return false;
        FreePicture(p);
        p->bitmap = u->bitmap;
        if (!p->bitmap) p->state = PIC_FAILED;
        g_unpacked = NULL;
        delete u;
        return true;
    }
    if (g_unpacking) return false;
    Unpacking* u = new Unpacking;
    u->data = p->data;
    u->w = w;
    u->h = h;
    u->round = round;
    u->back = back;
    HANDLE th = CreateThread(NULL, 0, UnpackThread, u, CREATE_SUSPENDED, NULL);
    if (!th) { delete u; return false; }
    g_unpacking = true;
    SetThreadPriority(th, THREAD_PRIORITY_BELOW_NORMAL);
    ResumeThread(th);
    CloseHandle(th);
    return false;
}

static void DrawGrid(HDC dc, HDC mem, const RECT& c);

#include "bands.h"

static void RedrawPicture(int i, bool thumb) {
    Sized as(CONTENT);
    RECT r = ItemRect(i);
    if (!thumb) r.top += g_thumbH + S(8);
    r.right = r.left + (thumb ? g_thumbW : AVATAR);
    r.bottom = r.top + (thumb ? g_thumbH : AVATAR);
    if (UseBands()) BandsPicture(r); else RedrawPart(&g_glide, g_list, r, BrushOf(SHADE_PAGE), DrawGrid);
}

static void UnpackAhead() {
    Sized as(CONTENT);
    KillTimer(g_list, TIMER_AHEAD);
    if (g_playerView || !(g_smooth || g_refit) || !g_itemH) return;
    RECT rc;
    GetClientRect(g_list, &rc);
    int first = ((g_scroll - g_headH - GAP) / g_itemH - 1) * g_columns, last = ((g_scroll - g_headH + rc.bottom) / g_itemH + 2) * g_columns;
    // With bands, also those of the next window, and only then those above.
    int begin = first, more = UseBands() ? (rc.bottom / g_itemH + 1) * g_columns : 0;
    if (more) { last += more; begin += g_columns; first -= g_columns; }
    if (last > (int)g_videos.size()) last = (int)g_videos.size();
    if (first < 0) first = 0;
    if (begin < first) begin = first;
    for (int n = 0; n < last - first; n++) {
        int i = begin + n < last ? begin + n : first + begin + n - last;
        Video& v = g_videos[i];
        if (v.isChannel) continue;
        bool thumb = v.thumb.state == PIC_HERE && !Fits(&v.thumb, g_thumbW);
        if (!thumb && (v.avatar.state != PIC_HERE || Fits(&v.avatar, AVATAR))) continue;
        Picture* p = thumb ? &v.thumb : &v.avatar;
        bool here = thumb ? Unpacked(p, g_thumbW, g_thumbH, 0, ColorOf(SHADE_PAGE))
                          : Unpacked(p, AVATAR, AVATAR, AVATAR / 2, ColorOf(SHADE_PAGE));
        if (here && p->grey) { p->grey = false; RedrawPicture(i, thumb); }
        if (here) n--;                 // its other picture
        else if (!g_unpacked) return;  // the thread has something to do, and says when it is done
    }
    g_refit = false;
}

// Fetches the pictures that are on screen and those just below, in reading order, and lets go of
// the ones that are far away, unpacked ones first. Whatever was still waiting for another part of the list is withdrawn.
static void WantPictures() {
    Sized as(CONTENT);
    EnterCriticalSection(&g_fetchLock);
    for (size_t i = g_fetches.size(); i-- > 0; ) {
        Fetch* f = g_fetches[i];
        if (f->kind != FETCH_THUMB && f->kind != FETCH_AVATAR && f->kind != FETCH_FACE) continue;
        if (f->kind == FETCH_FACE) g_faces[f->item].state = PIC_NONE;
        else if (f->list == g_listSerial) {
            Video& v = g_videos[f->item];
            (f->kind == FETCH_THUMB ? v.thumb : v.avatar).state = PIC_NONE;
        }
        delete f;
        g_fetches.erase(g_fetches.begin() + i);
    }
    LeaveCriticalSection(&g_fetchLock);
    if (g_playerView || !g_itemH) return;
    RECT rc;
    GetClientRect(g_list, &rc);
    int first = (g_scroll - g_headH - GAP) / g_itemH * g_columns, last = ((g_scroll - g_headH + rc.bottom) / g_itemH + 2) * g_columns;
    // While scrolling smoothly, more of them stay unpacked, about 12 MB at 100%, for the way back.
    int page = (rc.bottom / g_itemH + 1) * g_columns * (g_smooth ? 3 : 1);
    int asked = last + (UseBands() ? (rc.bottom / g_itemH + 1) * g_columns : 0);       // see bands.h
    for (int i = 0; i < (int)g_videos.size(); i++) {
        Video& v = g_videos[i];
        if (i < first - page || i >= last + page) { FreePicture(&v.thumb); FreePicture(&v.avatar); }
        if (i < first - KEEP_AROUND - page || i >= last + KEEP_AROUND + page) { ForgetPicture(&v.thumb); ForgetPicture(&v.avatar); }
        if (i < first || i >= asked) continue;
        for (int k = 0; k < 2; k++) {
            Picture& p = k ? v.avatar : v.thumb;
            if (p.state != PIC_NONE || (k && v.face)) continue;
            size_t host = 8, slash = p.url.find('/', host);
            if (p.url.compare(0, host, "https://") != 0 || slash == std::string::npos) { p.state = PIC_FAILED; continue; }
            Fetch* f = new Fetch;
            f->kind = k ? FETCH_AVATAR : FETCH_THUMB;
            f->list = g_listSerial;
            f->item = i;
            f->host = p.url.substr(host, slash - host);
            f->path = p.url.substr(slash);
            p.state = PIC_ASKED;
            Ask(f, false);
        }
    }
    // These come last, so that they never hold up the thumbnails.
    for (int i = first < 0 ? 0 : first; i < last && i < (int)g_videos.size(); i++) {
        Video& v = g_videos[i];
        if (!v.face || v.avatar.state != PIC_NONE || !ReadyFace(i)) continue;
        size_t slash = v.avatar.url.find('/', 8);
        if (slash == std::string::npos) { v.avatar.state = PIC_FAILED; continue; }
        Fetch* f = new Fetch;
        f->kind = FETCH_AVATAR;
        f->list = g_listSerial;
        f->item = i;
        f->host = v.avatar.url.substr(8, slash - 8);
        f->path = v.avatar.url.substr(slash);
        v.avatar.state = PIC_ASKED;
        Ask(f, false);
    }
    if (g_smooth) SetTimer(g_list, TIMER_AHEAD, 30, NULL);
    // The next part of the start page, when its end comes into view
    // The start page comes in small parts, and a fast PC with a large monitor would reach the end of the list before
    // the next one is here. An old PC has enough to do with those that are visible.
    if (g_smooth && !OneProcessor()) last += 2 * (rc.bottom / g_itemH + 1) * g_columns;
    if (last >= (int)g_videos.size() && !g_videos.empty() && !g_more.empty() && !g_moreAsked && (int)g_videos.size() < MostVideos()) {
        g_moreAsked = true;
        AskMore();
    }
}

static int LastScroll() {
    Sized as(CONTENT);
    RECT rc;
    GetClientRect(g_list, &rc);
    return g_headH + Rows() * g_itemH + GAP - rc.bottom;
}

static void ScrollTo(int y) {
    Sized as(CONTENT);
    RECT rc;
    GetClientRect(g_list, &rc);
    int all = g_headH + Rows() * g_itemH + GAP;
    if (y > all - rc.bottom) y = all - rc.bottom;
    if (y < 0) y = 0;
    SCROLLINFO si;
    ZeroMemory(&si, sizeof si);
    si.cbSize = sizeof si;
    si.fMask = SIF_RANGE | SIF_PAGE | SIF_POS | SIF_DISABLENOSCROLL;
    si.nMax = all - 1;
    si.nPage = rc.bottom;
    si.nPos = y;
    // The scroll bar can wait until the step is done, see AfterStep.
    g_barDue = UseBands() && g_glide.on;
    if (g_barDue) g_barNext = si; else SetBar(&g_glide, g_list, si);
    if (y == g_scroll) return;
    int d = g_scroll - y;
    if (g_glide.on || CardOf(g_list)) UpdateWindow(g_list);      // what is still to be drawn would not move along
    if (UseBands()) BandsBefore(y, rc); else DrawAhead(g_list, &g_glide, y, BrushOf(SHADE_PAGE), DrawGrid);
    g_scroll = y;
    LONGLONG start = Micros();
    MoveRows(g_list, d, g_glide.on);
    g_spent.move += (int)(Micros() - start);
    // On the way it is enough to ask for pictures when another row comes into view.
    if (!g_glide.on || y / g_itemH != (y + d) / g_itemH) WantPictures();
    g_stepping = true;
    UpdateWindow(g_list);
    g_stepping = false;
}

// Moves the grid from where it is, or is on its way to.
static void ScrollBy(int d) { GlideTo(&g_glide, GlideEnd(g_glide) + d, LastScroll()); }

static void LayoutGrid() {
    Sized as(CONTENT);
    RECT rc;
    GetClientRect(g_list, &rc);
    if (rc.right <= 0) return;
    if (!g_lineH) {
        HDC dc = GetDC(g_list);
        HGDIOBJ old = SelectObject(dc, g_bold);
        TEXTMETRICW tm;
        GetTextMetricsW(dc, &tm);
        g_lineH = tm.tmHeight + 1;
        SelectObject(dc, old);
        ReleaseDC(g_list, dc);
        g_itemH = 0;
    }
    // As many columns as have room at about three quarters of the full size or more. They then share the width.
    int room = rc.right - S(16), columns = (room * 100 / S(330) + 65) / 100;
    if (columns < 1) columns = 1;
    int wide = room / columns - S(16), least = S(160);
    wide = wide > THUMB_W ? (int)THUMB_W : wide < least ? least : wide;
    if (wide != THUMB_W) wide &= ~7;   // so that a small change of the window does not unpack every picture again
    if (wide != g_thumbW || !g_itemH) {
        g_refit = true;
        int was = g_itemH;
        g_thumbW = wide;
        g_thumbH = wide * 9 / 16;
        g_itemH = g_thumbH + S(8) + 4 * g_lineH + S(16);
        if (was && g_scroll > g_headH) g_scroll = g_headH + MulDiv(g_scroll - g_headH, g_itemH, was);
    }
    int head = g_headH, row = g_scroll > head ? (g_scroll - head) / g_itemH * g_columns : -1;
    bool other = columns != g_columns;
    g_columns = columns;
    g_headH = g_channelOpen ? MeasureHead() : 0;
    // Keep the same videos in view
    if (row >= 0) g_scroll = other ? g_headH + row / columns * g_itemH : g_scroll + g_headH - head;
    ScrollTo(g_scroll);
    WantPictures();
    DrawAgain(&g_glide, g_list, NULL);
    PaneCheck();
}

// The list has become longer, from this video on. Drawing all of it again would be seen as a stop on the way.
static void GridGrows(size_t from) {
    Sized as(CONTENT);
    if (!g_itemH || g_channelOpen || !from) { LayoutGrid(); return; }
    int was = g_scroll;
    ScrollTo(g_scroll);
    WantPictures();
    if (g_scroll != was) { DrawAgain(&g_glide, g_list, NULL); return; }
    RECT r;
    GetClientRect(g_list, &r);
    int top = ItemRect((int)from).top - S(4);
    if (g_glide.strip && g_glide.bottom > top + g_scroll) DropStrip(&g_glide);
    RECT news = { 0, top, r.right, 1 << 29 };
    BandsChanged(&news);
    if (top > r.top) r.top = top;
    if (r.top < r.bottom) InvalidateRect(g_list, &r, FALSE);
}

// Shows g_videos from the top.
static void ShowList() {
    g_scroll = g_selected = 0;
    LayoutGrid();
    // Lists can arrive while something is being typed, which must not lose the keyboard. Nor must a filter.
    HWND f = GetFocus();
    if (!g_videos.empty() && !g_playerView && !g_signing && (f == g_query ? g_searched && !g_typing : !IsFilter(f))) SetFocus(g_list);
}

static void Select(int i) {
    Sized as(CONTENT);
    int n = (int)g_videos.size();
    if (!n) return;
    i = i < 0 ? 0 : i >= n ? n - 1 : i;
    RedrawItem(g_selected);
    g_selected = i;
    RedrawItem(i);
    RECT rc, r = ItemRect(i);
    GetClientRect(g_list, &rc);
    OffsetRect(&r, 0, g_scroll - GlideEnd(g_glide));
    if (r.top < GAP) ScrollBy(r.top - GAP);
    else if (r.bottom > rc.bottom) ScrollBy(r.bottom - rc.bottom);
}

static int ItemAt(LPARAM lp) {
    Sized as(CONTENT);
    POINT p = { GET_X_LPARAM(lp), GET_Y_LPARAM(lp) };
    int first, last;
    ItemsBetween(p.y, p.y + 1, &first, &last);
    for (int i = first; i < last; i++) {
        RECT r = ItemRect(i);
        r.bottom -= S(12);
        if (PtInRect(&r, p)) return i;
    }
    return -1;
}

static void PlaySelected() {
    if (g_selected < 0 || g_selected >= (int)g_videos.size()) return;
    OpenVideo(g_videos[g_selected]);
}

static void RefitSoon();

// True if the picture in one of the lists is there in another size. The thread then unpacks it again, see UnpackAhead.
static bool Refits(const Picture* p, int w) {
    if (!p->bitmap || Fits(p, w)) return false;
    if (p->state != PIC_HERE) return true;
    g_refit = true;
    RefitSoon();
    return true;
}

static void DrawPicture(HDC dc, HDC mem, Picture* p, int x, int y, int w, int h, int round,
                        COLORREF back = ColorOf(SHADE_PAGE), bool later = false) {
    if (!later) UnpackPicture(p, w, h, round, back);
    BITMAP b = {};
    if (p->bitmap) GetObjectW(p->bitmap, sizeof b, &b);
    p->grey = b.bmWidth != w;
    if (p->bitmap) {
        HGDIOBJ old = SelectObject(mem, p->bitmap);
        if (!p->grey) BitBlt(dc, x, y, w, h, mem, 0, 0, SRCCOPY);
        else {
            SetStretchBltMode(dc, COLORONCOLOR);
            StretchBlt(dc, x, y, w, h, mem, 0, 0, b.bmWidth, b.bmHeight, SRCCOPY);
        }
        SelectObject(mem, old);
        return;
    }
    int state = SaveDC(dc);            // nothing of it may be left around the picture that comes later
    IntersectClipRect(dc, x, y, x + w, y + h);
    SelectObject(dc, GetStockObject(DC_BRUSH));
    SelectObject(dc, GetStockObject(NULL_PEN));
    SetDCBrushColor(dc, ColorOf(SHADE_NO_PICTURE));
    RoundRect(dc, x, y, x + w + 1, y + h + 1, round * 2, round * 2);
    RestoreDC(dc, state);
}

static int TextHeight(HDC dc) { TEXTMETRICW tm; GetTextMetricsW(dc, &tm); return tm.tmHeight; }

static void Text(HDC dc, const Str& s, int x, int y, int w, int h, UINT flags) {
    RECT r = { x, y, x + w, y + h };
    flags |= DT_NOPREFIX | DT_END_ELLIPSIS;
    if (HasEmoji(s)) DrawRich(dc, s, &r, flags, TextHeight(dc));
    else DrawTextW(dc, s.c_str(), (int)s.size(), &r, flags);
}

// How high a text is that is broken into lines of this width.
static int WrappedHeight(HDC dc, const Str& s, int w) {
    RECT r = { 0, 0, w, 0 };
    if (HasEmoji(s)) DrawRich(dc, s, &r, DT_WORDBREAK | DT_CALCRECT, TextHeight(dc));
    else DrawTextW(dc, s.c_str(), -1, &r, DT_WORDBREAK | DT_NOPREFIX | DT_CALCRECT);
    return r.bottom;
}

// The length of a video, in the corner of its picture that ends at right, bottom.
static void DrawLength(HDC dc, const Str& s, int right, int bottom) {
    SelectObject(dc, g_bold);
    SIZE sz;
    GetTextExtentPoint32W(dc, s.c_str(), (int)s.size(), &sz);
    RECT b = { right - sz.cx - S(16), bottom - sz.cy - S(10), right - S(6), bottom - S(6) };
    SelectObject(dc, GetStockObject(DC_BRUSH));
    SelectObject(dc, GetStockObject(NULL_PEN));
    SetDCBrushColor(dc, s == L"Live" ? RGB(204, 0, 0) : RGB(24, 24, 24));
    RoundRect(dc, b.left, b.top, b.right + 1, b.bottom + 1, S(6), S(6));
    SetTextColor(dc, RGB(255, 255, 255));
    DrawTextW(dc, s.c_str(), -1, &b, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
}

// The red line at the bottom of a picture: how much of the video was watched.
static void DrawWatched(HDC dc, const Video& v, int x, int bottom, int w) {
    int part = MulDiv(w - S(16), WatchedPercent(v), 100);
    if (!part) return;
    RECT r = { x + S(8), bottom - S(4), x + w - S(8), bottom };
    FillRect(dc, &r, BrushOf(SHADE_UNWATCHED));
    r.right = r.left + part;
    SetDCBrushColor(dc, RGB(204, 0, 0));
    FillRect(dc, &r, (HBRUSH)GetStockObject(DC_BRUSH));
}

// The list moves, or has just stopped. Until a moment later, no picture is unpacked while drawing.
static bool Scrolling() { return g_smooth && (g_drawingAhead || g_glide.on || Micros() - g_glide.when < 1000000); }

// picked: it is the selected one, which has another color behind it.
static void DrawVideo(HDC dc, HDC mem, Video& v, const RECT& r, bool picked) {
    int x = r.left, y = r.top;
    // Often only a strip of the picture or of the texts is wanted.
    RECT picture = { x, y, x + g_thumbW, y + g_thumbH }, texts = { r.left, picture.bottom, r.right, r.bottom };
    bool later = Scrolling();
    SetBkMode(dc, TRANSPARENT);
    if (RectVisible(dc, &picture)) {
        DrawPicture(dc, mem, &v.thumb, x, y, g_thumbW, g_thumbH, 0, ColorOf(SHADE_PAGE), later || Refits(&v.thumb, g_thumbW));
        if (!v.duration.empty()) DrawLength(dc, v.duration, x + g_thumbW, y + g_thumbH - (WatchedPercent(v) ? S(4) : 0));
        DrawWatched(dc, v, x, y + g_thumbH, g_thumbW);
    }
    if (!RectVisible(dc, &texts)) return;
    y += g_thumbH + S(8);
    int left = S(2);
    if (v.face || !v.avatar.url.empty()) {
        HRGN round = NULL;
        int state = SaveDC(dc);
        if (picked) {                  // the corners of the picture have the color of the page
            POINT at;
            GetWindowOrgEx(dc, &at);
            round = CreateEllipticRgn(x - at.x, y - at.y, x - at.x + AVATAR + 1, y - at.y + AVATAR + 1);
            ExtSelectClipRgn(dc, round, RGN_AND);
        }
        DrawPicture(dc, mem, &v.avatar, x, y, AVATAR, AVATAR, AVATAR / 2, ColorOf(SHADE_PAGE), later || Refits(&v.avatar, AVATAR));
        RestoreDC(dc, state);
        if (round) DeleteObject(round);
        left = AVATAR + S(10);
    }
    SetTextColor(dc, ColorOf(SHADE_TEXT));
    SelectObject(dc, g_bold);
    int lines = WrappedHeight(dc, v.title, g_thumbW - left) > g_lineH + 2 ? 2 : 1;
    Text(dc, v.title, x + left, y, g_thumbW - left, lines * g_lineH, lines == 2 ? DT_WORDBREAK | DT_EDITCONTROL : DT_SINGLELINE);
    y += lines * g_lineH + 1;
    SelectObject(dc, g_font);
    SetTextColor(dc, ColorOf(SHADE_GREY));
    if (v.channel.empty()) y -= g_lineH;       // as in a channel's own lists
    else Text(dc, v.channel, x + left, y, g_thumbW - left, g_lineH, DT_SINGLELINE);
    Str s = v.views;
    if (!v.age.empty()) s += (s.empty() ? L"" : L"  \x2022  ") + v.age;
    Text(dc, s, x + left, y + g_lineH, g_thumbW - left, g_lineH, DT_SINGLELINE);
}

static void DrawItem(HDC dc, HDC mem, int i) {
    RECT r = ItemRect(i);
    bool picked = i == g_selected;
    if (picked) {
        RECT f = { r.left - S(4), r.top - S(4), r.right + S(4), r.bottom - S(10) };
        Plain(dc, f, Look().pick);
        for (int k = 0; k < (GetFocus() == g_list ? S(2) : 1); k++) {
            PlainFrame(dc, f, Look().pickEdge);
            InflateRect(&f, -1, -1);
        }
    }
    if (g_videos[i].isChannel) DrawChannel(dc, mem, g_videos[i], r); else DrawVideo(dc, mem, g_videos[i], r, picked);
}

static void DrawGrid(HDC dc, HDC mem, const RECT& c) {
    if (g_headH && c.top < g_headH - g_scroll) DrawHead(dc, mem);
    int first, last;
    ItemsBetween(c.top - S(4), c.bottom + S(4), &first, &last);
    for (int i = first; i < last; i++) {
        RECT r = ItemRect(i), x;
        InflateRect(&r, S(4), S(4));
        if (IntersectRect(&x, &r, &c)) DrawItem(dc, mem, i);
    }
}

enum { TIMER_HOVER = 80 };
static void HoverMoves(HWND list, int at);         // see pane.h
static void HoverTimer(HWND list);

static LRESULT CALLBACK GridProc(HWND h, UINT m, WPARAM wp, LPARAM lp) {
    Sized as(CONTENT);
    if (!g_list) return DefWindowProcW(h, m, wp, lp);
    RECT rc;
    GetClientRect(h, &rc);
    switch (m) {
    case WM_PAINT:
        if (UseBands()) PaintBands(); else PaintList(h, &g_glide, BrushOf(SHADE_PAGE), DrawGrid);
        return 0;
    case WM_SHOWWINDOW:
        if (!wp) DropBands();
        break;
    case WM_ERASEBKGND: return 1;
    case WM_SIZE: CardLeave(h, false); LayoutGrid(); return 0;
    case WM_MOUSEMOVE: HoverMoves(h, ItemAt(lp)); return 0;
    case WM_TIMER:
        if (wp == TIMER_HOVER) HoverTimer(h);
        if (wp == TIMER_AHEAD) { CardPrepare(h); UnpackAhead(); }
        if (wp == TIMER_BANDS && !g_glide.on) BandsAhead(3000);
        return 0;
    case WM_SETFOCUS: case WM_KILLFOCUS:
        if (!g_videos.empty()) RedrawItem(g_selected);
        return 0;
    case WM_GETDLGCODE: return DLGC_WANTARROWS;
    case WM_VSCROLL:
        switch (LOWORD(wp)) {
        case SB_LINEUP: ScrollBy(-S(60)); break;
        case SB_LINEDOWN: ScrollBy(S(60)); break;
        case SB_PAGEUP: ScrollBy(S(40) - rc.bottom); break;
        case SB_PAGEDOWN: ScrollBy(rc.bottom - S(40)); break;
        case SB_THUMBTRACK: case SB_THUMBPOSITION: ScrollTo(BarTrack(h)); break;
        }
        return 0;
    case WM_MOUSEWHEEL:
        ScrollBy(WheelWay(&g_wheel, wp, S(120)));
        return 0;
    case WM_KEYDOWN: {
        int page = rc.bottom / g_itemH * g_columns;
        if (g_videos.empty()) {        // the About page of a channel
            if (wp == VK_UP || wp == VK_DOWN) ScrollBy(wp == VK_UP ? -S(60) : S(60));
            if (wp == VK_PRIOR || wp == VK_NEXT) ScrollBy(wp == VK_PRIOR ? S(40) - rc.bottom : rc.bottom - S(40));
            return 0;
        }
        if ((wp == VK_UP || wp == VK_PRIOR || wp == VK_HOME) && g_headH && g_selected < g_columns) { ScrollBy(-g_scroll); return 0; }
        switch (wp) {
        case VK_LEFT: Select(g_selected - 1); break;
        case VK_RIGHT: Select(g_selected + 1); break;
        case VK_UP: if (g_selected >= g_columns) Select(g_selected - g_columns); break;
        case VK_DOWN: Select(g_selected + g_columns); break;
        case VK_PRIOR: Select(g_selected - (page ? page : g_columns)); break;
        case VK_NEXT: Select(g_selected + (page ? page : g_columns)); break;
        case VK_HOME: Select(0); break;
        case VK_END: Select((int)g_videos.size() - 1); break;
        }
        return 0; }
    case WM_SETCURSOR:
        if (LOWORD(lp) == HTCLIENT) {
            POINT p;
            GetCursorPos(&p);
            ScreenToClient(h, &p);
            SetCursor(LoadCursorW(NULL, (LPCWSTR)(ItemAt(MAKELPARAM(p.x, p.y)) >= 0 || HeadAt(p.x, p.y, false) ? IDC_HAND : IDC_ARROW)));
            return TRUE;
        }
        break;
    case WM_LBUTTONDOWN:
        SetFocus(h);
        g_pressed = ItemAt(lp);
        if (g_pressed >= 0) { RedrawItem(g_selected); g_selected = g_pressed; RedrawItem(g_selected); }
        return 0;
    case WM_LBUTTONUP: {
        int i = g_pressed;
        g_pressed = -1;
        if (i >= 0 && i == ItemAt(lp) && i < (int)g_videos.size()) PlaySelected();
        else if (i < 0) HeadAt(GET_X_LPARAM(lp), GET_Y_LPARAM(lp), true);
        return 0; }
    case WM_CONTEXTMENU: {
        POINT p = { GET_X_LPARAM(lp), GET_Y_LPARAM(lp) };
        int i = g_selected;
        if (lp == -1) {                // from the keyboard
            if (i >= (int)g_videos.size()) return 0;
            RECT r = ItemRect(i);
            p.x = r.left + S(20);
            p.y = r.top < 0 ? S(20) : r.top + S(20);
            ClientToScreen(h, &p);
        } else {
            POINT c = p;
            ScreenToClient(h, &c);
            i = ItemAt(MAKELPARAM(c.x, c.y));
            if (i < 0) return 0;
            SetFocus(h);
            RedrawItem(g_selected);
            g_selected = i;
            RedrawItem(i);
        }
        VideoMenu(g_videos[i], p);
        return 0; }
    }
    return DefWindowProcW(h, m, wp, lp);
}

#include "icons.h"
#include "pages.h"
#include "search.h"
#include "signin.h"
#include "cookies.h"
#include "subscriptions.h"
#include "side.h"
#include "extras.h"
#include "history.h"
#include "menu.h"
#include "find.h"
#include "lists.h"
#include "watched.h"
#include "updates.h"
#include "media.h"

// ---------------------------------------------------------------- yt-dlp's answers

static void AddVideo(const std::vector<Str>& r) {
    Video v = NewVideo(r[0]);
    int seconds = _wtoi(r[1].c_str());
    v.duration = r[2] == L"is_live" ? L"Live" : seconds ? Clock(seconds) : L"";
    v.channel = Rich(r[3]);
    v.title = Rich(r[4]);
    if (!r[15].empty()) v.views = Short(wcstod(r[15].c_str(), NULL)) + L" views";
    v.avatar = NewPicture("");
    g_videos.push_back(v);
}

static Str BitRate(const Str& kbits) {
    int k = _wtoi(kbits.c_str());
    if (k <= 0) return Str();
    if (k < 1000) return L", " + Num(k) + L" kbit/s";
    return L", " + Num(k / 1000) + L"." + Num(k % 1000 / 100) + L" Mbit/s";
}

static Str VideoCodec(const Str& c) {
    if (c.compare(0, 3, L"vp9") == 0 || c.compare(0, 4, L"vp09") == 0) return L"VP9";
    if (c.compare(0, 4, L"av01") == 0) return L"AV1";
    if (c.compare(0, 4, L"avc1") != 0) return c;
    Str profile = c.size() > 6 ? c.substr(5, 2) : Str();
    return Str(L"H.264") + (profile == L"42" ? L" Baseline" : profile == L"4D" || profile == L"4d" ? L" Main" :
                            profile == L"64" ? L" High" : L"");
}

static Str AudioCodec(const Str& c) { return c == L"opus" ? L"Opus" : c.compare(0, 4, L"mp4a") == 0 ? L"AAC" : c; }

// Whether MPlayer gets AAC as one large file too. It reads HLS from YouTube by itself, a piece when it needs one, and
// the picture stands still meanwhile.
static bool WholeSound() { return !g_live && !g_relay.empty() && MpvToUse().empty(); }

// The fields are in the order of the --print option in WarmYtDlp.
static void AddStream(const std::vector<Str>& r) {
    Str n = r[5].substr(0, 3), rate = BitRate(r[12]);
    int hz = _wtoi(r[13].c_str()), channels = _wtoi(r[14].c_str());
    Str audio = r[8].empty() || r[8] == L"none" ? Str(n == L"251" ? L"Opus" : L"AAC") : AudioCodec(r[8]);
    if (hz) audio += L", " + Num(hz / 1000) + (hz % 1000 ? L"." + Num(hz % 1000 / 100) : Str()) + L" kHz";
    if (channels) audio += channels == 1 ? L" mono" : channels == 2 ? L" stereo" : L", " + Num(channels) + L" channels";
    bool https = r.size() > 17 && r[17] == L"https";
    if (r.size() > 18 && !r[18].empty()) g_doubtful = true;
    if (n == L"140" || n == L"139") {
        // Goes with VP9 and AV1 of a live video, see RelayLive.
        if (g_live && https && n == L"140") g_liveSound = r[6];
        // Without HLS it is the only AAC.
        if (!g_live && https && (g_via || g_doubtful || WholeSound())) { Sound s = { _wtoi(n.c_str()), r[6], audio + rate }; g_sounds.push_back(s); }
        return;
    }
    if (n == L"251" || n == L"234" || n == L"233") {
        Sound s = { _wtoi(n.c_str()), r[6], audio + rate };
        g_sounds.push_back(s);
        return;
    }
    Stream st;
    st.name = L"Auto";            // picture and sound in one stream, for videos without the usual ones
    st.url = r[6];
    st.height = st.fps = 0;
    st.codec = L'h';
    st.file = false;
    st.width = _wtoi(r[9].c_str());
    st.tall = _wtoi(r[10].c_str());
    for (int i = 0; i < FORMAT_COUNT; i++) if (n == FORMATS[i].id) {
        if (FORMATS[i].codec == L'b') {
            if (!g_live) break;        // only as "Auto"
            st.sound = audio;
        } else if (FORMATS[i].codec == L'f') st.file = true;
        else st.codec = FORMATS[i].codec;
        st.height = FORMATS[i].height;
        st.fps = FORMATS[i].fps ? FORMATS[i].fps : wcstod(r[11].c_str(), NULL) > 31 ? 60 : 30;
        st.name = Num(st.height) + (st.fps > 30 ? L"p60" : L"p");
    }
    if (st.height == 0 && !g_offered.empty()) {
        if (g_offered[0].height || st.width <= g_offered[0].width || _wtoi(r[10].c_str()) > 480) return;
        g_offered.clear();             // there is only a smaller one so far
    }
    if (g_live && st.file) return;     // those are pieces, and HLS has the same
    // yt-dlp lists what a live video that is over was made of, but that can no longer be played this way.
    if ((st.codec != L'h' || st.file) && r[2] == L"post_live") return;
    st.info = VideoCodec(r[7]);
    if (st.width) st.info += L", " + r[9] + L"x" + r[10];
    if (_wtoi(r[11].c_str())) st.info += L", " + Num((int)(wcstod(r[11].c_str(), NULL) + 0.5)) + L" fps";
    st.info += rate;
    if (!st.height || !st.sound.empty()) st.info += L"   |   " + audio;
    g_offered.push_back(st);
}

// Of a new video, YouTube refuses most of what it offers over HLS. So that is left out if there is the same as one file.
static void DropDoubtful() {
    if (!g_doubtful) return;
    std::vector<Stream> films;
    std::vector<Sound> sounds;
    bool file = false;
    for (size_t i = 0; i < g_offered.size(); i++) {
        const Stream& s = g_offered[i];
        if (s.file) file = true;
        if (s.file || s.codec != L'h' || !s.height) films.push_back(s);
    }
    for (size_t i = 0; i < g_sounds.size(); i++)
        if (g_sounds[i].format != 234 && g_sounds[i].format != 233) sounds.push_back(g_sounds[i]);
    Log(file ? L"A new video: HLS is left out" : L"A new video, but there is only HLS");
    if (!file) return;
    g_offered.swap(films);
    if (!sounds.empty()) g_sounds.swap(sounds);
}

// How much the user wants a codec: 0 for not at all. H.264 always comes last, because every video has it.
// Only mpv can play the others: MPlayer cannot go to another place in them without losing the picture.
static int CodecRank(wchar_t codec) {
    Str want = Ini(L"Playback", L"Codec", L"h264");
    if (codec == L'h') return 1;
    if (codec == L'v') return want == L"vp9" || want == L"av1" ? 2 : 0;
    return want == L"av1" ? 3 : 0;
}

// MPlayer reads far ahead in one large file, but not in HLS: there it opens the next piece at the moment when it needs
// the next picture. On a Pentium 4 that made every video stutter and fall behind the sound, piece after piece.
static bool FileFirst() { return !g_live && !g_relay.empty() && g_filmRefusals < 2 && MpvToUse().empty(); }

// Takes the best codec for each resolution. If there is nothing in those that the user wants, any will do.
static void ChooseStreams() {
    bool films = g_filmRefusals < 2 && !MpvToUse().empty();
    g_streams.clear();
    for (int pass = 0; pass < 2 && g_streams.empty(); pass++) for (size_t i = 0; i < g_offered.size(); i++) {
        const Stream& s = g_offered[i];
        int rank = CodecRank(s.codec);
        if (s.codec != L'h' && (!films || (g_live && g_liveSound.empty()) || (!rank && !pass))) continue;
        size_t at = 0;
        while (at < g_streams.size() && (g_streams[at].height < s.height || (g_streams[at].height == s.height && g_streams[at].fps < s.fps))) at++;
        if (at < g_streams.size() && g_streams[at].name == s.name) { 
            int old = CodecRank(g_streams[at].codec);
            bool other = s.file != g_streams[at].file;
            if (rank > old || (rank == old && (other ? s.file == FileFirst() : !s.sound.empty()))) g_streams[at] = s;
        }
        else g_streams.insert(g_streams.begin() + at, s);
    }
}

// Fills the list and picks the resolution that the user wants, or else the next lower one.
static void ListQualities() {
    Str want = g_picked.empty() ? Ini(L"Playback", L"Resolution", L"480p") : g_picked;
    int height = _wtoi(want.c_str());
    bool slow = Ini(L"Playback", L"Avoid60fps", L"1") != L"0";
    g_stream = 0;
    SendMessageW(g_quality, CB_RESETCONTENT, 0, 0);
    for (int i = 0; i < (int)g_streams.size(); i++) {
        const Stream& a = g_streams[i];
        const Stream& b = g_streams[g_stream];
        SendMessageW(g_quality, CB_ADDSTRING, 0, (LPARAM)a.name.c_str());
        if (b.name == want) continue;
        // A video made at 60 fps has no 30 fps version above 480p. 60 is only used if it was picked.
        if (a.fps > 30 && slow && a.name != want) continue;
        if (a.name == want || (a.height <= height && a.height > b.height)) g_stream = i;
    }
    SendMessageW(g_quality, CB_SETCURSEL, g_stream, 0);
    EnableWindow(g_quality, g_streams.size() > 1);
    SetWindowTextW(g_main, (g_playTitle + L" - TubeXPerience").c_str());
    SendMessageW(g_seek, TBM_SETRANGEMAX, TRUE, g_length > 0 ? g_length : 1);
    ShowTime();
}

static void CloseSound() {
    g_soundSerial++;
    g_relayed = false;
    RelayOpen("", g_main, 0, 0);
}

// Starts the video with the first sound that the ini file asks for and YouTube offers.
static void PickSound() {
    const int none = -1;
    std::vector<Str> order = Split(Ini(L"Playback", L"Audio", L"251,234,233"), L',');
    g_sound = none;
    for (size_t k = 0; k < order.size() && g_sound == none; k++) {
        int hls = _wtoi(order[k].c_str()), file = !WholeSound() ? 0 : hls == 234 ? 140 : hls == 233 ? 139 : 0;
        for (size_t i = 0; i < g_sounds.size(); i++)
            if (g_sounds[i].format == file || (g_sounds[i].format == hls && g_sound == none)) g_sound = (int)i;
    }
    if (g_sound == none && !g_sounds.empty()) g_sound = 0;
    int format = g_sound == none ? 0 : g_sounds[g_sound].format;
    // MPlayer cannot play sound that comes in pieces with a video that is one file, see StartPlayer.
    if ((format == 234 || format == 233) && FileFirst()) {
        g_filmRefusals = 2;
        ChooseStreams();
        ListQualities();
    }
    ShowInfo();
    if (g_sound == none || g_relay.empty() || (format != 251 && (!WholeSound() || format == 234 || format == 233))) {
        StartPlayer(g_resume);
        return;
    }
    g_soundSerial++;
    g_busySince = GetTickCount();
    g_busyText = L"Waiting for YouTube to release the sound";
    Status(L"Getting the sound...");
    RelayOpen(ToUtf8(g_sounds[g_sound].url), g_main, WM_SOUND_READY, g_soundSerial);
}

// The sound of this video cannot be had as Opus, or not as one file at all.
static void UseAac() {
    std::vector<Sound> rest;
    bool opus = g_sound >= 0 && g_sounds[g_sound].format == 251;
    for (size_t i = 0; i < g_sounds.size(); i++) {
        int format = g_sounds[i].format;
        if (format != 251 && (opus || format == 234 || format == 233)) rest.push_back(g_sounds[i]);
    }
    if (rest.empty()) { GiveUp(L"YouTube refuses the sound of this video. Please try again."); return; }
    if (g_relayed) {                     // it was refused in the middle: go on from here
        g_resume = g_pos;
        StopPlayer();
        CloseSound();
    }
    g_sounds.swap(rest);
    Log(L"Using AAC");
    PickSound();
}

// The size of the file that a link is for, as the link gives it.
static Str FileSize(const Str& url) {
    size_t p = url.find(L"clen=");
    return p == Str::npos ? Str() : url.substr(p + 5, url.find(L'&', p) - p - 5);
}

static void RenewLinks();

static Str FormatOf(const Str& url) {
    size_t p = url.find(L"itag=");
    return p == Str::npos ? Str() : url.substr(p + 5, url.find(L'&', p) - p - 5);
}

// Asks for new links for the sound or the picture, or both, while the player plays on with what it has. They come from
// the same answer, and YouTube often refuses both at the same time. Returns whether they are on their way.
static bool Renew(bool sound) {
    enum { RENEWALS = 4, FORGET_MS = 300000 };         // about one link in two works. Later on, all counts anew
    bool& waits = sound ? g_soundWaits : g_filmWaits;
    if (g_job == JOB_RENEW && (!waits || (!sound && g_filmWaiting != g_filmSerial))) {
        if (!sound) g_filmWaiting = g_filmSerial;
        return waits = true;
    }
    if (g_job != JOB_NONE || g_ended) return false;
    // The last answer had both, and only one was needed. On a Pentium 4 the next answer takes 10 seconds.
    const Str& spare = sound ? g_newSound : g_newFilm;
    if (!spare.empty() && FileSize(spare) == FileSize(sound ? g_sounds[g_sound].url : g_streams[g_stream].url)) {
        g_soundWaits = sound;
        g_filmWaits = !sound;
        g_filmWaiting = g_filmSerial;
        RenewLinks();
        return true;
    }
    if (GetTickCount() - g_renewedAt > FORGET_MS) g_renewals = 0;
    if (g_renewals >= RENEWALS) return false;
    g_renewals++;
    g_renewedAt = GetTickCount();
    g_newSound.clear();
    g_newFilm.clear();
    g_soundWaits = sound;
    g_filmWaits = !sound;
    g_filmWaiting = g_filmSerial;
    return RunYtDlp(JOB_RENEW, L"https://www.youtube.com/watch?v=" + g_playId,
                    sound ? L"Getting a new link for the sound" : L"Getting a new link for the video");
}

static void FilmFails();

// The answer to JOB_RENEW. The player has been playing on with what it had.
static void RenewLinks() {
    if (g_ended) return;
    if (g_filmWaits && g_filmWaiting == g_filmSerial) {
        Str& url = g_streams[g_stream].url;
        if (g_newFilm.empty() || FileSize(url) != FileSize(g_newFilm)) { FilmFails(); return; }
        for (size_t i = 0; i < g_offered.size(); i++) if (g_offered[i].url == url) g_offered[i].url = g_newFilm;
        url = g_newFilm;
        g_newFilm.clear();
        Log(L"The video goes on with the new link");
        RelayRenewFilm(ToUtf8(url));
    }
    if (g_started) Status(g_paused ? L"Paused" : L"Playing");
    else { g_busyText = L"Buffering"; Status(L"Buffering..."); }
    if (!g_soundWaits || !g_relayed) return;
    if (g_newSound.empty()) { UseAac(); return; }
    Str& url = g_sounds[g_sound].url;
    bool same = FileSize(url) == FileSize(g_newSound);
    url = g_newSound;
    g_newSound.clear();
    if (!same) {                         // not the file that MPlayer has begun to read
        g_resume = g_pos;
        StopPlayer();
        PickSound();
        return;
    }
    Log(L"The sound goes on with the new link");
    RelayRenew(ToUtf8(url));
}

// YouTube refuses the file of a video, and new links have not helped while it was playing. All is started anew once, after
// that it has to be H.264.
static void FilmFails() {
    if (g_pos) g_resume = g_pos;
    EnablePlayerControls(false);
    SetWindowTextW(g_pause, L"Pause");
    const wchar_t* why = L"YouTube refuses this video. Please try again.";
    bool last = g_streams[g_stream].codec == L'h';     // there is nothing else to try
    if (last) for (size_t i = 0; i < g_offered.size(); i++) if (g_offered[i].codec == L'h' && !g_offered[i].file && g_offered[i].height) {
        g_filmRefusals = 2;                            // but there is: the same in pieces
        UseH264(why);
        return;
    }
    if (++g_filmRefusals == 1) { Log(L"Asking for new links"); LookUp(); return; }
    if (last) GiveUp(why); else UseH264(why);
}

static void OnFilmRefused(int status) {
    if (!status) {                     // MPlayer has missed a part of a live video
        Log(L"Going on where the live video is now");
        g_liveGap = true;
        if (!g_paused && !g_ended) { g_paused = true; TogglePause(); }
        return;
    }
    Log(L"YouTube did not give the video: " + Num(status));
    if (g_ended || g_job == JOB_LINKS) return;
    if (!g_live && Renew(false)) return;
    if (g_job == JOB_RENEW) DropYtDlp();
    FilmFails();
}

static void OnSoundReady(int status) {
    if (!g_relayed) g_busyText.clear();
    if (!status) {
        Log(L"The sound was ready after " + Since(g_busySince));
        g_relayed = true;
        StartPlayer(g_resume);
        return;
    }
    Log(L"YouTube did not give the sound: " + Num(status));
    if (!g_relayed) { if (!LookUpAgain(2)) UseAac(); return; }
    if (Renew(true)) return;
    if (g_job == JOB_RENEW) DropYtDlp();
    UseAac();
}

#include "restricted.h"
#include "saving.h"
#include "subtitles.h"

// The answer is complete (or yt-dlp gave up).
static void FinishYtDlp() {
    Job job = g_job;
    Str took = Since(g_busySince);
    Log(L"yt-dlp answered after " + took);
    DropYtDlp();
    if (job == JOB_RENEW) { RenewLinks(); return; }
    if (job == JOB_SEARCH) {
        WarmYtDlp(false);     // the next one loads while the user reads the results
        if (g_videos.empty()) { Status(!g_ytError.empty() ? g_ytError : Filtered() ? Str(L"Nothing found with these filters.") : Str(L"Nothing found.")); return; }
        Status(Num((int)g_videos.size()) + L" videos, found in " + took + L".");
        ShowList();
        return;
    }
    DropDoubtful();
    ChooseStreams();
    if (g_streams.empty()) {
        if (AskOtherwise()) return;
        GiveUp(g_ytError.empty() ? L"This video has no stream that can be played." : g_ytError);
        return;
    }
    // No new copy is started here: loading it could make the video stutter.
    ListQualities();
    CheckResume();
    Str all;
    for (size_t i = 0; i < g_offered.size(); i++)
        all += (i && g_offered[i].codec == g_offered[i - 1].codec ? Str() : VideoCodec(g_offered[i].info.substr(0, g_offered[i].info.find(L','))) + L": ") + g_offered[i].name + L" ";
    Log(L"Length " + Clock(g_length) + L", offered: " + all);
    PickSound();
}

static void OnYtDlpLine(const std::string& raw) {
    Str l = FromUtf8(raw);
    if (l.compare(0, 12, L"Reading URLs") == 0) {
        g_ytReady = true;
        Log(L"yt-dlp finished loading after " + Since(g_ytLaunched));
        return;
    }
    if (l == L"@@DONE") { if (g_job == JOB_LINKS || g_job == JOB_RENEW) FinishYtDlp(); return; }
    if (l == L"@@LIST") { if (g_job == JOB_SEARCH) FinishYtDlp(); return; }
    if (l.compare(0, 2, L"@@") != 0) {
        Log(L"yt-dlp: " + l);
        NoteRefusal(l, &g_refusal);
        if (l.compare(0, 8, L"WARNING:") && l.compare(0, 11, L"Deprecated ")) g_ytError = l;
        return;
    }
    if (l.compare(0, 4, L"@@C[") == 0 && g_job == JOB_LINKS) { ReadChapters(raw.substr(3)); return; }
    if (l.compare(0, 7, L"@@SUBS\t") == 0) { if (g_job == JOB_LINKS) OnTracks(raw.substr(7)); return; }
    std::vector<Str> r = Split(l.substr(2), L'\t');
    if (r.size() < 17) return;
    if (g_job == JOB_SEARCH) { AddVideo(r); return; }
    if (g_job == JOB_RENEW && g_sound >= 0 && _wtoi(r[5].c_str()) == g_sounds[g_sound].format) g_newSound = r[6];
    if (g_job == JOB_RENEW && FormatOf(r[6]) == FormatOf(g_streams[g_stream].url)) g_newFilm = r[6];
    if (g_job != JOB_LINKS) return;
    g_length = _wtoi(r[1].c_str());
    g_live = r[2] == L"is_live";
    g_noTitle = r[4].compare(0, 15, L"youtube video #") == 0;         // yt-dlp made it up
    if (g_noTitle) FillTitle(); else g_playTitle = Plain(r[4]);
    g_playChannel = Plain(r[3]);
    if (!r[15].empty()) g_views = Short(wcstod(r[15].c_str(), NULL)) + L" views";
    if (!r[16].empty()) { g_likeCount = wcstod(r[16].c_str(), NULL); ShowRating(); }
    AddStream(r);
}

static void OnYtDlpExit() {
    if (g_job != JOB_NONE) { FinishYtDlp(); return; }
    Log(L"yt-dlp ended before it was used");
    DropYtDlp();
}

#include "mover.h"
#include "animate.h"

// ---------------------------------------------------------------- window

#include "seekbar.h"
#include "pane.h"
#include "controls.h"
#include "zoom.h"

// In full screen the controls sit in g_bar, a window of its own above the video, because
// MPlayer paints over anything that shares a window with it.
static void HoldControls(HWND parent) {
    HWND c[] = { g_back, g_pause, g_previous, g_forward, g_mute, g_early, g_late, g_seek, g_time, g_quality, g_volume, g_largeButton, g_full, g_speedList,
                 g_like, g_dislike, g_commentsButton, g_infoButton, g_downloadButton, g_subButton, g_nextButton };
    if (GetParent(c[0]) == parent) return;
    for (size_t i = 0; i < sizeof c / sizeof *c; i++) SetParent(c[i], parent);
}

static void ShowControls(bool on) {
    HWND c[] = { g_pause, g_previous, g_forward, g_mute, g_early, g_late, g_seek, g_time, g_quality, g_volume, g_largeButton, g_full, g_speedList,
                 g_like, g_dislike, g_commentsButton, g_infoButton, g_downloadButton, g_subButton, g_nextButton };
    if (!on) for (size_t i = 0; i < sizeof c / sizeof *c; i++) Show(c[i], false);
}

// The list, and what stands above it, between left and right.
static void LayoutLists(int left, int top, int right, int bottom) {
    int w = right - left, head = LayoutChannel(left, top, w);
    head += LayoutFilters(left, top + head);
    PutAt(g_codeView, left, top, w, bottom - top);
    PlaceList(g_list, left, top + head, w, bottom - top - head);
    Show(g_list, !g_playerView && !g_signing);
    Show(g_codeView, !g_playerView && g_signing);
}

// The video page, in the same place.
static void LayoutPage(int left, int top, int right, int bottom) {
    int all = right - left, side = MulDiv(all, 34, 100), edge = S(10);
    side = side > SIDE_WIDTH ? (int)SIDE_WIDTH : side < S(280) ? S(280) : side;
    bool there = g_sideMode || g_sideLeaving;
    g_sideHidden = there && all - side < S(330);
    if (!there || g_sideHidden) side = 0;
    int w = all - side - 2 * edge, head = High(16) + S(36);
    bool button = w > T(330);
    Put(g_watchHead, left + edge, top, w - (button ? T(112) : 0), head);
    Put(g_headSubscribe, left + edge + w - T(104), top + (head - S(25)) / 2, T(104), S(25), button);
    // The texts below the video keep some of the height, so with a wide window it is the height that limits the video.
    int room = bottom - top - head, texts = room * (g_smallVideo ? 50 : 27) / 100;
    if (texts < S(g_smallVideo ? 190 : 120)) texts = S(g_smallVideo ? 190 : 120);
    int high = w * 9 / 16;
    if (high > room - BAR_HEIGHT - texts) high = room - BAR_HEIGHT - texts;
    if (high < S(110)) high = S(110);
    int y = top + head;
    PutAt(g_video, left + edge, y, w, high);
    y += high;
    SetRect(&g_barAt, left + edge, y, left + edge + w, y + BAR_HEIGHT);
    LayoutBar(left + edge, y, w, false);
    y += BAR_HEIGHT + S(8);
    int end = bottom;
    HoldWriting(g_writeOpen ? g_main : g_side);
    if (g_writeOpen) end -= LayoutWriting(left + edge - S(8), w + S(16), bottom);
    HWND c[] = { g_writeText, g_write, g_send };
    for (int i = 0; i < 3; i++) Show(c[i], g_writeOpen);
    if (!g_writeOpen) Show(g_noReply, false);
    PlaceList(g_pageList, left + edge, y, w + edge - S(2), end - y > 0 ? end - y : 0);
    int x = PanelAt(right - side, side);
    if (side && g_sideLeaving) PutAt(g_side, x, top, side, bottom - top);
    else if (side) LayoutSide(x, top, side, bottom - top);
    Show(g_side, side);
}

// The large video, and full screen. What stands next to the video takes its room from it. In full screen it reaches
// down to the bottom, and the controls only cover the video, unless that would be too narrow for them.
static void LayoutLarge(int w, int h) {
    bool bars = !g_fullscreen;
    int vh = bars ? h - BAR_HEIGHT : h;
    int side = g_sideMode || g_sideLeaving ? (w / 2 < SIDE_WIDTH ? w / 2 : SIDE_WIDTH) : 0, vw = w - side;
    g_sideHidden = false;
    HoldWriting(g_side);
    if (bars) SetRect(&g_barAt, 0, vh, w, h);
    else {
        g_barWidth = vw < T(560) ? w : vw;
        PlaceBar();
    }
    PutAt(g_video, 0, 0, vw, vh);
    int sideH = !bars && vw < T(560) ? vh - BAR_HEIGHT : vh;
    if (side && g_sideLeaving) PutAt(g_side, PanelAt(vw, side), 0, side, sideH);
    else if (side) LayoutSide(PanelAt(vw, side), 0, side, sideH);
    LayoutBar(0, bars ? vh : 0, bars ? w : g_barWidth, true);
    Show(g_side, side);
}

static void Layout() {
    Sized as(WINDOW);
    CheckMovers();
    RECT rc, bar = g_barAt;
    GetClientRect(g_main, &rc);
    int w = rc.right, h = rc.bottom;
    bool bars = !g_fullscreen, tools = bars && !(g_playerView && g_bigVideo), had = g_toolsShown;
    SendMessageW(g_status, WM_SIZE, 0, 0);
    RECT rs;
    GetWindowRect(g_status, &rs);
    if (bars) h -= rs.bottom - rs.top;
    Show(g_status, bars);
    SplitStatus();

    g_toolsShown = tools;
    SetRectEmpty(&g_barAt);
    HoldControls(bars ? g_main : g_bar);
    int top = tools ? (int)TOOL_HEIGHT : 0, left = tools ? PaneWidth() : 0;
    ShowTools(tools);
    if (tools) LayoutTools(w);
    Put(g_pane, PaneX(), top, left, h - top, tools);
    if (!tools) ShowWindow(g_back, SW_SHOW);

    Show(g_video, g_playerView);
    ShowControls(g_playerView);
    LayoutLists(tools ? left : 0, TOOL_HEIGHT, w, h);
    if (!g_playerView) Show(g_side, false);
    else if (PageOn()) LayoutPage(left, top, w, h);
    else LayoutLarge(w, h);
    HWND page[] = { g_watchHead, g_pageList };
    for (int i = 0; i < 2; i++) Show(page[i], PageOn());
    if (!PageOn()) Show(g_headSubscribe, false);
    if (g_playerView) MpvFit();
    ShowWindow(g_bar, !bars && (g_barShown || g_barSlide.on) ? SW_SHOWNA : SW_HIDE);
    if (!bars && g_barShown) RedrawWindow(g_bar, NULL, NULL, RDW_INVALIDATE | RDW_ERASE | RDW_ALLCHILDREN);
    if (!Still() && (had != g_toolsShown || !EqualRect(&bar, &g_barAt))) InvalidateRect(g_main, NULL, TRUE);
}

// Full screen: the controls come up when the mouse moves near the bottom edge, and go shortly
// after it leaves. The pointer itself is hidden when it rests on a playing video.
static void CheckMouse() {
    DWORD now = GetTickCount();
    POINT p;
    GetCursorPos(&p);
    if (p.x != g_mouse.x || p.y != g_mouse.y) {
        g_mouse = p;
        g_mouseMoved = now;
        if (g_hideCursor) { g_hideCursor = false; SetCursor(LoadCursorW(NULL, (LPCWSTR)IDC_ARROW)); }
    }
    HWND at = WindowFromPoint(p);
    bool onVideo = at == g_video || at == g_subs || IsChild(g_video, at);
    if (!g_hideCursor && onVideo && g_started && !g_paused && now - g_mouseMoved > 2000) {
        g_hideCursor = true;
        SetCursor(NULL);
    }
    if (g_hideCursor && (!g_started || g_paused)) {
        g_hideCursor = false;
        g_mouseMoved = now;
        SetCursor(LoadCursorW(NULL, (LPCWSTR)IDC_ARROW));
    }

    if (!g_fullscreen) return;
    RECT rc;
    GetWindowRect(g_main, &rc);
    HWND active = GetForegroundWindow();
    bool inside = PtInRect(&rc, p) && (active == g_main || active == g_bar);
    inside = inside && p.x < rc.left + g_barWidth;
    bool onBar = g_barShown && inside && p.y >= rc.bottom - BAR_HEIGHT;
    bool coming = inside && p.y >= rc.bottom - BAR_HEIGHT - S(70) && now - g_mouseMoved < 300;
    bool busy = g_barShown && (GetCapture() || SpeedOpen() || SendMessageW(g_quality, CB_GETDROPPEDSTATE, 0, 0));
    if (onBar || coming || busy) {
        g_barSeen = now;
        if (!g_barShown) ShowBar(true);
    } else if (g_barShown && now - g_barSeen > 1200) {
        SetFocus(g_video);
        ShowBar(false);
    }
}

#include "taskbar.h"

static LRESULT CALLBACK VideoProc(HWND h, UINT m, WPARAM wp, LPARAM lp) {
    Sized as(WINDOW);
    if (m == WM_LBUTTONDOWN) SetFocus(h);
    if ((m == WM_MOUSEWHEEL || m == WM_VSCROLL) && SideScrolls(m, wp, lp)) return 0;
    if (m == WM_SETCURSOR && GetFocus() == g_sideList) SetFocus(h);        // see SideListProc
    if (m == WM_SETCURSOR && g_hideCursor) { SetCursor(NULL); return TRUE; }
    if (m == WM_LBUTTONDBLCLK) SetFullscreen(!g_fullscreen);
    return DefWindowProcW(h, m, wp, lp);
}

// Draws in memory first, so that nobody sees one color and then the next above it. A Pentium 4 draws at once.
static void PaintWhole(HDC to, void (*paint)(HDC)) {
    RECT r;
    if (OneProcessor()) { paint(to); return; }
    if (GetClipBox(to, &r) <= NULLREGION) return;
    HDC dc = CreateCompatibleDC(to);
    HBITMAP bmp = CreateCompatibleBitmap(to, r.right - r.left, r.bottom - r.top);
    if (!dc || !bmp) paint(to);
    else {
        int state = SaveDC(dc);
        SelectObject(dc, bmp);
        SetWindowOrgEx(dc, r.left, r.top, NULL);
        paint(dc);
        BitBlt(to, r.left, r.top, r.right - r.left, r.bottom - r.top, dc, r.left, r.top, SRCCOPY);
        RestoreDC(dc, state);
    }
    if (bmp) DeleteObject(bmp);
    if (dc) DeleteDC(dc);
}

static void PaintFullBar(HDC dc) {
    RECT rc = { 0, 0, g_barWidth, BAR_HEIGHT };
    PaintBar(dc, rc);
}

static LRESULT CALLBACK BarProc(HWND h, UINT m, WPARAM wp, LPARAM lp) {
    Sized as(WINDOW);
    if (LRESULT brush = ControlColor(m, wp, SHADE_FACE)) return brush;
    if (m == WM_ERASEBKGND) {
        PaintWhole((HDC)wp, PaintFullBar);
        return 1;
    }
    if (m == WM_COMMAND || m == WM_HSCROLL || m == WM_DRAWITEM) return SendMessageW(g_main, m, wp, lp);
    if (m == WM_MOUSEACTIVATE) return MA_NOACTIVATE;
    if (m == WM_CLOSE) return SendMessageW(g_main, m, 0, 0);
    return DefWindowProcW(h, m, wp, lp);
}

// For T() and High().
static void MeasureText() {
    static const wchar_t SAMPLE[] = L"Similar videos Comments Full screen Options";
    HDC dc = GetDC(NULL);
    HGDIOBJ old = SelectObject(dc, g_font);
    SIZE s;
    GetTextExtentPoint32W(dc, SAMPLE, lstrlenW(SAMPLE), &s);
    SelectObject(dc, old);
    ReleaseDC(NULL, dc);
    g_textWide = s.cx > S(XP_SAMPLE) ? MulDiv(s.cx, 1000, S(XP_SAMPLE)) : 1000;
    g_textHigh = s.cy;
}

static void CreateFonts(int which) {
    Sized as(which);
    NONCLIENTMETRICSW nm;
    nm.cbSize = sizeof nm;
    SystemParametersInfoW(SPI_GETNONCLIENTMETRICS, sizeof nm, &nm, 0);
    nm.lfMessageFont.lfHeight = MulDiv(nm.lfMessageFont.lfHeight, g_dpi, g_systemDpi);
    g_font = CreateFontIndirectW(&nm.lfMessageFont);
    MeasureText();

    nm.lfMessageFont.lfWeight = FW_BOLD;
    g_bold = CreateFontIndirectW(&nm.lfMessageFont);

    nm.lfMessageFont.lfHeight = nm.lfMessageFont.lfHeight * 3 / 2;
    g_large = CreateFontIndirectW(&nm.lfMessageFont);
    nm.lfMessageFont.lfHeight = nm.lfMessageFont.lfHeight * 5 / 2;
    g_huge = CreateFontIndirectW(&nm.lfMessageFont);
    SizeSet s = { g_dpi, g_textWide, g_textHigh, g_font, g_bold, g_large, g_huge };
    g_sizes[which] = s;
}

static BOOL CALLBACK NewFont(HWND h, LPARAM was) {
    HFONT f = (HFONT)SendMessageW(h, WM_GETFONT, 0, 0);
    if (f == ((HFONT*)was)[0]) SendMessageW(h, WM_SETFONT, (WPARAM)g_font, FALSE);
    if (f == ((HFONT*)was)[1]) SendMessageW(h, WM_SETFONT, (WPARAM)g_bold, FALSE);
    return TRUE;
}

static void RefitSoon() {
    HWND lists[] = { g_list, g_sideList, g_pageList };
    for (int i = 0; i < 3; i++) SetTimer(lists[i], TIMER_AHEAD, 10, NULL);
}

// Pictures that were made or fetched for another scaling. What is unpacked stays until there is something better, and a
// picture that is larger than needed is not fetched again.
static void FitPicture(Picture* p, int px) {
    std::string url = SizedUrl(p->url, px);
    if (url == p->url || p->state == PIC_FAILED || (p->state == PIC_HERE && PictureSize(p->url) >= PictureSize(url))) return;
    p->url = url;
    p->state = PIC_NONE;
    std::string().swap(p->data);
}

static void FitPictures() {
    Sized as(CONTENT);
    for (size_t i = 0; i < g_videos.size(); i++) {
        FitPicture(&g_videos[i].thumb, g_videos[i].isChannel ? CHANNEL_PHOTO : THUMB_W);
        if (!g_videos[i].face) FitPicture(&g_videos[i].avatar, AVATAR);
    }
    for (size_t i = 0; i < g_similar.size(); i++) FitPicture(&g_similar[i].thumb, THUMB_W);
    for (size_t i = 0; i < g_next.size(); i++) FitPicture(&g_next[i].thumb, THUMB_W);
    for (size_t i = 0; i < g_comments.size(); i++) FitPicture(&g_comments[i].photo, AVATAR);
    for (size_t i = 0; i < g_chat.size(); i++) FitPicture(&g_chat[i].photo, SMALL_AVATAR);
    for (size_t i = 0; i < g_infoOwners.size(); i++) FitPicture(&g_infoOwners[i].photo, Larger(INFO_PHOTO.normal));
}

static void SetSmallIcon() {
    // It is drawn separately, and Windows would otherwise shrink the large one.
    static HICON last;
    HICON icon = (HICON)LoadImageW(g_inst, MAKEINTRESOURCEW(APP_ICON), IMAGE_ICON, SystemSize(SM_CXSMICON), SystemSize(SM_CYSMICON), 0);
    SendMessageW(g_main, WM_SETICON, ICON_SMALL, (LPARAM)icon);
    if (last) DestroyIcon(last);
    last = icon;
}

// The window has come to a screen with another scaling, or the user has changed it in Windows, the size of the window's
// parts in the options, or the zoom.
// place: where Windows wants it to be then, or NULL if the screen is the same.
static void Rescale(int screenDpi, const RECT* place) {
    Sized as(WINDOW);
    SizeSet was[2] = { g_sizes[0], g_sizes[1] };
    g_screenDpi = screenDpi;
    SetSizes();
    bool window = g_sizes[WINDOW].dpi != was[WINDOW].dpi, content = g_sizes[CONTENT].dpi != was[CONTENT].dpi;
    // A dialog that is open can be using the last fonts.
    bool spare = g_savings.empty() && IsWindowEnabled(g_main);
    for (int i = 0; i < 2; i++) {
        if (!(i == WINDOW ? window : content)) continue;
        CreateFonts(i);
        if (i == WINDOW) {
            EnumChildWindows(g_main, NewFont, (LPARAM)&was[i].font);
            EnumChildWindows(g_bar, NewFont, (LPARAM)&was[i].font);
            SendMessageW(g_status, WM_SETFONT, (WPARAM)g_font, FALSE);    // it had one of its own
        }
        HFONT old[] = { was[i].font, was[i].bold, was[i].large, was[i].huge };
        for (int k = 0; spare && k < 4; k++) DeleteObject(old[k]);
        if (i == WINDOW) Log(L"Scaling: " + Num(MulDiv(g_sizes[i].dpi, 100, 96)) + L"%");
    }
    if (content) {
        g_refit = true;
        int now = g_sizes[CONTENT].dpi, old = was[CONTENT].dpi;
        g_scroll = MulDiv(GlideEnd(g_glide), now, old);
        g_sideScroll = MulDiv(GlideEnd(g_sideGlide), now, old);
        g_pageScroll = MulDiv(GlideEnd(g_pageGlide), now, old);
        g_lineH = g_sideMeasured = g_infoWidth = 0;
        for (size_t i = 0; i < g_comments.size(); i++) g_comments[i].lines = 0;
        for (size_t i = 0; i < g_chat.size(); i++) g_chat[i].h = 0;
    }
    if (window || content) { FitPictures(); FreeHead(); }
    if (window) {
        FreePicture(&g_photo);
        if (AccountSignedIn()) AskPhoto();
        if (place) SetSmallIcon();
    }
    if (place || (window && !IsZoomed(g_main) && !g_fullscreen)) {
        RECT r;
        if (place) r = *place; else GetWindowRect(g_main, &r);     // Windows makes it larger if it is too small now
        if (g_fullscreen) {
            MONITORINFO mi = { sizeof mi, {0,0,0,0}, {0,0,0,0}, 0 };
            if (GetMonitorInfoW(MonitorFromRect(place, MONITOR_DEFAULTTONEAREST), &mi)) r = mi.rcMonitor;
        }
        SetWindowPos(g_main, NULL, r.left, r.top, r.right - r.left, r.bottom - r.top, SWP_NOZORDER | SWP_NOACTIVATE);
    }
    if (window || place) {
        Layout();
        RedrawWindow(g_main, NULL, NULL, RDW_INVALIDATE | RDW_ERASE | RDW_ALLCHILDREN);
        if (g_barShown) RedrawWindow(g_bar, NULL, NULL, RDW_INVALIDATE | RDW_ERASE | RDW_ALLCHILDREN);
        if (g_playerView) SetTimer(g_main, TIMER_REDRAW, 700, NULL);
    }
    LayoutGrid();
    SideChanged();
    PageChanged();
}

// The colors of the windows themselves, and of all controls in them.
static void ThemeWindows(bool changed) {
    SetClassLongW(g_main, GCL_HBRBACKGROUND, (LONG)(INT_PTR)BrushOf(SHADE_PAGE));
    SetClassLongW(g_bar, GCL_HBRBACKGROUND, (LONG)(INT_PTR)BrushOf(SHADE_FACE));
    SetClassLongW(g_side, GCL_HBRBACKGROUND, (LONG)(INT_PTR)BrushOf(SHADE_PAGE));
    EnumChildWindows(g_main, ThemeControl, changed);
    EnumChildWindows(g_bar, ThemeControl, changed);
    for (size_t i = 0; i < g_savings.size(); i++) {
        EnumChildWindows(g_savings[i]->window, ThemeControl, changed);
        ThemeTitleBar(g_savings[i]->window);
        RedrawWindow(g_savings[i]->window, NULL, NULL, RDW_INVALIDATE | RDW_ERASE | RDW_ALLCHILDREN);
    }
    ThemeTitleBar(g_main);
}

// Changes the colors if the options or Windows say so.
static void ApplyTheme() {
    g_themeDue = false;
    int was = g_skin;
    if (WantSkin() == was) return;
    PickTheme();
    Log(Str(L"Colors: ") + Look().name);
    // The round corners of the pictures have the color of what is behind them.
    FreePictures();
    for (size_t i = 0; i < g_next.size(); i++) FreePicture(&g_next[i].thumb);
    for (size_t i = 0; i < g_comments.size(); i++) FreePicture(&g_comments[i].photo);
    for (size_t i = 0; i < g_chat.size(); i++) FreePicture(&g_chat[i].photo);
    FreeOwnerPhotos();
    FreeHead();
    FreePicture(&g_photo);
    ThemeWindows(was == SKIN_ZUNE || g_dark);
    MakePlayOn();
    Layout();                          // puts it in its place
    RedrawWindow(g_main, NULL, NULL, RDW_INVALIDATE | RDW_ERASE | RDW_FRAME | RDW_ALLCHILDREN);
    RedrawWindow(g_bar, NULL, NULL, RDW_INVALIDATE | RDW_ERASE | RDW_FRAME | RDW_ALLCHILDREN);
    if (g_playerView) SetTimer(g_main, TIMER_REDRAW, 700, NULL);
}

static void CreateControls() {
    CreateFonts(WINDOW);
    CreateFonts(CONTENT);
    g_back = Child(L"BUTTON", L"Back", WS_TABSTOP, IDC_BACK);
    g_home = Child(L"BUTTON", L"Home", WS_TABSTOP, IDC_HOME);
    g_query = Child(L"EDIT", L"", WS_TABSTOP | ES_AUTOHSCROLL, IDC_QUERY, WS_EX_CLIENTEDGE);
    SendMessageW(g_query, EM_LIMITTEXT, 300, 0);
    g_search = Child(L"BUTTON", L"Search", WS_TABSTOP | BS_DEFPUSHBUTTON, IDC_SEARCH);
    CreateFind();
    CreateFilters();
    g_account = Child(L"TxpAccount", L"", 0, IDC_ACCOUNT);
    g_signButton = Child(L"BUTTON", L"Sign in", WS_TABSTOP, IDC_SIGNIN);
    g_options = Child(L"BUTTON", L"Options", WS_TABSTOP, IDC_OPTIONS);
    ReadOptions();
    g_codeView = Child(L"TxpCode", L"", 0, IDC_CODE);
    CreatePane();
    g_list = Child(L"TxpGrid", L"", WS_TABSTOP | WS_VSCROLL, IDC_LIST);
    g_video = Child(L"TxpVideo", L"", WS_CLIPCHILDREN, 0);
    g_bar = CreateWindowExW(WS_EX_TOOLWINDOW, L"TxpBar", L"", WS_POPUP | WS_CLIPCHILDREN, 0, 0, 10, BAR_HEIGHT, g_main, NULL, g_inst, NULL);
    g_subs = CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE, L"TxpSubs", L"", WS_POPUP, 0, 0, 10, 10, g_main, NULL, g_inst, NULL);
    g_pause = Child(L"BUTTON", L"Pause", WS_TABSTOP, IDC_PAUSE);
    g_seek = Child(TRACKBAR_CLASSW, L"", TBS_HORZ | TBS_NOTICKS, IDC_SEEK);
    g_seekProc = (WNDPROC)(INT_PTR)SetWindowLongW(g_seek, GWL_WNDPROC, (LONG)(INT_PTR)SeekProc);
    g_quality = Child(L"COMBOBOX", L"", CBS_DROPDOWNLIST | WS_VSCROLL, IDC_QUALITY);
    g_volume = Child(TRACKBAR_CLASSW, L"", TBS_HORZ | TBS_NOTICKS, IDC_VOLUME);
    SendMessageW(g_volume, TBM_SETRANGE, FALSE, MAKELPARAM(0, 100));
    SendMessageW(g_volume, TBM_SETPOS, TRUE, _wtoi(Ini(L"Playback", L"Volume", L"80").c_str()));
    g_full = Child(L"BUTTON", L"Full screen", WS_TABSTOP, IDC_FULL);
    CreateSpeed();
    CreateSide();
    g_subButton = Child(L"BUTTON", L"Subtitles", WS_TABSTOP | WS_DISABLED, IDC_SUBTITLES);
    CreateBar();
    DressButtons(g_main);
    DressBar();
    g_status = CreateWindowExW(0, STATUSCLASSNAMEW, L"", WS_CHILD | WS_VISIBLE | SBARS_SIZEGRIP, 0, 0, 0, 0,
                               g_main, (HMENU)IDC_STATUS, g_inst, NULL);
    if (g_dpi != g_systemDpi) SendMessageW(g_status, WM_SETFONT, (WPARAM)g_font, FALSE);
}

static LRESULT CALLBACK MainProc(HWND h, UINT m, WPARAM wp, LPARAM lp) {
    Sized as(WINDOW);
    if (LRESULT brush = ControlColor(m, wp, SHADE_PAGE)) return brush;
    if (m == WM_CTLCOLORSTATIC && (HWND)lp == g_writeText) { SetBkColor((HDC)wp, ColorOf(SHADE_PAGE)); return (LRESULT)BrushOf(SHADE_PAGE); }
    if (m == g_toolbarMessage && m) { ToolbarSays((int)wp, lp); return 0; }
    switch (m) {
    case WM_CREATE:
        g_main = h;
        ReadZoom();
        ReadScale(h);
        PickTheme();
        CreateControls();
        ThemeWindows(false);
        SetTimer(h, TIMER_TICK, 1000, NULL);
        return 0;
    case WM_SIZE:
        if (wp != SIZE_MINIMIZED) Layout();
        HideSuggestions();
        if (g_ringShown) RingTick();
        if (g_subsUp) SubsTick();
        return 0;
    case WM_MOVE:
        HideSuggestions();
        if (g_ringShown) RingTick();
        if (g_subsUp) SubsTick();
        return 0;
    case 0x02E0:                       // WM_DPICHANGED, from Windows 10 on
        Rescale(HIWORD(wp), (const RECT*)lp);
        return 0;
    case WM_THEMECHANGED:              // on Windows XP, perhaps another color of Luna
    case WM_SETTINGCHANGE:             // Windows sends several of these at once, so the clock deals with them
        g_themeDue = true;
        break;
    case WM_GETMINMAXINFO:
        if (!g_fullscreen) {
            ((MINMAXINFO*)lp)->ptMinTrackSize.x = T(LEAST_WIDE) + S(16);
            ((MINMAXINFO*)lp)->ptMinTrackSize.y = S(400);
        }
        return 0;
    case WM_COMMAND:
        if (SpeedCommand(wp)) return 0;
        if (lp && SearchCommand(LOWORD(wp), HIWORD(wp))) return 0;
        if (HIWORD(wp) == BN_CLICKED && SideCommand(LOWORD(wp))) return 0;
        if (HIWORD(wp) == BN_CLICKED && FindCommand(LOWORD(wp))) return 0;
        if (HIWORD(wp) == BN_CLICKED && PageCommand(LOWORD(wp))) return 0;
        switch (LOWORD(wp)) {
        case IDC_HOME: NavSound(); LeaveVideo(); OpenHome(); return 0;
        case IDC_SEARCH: Search(); return 0;
        case IDC_SIGNIN: PressSignIn(); return 0;
        case IDC_BACK:
            if (!g_playerView) { GoBack(); SetFocus(g_list); return 0; }
            NavSound();
            BackToResults(L"");
            return 0;
        case IDC_OPTIONS: OpenOptions(); return 0;
        case IDC_PAUSE: TogglePause(); SetFocus(g_video); return 0;
        case IDC_QUALITY:
            if (HIWORD(wp) == CBN_SELENDOK) ChangeQuality();
            if (HIWORD(wp) == CBN_CLOSEUP) SetFocus(g_video);
            return 0;
        case IDC_DOWNLOAD:
            if (g_live) Status(L"This video is live. It can be downloaded once it is over.");
            else SaveVideo(g_playId, g_playTitle);
            return 0;
        case IDC_SUBTITLES: PressSubs(); SetFocus(g_video); return 0;
        case IDC_FULL: SetFullscreen(!g_fullscreen); SetFocus(g_video); return 0;
        }
        break;
    case WM_HSCROLL:
        if ((HWND)lp == g_volume) SetVolume((int)SendMessageW(g_volume, TBM_GETPOS, 0, 0));
        if ((HWND)lp == g_seek) {
            int code = LOWORD(wp);
            if (code == TB_THUMBTRACK) { g_dragging = true; return 0; }
            if (code == TB_ENDTRACK) { g_dragging = false; SetFocus(g_video); return 0; }
            g_dragging = false;
            SeekTo((int)SendMessageW(g_seek, TBM_GETPOS, 0, 0));
        }
        return 0;
    case WM_DRAWITEM:
        if (((const DRAWITEMSTRUCT*)lp)->hwndItem == g_status) { DrawZoom(((const DRAWITEMSTRUCT*)lp)->hDC); return TRUE; }
        return DrawButton((const DRAWITEMSTRUCT*)lp);
    case WM_NOTIFY: {
        const NMHDR* n = (const NMHDR*)lp;
        if (n->hwndFrom == g_status && (n->code == (UINT)NM_CLICK || n->code == (UINT)NM_DBLCLK)) { PressZoom(); return TRUE; }
        break; }
    case WM_SETCURSOR:
        if ((HWND)wp == g_status) ZoomHot();
        break;
    case WM_FRAME: OnFrame(); return 0;
    case WM_MOUSEWHEEL: case WM_VSCROLL:
        if (SideScrolls(m, wp, lp)) return 0;
        break;
    case WM_UNPACKED: OnUnpacked((Unpacking*)lp); return 0;
    case WM_ERASEBKGND:
        PaintWhole((HDC)wp, PaintMain);
        return 1;
    case WM_TIMER:
        if (wp == TIMER_REDRAW) {
            KillTimer(h, TIMER_REDRAW);
            // Where Windows composes the windows, a player cannot leave anything on the others.
            if (GlassOn()) { RedrawWindow(g_video, NULL, NULL, RDW_INVALIDATE | RDW_ERASE); return 0; }
            RedrawWindow(h, NULL, NULL, RDW_INVALIDATE | RDW_ERASE | RDW_ALLCHILDREN);
            if (g_barShown) RedrawWindow(g_bar, NULL, NULL, RDW_INVALIDATE | RDW_ERASE | RDW_ALLCHILDREN);
            return 0;
        }
        if (wp == TIMER_POLL) { Poll(); return 0; }
        if (SearchTimer(wp)) return 0;
        if (wp == TIMER_ZOOM) { ZoomTimer(); return 0; }
        if (wp == TIMER_ZOOM_DONE) { ZoomDone(); return 0; }
        if (wp == TIMER_ZOOM_HOT) { ZoomHot(); return 0; }
        if (wp == TIMER_SKIP) { SkipTimer(); return 0; }
        if (wp == TIMER_MOUSE) { CheckMouse(); AskTime(); RingTick(); SubsTick(); MediaTick(); return 0; }
        if (g_signing) TickCode();
        PaneCheck();
        SideTick();
        QueueTick();
        ExtrasTick();
        HistoryTick();
        UpdateTick();
        SoundEndTick();
        SeekBarTick();
        TellToolbar();
        // Not while a small window is open, because its controls were made for the other theme.
        if (g_themeDue && IsWindowEnabled(h)) ApplyTheme();
        if (!g_busyText.empty())
            Status(g_busyText + L"... " + Num((GetTickCount() - g_busySince) / 1000) + L" s");
        AskTime();
        return 0;
    case WM_MEDIA: MediaCommand((int)wp); return 0;
    case WM_HOTKEY: OnMediaKey((int)wp); return 0;
    case WM_APPCOMMAND:
        if (OnAppCommand(lp)) return TRUE;
        break;
    case WM_FETCHED:
        OnFetched((Fetch*)lp);
        return 0;
    case WM_SUGGESTED:
        OnSuggested((Suggested*)lp);
        return 0;
    case WM_RELAY_LOG:
        Log(FromUtf8(*(std::string*)lp));
        delete (std::string*)lp;
        return 0;
    case WM_UPDATE:
        OnUpdate((int)wp, lp != 0);
        return 0;
    case WM_SOUND_READY:
        if ((int)wp == g_soundSerial) OnSoundReady((int)lp);
        return 0;
    case WM_FILM_REFUSED:
        if ((int)wp == g_filmSerial) OnFilmRefused((int)lp);
        return 0;
    case WM_SAVING_LINE:
        if (Saving* s = SavingOf((int)wp)) OnSavingLine(s, *(std::string*)lp);
        delete (std::string*)lp;
        return 0;
    case WM_SAVING_EXIT:
        if (Saving* s = SavingOf((int)wp)) OnSavingExit(s);
        return 0;
    case WM_YTDLP_LINE:
        if ((int)wp == g_ytSerial) OnYtDlpLine(*(std::string*)lp);
        delete (std::string*)lp;
        return 0;
    case WM_YTDLP_EXIT:
        if ((int)wp == g_ytSerial) OnYtDlpExit();
        return 0;
    case WM_PLAYER_LINE:
        if ((int)wp == g_playerSerial) OnPlayerLine(*(std::string*)lp);
        delete (std::string*)lp;
        return 0;
    case WM_PLAYER_EXIT:
        if ((int)wp == g_playerSerial) OnPlayerExit();
        return 0;
    case WM_CLOSE:
        if (!MayEnd()) return 0;
        break;
    case WM_DESTROY:
        ZoomDone();
        EndFade();
        CloseBox();
        TellToolbar(true, true);
        EndSavings();
        WritePrivateProfileStringW(L"Playback", L"Volume",
            Num(g_loud && !SendMessageW(g_volume, TBM_GETPOS, 0, 0) ? g_loud : (int)SendMessageW(g_volume, TBM_GETPOS, 0, 0)).c_str(), g_ini.c_str());
        SaveFaces();
        DropYtDlp();
        FinishHistory();               // also stops the player
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(h, m, wp, lp);
}

static bool HandleKey(const MSG& msg) {
    if (msg.message != WM_KEYDOWN) return false;
    HWND f = GetFocus();
    if (!g_playerView) {
        if (FilterOpen()) return false;
        if (SearchKey(msg.wParam, f)) return true;
        if (msg.wParam == VK_ESCAPE && g_signing) { CancelSignIn(); return true; }
        if (FindKey(msg.wParam, f)) return true;
        if (msg.wParam == VK_ESCAPE && g_feed != FETCH_NONE) { CancelFeed(); Status(L"Cancelled"); return true; }
        if (msg.wParam == VK_ESCAPE && g_job != JOB_NONE && g_job != JOB_RENEW) { DropYtDlp(); Status(L"Cancelled"); WarmYtDlp(false); return true; }
        if (msg.wParam != VK_RETURN) return false;
        if (f == g_pane) return PaneKey(VK_RETURN);
        if (FindDressed(f)) return false;      // a button takes it itself
        if (f == g_list) PlaySelected(); else Search();
        return true;
    }
    if (f == g_query) {
        if (SearchKey(msg.wParam, f)) return true;
        if (msg.wParam == VK_RETURN) Search();
        else if (msg.wParam == VK_ESCAPE) SetFocus(g_video);
        else return false;
        return true;
    }
    if (f == g_pane && (msg.wParam == VK_UP || msg.wParam == VK_DOWN || msg.wParam == VK_RETURN || msg.wParam == VK_SPACE)) return PaneKey(msg.wParam);
    if (f == g_write && PageOn() && msg.wParam == VK_ESCAPE) { OpenWriting(false); return true; }
    if (f == g_chatWrite && msg.wParam == VK_RETURN) { SendChat(); return true; }
    if (f == g_write || f == g_chatWrite) {        // all other keys are for the text
        if (msg.wParam != VK_ESCAPE) return false;
        SetFocus(g_video);
        return true;
    }
    if (SpeedOpen() || SendMessageW(g_quality, CB_GETDROPPEDSTATE, 0, 0)) return false;
    if (SpeedKey(msg.wParam)) return true;
    int vol = (int)SendMessageW(g_volume, TBM_GETPOS, 0, 0);
    switch (msg.wParam) {
    case VK_ESCAPE:
        if (g_fullscreen || g_fading) SetFullscreen(false);
        else if (g_sideMode && !PageOn()) OpenSide(g_sideMode);     // closes it
        else { NavSound(); BackToResults(L""); }
        return true;
    case VK_SPACE:
        if (f != g_video && f != g_sideList && f != g_pageList) return false;   // let a focused button take it
        TogglePause();
        return true;
    case VK_LEFT:  SeekTo(g_pos - 10); return true;
    case VK_RIGHT: SeekTo(g_pos + 10); return true;
    case VK_HOME:  SeekTo(0); return true;
    case VK_UP:    SetVolume(vol + 5); return true;
    case VK_DOWN:  SetVolume(vol - 5); return true;
    case VK_PRIOR: case VK_NEXT:
        if (PageOn() || g_sideMode) SendMessageW(PageOn() ? g_pageList : g_sideList, WM_VSCROLL, msg.wParam == VK_PRIOR ? SB_PAGEUP : SB_PAGEDOWN, 0);
        return true;
    case 'T':      SetBigVideo(!g_bigVideo); return true;
    case 'C':      ToggleSubs(); return true;
    case 'F':      SetFullscreen(!g_fullscreen); return true;
    case 'N':      PressNext(); return true;
    }
    return false;
}

static Str RegText(const wchar_t* key, const wchar_t* name) {
    HKEY k;
    wchar_t b[256];
    DWORD n = sizeof b - 4, type = 0;
    ZeroMemory(b, sizeof b);
    if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, key, 0, KEY_READ, &k) != ERROR_SUCCESS) return L"unknown";
    LONG e = RegQueryValueExW(k, name, NULL, &type, (BYTE*)b, &n);
    RegCloseKey(k);
    if (e != ERROR_SUCCESS || (type != REG_SZ && type != REG_MULTI_SZ)) return L"unknown";
    Str s = b;
    size_t p = s.find_first_not_of(L' ');
    return p == Str::npos ? Str(L"unknown") : s.substr(p);
}

// One log per run, named after the PC and the time, starting with what kind of PC it is.
static void StartLog() {
    wchar_t pc[MAX_COMPUTERNAME_LENGTH + 1] = L"PC", when[32];
    DWORD n = MAX_COMPUTERNAME_LENGTH + 1;
    GetComputerNameW(pc, &n);
    SYSTEMTIME t;
    GetLocalTime(&t);
    wsprintfW(when, L"%04d-%02d-%02d_%02d-%02d-%02d", t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute, t.wSecond);
    CreateDirectoryW((g_dir + L"logs").c_str(), NULL);
    g_log = g_dir + L"logs\\" + pc + L"_" + when + L".log";

    OSVERSIONINFOW os;
    ReadWindows(&os);
    SYSTEM_INFO si;
    GetSystemInfo(&si);
    MEMORYSTATUS ms;
    GlobalMemoryStatus(&ms);
    const wchar_t* cpu = L"HARDWARE\\DESCRIPTION\\System\\CentralProcessor\\0";
    Log(L"TubeXPerience " + OwnVersion());
    Log(Str(L"PC:       ") + pc);
    Log(L"Windows:  " + Num(os.dwMajorVersion) + L"." + Num(os.dwMinorVersion) + L"." +
        Num(os.dwBuildNumber & 0xFFFF) + L" " + os.szCSDVersion);
    Log(L"CPU:      " + RegText(cpu, L"ProcessorNameString") + L", " + Num(si.dwNumberOfProcessors) + L" threads" +
        (IsProcessorFeaturePresent(PF_XMMI64_INSTRUCTIONS_AVAILABLE) ? L", SSE2" : L", no SSE2") +
        (IsProcessorFeaturePresent(PF_SSE3_INSTRUCTIONS_AVAILABLE) ? L", SSE3" : L""));
    Log(L"Memory:   " + Num((int)(ms.dwTotalPhys >> 20)) + L" MB, " + Num((int)(ms.dwAvailPhys >> 20)) + L" MB free");
    DISPLAY_DEVICEW dd;
    for (DWORD i = 0; ; i++) {
        ZeroMemory(&dd, sizeof dd);
        dd.cb = sizeof dd;
        if (!EnumDisplayDevicesW(NULL, i, &dd, 0)) break;
        if (dd.StateFlags & DISPLAY_DEVICE_ATTACHED_TO_DESKTOP) {
            Log(Str(L"Graphics: ") + dd.DeviceString);
            if (g_card.empty()) g_card = dd.DeviceString;
            while (!g_card.empty() && g_card[g_card.size() - 1] == L' ') g_card.erase(g_card.size() - 1);
        }
    }
    HDC dc = GetDC(NULL);
    Log(L"Screen:   " + Num(GetDeviceCaps(dc, HORZRES)) + L"x" + Num(GetDeviceCaps(dc, VERTRES)) + L", " +
        Num(GetDeviceCaps(dc, BITSPIXEL) * GetDeviceCaps(dc, PLANES)) + L"-bit");
    ReleaseDC(NULL, dc);
    Log(L"BIOS:     " + RegText(L"HARDWARE\\DESCRIPTION\\System", L"SystemBiosVersion"));
    bool net = g_dir.compare(0, 2, L"\\\\") == 0 || GetDriveTypeW(g_dir.substr(0, 3).c_str()) == DRIVE_REMOTE;
    ULARGE_INTEGER avail;
    avail.QuadPart = 0;
    GetDiskFreeSpaceExW(g_dir.c_str(), &avail, NULL, NULL);
    Log(Str(L"Folder:   on a ") + (net ? L"network" : L"local") + L" drive, " + Num((int)(avail.QuadPart >> 20)) + L" MB free");
}

int WINAPI wWinMain(HINSTANCE inst, HINSTANCE, LPWSTR said, int show) {
    g_inst = inst;
    InitializeCriticalSection(&g_startLock);
    InitializeCriticalSection(&g_mpvLock);
    wchar_t path[MAX_PATH];
    GetModuleFileNameW(NULL, path, MAX_PATH);
    g_dir = path;
    g_dir.erase(g_dir.find_last_of(L'\\') + 1);
    g_ini = g_dir + L"TubeXPerience.ini";
    g_toolbarMessage = RegisterWindowMessageW(TOOLBAR_MESSAGE);
    if (!lstrcmpiW(said, L"/removetoolbar")) { UninstallToolbar(); return 0; }
    StartLog();
    ReadPicture();
    WatchForCrashes();

    INITCOMMONCONTROLSEX ic = { sizeof ic, ICC_BAR_CLASSES | ICC_PROGRESS_CLASS | ICC_LISTVIEW_CLASSES | ICC_STANDARD_CLASSES };
    InitCommonControlsEx(&ic);
    WNDCLASSW wc;
    ZeroMemory(&wc, sizeof wc);
    wc.hInstance = inst;
    wc.hCursor = LoadCursorW(NULL, (LPCWSTR)IDC_ARROW);
    wc.lpfnWndProc = VideoProc;
    wc.lpszClassName = L"TxpVideo";
    wc.style = CS_DBLCLKS;
    wc.hbrBackground = (HBRUSH)GetStockObject(BLACK_BRUSH);
    RegisterClassW(&wc);
    wc.lpfnWndProc = SubsProc;
    wc.lpszClassName = L"TxpSubs";
    RegisterClassW(&wc);
    wc.lpfnWndProc = SeekTipProc;
    wc.lpszClassName = L"TxpSeekTip";
    RegisterClassW(&wc);
    wc.lpfnWndProc = GridProc;
    wc.lpszClassName = L"TxpGrid";
    wc.style = 0;
    wc.hbrBackground = NULL;
    RegisterClassW(&wc);
    wc.lpfnWndProc = FadeProc;
    wc.lpszClassName = L"TxpFade";
    RegisterClassW(&wc);
    wc.lpfnWndProc = AccountProc;
    wc.lpszClassName = L"TxpAccount";
    RegisterClassW(&wc);
    wc.lpfnWndProc = CodeProc;
    wc.lpszClassName = L"TxpCode";
    RegisterClassW(&wc);
    wc.lpfnWndProc = BarProc;
    wc.lpszClassName = L"TxpBar";
    wc.style = 0;
    wc.hbrBackground = (HBRUSH)(COLOR_BTNFACE + 1);
    RegisterClassW(&wc);
    RegisterSuggest();
    wc.lpfnWndProc = MainProc;
    wc.lpszClassName = L"TubeXPerience";
    wc.style = 0;
    wc.hbrBackground = (HBRUSH)(COLOR_BTNFACE + 1);
    wc.hIcon = LoadIconW(inst, MAKEINTRESOURCEW(APP_ICON));
    RegisterClassW(&wc);

    Gdiplus::GdiplusStartupInput gi;
    ULONG_PTR gdiplus;
    Gdiplus::GdiplusStartup(&gdiplus, &gi, NULL);
    StartFetching();

    CreateWindowExW(0, L"TubeXPerience", L"TubeXPerience", WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN,
                    CW_USEDEFAULT, CW_USEDEFAULT, 1024, 700, NULL, NULL, inst, NULL);
    if (!g_main) return 1;
    g_relay = FromUtf8(RelayStart(g_main, WM_RELAY_LOG));
    if (g_relay.empty()) Log(L"No local port, MPlayer gets everything by itself");
    // Three videos fit next to each other in 1024 pixels, so a small screen is used in full.
    RECT wa;
    SystemParametersInfoW(SPI_GETWORKAREA, 0, &wa, 0);
    if (wa.right - wa.left <= S(1024) && show == SW_SHOWNORMAL) show = SW_SHOWMAXIMIZED;
    if (g_dpi != 96) {                 // only now is it known on which screen the window is
        MONITORINFO mi = { sizeof mi, {0,0,0,0}, {0,0,0,0}, 0 };
        if (GetMonitorInfoW(MonitorFromWindow(g_main, MONITOR_DEFAULTTONEAREST), &mi)) wa = mi.rcWork;
        RECT r;
        GetWindowRect(g_main, &r);
        int w = S(1024), h = S(700);
        if (w > wa.right - wa.left) w = wa.right - wa.left;
        if (h > wa.bottom - wa.top) h = wa.bottom - wa.top;
        int x = r.left + w > wa.right ? wa.right - w : r.left, y = r.top + h > wa.bottom ? wa.bottom - h : r.top;
        SetWindowPos(g_main, NULL, x, y, w, h, SWP_NOZORDER | SWP_NOACTIVATE);
    }
    Log(L"Scaling: " + Num(MulDiv(g_dpi, 100, 96)) + L"%");
    SetSmallIcon();
    ShowWindow(g_main, show);
    SetFocus(g_query);
    PrepareOpus();
    AccountLoad();
    WebsiteLoad();
    LoadFaces();
    LoadPositions();
    Log(AccountSignedIn() ? L"Signed in" : L"Not signed in");
    OpenHome();
    if (AccountSignedIn()) { ShowAccount(); WhenTokenReady(WAIT_CHANNELS); }
    WarmYtDlp(false);
    DropOldSelf();
    StartUpdates();
    StartToolbar();

    MSG msg;
    while (GetMessageW(&msg, NULL, 0, 0) > 0) {
        if (SavingMessage(&msg)) continue;
        if (ZoomMessage(msg)) continue;
        if (msg.message == WM_MOUSEWHEEL && PaneScrolls(msg.wParam, msg.lParam)) continue;
        if (msg.message == WM_MOUSEWHEEL && !g_playerView) { SendMessageW(g_list, WM_MOUSEWHEEL, msg.wParam, msg.lParam); continue; }
        if (msg.message == WM_MOUSEWHEEL && SideScrolls(msg.message, msg.wParam, msg.lParam)) continue;
        if (HandleKey(msg)) continue;
        if (IsDialogMessageW(g_main, &msg)) continue;
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    return 0;
}
