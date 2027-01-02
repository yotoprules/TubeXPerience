// The channel pictures of the signed-in start page. Included once, by main.cpp.
// The TV app's tiles name the channel but have no picture of it. So each channel is asked for the
// address of its picture, once, in about 220 bytes. The address is remembered for later runs.

struct Face {
    std::string id;                // the channel, or ? and a video if the tile did not name the channel
    std::string owner;             // for a video: its channel, once that is known
    std::string url, data;         // data: the small JPEG, shared by all videos of the channel
    int day;                       // when the address was asked for
    int tries;
    int list;                      // the list on screen when it failed. The next list asks again.
    PictureState state;            // of the address: PIC_ASKED while on its way
};
enum { FACE_DAYS = 30, MOST_FACES = 1500, FACE_FAILURES = 6 };
static std::vector<Face> g_faces;  // only ever gets longer, so a number stays valid
static bool g_facesNew;            // there is something to save
static int g_faceFailures;         // in a row
static int g_faceList;             // the list on screen when these were counted

static int Today() {
    FILETIME t;
    GetSystemTimeAsFileTime(&t);
    return (int)((((ULONGLONG)t.dwHighDateTime << 32) | t.dwLowDateTime) / 864000000000ULL);
}

static Str FaceFile() {
    wchar_t p[MAX_PATH];
    if (SHGetFolderPathW(NULL, CSIDL_APPDATA, NULL, 0, p) != S_OK) return Str();
    CreateDirectoryW((Str(p) + L"\\TubeXPerience").c_str(), NULL);
    return Str(p) + L"\\TubeXPerience\\channel-pictures.txt";
}

static int FindFace(const std::string& id) {
    for (size_t i = 0; i < g_faces.size(); i++) if (g_faces[i].id == id) return (int)i;
    Face f;
    f.id = id;
    f.day = f.tries = f.list = 0;
    f.state = PIC_NONE;
    g_faces.push_back(f);
    return (int)g_faces.size() - 1;
}

// One line for each channel: its number, the day, the address.
static void LoadFaces() {
    HANDLE h = CreateFileW(FaceFile().c_str(), GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
    if (h == INVALID_HANDLE_VALUE) return;
    DWORD size = GetFileSize(h, NULL), n = 0;
    std::string s(size < (1 << 20) ? size : 0, 0);
    if (!s.empty() && !ReadFile(h, &s[0], (DWORD)s.size(), &n, NULL)) n = 0;
    CloseHandle(h);
    s.resize(n);
    int today = Today();
    for (size_t p = 0, e; (e = s.find('\n', p)) != std::string::npos; p = e + 1) {
        size_t a = s.find(' ', p), b = a < e ? s.find(' ', a + 1) : std::string::npos;
        if (b == std::string::npos || b > e || s.compare(b + 1, 8, "https://") != 0) continue;
        int day = atoi(s.c_str() + a + 1), old = today - day;
        // Channels change their pictures now and then. A clock that was set back also counts as old.
        if (old < 0 || old > FACE_DAYS || g_faces.size() >= MOST_FACES) continue;
        Face f;
        f.id = s.substr(p, a - p);
        f.url = s.substr(b + 1, e - b - 1);
        f.day = day;
        f.tries = f.list = 0;
        f.state = PIC_HERE;
        g_faces.push_back(f);
    }
}

static void SaveFaces() {
    if (!g_facesNew) return;
    std::string s;
    int left = MOST_FACES;
    for (size_t i = g_faces.size(); i-- > 0 && left; ) {           // the newest first
        const Face& f = g_faces[i];
        if (f.state != PIC_HERE || f.id[0] == '?') continue;
        s += f.id + " " + ToUtf8(Num(f.day)) + " " + f.url + "\n";
        left--;
    }
    Str name = FaceFile(), fresh = name + L".new";
    HANDLE h = CreateFileW(fresh.c_str(), GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, 0, NULL);
    if (h == INVALID_HANDLE_VALUE) return;
    DWORD n = 0;
    bool ok = WriteFile(h, s.data(), (DWORD)s.size(), &n, NULL) && n == s.size();
    CloseHandle(h);
    if (ok) MoveFileExW(fresh.c_str(), name.c_str(), MOVEFILE_REPLACE_EXISTING);
    g_facesNew = false;
}

static std::string FaceKey(const Video& v) { return v.channelId.empty() ? "?" + ToUtf8(v.id) : v.channelId; }

static void AskFace(int i) {
    Face& face = g_faces[i];
    Fetch* f = new Fetch;
    f->kind = FETCH_FACE;
    f->list = 0;
    f->item = i;
    f->host = "youtubei.googleapis.com";
    bool video = face.id[0] == '?';
    f->path = video ? "/youtubei/v1/next?prettyPrint=false" : "/youtubei/v1/browse?prettyPrint=false";
    // Says nothing about who is asking. The website's kind of answer is the shortest.
    f->json = "{\"context\":{\"client\":{\"clientName\":\"WEB\",\"clientVersion\":\"2.20260708.00.00\",\"hl\":\"en\","
        "\"gl\":\"" + Country() + "\"}},\"" + (video ? "videoId\":\"" + face.id.substr(1) : "browseId\":\"" + face.id) + "\"}";
    f->headers = video ? "X-Goog-FieldMask: contents.twoColumnWatchNextResults.results.results.contents."
        "videoSecondaryInfoRenderer.owner.videoOwnerRenderer.thumbnail.thumbnails.url," + std::string(OWNER_MASK) + "\r\n" :
        std::string("X-Goog-FieldMask: metadata.channelMetadataRenderer.avatar.thumbnails.url\r\n");
    face.state = PIC_ASKED;
    Ask(f, false);
}

// Gets the picture of video i one step further. True if its address is known and it is to be fetched now.
static bool ReadyFace(int i) {
    Sized as(CONTENT);
    Video& v = g_videos[i];
    int n = FindFace(FaceKey(v));
    if (!g_faces[n].owner.empty()) {
        // The video was in an earlier list too, and it is known whose it is.
        v.channelId = g_faces[n].owner;
        n = FindFace(v.channelId);
    }
    Face& face = g_faces[n];
    if (!face.data.empty()) {
        v.avatar.data = face.data;
        v.avatar.state = PIC_HERE;
        if (!g_smooth) RedrawItem(i);  // else it is unpacked first, see WantPictures
        return false;
    }
    // YouTube refuses now and then. A new list, such as after a click on Home, is a new chance.
    if (g_faceList != g_listSerial) { g_faceList = g_listSerial; g_faceFailures = 0; }
    if (face.state == PIC_FAILED && face.list != g_listSerial) { face.state = PIC_NONE; face.tries = 0; }
    if (face.state == PIC_NONE && g_faceFailures < FACE_FAILURES) AskFace(n);
    if (face.state != PIC_HERE) return false;
    // Another video of the same channel may be fetching it already.
    for (size_t k = 0; k < g_videos.size(); k++)
        if (g_videos[k].face && g_videos[k].avatar.state == PIC_ASKED && FaceKey(g_videos[k]) == face.id) return false;
    v.avatar.url = SizedUrl(face.url, AVATAR);        // it can come from a run with another scaling
    return true;
}

static void OnFace(Fetch* f) {
    Sized as(CONTENT);
    int n = f->item;
    std::string id = f->ok && g_faces[n].id[0] == '?' ? ReadOwnerId(f->body) : std::string();
    if (!id.empty()) {
        // Now it is known whose video it is, also for the menu. From here on the picture belongs to the channel.
        Str video = FromUtf8(g_faces[n].id.substr(1));
        for (size_t i = 0; i < g_videos.size(); i++)
            if (g_videos[i].id == video && g_videos[i].channelId.empty()) g_videos[i].channelId = id;
        g_faces[n].owner = id;
        g_faces[n].state = PIC_NONE;
        n = FindFace(id);
        // A video of several channels comes without a picture. Then the channel is asked for it.
        if (g_faces[n].state != PIC_NONE || !strstr(f->body.c_str(), "\"thumbnails\":")) { g_faceFailures = 0; WantPictures(); return; }
    }
    Face& face = g_faces[n];
    const char* p = strstr(f->body.c_str(), "\"thumbnails\":");
    std::string url = f->ok && p ? JsonString(JsonGet(JsonFirst(p + 13), "url")) : std::string();
    size_t host = url.find('/', 8);
    if (url.compare(0, 8, "https://") == 0 && host != std::string::npos) {
        url = SizedUrl(url, AVATAR);
        // The same pictures are on both servers, and there already is a connection to this one.
        if (url.compare(0, host, "https://yt3.googleusercontent.com") == 0) url = "https://yt3.ggpht.com" + url.substr(host);
        face.url = url;
        face.day = Today();
        face.state = PIC_HERE;
        g_facesNew = true;
        g_faceFailures = 0;
    } else {
        face.state = !f->ok && ++face.tries < 2 ? PIC_NONE : PIC_FAILED;
        face.list = g_listSerial;
        if (!f->ok) g_faceFailures++;
        static int logged;
        if (logged++ < 5) Log(L"Channel picture: " + FromUtf8(f->ok ? "none in the answer, " + JsonShape(f->body) : f->error));
        if (g_faceFailures == FACE_FAILURES) Log(L"No more channel pictures are asked for in this list");
    }
    WantPictures();
}

// The picture itself has arrived, or not.
static void OnFacePicture(const Video& v, bool ok) {
    int n = FindFace(FaceKey(v));
    if (ok) { g_faces[n].data = v.avatar.data; WantPictures(); return; }
    // Perhaps the channel has a new one. The next list asks for its address again.
    if (v.avatar.state == PIC_FAILED && g_faces[n].state == PIC_HERE) {
        g_faces[n].state = PIC_FAILED;
        g_faces[n].list = g_listSerial;
        g_facesNew = true;
    }
}
