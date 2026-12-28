// The keyboard's media keys, and the media box of Windows. Part of the window, included once, by main.cpp.
//
// Windows 8.1 and newer show what is playing in a box, when a media key is pressed or the volume is changed,
// and on the lock screen. Windows sends the media keys to the program that played last, wherever the keyboard is,
// so there we only have to listen to the box. Older versions have no such box. There the keys are asked for while a
// video is open. Those that another program has asked for before stay with that one.
//
// The box belongs to the Windows Runtime, which XP does not have. So nothing of it is linked, and the few parts
// that we need are described here, in the order in which Windows has them.

enum { MEDIA_TOGGLE = 1, MEDIA_PLAY, MEDIA_PAUSE, MEDIA_STOP, MEDIA_NEXT, MEDIA_PREVIOUS };

// Also for other parts of the program. From another thread: PostMessage(g_main, WM_MEDIA, what, 0).
static void MediaCommand(int what) {
    if (!g_playerView) return;
    bool stands = g_paused || g_ended;
    switch (what) {
    case MEDIA_TOGGLE: TogglePause(); break;
    case MEDIA_PLAY: if (stands) TogglePause(); break;
    case MEDIA_PAUSE: case MEDIA_STOP: if (!stands) TogglePause(); break;
    case MEDIA_NEXT: PressNext(); break;
    case MEDIA_PREVIOUS: PressPrevious(); break;
    }
}

// ---------------------------------------------------------------- the box

typedef void* WinText;                 // HSTRING
enum { BOX_PLAYING = 3, BOX_PAUSED = 4, BOX_MUSIC = 1 };

#define UNUSED(n) virtual HRESULT WINAPI Unused##n() = 0;
struct WinObject : IUnknown { UNUSED(A) UNUSED(B) UNUSED(C) };         // IInspectable

struct MusicLines : WinObject {        // IMusicDisplayProperties
    UNUSED(1)
    virtual HRESULT WINAPI SetTitle(WinText) = 0;
    UNUSED(2) UNUSED(3) UNUSED(4)
    virtual HRESULT WINAPI SetArtist(WinText) = 0;
};

struct BoxDisplay : WinObject {        // ISystemMediaTransportControlsDisplayUpdater
    UNUSED(1)
    virtual HRESULT WINAPI SetType(int) = 0;
    UNUSED(2) UNUSED(3) UNUSED(4)
    virtual HRESULT WINAPI SetThumbnail(IUnknown*) = 0;
    virtual HRESULT WINAPI GetMusic(MusicLines**) = 0;
    UNUSED(5) UNUSED(6) UNUSED(7)
    virtual HRESULT WINAPI ClearAll() = 0;
    virtual HRESULT WINAPI Update() = 0;
};

struct MediaBox : WinObject {          // ISystemMediaTransportControls
    UNUSED(1)
    virtual HRESULT WINAPI SetStatus(int) = 0;
    virtual HRESULT WINAPI GetDisplay(BoxDisplay**) = 0;
    UNUSED(2) UNUSED(3)
    virtual HRESULT WINAPI Enable(BYTE) = 0;
    UNUSED(4)
    virtual HRESULT WINAPI EnablePlay(BYTE) = 0;
    UNUSED(5)
    virtual HRESULT WINAPI EnableStop(BYTE) = 0;
    UNUSED(6)
    virtual HRESULT WINAPI EnablePause(BYTE) = 0;
    UNUSED(7) UNUSED(8) UNUSED(9) UNUSED(10) UNUSED(11) UNUSED(12) UNUSED(13)
    virtual HRESULT WINAPI EnablePrevious(BYTE) = 0;
    UNUSED(14)
    virtual HRESULT WINAPI EnableNext(BYTE) = 0;
    UNUSED(15) UNUSED(16) UNUSED(17) UNUSED(18)
    virtual HRESULT WINAPI OnButton(IUnknown*, INT64* token) = 0;
};

struct BoxOfWindow : WinObject { virtual HRESULT WINAPI GetForWindow(HWND, REFIID, void**) = 0; };      // ISystemMediaTransportControlsInterop
struct PressedButton : WinObject { virtual HRESULT WINAPI GetButton(int*) = 0; };       // ISystemMediaTransportControlsButtonPressedEventArgs
struct PictureMaker : WinObject {      // IRandomAccessStreamReferenceStatics
    UNUSED(1) UNUSED(2)
    virtual HRESULT WINAPI FromStream(IUnknown*, IUnknown**) = 0;
};
#undef UNUSED

static const GUID ID_UNKNOWN = { 0, 0, 0, { 0xc0, 0, 0, 0, 0, 0, 0, 0x46 } };
static const GUID ID_BOX = { 0x99fa3ff4, 0x1742, 0x42a6, { 0x90, 0x2e, 0x08, 0x7d, 0x41, 0xf9, 0x65, 0xec } };
static const GUID ID_BOX_OF_WINDOW = { 0xddb0472d, 0xc911, 0x4a1f, { 0x86, 0xd9, 0xdc, 0x3d, 0x71, 0xa9, 0x5f, 0x5a } };
static const GUID ID_BUTTON_HANDLER = { 0x0557e996, 0x7b23, 0x5bae, { 0xaa, 0x81, 0xea, 0x0d, 0x67, 0x11, 0x43, 0xa4 } };
static const GUID ID_PICTURE_MAKER = { 0x857309dc, 0x3fbf, 0x4e7d, { 0x98, 0x6f, 0xef, 0x3b, 0x1a, 0x07, 0xa9, 0x64 } };
static const GUID ID_STREAM = { 0x905a0fe1, 0xbc53, 0x11df, { 0x8c, 0x49, 0x00, 0x1e, 0x4f, 0xc6, 0x86, 0xda } };
static const GUID ID_ANY_THREAD = { 0x94ea2b94, 0xe9cc, 0x49e0, { 0xc0, 0xff, 0xee, 0x64, 0xca, 0x8f, 0x5b, 0x90 } };

// Windows calls this on a thread of its own when a button of the box or a media key is pressed.
struct ButtonHandler : IUnknown {
    HRESULT WINAPI QueryInterface(REFIID id, void** p) {
        bool ours = IsEqualGUID(id, ID_UNKNOWN) || IsEqualGUID(id, ID_BUTTON_HANDLER) || IsEqualGUID(id, ID_ANY_THREAD);
        *p = ours ? this : NULL;
        return ours ? S_OK : E_NOINTERFACE;
    }
    ULONG WINAPI AddRef() { return 2; }                // there is one, and it stays
    ULONG WINAPI Release() { return 1; }
    virtual HRESULT WINAPI Invoke(IUnknown*, PressedButton* pressed) {
        static const BYTE WHAT[] = { MEDIA_PLAY, MEDIA_PAUSE, MEDIA_STOP, 0, 0, 0, MEDIA_NEXT, MEDIA_PREVIOUS };
        int b = -1;
        if (pressed && SUCCEEDED(pressed->GetButton(&b)) && b >= 0 && b < (int)sizeof WHAT && WHAT[b]) PostMessageW(g_main, WM_MEDIA, WHAT[b], 0);
        return S_OK;
    }
};

static MediaBox* g_box;
static BoxDisplay* g_boxDisplay;
static HRESULT (WINAPI *g_makeText)(const wchar_t*, UINT32, WinText*);
static HRESULT (WINAPI *g_freeText)(WinText);
static HRESULT (WINAPI *g_getFactory)(WinText, REFIID, void**);
static std::string g_poster;           // the picture of the video, as a JPEG
static Str g_posterId;                 // the video that it was asked for

static HRESULT Factory(const wchar_t* name, REFIID id, void** p) {
    WinText t = NULL;
    HRESULT r = g_makeText(name, lstrlenW(name), &t);
    if (SUCCEEDED(r)) r = g_getFactory(t, id, p);
    g_freeText(t);
    return r;
}

// Only when the first video is played, so that the program starts as fast as before.
static bool OpenBox() {
    static bool tried;
    if (tried) return g_box != NULL;
    tried = true;
    if (WindowsVersion() < 0x0603) return false;
    HMODULE m = LoadLibraryW(L"combase.dll");
    HRESULT (WINAPI *init)(int) = m ? (HRESULT (WINAPI*)(int))(void*)GetProcAddress(m, "RoInitialize") : NULL;
    g_makeText = Newer<HRESULT (WINAPI*)(const wchar_t*, UINT32, WinText*)>(L"combase.dll", "WindowsCreateString");
    g_freeText = Newer<HRESULT (WINAPI*)(WinText)>(L"combase.dll", "WindowsDeleteString");
    g_getFactory = Newer<HRESULT (WINAPI*)(WinText, REFIID, void**)>(L"combase.dll", "RoGetActivationFactory");
    HRESULT r = E_NOTIMPL;
    if (init && g_makeText && g_freeText && g_getFactory) {
        init(0);                       // for one thread, as the folder window of the options wants it too
        BoxOfWindow* maker = NULL;
        r = Factory(L"Windows.Media.SystemMediaTransportControls", ID_BOX_OF_WINDOW, (void**)&maker);
        if (SUCCEEDED(r)) { r = maker->GetForWindow(g_main, ID_BOX, (void**)&g_box); maker->Release(); }
        if (SUCCEEDED(r)) r = g_box->GetDisplay(&g_boxDisplay);
        static ButtonHandler handler;
        INT64 token;
        if (SUCCEEDED(r)) r = g_box->OnButton(&handler, &token);
        if (FAILED(r) && g_box) { g_box->Enable(FALSE); g_box->Release(); g_box = NULL; }
    }
    if (!g_box) { Log(L"No media box: " + Num((int)r)); return false; }
    g_box->EnablePlay(TRUE);
    g_box->EnablePause(TRUE);
    g_box->EnableStop(TRUE);
    Log(L"The video is shown in the media box of Windows");
    return true;
}

static void SetPoster() {
    HRESULT (WINAPI *wrap)(IStream*, int, REFIID, void**) = NULL;
    if (HMODULE m = LoadLibraryW(L"shcore.dll")) wrap = (HRESULT (WINAPI*)(IStream*, int, REFIID, void**))(void*)GetProcAddress(m, "CreateRandomAccessStreamOverStream");
    HGLOBAL mem = wrap && !g_poster.empty() ? GlobalAlloc(GMEM_MOVEABLE, g_poster.size()) : NULL;
    IStream* plain = NULL;
    IUnknown *stream = NULL, *picture = NULL;
    PictureMaker* maker = NULL;
    if (mem) {
        memcpy(GlobalLock(mem), g_poster.data(), g_poster.size());
        GlobalUnlock(mem);
        if (CreateStreamOnHGlobal(mem, TRUE, &plain) != S_OK) GlobalFree(mem);
    }
    if (plain && SUCCEEDED(wrap(plain, 0, ID_STREAM, (void**)&stream)) &&
        SUCCEEDED(Factory(L"Windows.Storage.Streams.RandomAccessStreamReference", ID_PICTURE_MAKER, (void**)&maker)))
        maker->FromStream(stream, &picture);
    if (picture) g_boxDisplay->SetThumbnail(picture);
    if (picture) picture->Release();
    if (maker) maker->Release();
    if (stream) stream->Release();
    if (plain) plain->Release();
}

static void AskPoster() {
    g_poster.clear();
    g_posterId = g_playId;
    Fetch* f = new Fetch;
    f->kind = FETCH_POSTER;
    f->list = f->item = 0;
    f->host = "i.ytimg.com";
    f->path = "/vi/" + ToUtf8(g_playId) + "/mqdefault.jpg";
    Ask(f, false);
}

static void DescribeVideo(const Str& title, const Str& channel) {
    g_boxDisplay->ClearAll();
    g_boxDisplay->SetType(BOX_MUSIC);  // as browsers do it. For videos, the box can leave out the second line
    MusicLines* lines = NULL;
    if (SUCCEEDED(g_boxDisplay->GetMusic(&lines)) && lines) {
        WinText a = NULL, b = NULL;
        g_makeText(title.c_str(), (UINT32)title.size(), &a);
        g_makeText(channel.c_str(), (UINT32)channel.size(), &b);
        lines->SetTitle(a);
        lines->SetArtist(b);
        g_freeText(a);
        g_freeText(b);
        lines->Release();
    }
    SetPoster();
    g_boxDisplay->Update();
}

static Str ChannelPlaying() {
    if (!g_playChannel.empty() || !g_watchHere || g_watch.owners.empty()) return g_playChannel;
    return Plain(FromUtf8(g_watch.owners[0].name));
}

// Tells the box what has changed.
static void FillBox() {
    static bool shown;
    static int status, next, previous;
    static Str title, channel;
    static size_t poster;
    if (!g_playerView) {
        if (!shown) return;
        shown = false;
        g_poster.clear();
        g_posterId.clear();
        g_boxDisplay->ClearAll();
        g_boxDisplay->Update();
        g_box->Enable(FALSE);
        return;
    }
    if (g_posterId != g_playId) AskPoster();
    // While a video loads it counts as playing, so that the box does not go away between two videos.
    int nowStatus = g_paused || g_ended ? BOX_PAUSED : BOX_PLAYING, nowNext = HasNext(), nowPrevious = HasPrevious();
    Str nowChannel = ChannelPlaying();
    if (!shown) {
        g_box->Enable(TRUE);
        status = next = previous = -1;
        title.clear();
    }
    if (nowNext != next) g_box->EnableNext((BYTE)(next = nowNext));
    if (nowPrevious != previous) g_box->EnablePrevious((BYTE)(previous = nowPrevious));
    if (nowStatus != status) g_box->SetStatus(status = nowStatus);
    if (!shown || title != g_playTitle || channel != nowChannel || poster != g_poster.size()) {
        title = g_playTitle;
        channel = nowChannel;
        poster = g_poster.size();
        DescribeVideo(title, channel);
    }
    shown = true;
}

static void OnPoster(Fetch* f) {
    if (!f->ok || f->path != "/vi/" + ToUtf8(g_posterId) + "/mqdefault.jpg") return;
    g_poster.swap(f->body);
}

static void CloseBox() { if (g_box) g_box->Enable(FALSE); }

// ---------------------------------------------------------------- the keys, where there is no box

struct MediaKey { int key, command, what; };           // what Windows calls it, as a key and as a command
static const MediaKey MEDIA_KEYS[] = {
    { VK_MEDIA_PLAY_PAUSE, APPCOMMAND_MEDIA_PLAY_PAUSE, MEDIA_TOGGLE }, { VK_MEDIA_STOP, APPCOMMAND_MEDIA_STOP, MEDIA_STOP },
    { VK_MEDIA_NEXT_TRACK, APPCOMMAND_MEDIA_NEXTTRACK, MEDIA_NEXT }, { VK_MEDIA_PREV_TRACK, APPCOMMAND_MEDIA_PREVIOUSTRACK, MEDIA_PREVIOUS },
    { 0, 46 /* APPCOMMAND_MEDIA_PLAY */, MEDIA_PLAY }, { 0, 47 /* APPCOMMAND_MEDIA_PAUSE */, MEDIA_PAUSE },
};
enum { MEDIA_KEY_COUNT = sizeof MEDIA_KEYS / sizeof *MEDIA_KEYS, REPEATS_WITHIN = 1100, SAME_PRESS = 400 };
static bool g_mediaKeys;               // they have been asked for
static int g_mediaKeyDown;             // the one that is being held down
static DWORD g_mediaKeyAt;

static void AskKeys(bool on) {
    if (on == g_mediaKeys) return;
    g_mediaKeys = on;
    int got = 0;
    for (int i = 0; i < MEDIA_KEY_COUNT; i++) if (int key = MEDIA_KEYS[i].key) {
        if (on) got += RegisterHotKey(g_main, key, 0, key) != 0; else UnregisterHotKey(g_main, key);
    }
    static bool said;
    if (on && !said) { said = true; Log(Num(got) + L" of 4 media keys are free for us"); }
}

// A key that is held down comes again and again, and XP has no way to ask for it only once.
static void OnMediaKey(int key) {
    DWORD now = GetTickCount();
    bool again = key == g_mediaKeyDown && now - g_mediaKeyAt < REPEATS_WITHIN;
    g_mediaKeyDown = key;
    g_mediaKeyAt = now;
    for (int i = 0; i < MEDIA_KEY_COUNT && !again; i++) if (MEDIA_KEYS[i].key == key) MediaCommand(MEDIA_KEYS[i].what);
}

// The same as a command to the window in front, also from remote controls. Returns whether it was for us.
static bool OnAppCommand(LPARAM lp) {
    if (!g_playerView || g_box) return false;          // Windows passes it on to the box
    int command = GET_APPCOMMAND_LPARAM(lp);
    for (int i = 0; i < MEDIA_KEY_COUNT; i++) if (MEDIA_KEYS[i].command == command) {
        // Some keyboards could send both.
        if (!g_mediaKeyAt || GetTickCount() - g_mediaKeyAt > SAME_PRESS) MediaCommand(MEDIA_KEYS[i].what);
        return true;
    }
    return false;
}

// Called ten times a second while a video is open, and when it is left.
static void MediaTick() {
    if (g_playerView ? OpenBox() : g_box != NULL) { FillBox(); return; }
    AskKeys(g_playerView);
    if (g_mediaKeyDown && !(GetAsyncKeyState(g_mediaKeyDown) & 0x8000)) g_mediaKeyDown = 0;
}
