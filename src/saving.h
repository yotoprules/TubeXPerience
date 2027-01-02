// Downloading videos into files, each in a small window of its own. Included once, by main.cpp.
//
// The window first asks yt-dlp what YouTube has of the video, and then shows it to choose from. yt-dlp also does the
// downloading. YouTube has picture and sound as two files, and join.exe, see join.c, makes one of them. Both run below
// normal priority, so that a video can go on playing, and in a folder that is deleted when it is over.
//
// Several of these windows can be open at once. The main window stays as it is, and playing knows nothing of this.

enum { IDC_KEEP_KIND = 700, IDC_KEEP_SIZE, IDC_KEEP_CODEC, IDC_KEEP_SOUND, IDC_KEEP_TYPE, IDC_KEEP_FOLDER, IDC_KEEP_BROWSE,
       IDC_KEEP_DEFAULT, IDC_KEEP_TEXT, IDC_KEEP_BAR, IDC_KEEP_TITLE };
enum SavingStage { SAVING_ASKS, SAVING_CHOICE, SAVING_LOADS, SAVING_JOINS, SAVING_DONE, SAVING_FAILED };
enum SavingKind { KIND_BOTH, KIND_VIDEO, KIND_SOUND };
enum { SAVING_TRIES = 3, MP3_KBITS = 192 };          // the second as in join.c

struct Film { Str id, name; int height, fps; wchar_t codec; bool pieces; double bytes; };      // codec: h, v or a. pieces: over HLS
struct Track { Str id; bool opus; double kbits, bytes; };

// What can be made. join: what join.exe calls it.
struct FileType { const wchar_t *text, *end, *join; };
static const FileType FILE_TYPES[] = {
    { L"MP4", L".mp4", L"mp4" }, { L"MKV", L".mkv", L"matroska" }, { L"WebM", L".webm", L"webm" },
    { L"MP3 (converted, 192 kbit/s)", L".mp3", L"mp3" }, { L"OPUS", L".opus", L"opus" },
    { L"M4A (AAC)", L".m4a", L"ipod" }, { L"AAC", L".aac", L"adts" } };
enum { TYPE_MP4, TYPE_MKV, TYPE_WEBM, TYPE_MP3, TYPE_OPUS, TYPE_M4A, TYPE_AAC, TYPE_COUNT };

struct Saving {
    int serial;                        // of the program that is running for it
    HWND window;
    SavingStage stage;
    Str id, title, channel;
    Via via;                           // who YouTube is asked as, see restricted.h
    bool keyWait, ageLimit, live;
    bool helperWait;                   // starts over when the helpers are there
    Str error;
    int length, tries;
    std::vector<Film> films;
    std::vector<Track> tracks;
    HANDLE job, proc;
    // What was picked.
    SavingKind kind;
    int film, track, type;             // the first two are -1 if there is none
    bool typePicked;                   // by the user, in this window
    Str folder, temp, file;            // temp: the folder for what is not finished
    double done[2], all[2];            // bytes of picture and sound
    int bar;
};
static std::vector<Saving*> g_savings;
static int g_savingSerial;

static void ShowSaving(Saving* s);
static void PickDefaults(Saving* s);

static Saving* SavingOf(HWND window) {
    for (size_t i = 0; i < g_savings.size(); i++) if (g_savings[i]->window == window) return g_savings[i];
    return NULL;
}

static Saving* SavingOf(int serial) {
    for (size_t i = 0; i < g_savings.size(); i++) if (g_savings[i]->serial == serial) return g_savings[i];
    return NULL;
}

// Whether a program is at work for one of them, or will be.
static int SavingsRunning() {
    int n = 0;
    for (size_t i = 0; i < g_savings.size(); i++) n += g_savings[i]->stage == SAVING_LOADS || g_savings[i]->stage == SAVING_JOINS;
    return n;
}

static bool SavingUsesYtDlp() {
    for (size_t i = 0; i < g_savings.size(); i++) if (g_savings[i]->stage == SAVING_ASKS || g_savings[i]->stage == SAVING_LOADS) return true;
    return false;
}

static void SavingText(Saving* s, const Str& text) { SetDlgItemTextW(s->window, IDC_KEEP_TEXT, text.c_str()); }

static void SavingBar(Saving* s, int percent) {
    if (percent == s->bar) return;
    s->bar = percent;
    HWND bar = GetDlgItem(s->window, IDC_KEEP_BAR);
    ShowWindow(bar, percent < 0 ? SW_HIDE : SW_SHOW);
    if (percent >= 0) SendMessageW(bar, PBM_SETPOS, percent, 0);
    SetWindowTextW(s->window, ((percent < 0 ? Str(L"Download") : Num(percent) + L"%") + L" - " + s->title).c_str());
}

// ---------------------------------------------------------------- the folder

static Str Megabytes(double bytes) {
    double mb = bytes / (1 << 20);
    if (mb >= 1000) return Num((int)(mb / 1024)) + L"." + Num((int)(mb * 10 / 1024) % 10) + L" GB";
    return mb >= 10 ? Num((int)(mb + .5)) + L" MB" : Num((int)mb) + L"." + Num((int)(mb * 10) % 10) + L" MB";
}

static bool IsFolder(const Str& p) {
    DWORD a = GetFileAttributesW(p.c_str());
    return a != INVALID_FILE_ATTRIBUTES && (a & FILE_ATTRIBUTE_DIRECTORY);
}

// A name for a file, made of the title of the video. most: characters that there is room for.
static Str FileName(const Str& title, size_t most) {
    Str r;
    for (size_t i = 0; i < title.size(); i++) {
        wchar_t c = title[i];
        if (c == L':' || c == L'|' || c == L'/' || c == L'\\') r += L'-';
        else if (c == L'"') r += L'\'';
        else if (c >= 32 && c != L'<' && c != L'>' && c != L'?' && c != L'*') r += c;
    }
    if (r.size() > most) r.resize(most);
    if (!r.empty() && r[r.size() - 1] >= 0xD800 && r[r.size() - 1] < 0xDC00) r.resize(r.size() - 1);      // half a character
    while (!r.empty() && (r[r.size() - 1] == L' ' || r[r.size() - 1] == L'.')) r.resize(r.size() - 1);
    while (!r.empty() && r[0] == L' ') r.erase(0, 1);
    // Names of devices, which Windows does not take for files.
    static const wchar_t* devices[] = { L"CON", L"PRN", L"AUX", L"NUL", L"COM", L"LPT" };
    Str base = r.substr(0, r.find(L'.'));
    for (int i = 0; i < 6; i++)
        if (!lstrcmpiW(base.substr(0, 3).c_str(), devices[i]) && (i < 4 ? base.size() == 3 : base.size() == 4)) r = L"_" + r;
    return r.empty() ? Str(L"Video") : r;
}

// path plus end, or with a number in between if that is there already.
static Str FreeName(const Str& path, const Str& end) {
    for (int i = 1; ; i++) {
        Str p = path + (i > 1 ? L" (" + Num(i) + L")" : Str()) + end;
        if (GetFileAttributesW(p.c_str()) == INVALID_FILE_ATTRIBUTES) return p;
    }
}

// ---------------------------------------------------------------- the programs

static void StopSaving(Saving* s) {
    s->serial = 0;
    s->keyWait = false;
    if (s->job) { TerminateJobObject(s->job, 0); CloseHandle(s->job); s->job = NULL; }
    if (s->proc) { WaitForSingleObject(s->proc, 3000); CloseHandle(s->proc); s->proc = NULL; }       // its files are free then
    if (!s->temp.empty()) { DeleteTree(s->temp); s->temp.clear(); }
}

static void SavingFailed(Saving* s, const Str& why) {
    Log(L"Download: " + why);
    StopSaving(s);
    s->stage = SAVING_FAILED;
    ShowSaving(s);
    SavingText(s, why);
}

static HANDLE NewQuietJob() {
    HANDLE j = CreateJobObjectW(NULL, NULL);
    JOBOBJECT_EXTENDED_LIMIT_INFORMATION li;
    ZeroMemory(&li, sizeof li);
    li.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE | JOB_OBJECT_LIMIT_PRIORITY_CLASS;
    li.BasicLimitInformation.PriorityClass = BELOW_NORMAL_PRIORITY_CLASS;
    if (j) SetInformationJobObject(j, JobObjectExtendedLimitInformation, &li, sizeof li);
    return j;
}

static bool RunForSaving(Saving* s, const Str& cmd, const Str& dir, const std::string& in) {
    if (s->job) CloseHandle(s->job);
    if (s->proc) CloseHandle(s->proc);
    s->proc = NULL;
    s->job = NewQuietJob();
    HANDLE out, to = NULL;
    DWORD err, n = 0;
    Log(cmd);
    if (!Start(cmd, dir, s->job, &out, in.empty() ? NULL : &to, &s->proc, &err)) {
        SavingFailed(s, L"A program that is needed did not start: " + LastErrorText(err));
        return false;
    }
    if (to) {
        if (!WriteFile(to, in.data(), (DWORD)in.size(), &n, NULL) || n != in.size()) Log(L"yt-dlp did not take the sign-in");
        CloseHandle(to);
    }
    s->serial = ++g_savingSerial;
    StartReader(out, s->serial, WM_SAVING_LINE, WM_SAVING_EXIT);
    return true;
}

// The options that name what is wanted. Both times the same, because the ids of sounds in several languages change.
static Str FilmFormat(const Str& id, bool pieces) { return L"bv[format_id^=" + id + (pieces ? L"]" : L"][protocol=https]"); }
static Str TrackFormat(const Str& id) { return L"ba[format_id^=" + id + L"]"; }

// If the helpers are on their way, the window goes on by itself once they are there.
static void HelperMissing(Saving* s, const Str& why) {
    s->helperWait = ToolOnItsWay(HELPERS);
    SavingFailed(s, s->helperWait ? Str(L"TubeXPerience's helpers are being installed. This goes on once they are there.") : why);
}

// Starts yt-dlp to ask what there is, or to download what was picked.
static void AskForSaving(Saving* s) {
    if (s->via == VIA_CODE && !TokenFresh()) { s->keyWait = true; WhenTokenReady(WAIT_SAVING); return; }
    HWND window = s->window;
    Str exe = FindYtDlp(), why;
    if (!SavingOf(window)) return;     // closed while the user was being asked for yt-dlp
    if (exe.empty()) { SavingFailed(s, L"yt-dlp is needed for downloading."); return; }
    // At the end it would be too late to notice that join.exe is not there.
    if (s->stage == SAVING_ASKS && FindHelper(JOIN, window, L"Downloading videos", &why).empty()) {
        if (SavingOf(window)) HelperMissing(s, why);
        return;
    }
    Str cmd = Quote(exe) + L" --ignore-config --encoding utf-8 --no-playlist", dir = g_dir;
    if (s->stage == SAVING_ASKS) {
        Str f;
        static const wchar_t* tracks[] = { L"251", L"250", L"249", L"140", L"139", L"234", L"233" };
        for (int i = 0; i < FORMAT_COUNT; i++) if (FORMATS[i].codec != L'b') f += FilmFormat(FORMATS[i].id, FORMATS[i].codec == L'h') + L",";
        for (int i = 0; i < 7; i++) f += (i ? L"," : L"") + TrackFormat(tracks[i]);
        cmd += L" --simulate -f " + Quote(f) + L" --print \"@@F%(format_id)s\t%(fps|0)s\t%(tbr,abr,vbr|0)s\t"
            L"%(filesize,filesize_approx|0)s\t%(duration|0)d\t%(live_status|)s\t%(channel,uploader|)s\t%(title)s\"";
    } else {
        Str f;
        if (s->film >= 0) f = FilmFormat(s->films[s->film].id, s->films[s->film].pieces);
        if (s->track >= 0) f += (f.empty() ? L"" : L",") + TrackFormat(s->tracks[s->track].id);
        cmd += L" --no-mtime --fixup never --newline --progress --progress-delta 0.5 --progress-template "
            L"\"download:@@P%(info.format_id)s\t%(progress.downloaded_bytes)s\t%(progress.total_bytes)s\t"
            L"%(progress.total_bytes_estimate)s\t%(progress.speed)s\t%(progress.eta)s\" -o \"%(format_id)s.%(ext)s\" -f " + Quote(f);
        dir = s->temp;                 // its name stays out of the options, where % has a meaning
    }
    std::string in;
    if (!s->via) cmd += L" --extractor-args \"youtube:player_client=visionos\" -- " + VideoLink(s->id);
    else if (!UserOptions(s->via, s->id, window, &cmd, &in, &why)) { if (SavingOf(window)) HelperMissing(s, why); return; }
    s->error.clear();
    s->ageLimit = false;
    RunForSaving(s, cmd, dir, in);
}

static void SavingKeyHere() {
    for (size_t i = 0; i < g_savings.size(); i++) if (g_savings[i]->keyWait) {
        g_savings[i]->keyWait = false;
        AskForSaving(g_savings[i]);
    }
}

static void SavingNoKey(const Str& why) {
    for (size_t i = 0; i < g_savings.size(); i++) if (g_savings[i]->keyWait) SavingFailed(g_savings[i], why);
}

static void OpenSaving(Saving* s);
static void SavingHelpersHere() {
    for (size_t i = 0; i < g_savings.size(); i++) if (g_savings[i]->helperWait) {
        g_savings[i]->helperWait = false;
        if (g_savings[i]->stage == SAVING_FAILED) OpenSaving(g_savings[i]);
    }
}

// Starts join.exe on what yt-dlp has left in the folder.
static void JoinSaving(Saving* s) {
    Str parts[2], exe = HelperHere(JOIN), cmd;
    int n = 0;
    for (int i = 0; i < 2; i++) {
        if ((i ? s->track : s->film) < 0) continue;
        WIN32_FIND_DATAW d;
        HANDLE h = FindFirstFileW((s->temp + L"\\" + (i ? s->tracks[s->track].id : s->films[s->film].id) + L"*").c_str(), &d);
        if (h == INVALID_HANDLE_VALUE) { SavingFailed(s, L"yt-dlp did not download everything. Details are in the logs folder."); return; }
        FindClose(h);
        parts[n++] = d.cFileName;
    }
    if (exe.empty()) { SavingFailed(s, L"join.exe is needed, and is no longer in the program's folder."); return; }
    s->stage = SAVING_JOINS;
    const FileType& t = FILE_TYPES[s->type];
    cmd = Quote(exe) + L" " + t.join + L" " + Quote(Str(L"new") + t.end) + L" " + Quote(s->title) + L" " + Quote(s->channel);
    for (int i = 0; i < n; i++) cmd += L" " + Quote(parts[i]);
    SavingBar(s, 0);
    SavingText(s, s->type == TYPE_MP3 ? L"Converting to MP3..." : L"Putting the file together...");
    RunForSaving(s, cmd, s->temp, "");
}

static void FinishSaving(Saving* s) {
    const FileType& t = FILE_TYPES[s->type];
    Str name = s->folder + L"\\" + FileName(s->title, MAX_PATH - 20 - s->folder.size()), made = s->temp + L"\\new" + t.end;
    s->file = FreeName(name, t.end);
    if (!MoveFileW(made.c_str(), s->file.c_str())) { SavingFailed(s, L"The file could not be saved: " + LastErrorText(GetLastError())); return; }
    WIN32_FILE_ATTRIBUTE_DATA a;
    ZeroMemory(&a, sizeof a);
    GetFileAttributesExW(s->file.c_str(), GetFileExInfoStandard, &a);
    StopSaving(s);
    s->stage = SAVING_DONE;
    SavingBar(s, 100);
    ShowSaving(s);
    SavingText(s, L"Saved as " + s->file.substr(s->file.rfind(L'\\') + 1) + L", " + Megabytes(a.nFileSizeHigh * 4294967296.0 + a.nFileSizeLow));
    SetWindowTextW(s->window, (L"Downloaded - " + s->title).c_str());
    Log(L"Download finished");
}

// ---------------------------------------------------------------- their answers

static double Number(const Str& s) { return wcstod(s.c_str(), NULL); }       // 0 for "NA"

static void AddFormat(Saving* s, const std::vector<Str>& r) {
    Str id = r[0].substr(0, 3);
    double rate = Number(r[2]), bytes = Number(r[3]);
    s->length = _wtoi(r[4].c_str());
    s->live = r[5] == L"is_live";
    s->channel = Plain(r[6]);
    s->title = Plain(r[7]);
    if (bytes <= 0) bytes = rate * 125 * s->length;
    for (int i = 0; i < FORMAT_COUNT; i++) if (id == FORMATS[i].id) {
        // yt-dlp lists what a live video that is over was made of, but only HLS can still be had.
        if (FORMATS[i].codec != L'h' && r[5] == L"post_live") return;
        Film f = { id, Str(), FORMATS[i].height, FORMATS[i].fps ? FORMATS[i].fps : Number(r[1]) > 31 ? 60 : 30,
                   FORMATS[i].codec == L'f' ? L'h' : FORMATS[i].codec, FORMATS[i].codec == L'h', bytes };
        f.name = Num(f.height) + (f.fps > 30 ? L"p60" : L"p");
        size_t at = 0;
        for (; at < s->films.size(); at++) {
            Film& o = s->films[at];
            if (o.name == f.name && o.codec == f.codec) {      // H.264 as one file rather than in pieces
                if (o.pieces) o = f;
                return;
            }
            if (o.height > f.height || (o.height == f.height && o.fps > f.fps)) break;
        }
        s->films.insert(s->films.begin() + at, f);
        return;
    }
    Track t = { id, id[0] == L'2' && id[1] != L'3', rate, bytes };
    if (r[5] == L"post_live" && id[1] != L'3') return;
    // The same AAC, but in pieces.
    for (size_t i = 0; i < s->tracks.size(); i++)
        if ((id == L"234" && s->tracks[i].id == L"140") || (id == L"233" && s->tracks[i].id == L"139")) return;
    s->tracks.push_back(t);
}

static void OnSavingLine(Saving* s, const std::string& raw) {
    Str l = FromUtf8(raw);
    if (s->stage == SAVING_JOINS) {
        if (l == L"@@DONE") return;
        if (l.compare(0, 2, L"@@") == 0) { SavingBar(s, _wtoi(l.c_str() + 2)); return; }
        Log(L"join: " + l);
        s->error = l;
        return;
    }
    if (l.compare(0, 3, L"@@F") == 0) {
        std::vector<Str> r = Split(l.substr(3), L'\t');
        if (r.size() >= 8 && s->stage == SAVING_ASKS) AddFormat(s, r);
        return;
    }
    if (l.compare(0, 3, L"@@P") == 0) {
        std::vector<Str> r = Split(l.substr(3), L'\t');
        if (r.size() < 6 || s->stage != SAVING_LOADS) return;
        int part = s->track >= 0 && r[0].compare(0, 3, s->tracks[s->track].id) == 0;
        double size = Number(r[2]) > 0 ? Number(r[2]) : Number(r[3]);
        s->done[part] = Number(r[1]);
        if (size > 0) s->all[part] = size;
        double done = s->done[0] + s->done[1], all = s->all[0] + s->all[1], speed = Number(r[4]);
        if (all < done) all = done;
        Str text = Megabytes(done) + L" of " + Megabytes(all);
        if (speed > 0) text += L", " + Megabytes(speed) + L"/s, " + Clock((int)((all - done) / speed)) + L" left";
        SavingText(s, text);
        SavingBar(s, all > 0 ? (int)(done * 100 / all) : 0);
        return;
    }
    Log(L"yt-dlp: " + l);
    if (SaysAgeLimit(l)) s->ageLimit = true;
    if (l.compare(0, 6, L"ERROR:") == 0) s->error = l;
}

static void OnSavingExit(Saving* s) {
    DWORD code = 1;
    if (s->proc && WaitForSingleObject(s->proc, 5000) == WAIT_OBJECT_0) GetExitCodeProcess(s->proc, &code);
    s->serial = 0;
    if (s->stage == SAVING_JOINS) {
        if (code) SavingFailed(s, s->error.empty() ? Str(L"The file could not be put together.") : s->error); else FinishSaving(s);
        return;
    }
    if (s->stage == SAVING_LOADS) {
        if (!code) { JoinSaving(s); return; }
        // YouTube refuses some links now and then. New ones usually work, and yt-dlp goes on where it was.
        if (++s->tries < SAVING_TRIES) {
            Log(L"Download: trying again with new links");
            SavingText(s, L"YouTube broke off. Trying again...");
            AskForSaving(s);
        } else SavingFailed(s, s->error.empty() ? Str(L"The download failed. Details are in the logs folder.") : s->error);
        return;
    }
    if (s->live) { SavingFailed(s, L"This video is live. It can be downloaded once it is over."); return; }
    if (s->films.empty() && s->tracks.empty()) {
        Via next = NextVia(s->via, s->ageLimit);
        if (next) {
            s->via = next;
            SavingText(s, L"Asking YouTube with your account...");
            AskForSaving(s);
            return;
        }
        SavingFailed(s, s->ageLimit ? Str(s->via ? L"YouTube does not show this age-restricted video to your account." :
                         L"This video is age-restricted. To download it, sign in with an account that has its age confirmed.") :
                     s->error.empty() ? Str(L"YouTube has nothing of this video that can be downloaded.") : s->error);
        return;
    }
    s->stage = SAVING_CHOICE;
    Log(L"Download: " + Num((int)s->films.size()) + L" videos and " + Num((int)s->tracks.size()) + L" sounds to choose from");
    PickDefaults(s);
    ShowSaving(s);
}

// ---------------------------------------------------------------- what to choose from

static const wchar_t* CodecName(wchar_t c) { return c == L'v' ? L"VP9" : c == L'a' ? L"AV1" : L"H.264"; }

static bool TypeFits(const Saving* s, int type) {
    bool opus = s->track >= 0 && s->tracks[s->track].opus, any[2] = { false, false };
    if (s->kind != KIND_SOUND) {
        if (type == TYPE_WEBM) return s->film >= 0 && s->films[s->film].codec != L'h' && (s->track < 0 || s->kind == KIND_VIDEO || opus);
        return type < TYPE_WEBM;
    }
    // Here it is the other way around: the sound follows from the type.
    for (size_t i = 0; i < s->tracks.size(); i++) any[s->tracks[i].opus] = true;
    return type == TYPE_MP3 || (type == TYPE_OPUS && any[1]) || (type >= TYPE_M4A && any[0]);
}

// What suits what was picked, unless the user picked something else the last time.
static void PickType(Saving* s) {
    bool sound = s->kind == KIND_SOUND;
    int last = _wtoi(Ini(L"Downloads", sound ? L"SoundType" : L"VideoType", L"-1").c_str());
    if (last >= 0 && last < TYPE_COUNT && TypeFits(s, last)) { s->type = last; return; }
    bool opus = s->track >= 0 && s->tracks[s->track].opus;
    s->type = sound ? opus ? TYPE_OPUS : TYPE_M4A : TypeFits(s, TYPE_WEBM) ? TYPE_WEBM : opus ? TYPE_MKV : TYPE_MP4;
}

// The first with this kind of sound, which is the best one.
static int TrackLike(const Saving* s, bool opus) {
    for (size_t i = 0; i < s->tracks.size(); i++) if (s->tracks[i].opus == opus) return (int)i;
    return s->tracks.empty() ? -1 : 0;
}

// Picks what would be played, by the same rules as ChooseStreams, ListQualities and PickSound.
static void PickDefaults(Saving* s) {
    bool here = s->id == g_playId && g_playerView && !g_streams.empty();
    Str want = Ini(L"Playback", L"Resolution", L"480p");
    wchar_t codec = 0;
    if (here) { want = g_streams[g_stream].name; codec = g_streams[g_stream].codec; }
    int height = _wtoi(want.c_str());
    bool slow = Ini(L"Playback", L"Avoid60fps", L"1") != L"0", mpv = !MpvToUse().empty();
    s->film = -1;
    for (int pass = 0; pass < 2 && s->film < 0; pass++) for (size_t i = 0; i < s->films.size(); i++) {
        const Film& f = s->films[i];
        int rank = f.codec == L'h' || mpv ? CodecRank(f.codec) : 0;
        if (!rank && !pass && f.codec != codec) continue;
        if (s->film < 0) { s->film = (int)i; continue; }
        const Film& b = s->films[s->film];
        if (f.name == b.name) {
            if (codec ? f.codec == codec : rank > (b.codec == L'h' || mpv ? CodecRank(b.codec) : 0)) s->film = (int)i;
            continue;
        }
        if (b.name == want || (f.fps > 30 && slow && f.name != want)) continue;
        if (f.name == want || (f.height <= height && f.height > b.height)) s->film = (int)i;
    }
    s->track = -1;
    if (here && g_sound >= 0) s->track = TrackLike(s, g_sounds[g_sound].format == 251);
    std::vector<Str> order = Split(Ini(L"Playback", L"Audio", L"251,234,233"), L',');
    for (size_t k = 0; k < order.size() && s->track < 0; k++) {
        int n = _wtoi(order[k].c_str());
        if (n == 251 && g_opusPlayer.empty() && MpvHere().empty()) continue;
        for (size_t i = 0; i < s->tracks.size() && s->track < 0; i++) {
            int t = _wtoi(s->tracks[i].id.c_str());
            if (t == n || (n == 234 && t == 140) || (n == 233 && t == 139)) s->track = (int)i;
        }
    }
    if (s->track < 0) s->track = TrackLike(s, true);
    s->kind = s->films.empty() ? KIND_SOUND : s->tracks.empty() ? KIND_VIDEO : KIND_BOTH;
    PickType(s);
}

// ---------------------------------------------------------------- the window

static void AddChoice(HWND box, const Str& text, int what, bool on) {
    int i = (int)SendMessageW(box, CB_ADDSTRING, 0, (LPARAM)text.c_str());
    SendMessageW(box, CB_SETITEMDATA, i, what);
    if (on) SendMessageW(box, CB_SETCURSEL, i, 0);
}

static int Chosen(HWND d, int id) {
    HWND box = GetDlgItem(d, id);
    int i = (int)SendMessageW(box, CB_GETCURSEL, 0, 0);
    return i < 0 ? -1 : (int)SendMessageW(box, CB_GETITEMDATA, i, 0);
}

// Brings the window up to date with the rest.
static void ShowSaving(Saving* s) {
    HWND d = s->window, kind = GetDlgItem(d, IDC_KEEP_KIND), size = GetDlgItem(d, IDC_KEEP_SIZE), codec = GetDlgItem(d, IDC_KEEP_CODEC),
         sound = GetDlgItem(d, IDC_KEEP_SOUND), type = GetDlgItem(d, IDC_KEEP_TYPE);
    bool choice = s->stage == SAVING_CHOICE, over = s->stage == SAVING_DONE || s->stage == SAVING_FAILED;
    SetDlgItemTextW(d, IDC_KEEP_TITLE, s->title.c_str());
    HWND all[] = { kind, size, codec, sound, type };
    for (int i = 0; i < 5; i++) SendMessageW(all[i], CB_RESETCONTENT, 0, 0);
    if (s->film >= 0 || s->track >= 0) {
        if (!s->films.empty() && !s->tracks.empty()) AddChoice(kind, L"Video and sound", KIND_BOTH, s->kind == KIND_BOTH);
        if (!s->films.empty()) AddChoice(kind, L"Video only", KIND_VIDEO, s->kind == KIND_VIDEO);
        if (!s->tracks.empty()) AddChoice(kind, L"Sound only", KIND_SOUND, s->kind == KIND_SOUND);
        for (size_t i = 0; i < s->films.size(); i++) {
            const Film& f = s->films[i];
            if (!i || s->films[i - 1].name != f.name) AddChoice(size, f.name, (int)i, f.name == s->films[s->film].name);
            if (f.name == s->films[s->film].name) AddChoice(codec, CodecName(f.codec), (int)i, (int)i == s->film);
        }
        for (size_t i = 0; i < s->tracks.size(); i++) {
            const Track& t = s->tracks[i];
            AddChoice(sound, (t.opus ? L"Opus" : L"AAC") + (t.kbits >= 1 ? L", " + Num((int)(t.kbits + .5)) + L" kbit/s" : Str()), (int)i, (int)i == s->track);
        }
        for (int i = 0; i < TYPE_COUNT; i++) if (TypeFits(s, i)) AddChoice(type, FILE_TYPES[i].text, i, i == s->type);
    }
    EnableWindow(kind, choice);
    EnableWindow(size, choice && s->kind != KIND_SOUND);
    EnableWindow(codec, choice && s->kind != KIND_SOUND);
    EnableWindow(sound, choice && s->kind != KIND_VIDEO);
    EnableWindow(type, choice);
    EnableWindow(GetDlgItem(d, IDC_KEEP_FOLDER), choice || s->stage == SAVING_ASKS);
    EnableWindow(GetDlgItem(d, IDC_KEEP_BROWSE), choice || s->stage == SAVING_ASKS);
    EnableWindow(GetDlgItem(d, IDC_KEEP_DEFAULT), choice || s->stage == SAVING_ASKS);
    SetDlgItemTextW(d, IDOK, s->stage == SAVING_DONE ? L"Open folder" : s->stage == SAVING_FAILED ? L"Try again" : L"Download");
    SetDlgItemTextW(d, IDCANCEL, over ? L"Close" : L"Cancel");
    EnableWindow(GetDlgItem(d, IDOK), choice || over);
    if (s->bar < 0) SetWindowTextW(d, (L"Download - " + s->title).c_str());
    // The keyboard must not be left at something that is grey now.
    HWND focus = GetFocus();
    if (GetActiveWindow() == d && (!focus || focus == d || !IsWindowEnabled(focus) || focus == GetDlgItem(d, IDCANCEL))) SetFocus(GetDlgItem(d, choice || over ? IDOK : IDCANCEL));
    if (!choice) return;
    double bytes = (s->kind != KIND_SOUND && s->film >= 0 ? s->films[s->film].bytes : 0) + (s->kind != KIND_VIDEO && s->track >= 0 ? s->tracks[s->track].bytes : 0);
    if (s->type == TYPE_MP3) bytes = MP3_KBITS * 125.0 * s->length;
    Str text = bytes > 0 ? L"About " + Megabytes(bytes) + L"." : Str();
    if (s->length) text = Clock(s->length) + L" long. " + text;
    if (s->type == TYPE_MP4 && s->kind == KIND_BOTH && s->track >= 0 && s->tracks[s->track].opus)
        text += L" Some older players cannot play Opus in MP4. AAC works everywhere.";
    SavingText(s, text);
}

static void SavingChosen(Saving* s, int id) {
    int now = Chosen(s->window, id), was = s->type;
    if (now < 0 || s->stage != SAVING_CHOICE) return;
    if (id == IDC_KEEP_KIND) { s->kind = (SavingKind)now; PickType(s); }
    if (id == IDC_KEEP_CODEC) s->film = now;
    if (id == IDC_KEEP_SIZE) {         // with the codec that it had, if there is that
        wchar_t codec = s->films[s->film].codec;
        s->film = now;
        for (size_t i = now; i < s->films.size() && s->films[i].name == s->films[now].name; i++) if (s->films[i].codec == codec) s->film = (int)i;
    }
    if (id == IDC_KEEP_SOUND) {
        s->track = now;
        bool opus = s->tracks[now].opus;
        if (s->kind == KIND_SOUND && opus && s->type >= TYPE_M4A) s->type = TYPE_OPUS;
        if (s->kind == KIND_SOUND && !opus && s->type == TYPE_OPUS) s->type = TYPE_M4A;
    }
    if (id == IDC_KEEP_TYPE) {
        s->type = now;
        s->typePicked = true;
        bool opus = now == TYPE_OPUS || now == TYPE_MP3;
        if (s->kind == KIND_SOUND && s->tracks[s->track].opus != opus) s->track = TrackLike(s, opus);
        if (now != was) WritePrivateProfileStringW(L"Downloads", s->kind == KIND_SOUND ? L"SoundType" : L"VideoType", Num(now).c_str(), g_ini.c_str());
    } else if (id != IDC_KEEP_KIND && (!s->typePicked || !TypeFits(s, s->type)) && s->kind != KIND_SOUND) PickType(s);
    ShowSaving(s);
}

// The user has pressed Download.
static void BeginSaving(Saving* s) {
    HWND d = s->window;
    Str folder = CleanFolder(WindowText(GetDlgItem(d, IDC_KEEP_FOLDER)));
    // SHCreateDirectoryEx makes the ones above it too, and wants the whole path.
    if (folder.size() < 3 || (folder[1] != L':' && folder.compare(0, 2, L"\\\\") != 0) || folder.size() > 180 ||
        (!IsFolder(folder) && SHCreateDirectoryExW(d, folder.c_str(), NULL) != ERROR_SUCCESS && !IsFolder(folder))) {
        MessageBoxW(d, (L"This folder cannot be used:\n" + folder + L"\n\nPlease choose another one.").c_str(), L"TubeXPerience", MB_OK | MB_ICONWARNING);
        return;
    }
    double need = (s->kind != KIND_SOUND ? s->films[s->film].bytes : 0) + (s->kind != KIND_VIDEO ? s->tracks[s->track].bytes : 0);
    ULARGE_INTEGER avail;
    // For the parts and for what is made of them.
    if (GetDiskFreeSpaceExW((folder + L"\\").c_str(), &avail, NULL, NULL) && (double)avail.QuadPart < need * 2 &&
        MessageBoxW(d, (L"This needs about " + Megabytes(need * 2) + L" while it is being made, and there are only " + Megabytes((double)avail.QuadPart) +
                        L" free.\n\nDownload it anyway?").c_str(), L"TubeXPerience", MB_YESNO | MB_ICONWARNING) != IDYES) return;
    if (SendDlgItemMessageW(d, IDC_KEEP_DEFAULT, BM_GETCHECK, 0, 0) == BST_CHECKED && !SaveFolder(folder)) {
        MessageBoxW(d, L"The folder could not be saved as the default. The download goes there anyway.", L"TubeXPerience", MB_OK | MB_ICONWARNING);
    }
    s->folder = folder;
    if (s->folder[s->folder.size() - 1] == L'\\') s->folder.resize(s->folder.size() - 1);       // of a drive
    s->temp = FreeName(s->folder + L"\\" + FileName(s->title, 40), L".download");
    if (!CreateDirectoryW(s->temp.c_str(), NULL)) {
        Str why = LastErrorText(GetLastError());
        s->temp.clear();
        MessageBoxW(d, (L"Nothing can be written in this folder:\n" + folder + L"\n\n" + why).c_str(), L"TubeXPerience", MB_OK | MB_ICONWARNING);
        return;
    }
    if (s->kind == KIND_SOUND) s->film = -1;
    if (s->kind == KIND_VIDEO) s->track = -1;
    s->done[0] = s->done[1] = 0;
    s->all[0] = s->film >= 0 ? s->films[s->film].bytes : 0;
    s->all[1] = s->track >= 0 ? s->tracks[s->track].bytes : 0;
    s->tries = 0;
    Log(Str(L"Downloading") + (s->film >= 0 ? L" " + s->films[s->film].name + L" " + CodecName(s->films[s->film].codec) : Str()) +
        (s->track >= 0 ? s->tracks[s->track].opus ? L" Opus" : L" AAC" : L"") + L" as " + FILE_TYPES[s->type].text);
    int film = s->film, track = s->track;
    if (film < 0) s->film = s->films.empty() ? -1 : 0;     // so that the grey lists are not empty
    if (track < 0) s->track = s->tracks.empty() ? -1 : 0;
    s->stage = SAVING_LOADS;
    ShowSaving(s);
    s->film = film;
    s->track = track;
    SavingBar(s, 0);
    SavingText(s, L"Asking YouTube for the video...");
    AskForSaving(s);
}

// Asks YouTube what there is, at first and after a failure.
static void OpenSaving(Saving* s) {
    s->stage = SAVING_ASKS;
    s->films.clear();
    s->tracks.clear();
    s->film = s->track = -1;
    s->live = false;
    SavingBar(s, -1);
    ShowSaving(s);
    SavingText(s, L"Asking YouTube what there is of this video...");
    AskForSaving(s);
}

static void CreateSavingControls(HWND d, Saving* s) {
    HDC dc = GetDC(d);
    HGDIOBJ old = SelectObject(dc, g_font);
    int line = TextHeight(dc);
    SelectObject(dc, old);
    ReleaseDC(d, dc);
    const int left = S(10), label = T(90), wide = T(270), row = line + S(15), all = label + wide;
    int y = S(10);
    HWND title = OptionControl(d, L"STATIC", s->title.c_str(), SS_NOPREFIX | SS_ENDELLIPSIS, left, y, all, line + 2, IDC_KEEP_TITLE);
    SendMessageW(title, WM_SETFONT, (WPARAM)g_bold, FALSE);
    y += line + S(12);
    static const struct { const wchar_t* text; int id; } BOXES[] = { { L"Download:", IDC_KEEP_KIND }, { L"Resolution:", IDC_KEEP_SIZE },
        { L"Video codec:", IDC_KEEP_CODEC }, { L"Sound:", IDC_KEEP_SOUND }, { L"File type:", IDC_KEEP_TYPE } };
    for (int i = 0; i < 5; i++) {
        OptionControl(d, L"STATIC", BOXES[i].text, 0, left, y + S(4), label - S(6), line + 2, -1);
        OptionControl(d, L"COMBOBOX", L"", CBS_DROPDOWNLIST | WS_VSCROLL | WS_TABSTOP, left + label, y, wide, S(260), BOXES[i].id);
        y += row;
    }
    OptionControl(d, L"STATIC", L"Save in:", 0, left, y + S(4), label - S(6), line + 2, -1);
    HWND edit = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", DownloadFolder().c_str(), WS_CHILD | WS_VISIBLE | WS_TABSTOP | ES_AUTOHSCROLL,
                                left + label, y, wide - T(86), line + S(8), d, (HMENU)IDC_KEEP_FOLDER, g_inst, NULL);
    SendMessageW(edit, WM_SETFONT, (WPARAM)g_font, FALSE);
    OptionControl(d, L"BUTTON", L"Browse...", BS_PUSHBUTTON | WS_TABSTOP, left + all - T(80), y - 1, T(80), line + S(10), IDC_KEEP_BROWSE);
    y += row;
    OptionControl(d, L"BUTTON", L"Make this the default folder", BS_AUTOCHECKBOX | WS_TABSTOP, left + label, y, wide, line + S(5), IDC_KEEP_DEFAULT);
    y += line + S(14);
    OptionControl(d, L"STATIC", L"", SS_NOPREFIX, left, y, all, line * 3 + 2, IDC_KEEP_TEXT);
    y += line * 3 + S(6);
    HWND bar = OptionControl(d, PROGRESS_CLASSW, L"", 0, left, y, all, S(16), IDC_KEEP_BAR);
    ShowWindow(bar, SW_HIDE);
    if (g_dark) {                      // Windows' own look is always light
        SetWindowTheme(bar, L"", L"");
        SendMessageW(bar, PBM_SETBKCOLOR, 0, ColorOf(SHADE_FIELD));
        SendMessageW(bar, PBM_SETBARCOLOR, 0, ColorOf(SHADE_MARK));
    }
    y += S(16) + S(10);
    OptionControl(d, L"BUTTON", L"Download", BS_DEFPUSHBUTTON | WS_TABSTOP, left + all - T(202), y, T(110), S(25), IDOK);
    OptionControl(d, L"BUTTON", L"Cancel", BS_PUSHBUTTON | WS_TABSTOP, left + all - T(84), y, T(84), S(25), IDCANCEL);
    DressButtons(d);
    PlaceDialog(d, all + 2 * left, y + S(25) + S(10));
    // A second window does not hide the first.
    RECT r, wa = WorkArea();
    GetWindowRect(d, &r);
    int off = (int)(g_savings.size() - 1) % 6 * S(24);
    if (off && r.right + off <= wa.right && r.bottom + off <= wa.bottom)
        SetWindowPos(d, NULL, r.left + off, r.top + off, 0, 0, SWP_NOSIZE | SWP_NOZORDER);
}

static void CloseSaving(Saving* s) {
    if ((s->stage == SAVING_LOADS || s->stage == SAVING_JOINS) &&
        MessageBoxW(s->window, L"Stop this download? What is there so far will be deleted.", L"TubeXPerience", MB_YESNO | MB_ICONQUESTION) != IDYES) return;
    // It can have ended while the question was on the screen, which changes nothing here.
    if (s->stage != SAVING_DONE) Log(L"Download closed");
    DestroyWindow(s->window);
}

static INT_PTR CALLBACK SavingProc(HWND d, UINT m, WPARAM wp, LPARAM lp) {
    Sized as(WINDOW);
    if (LRESULT brush = ControlColor(m, wp, SHADE_FACE)) return brush;
    Saving* s = m == WM_INITDIALOG ? (Saving*)lp : SavingOf(d);
    if (!s) return FALSE;
    switch (m) {
    case WM_INITDIALOG:
        s->window = d;
        SetWindowTextW(d, (L"Download - " + s->title).c_str());
        SendMessageW(d, WM_SETICON, ICON_BIG, (LPARAM)LoadIconW(g_inst, MAKEINTRESOURCEW(APP_ICON)));
        SendMessageW(d, WM_SETICON, ICON_SMALL, SendMessageW(g_main, WM_GETICON, ICON_SMALL, 0));
        CreateSavingControls(d, s);
        SendMessageW(d, DM_SETDEFID, IDOK, 0);
        return TRUE;
    case WM_DRAWITEM: return DrawButton((const DRAWITEMSTRUCT*)lp);
    case WM_COMMAND:
        if (LOWORD(wp) >= IDC_KEEP_KIND && LOWORD(wp) <= IDC_KEEP_TYPE) {
            // While its list is open, a change is only final with the first of these.
            if (HIWORD(wp) == CBN_SELENDOK || (HIWORD(wp) == CBN_SELCHANGE && !SendMessageW((HWND)lp, CB_GETDROPPEDSTATE, 0, 0))) SavingChosen(s, LOWORD(wp));
            return TRUE;
        }
        if (HIWORD(wp) != BN_CLICKED) break;
        if (LOWORD(wp) == IDC_KEEP_BROWSE) { BrowseFolder(d, IDC_KEEP_FOLDER); return TRUE; }
        if (LOWORD(wp) == IDCANCEL) { CloseSaving(s); return TRUE; }
        if (LOWORD(wp) != IDOK) break;
        if (s->stage == SAVING_CHOICE) BeginSaving(s);
        else if (s->stage == SAVING_FAILED) OpenSaving(s);
        else if (s->stage == SAVING_DONE) {
            // Explorer takes no spaces around the comma, and shows the file picked out.
            ShellExecuteW(d, L"open", L"explorer.exe", (L"/select," + Quote(s->file)).c_str(), NULL, SW_SHOWNORMAL);
        }
        return TRUE;
    case WM_DESTROY:
        StopSaving(s);
        for (size_t i = 0; i < g_savings.size(); i++) if (g_savings[i] == s) { g_savings.erase(g_savings.begin() + i); break; }
        delete s;
        return TRUE;
    }
    return FALSE;
}

// The window for one video. If there is one already, that comes to the front.
static void SaveVideo(const Str& id, const Str& title) {
    for (size_t i = 0; i < g_savings.size(); i++) if (g_savings[i]->id == id && g_savings[i]->stage != SAVING_DONE) {
        ShowWindow(g_savings[i]->window, SW_RESTORE);
        SetForegroundWindow(g_savings[i]->window);
        return;
    }
    Saving* s = new Saving();
    s->id = id;
    s->title = NoEmoji(title);
    s->film = s->track = s->bar = -1;
    s->via = id == g_playId && g_playerView ? g_via : VIA_NOBODY;
    g_savings.push_back(s);
    struct { DLGTEMPLATE t; WORD menu, cls, title; } empty;
    ZeroMemory(&empty, sizeof empty);
    empty.t.style = WS_POPUP | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX;
    // It belongs to no other window, or it would always be above the video.
    if (!CreateDialogIndirectParamW(g_inst, &empty.t, NULL, SavingProc, (LPARAM)s)) { g_savings.pop_back(); delete s; return; }
    ShowWindow(s->window, SW_SHOW);
    OpenSaving(s);
}

// Whether a message was meant for one of these windows.
static bool SavingMessage(MSG* msg) {
    for (size_t i = 0; i < g_savings.size(); i++) if (IsDialogMessageW(g_savings[i]->window, msg)) return true;
    return false;
}

static bool SavingInFront() { return SavingOf(GetForegroundWindow()) != NULL; }

// The program is about to end. False if the user wants to wait for the downloads.
static bool MayEnd() {
    int n = SavingsRunning();
    return !n || MessageBoxW(g_main, n == 1 ? L"A download is not finished yet. Stop it and close TubeXPerience?" :
        (Num(n) + L" downloads are not finished yet. Stop them and close TubeXPerience?").c_str(), L"TubeXPerience", MB_YESNO | MB_ICONQUESTION) == IDYES;
}

static void EndSavings() { while (!g_savings.empty()) DestroyWindow(g_savings[0]->window); }
