// mpv, the player for 64-bit Windows 10 and 11. Included once, by main.cpp.
//
// MPlayer, which plays on older ones, can only decode on the processor, and only H.264 well. updates.h fetches the
// one that this Windows needs. mpv plays in the same window, with sound and video from the same relay. If it is
// not there or does not work, and MPlayer is there, that one plays the video as H.264.
//
// We talk to it over a pipe, in lines of JSON. What it says is passed to the window as MPlayer would say it,
// so that the rest of the program does not have to know which of the two is playing.

static bool g_mpv;                     // the player that runs now is mpv
static bool g_mpvFailed;               // it could not play this video
static Str g_hardware;                 // how it decodes on the graphics card, empty if it does not
static CRITICAL_SECTION g_mpvLock;     // for these two
static HANDLE g_mpvPipe;
static int g_mpvSerial;                // the player at the other end

enum { MPV_START_MS = 30000, ASK_TIME = 1, ASK_HARDWARE = 2, ASK_BUFFER = 3 };

static bool MpvPossible() { return WindowsVersion() >= 0x0A00 && NativeMachine() == IMAGE_FILE_MACHINE_AMD64; }

static std::vector<Str> MpvGuesses() { return std::vector<Str>(1, g_dir + L"mpv\\mpv.exe"); }

static Str MpvHere() { return MpvPossible() ? ToolHere(L"Mpv", MpvGuesses()) : Str(); }

// mpv can repeat a warning with every picture. Each line goes into the log once for each video.
static bool MpvNews(const Str& s) {
    static std::vector<Str> said;
    static int serial;
    if (serial != g_playerSerial) { serial = g_playerSerial; said.clear(); }
    for (size_t i = 0; i < said.size(); i++) if (said[i] == s) return false;
    if (said.size() >= 200) return false;
    said.push_back(s);
    return true;
}

// For the video that is being played: where it is, or empty if it must be MPlayer.
static Str MpvToUse() { return g_mpvFailed || (g_held & 8) ? Str() : MpvHere(); }

static void MpvSend(const std::string& json) {
    std::string line = json + "\n";
    EnterCriticalSection(&g_mpvLock);
    if (g_mpvPipe && g_mpvSerial == g_playerSerial) {
        OVERLAPPED o;
        DWORD n;
        ZeroMemory(&o, sizeof o);
        o.hEvent = CreateEventW(NULL, TRUE, FALSE, NULL);
        // The pipe takes a line at once, unless mpv is stuck. That must not freeze our window.
        if (!WriteFile(g_mpvPipe, line.data(), (DWORD)line.size(), NULL, &o) && GetLastError() == ERROR_IO_PENDING) {
            if (WaitForSingleObject(o.hEvent, 200) != WAIT_OBJECT_0) CancelIo(g_mpvPipe);
            GetOverlappedResult(g_mpvPipe, &o, &n, TRUE);
        }
        CloseHandle(o.hEvent);
    }
    LeaveCriticalSection(&g_mpvLock);
}

// mpv has a window of its own inside g_video. It is meant to follow that one's size, but we do not rely on it.
static void MpvFit() {
    HWND w = g_mpv ? GetWindow(g_video, GW_CHILD) : NULL;
    RECT r;
    GetClientRect(g_video, &r);
    if (w) SetWindowPos(w, NULL, 0, 0, r.right, r.bottom, SWP_NOZORDER | SWP_NOACTIVATE | SWP_ASYNCWINDOWPOS);
}

static void MpvPost(int serial, const std::string& s) {
    std::string* m = new std::string(s);
    if (!PostMessageW(g_main, WM_PLAYER_LINE, serial, (LPARAM)m)) delete m;
}

static void MpvLine(int serial, const std::string& line, bool* playing) {
    const char *p = line.c_str(), *id = JsonGet(p, "request_id"), *data = JsonGet(p, "data");
    if (data && JsonString(JsonGet(p, "name")) == "core-idle") {
        if (!*playing && *data == 'f') {
            *playing = true;
            MpvPost(serial, "Starting playback...");
        }
        MpvPost(serial, *data == 'f' ? "MPV_RUNS" : "MPV_IDLE");
    }
    if (!id) return;
    std::string value = data && *data != 'n' ? *data == '"' ? JsonString(data) : std::string(data, JsonSkip(data) - data) : std::string();
    if (atoi(id) == ASK_TIME) MpvPost(serial, value.empty() ? "ANS_ERROR" : "ANS_time_pos=" + value);
    if (atoi(id) == ASK_BUFFER) MpvPost(serial, "ANS_buffer=" + value);
    if (atoi(id) == ASK_HARDWARE) MpvPost(serial, "ANS_hardware=" + (value == "no" ? std::string() : value));
}

struct MpvLink { int serial; Str name; };

static DWORD WINAPI MpvThread(void* p) {
    MpvLink* l = (MpvLink*)p;
    HANDLE h = INVALID_HANDLE_VALUE;
    DWORD since = GetTickCount();
    while (h == INVALID_HANDLE_VALUE && l->serial == g_playerSerial && GetTickCount() - since < MPV_START_MS) {
        h = CreateFileW(l->name.c_str(), GENERIC_READ | GENERIC_WRITE, 0, NULL, OPEN_EXISTING,
                        FILE_FLAG_OVERLAPPED | SECURITY_SQOS_PRESENT | SECURITY_IDENTIFICATION, NULL);
        if (h == INVALID_HANDLE_VALUE) Sleep(30);
    }
    if (h == INVALID_HANDLE_VALUE) { MpvPost(l->serial, "MPV_SILENT"); delete l; return 0; }
    EnterCriticalSection(&g_mpvLock);
    g_mpvPipe = h;
    g_mpvSerial = l->serial;
    LeaveCriticalSection(&g_mpvLock);
    // It tells this when it changes, and what it is right now, in case the video began before we were here.
    MpvSend("{\"command\":[\"observe_property\",1,\"core-idle\"]}");
    std::string line;
    bool playing = false;
    char b[4096];
    OVERLAPPED o;
    ZeroMemory(&o, sizeof o);
    o.hEvent = CreateEventW(NULL, TRUE, FALSE, NULL);
    for (;;) {
        DWORD n = 0;
        ResetEvent(o.hEvent);
        if (!ReadFile(h, b, sizeof b, NULL, &o) && GetLastError() != ERROR_IO_PENDING) break;
        if (!GetOverlappedResult(h, &o, &n, TRUE) || !n) break;
        for (DWORD i = 0; i < n; i++) {
            if (b[i] != '\n') { line += b[i]; continue; }
            MpvLine(l->serial, line, &playing);
            line.clear();
        }
    }
    EnterCriticalSection(&g_mpvLock);
    if (g_mpvPipe == h) g_mpvPipe = NULL;
    LeaveCriticalSection(&g_mpvLock);
    CloseHandle(h);
    CloseHandle(o.hEvent);
    delete l;
    return 0;
}

static Str MpvPipeName() { return L"\\\\.\\pipe\\TubeXPerience-" + Num((int)GetCurrentProcessId()) + L"-" + Num(g_playerSerial); }

static void MpvConnect() {
    MpvLink* l = new MpvLink;
    l->serial = g_playerSerial;
    l->name = MpvPipeName();
    HANDLE th = CreateThread(NULL, 0, MpvThread, l, 0, NULL);
    if (th) CloseHandle(th); else delete l;
}

// It would show itself in the media box of Windows, next to us, see media.h. Versions before 0.40 don't know the option.
static Str FileVersion(const Str& path);       // see updates.h
static const wchar_t* MpvNoBox(const Str& exe) {
    Str v = FileVersion(exe);
    int part[2] = { 0, 0 };
    size_t p = v.find_first_of(L"0123456789");
    if (p != Str::npos) { part[0] = _wtoi(v.c_str() + p); p = v.find(L'.', p); }
    if (p != Str::npos) part[1] = _wtoi(v.c_str() + p + 1);
    return part[0] || part[1] >= 40 ? L" --media-controls=no" : L"";
}

// On Intel's graphics, Windows can give the video a layer of its own in the picture of the monitor, and then the rest of
// the window may scroll badly, although all of our steps are in time. Without "flip" the video is a part of the window.
static const wchar_t* MpvLayer() {
    return g_card.find(L"Intel") != Str::npos ? L"--d3d11-flip=no " : L"";
}

static Str MpvOptions() {
    // Less work for the graphics card, which also has to show the window while it scrolls. It cannot be seen.
    return Str(L"--cscale=bilinear --sigmoid-upscaling=no --linear-downscaling=no --hdr-compute-peak=no ") + MpvLayer() + Ini(L"Playback", L"MpvOptions", L"--hwdec=auto-safe") + (OptionOn(L"GraphicsCard") ? L"" : L" --hwdec=no") +
        // The sound of a live video may begin with a later piece than the picture. Their own times tell.
        (g_live ? L" --rebase-start-time=no" : L"") +
        L" --no-config --load-scripts=no --ytdl=no --idle=no --keep-open=no --osc=no --osd-level=0 --input-default-bindings=no"
        L" --input-vo-keyboard=no --input-cursor=no --input-terminal=no --terminal=yes --term-status-msg= --msg-color=no"
        L" --cache=yes --demuxer-max-bytes=64MiB --demuxer-max-back-bytes=16MiB --demuxer-lavf-o=extension_picky=0"
        L" --volume-max=100 --input-ipc-server=" + MpvPipeName();
}

// Takes the few commands that we give to MPlayer.
static void MpvCommand(const Str& s) {
    size_t at;
    if (s == L"pause") MpvSend(std::string("{\"command\":[\"set_property\",\"pause\",") + (g_paused ? "true]}" : "false]}"));
    else if (s == L"quit") MpvSend("{\"command\":[\"quit\"]}");
    else if (s.find(L"get_property time_pos") != Str::npos) MpvSend("{\"command\":[\"get_property\",\"time-pos\"],\"request_id\":" + ToUtf8(Num(ASK_TIME)) + "}");
    else if (s == L"hardware") MpvSend("{\"command\":[\"get_property\",\"hwdec-current\"],\"request_id\":" + ToUtf8(Num(ASK_HARDWARE)) + "}");
    else if (s == L"buffer") MpvSend("{\"command\":[\"get_property\",\"demuxer-cache-time\"],\"request_id\":" + ToUtf8(Num(ASK_BUFFER)) + "}");
    else if ((at = s.find(L"seek ")) != Str::npos)
        MpvSend("{\"command\":[\"seek\"," + ToUtf8(s.substr(at + 5, s.find(L' ', at + 5) - at - 5)) + ",\"absolute+exact\"]}");
    else if (s.compare(0, 6, L"speed ") == 0) MpvSend("{\"command\":[\"set_property\",\"speed\"," + ToUtf8(s.substr(6)) + "]}");
    else if ((at = s.find(L"volume ")) != Str::npos)
        MpvSend("{\"command\":[\"set_property\",\"volume\"," + ToUtf8(Num(_wtoi(s.c_str() + at + 7))) + "]}");
}
