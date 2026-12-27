// Subtitles: those that came with the video, and the ones that YouTube makes from the speech by itself.
// Part of the window, included once, by main.cpp.
//
// yt-dlp says which ones there are, together with the streams. The text comes straight from YouTube, and only for
// the language that is shown. We draw it ourselves, so it looks the same with MPlayer and mpv, and neither has to
// find a font. It is in a window of its own above the video, like the controls in full screen, because MPlayer paints
// over everything else. The window has the shape of the lines, and nothing is drawn until the text changes, so that
// it costs a Pentium 4 next to nothing.

struct SubTrack { std::string url; Str code, name; bool automatic; };
struct Cue { int from, to; Str text; };        // in milliseconds. \n between lines

static std::vector<SubTrack> g_subTracks;      // what the video has
static int g_subTrack = -1;            // the one that is shown or being fetched, -1 for none
static std::vector<Cue> g_cues;        // its texts, in order
static int g_cueSerial, g_cueTries;    // the first grows with every request, so late answers are ignored
static double g_subTime;               // where the video was at g_subTick, in seconds
static DWORD g_subTick;
static double g_subShown;              // the time that the lines on screen are for
static bool g_subsUp;                  // there are lines on screen
static Str g_subText;                  // what they say, with SUB_NEXT between two texts
static RECT g_subVideo;                // where the video was when they were made, and how high they had to stay above it
static HFONT g_subFont;

enum { SUB_NEXT = 3, SUB_LINES = 6 };
static const COLORREF SUB_BACK = RGB(16, 16, 16), SUB_COLOR = RGB(255, 255, 255);

struct SubLine { Str text; RECT place; };      // in g_subs
static std::vector<SubLine> g_subLines;

// How fast the video plays, 1 for normal. The speed control of 0.20 has that in g_speed.
static double SubSpeed() { return 1; }

static bool SubsWanted() { return Ini(L"Subtitles", L"Show", L"0") == L"1"; }

// ---------------------------------------------------------------- which ones there are

static std::string UrlValue(const std::string& url, const char* key) {
    size_t p = url.find(std::string("&") + key + "=");
    if (p == std::string::npos) return std::string();
    p += strlen(key) + 2;
    return url.substr(p, url.find('&', p) - p);
}

// Sets a value in an address, or takes it out if it is empty.
static void SetUrlValue(std::string* url, const char* key, const char* value) {
    size_t p = url->find(std::string("&") + key + "=");
    if (p != std::string::npos) {
        size_t e = url->find('&', p + 1);
        url->erase(p, e == std::string::npos ? e : e - p);
    }
    if (*value) *url += std::string("&") + key + "=" + value;
}

static Str BaseCode(const Str& code) { return code.substr(0, code.find(L'-')); }

// The name of a language, for the automatic ones. yt-dlp only has one for each translation.
static Str LanguageName(const Str& code) {
    for (int pass = 0; pass < 2; pass++) for (const Choice* c = LANGUAGES + 1; c->value; c++)
        if ((pass ? BaseCode(code) : code) == c->value) return c->text;
    return code;
}

static void AddTrack(std::string url, const Str& code, Str name, bool automatic) {
    if (url.compare(0, 38, "https://www.youtube.com/api/timedtext?") != 0) return;
    SetUrlValue(&url, "tlang", "");              // a translation
    SetUrlValue(&url, "fmt", "srv1");            // whole lines with their times, and nothing else
    if (name.empty()) name = LanguageName(code);
    SubTrack t = { url, code, automatic ? name + L" (automatic)" : name, automatic };
    g_subTracks.push_back(t);
}

// line: what yt-dlp printed after @@SUBS and a tab, see YtDlpOptions. First {"en": {"url": ..., "name": ...}, ...}, then,
// after another tab, the beginning of a long list with the automatic ones in every language that YouTube can translate
// them to. One of these is enough to get the address of the original.
static void ReadTracks(const std::string& line) {
    g_subTracks.clear();
    size_t tab = line.find('\t');
    std::string first = line.substr(0, tab), rest = tab == std::string::npos ? std::string() : line.substr(tab + 1);
    const char* p = JsonBlank(first.c_str());
    if (*p == '{') for (p = JsonBlank(p + 1); *p == '"'; ) {
        Str code = FromUtf8(JsonString(p));
        p = JsonBlank(JsonSkipString(p));
        if (*p != ':') break;
        p = JsonBlank(p + 1);
        AddTrack(JsonString(JsonGet(p, "url")), code, Plain(FromUtf8(JsonString(JsonGet(p, "name")))), false);
        p = JsonBlank(JsonSkip(p));
        if (*p == ',') p = JsonBlank(p + 1);
    }
    for (size_t at = 0; (at = rest.find("\"url\": ", at)) != std::string::npos; at += 7) {
        std::string url = JsonString(rest.c_str() + at + 7);
        if (UrlValue(url, "kind") != "asr" || UrlValue(url, "lang").empty() || UrlValue(url, "fmt").empty()) continue;     // cut off
        Str code = FromUtf8(UrlValue(url, "lang"));
        AddTrack(url, code, LanguageName(code), true);
        break;
    }
}

// Two languages that Windows calls differently
static Str YouTubeCode(const Str& code) { return code == L"he" ? L"iw" : code == L"nb" || code == L"nn" ? L"no" : code; }

static int FindTrack(const Str& code, bool automatic) {
    for (int pass = 0; pass < 2; pass++) for (size_t i = 0; i < g_subTracks.size(); i++) {
        const SubTrack& t = g_subTracks[i];
        if (t.automatic == automatic && (pass ? BaseCode(t.code) == BaseCode(code) : t.code == code)) return (int)i;
    }
    return -1;
}

// The language that the user wants. If the video does not have it, the one that is spoken, as far as that is known.
static int BestTrack() {
    if (g_subTracks.empty()) return -1;
    Str want = Ini(L"Subtitles", L"Language", L"auto"), spoken;
    if (want == L"auto") {
        wchar_t b[16] = L"en";
        GetLocaleInfoW(LOCALE_USER_DEFAULT, LOCALE_SISO639LANGNAME, b, 16);
        want = YouTubeCode(b);
    }
    for (size_t i = 0; i < g_subTracks.size(); i++) if (g_subTracks[i].automatic) spoken = g_subTracks[i].code;
    const Str order[] = { want, spoken, L"en" };
    for (int i = 0; i < 3; i++) for (int automatic = 0; automatic < 2; automatic++) {
        int t = order[i].empty() ? -1 : FindTrack(order[i], automatic != 0);
        if (t >= 0) return t;
    }
    return 0;
}

// ---------------------------------------------------------------- the texts

static void ShowSubButton() {
    EnableWindow(g_subButton, !g_subTracks.empty());
    SendMessageW(g_subButton, BM_SETCHECK, g_subTrack >= 0 ? BST_CHECKED : BST_UNCHECKED, 0);
}

static void AskSubtitles() {
    const std::string& url = g_subTracks[g_subTrack].url;
    size_t slash = url.find('/', 8);
    g_cueSerial++;
    g_cueTries++;
    Fetch* f = new Fetch;
    f->kind = FETCH_SUBTITLES;
    f->list = g_cueSerial;
    f->item = 0;
    f->host = url.substr(8, slash - 8);
    f->path = url.substr(slash);
    Ask(f, true);
}

static void HideSubs() {
    if (g_subsUp) ShowWindow(g_subs, SW_HIDE);
    g_subsUp = false;
    g_subText.clear();
}

// -1 for none
static void UseTrack(int track) {
    g_cueSerial++;
    g_cueTries = 0;
    std::vector<Cue>().swap(g_cues);
    HideSubs();
    g_subTrack = track;
    ShowSubButton();
    if (track < 0) return;
    Log(L"Subtitles: " + g_subTracks[track].name);
    AskSubtitles();
}

// A video was chosen, and nothing is known about it yet.
static void SubsNewVideo() {
    g_subTracks.clear();
    UseTrack(-1);
}

// yt-dlp has said what there is. That can be again for the same video, when it needed new links.
static void OnTracks(const std::string& line) {
    bool had = g_subTrack >= 0, automatic = had && g_subTracks[g_subTrack].automatic;
    Str code = had ? g_subTracks[g_subTrack].code : Str();
    ReadTracks(line);
    if (g_live) g_subTracks.clear();             // the text of those is only made while they go on
    Str all;
    for (size_t i = 0; i < g_subTracks.size() && i < 20; i++) all += L" " + g_subTracks[i].code + (g_subTracks[i].automatic ? L" (automatic)" : L"");
    Log(L"Subtitles offered:" + (all.empty() ? Str(L" none") : all));
    if (had && !g_cues.empty()) {                // they are here already
        g_subTrack = FindTrack(code, automatic);
        if (g_subTrack >= 0) { ShowSubButton(); return; }
    }
    UseTrack(SubsWanted() ? BestTrack() : -1);
}

// Replaces &amp; and the like, once.
static std::string Unescape(const std::string& s) {
    static const struct { const char *name, *is; } NAMES[] = {
        { "amp;", "&" }, { "lt;", "<" }, { "gt;", ">" }, { "quot;", "\"" }, { "apos;", "'" }, { "nbsp;", " " } };
    std::string r;
    for (size_t i = 0; i < s.size(); i++) {
        if (s[i] != '&') { r += s[i]; continue; }
        if (i + 2 < s.size() && s[i + 1] == '#') {
            bool hex = (s[i + 2] | 32) == 'x';
            char* end;
            unsigned long c = strtoul(s.c_str() + i + (hex ? 3 : 2), &end, hex ? 16 : 10);
            if (*end == ';' && c && c < 0x110000) {
                Str w = c < 0x10000 ? Str(1, (wchar_t)c) : Str(1, (wchar_t)(0xD7C0 + (c >> 10))) + (wchar_t)(0xDC00 | (c & 0x3FF));
                r += ToUtf8(w);
                i = end - s.c_str();
                continue;
            }
        }
        size_t k = 0, n = sizeof NAMES / sizeof *NAMES;
        while (k < n && s.compare(i + 1, strlen(NAMES[k].name), NAMES[k].name) != 0) k++;
        if (k == n) { r += '&'; continue; }
        r += NAMES[k].is;
        i += strlen(NAMES[k].name);
    }
    return r;
}

// Takes out <i>, <font color="..."> and the like, but not a heart, "<3".
static std::string NoTags(const std::string& s) {
    std::string r;
    for (size_t i = 0; i < s.size(); i++) {
        char next = i + 1 < s.size() ? s[i + 1] | 32 : 0;
        size_t end = s[i] == '<' && ((next >= 'a' && next <= 'z') || s[i + 1] == '/') ? s.find('>', i) : std::string::npos;
        if (end == std::string::npos) r += s[i]; else i = end;
    }
    return r;
}

// One text as it is drawn: without empty lines, and with what XP's fonts can show.
static Str CueText(const std::string& raw) {
    Str s = FromUtf8(Unescape(NoTags(Unescape(raw)))), r;
    // Songs have notes, which Plain() would take out. These two are in the fonts of XP.
    for (size_t i = 0; i < s.size(); i++) {
        if (s[i] == 0x2669 || s[i] == 0x266A) s[i] = 1;
        else if (s[i] == 0x266B || s[i] == 0x266C) s[i] = 2;
        else if (s[i] == L'\r' || s[i] == L'\t') s[i] = L' ';
        else if (s[i] < 32 && s[i] != L'\n') s[i] = L' ';
    }
    std::vector<Str> lines = Split(s, L'\n');
    for (size_t i = 0; i < lines.size(); i++) {
        size_t e = lines[i].find_last_not_of(L' ');
        if (e == Str::npos) continue;
        Str l = Rich(lines[i].substr(0, e + 1));
        if (!l.empty() && l[0] == L' ') l.erase(0, 1);
        if (!l.empty()) r += (r.empty() ? L"" : L"\n") + l;
    }
    // Newer versions of Windows take a missing one from another font.
    static int notes = -1;
    if (notes < 0) {
        HDC dc = GetDC(NULL);
        HGDIOBJ old = SelectObject(dc, g_font);
        WORD glyph = 0xFFFF;
        GetGlyphIndicesW(dc, L"\x266A", 1, &glyph, GGI_MARK_NONEXISTING_GLYPHS);
        SelectObject(dc, old);
        ReleaseDC(NULL, dc);
        notes = glyph != 0xFFFF || WindowsVersion() >= 0x0601;
    }
    for (size_t i = 0; i < r.size(); i++) if (r[i] == 1 || r[i] == 2) r[i] = notes ? r[i] + 0x2669 : L'*';
    return r;
}

static double Attribute(const std::string& tag, const char* name) {
    size_t p = tag.find(name);
    return p == std::string::npos ? -1 : strtod(tag.c_str() + p + strlen(name), NULL);
}

// <text start="1.36" dur="1.68">[Music]</text>, one after the other. The lines of the automatic ones overlap: each stays
// until the one after the next begins, and so moves up by one line.
static std::vector<Cue> ReadCues(const std::string& xml) {
    std::vector<Cue> all;
    for (size_t p = 0; (p = xml.find("<text ", p)) != std::string::npos; ) {
        size_t open = xml.find('>', p), close = xml.find("</text>", p);
        if (open == std::string::npos) break;
        std::string tag = xml.substr(p, open - p);
        p = open;
        if (tag[tag.size() - 1] == '/' || close == std::string::npos) continue;
        double start = Attribute(tag, " start=\""), dur = Attribute(tag, " dur=\"");
        if (!(start >= 0 && start < 1e6 && dur < 1e6)) continue;
        Cue c = { (int)(start * 1000), dur > 0 ? (int)((start + dur) * 1000) : -1, CueText(xml.substr(open + 1, close - open - 1)) };
        p = close;
        if (c.text.empty()) continue;
        size_t at = all.size();
        while (at && all[at - 1].from > c.from) at--;
        all.insert(all.begin() + at, c);
    }
    for (size_t i = 0; i < all.size(); i++)      // without a length: until the next one
        if (all[i].to < 0) all[i].to = i + 1 < all.size() ? all[i + 1].from : all[i].from + 5000;
    return all;
}

static void OnSubtitles(Fetch* f) {
    if (f->list != g_cueSerial || g_subTrack < 0) return;
    if (f->ok) g_cues = ReadCues(f->body);
    if (!g_cues.empty()) {
        Log(L"Subtitles: " + Num((int)g_cues.size()) + L" texts, " + Num((int)f->body.size() / 1024) + L" KB");
        return;
    }
    Log(L"Subtitles: " + (f->ok ? L"no text in " + Num((int)f->body.size()) + L" bytes" : FromUtf8(f->error)));
    if (g_cueTries < 2) { AskSubtitles(); return; }
    Status(L"YouTube did not give the subtitles. Please try again.");
    UseTrack(-1);
}

// ---------------------------------------------------------------- what is on screen

// Where the video is now. The players are only asked once a second, so the time in between is counted here.
static double SubsNow() {
    if (!g_started || g_paused || !g_moving) return g_subTime;
    DWORD since = GetTickCount() - g_subTick;
    return g_subTime + (since > 3000 ? 3000 : since) / 1000.0 * SubSpeed();
}

// The video is at this time, because the player says so or was told to go there.
static void SubsAt(double now) { g_subTime = now; g_subTick = GetTickCount(); }

// To be called just before the video is paused, goes on or changes its speed.
static void SubsHold() { SubsAt(SubsNow()); }

static int SubWidth(HDC dc, const Str& s) {
    if (HasEmoji(s)) {
        RECT r = { 0, 0, 30000, 0 };
        DrawRich(dc, s, &r, DT_SINGLELINE | DT_CALCRECT, TextHeight(dc));
        return r.right - r.left;
    }
    SIZE size;
    GetTextExtentPoint32W(dc, s.c_str(), (int)s.size(), &size);
    return size.cx;
}

// Breaks a text into lines that are no wider than room.
static void BreakLines(HDC dc, const Str& text, int room, std::vector<Str>* out) {
    std::vector<Str> lines = Split(text, L'\n');
    for (size_t i = 0; i < lines.size(); i++) {
        Str s = lines[i];
        while (SubWidth(dc, s) > room) {
            size_t fit = 1, most = s.size();     // how many characters fit
            while (fit + 1 < most) { size_t mid = (fit + most) / 2; if (SubWidth(dc, s.substr(0, mid)) <= room) fit = mid; else most = mid; }
            size_t b = fit;
            while (b > 0 && !BreakAt(s, (int)b)) b--;
            if (!b) b = fit;                     // one long word
            if (b > 1 && s[b] >= 0xDC00 && s[b] < 0xE000) b--;
            out->push_back(s.substr(0, b));
            while (b < s.size() && s[b] == L' ') b++;
            s.erase(0, b);
            if (s.empty()) break;
        }
        if (!s.empty()) out->push_back(s);
    }
}

static void MakeSubFont(int high) {
    static int made;
    Str size = Ini(L"Subtitles", L"Size", L"100");
    int percent = _wtoi(size.c_str());
    int px = MulDiv(high, percent < 50 || percent > 300 ? 100 : percent, 2100);      // 23 of 480 lines
    if (px < S(13)) px = S(13);
    if (px == made) return;
    made = px;
    LOGFONTW lf;
    GetObjectW(g_font, sizeof lf, &lf);
    lf.lfHeight = -px;
    lf.lfWidth = 0;
    if (g_subFont) DeleteObject(g_subFont);
    g_subFont = CreateFontIndirectW(&lf);
}

// Puts g_subText above the lower edge of v, which is where the video is on the screen.
static void PlaceSubs(const RECT& v) {
    int w = v.right - v.left, h = v.bottom - v.top;
    MakeSubFont(h);
    HDC dc = GetDC(g_subs);
    HGDIOBJ old = SelectObject(dc, g_subFont);
    int pad = TextHeight(dc) / 3, line = TextHeight(dc) + S(2), wide = 0;
    std::vector<Str> texts = Split(g_subText, SUB_NEXT), lines;
    for (size_t i = 0; i < texts.size(); i++) BreakLines(dc, texts[i], w * 9 / 10 - 2 * pad, &lines);
    size_t most = (h - S(8)) / line;
    if (most > SUB_LINES) most = SUB_LINES;
    if (most < 1) most = 1;
    if (lines.size() > most) lines.erase(lines.begin(), lines.end() - most);
    g_subLines.clear();
    std::vector<int> widths;
    for (size_t i = 0; i < lines.size(); i++) {
        widths.push_back(SubWidth(dc, lines[i]) + 2 * pad);
        if (widths[i] > wide) wide = widths[i];
    }
    SelectObject(dc, old);
    ReleaseDC(g_subs, dc);
    HRGN shape = CreateRectRgn(0, 0, 0, 0);
    for (size_t i = 0; i < lines.size(); i++) {
        int x = (wide - widths[i]) / 2;
        SubLine l = { lines[i], { x, (int)i * line, x + widths[i], ((int)i + 1) * line } };
        g_subLines.push_back(l);
        HRGN r = CreateRectRgnIndirect(&l.place);
        CombineRgn(shape, shape, r, RGN_OR);
        DeleteObject(r);
    }
    int high = (int)lines.size() * line, y = v.bottom - h / 24 - high;
    if (y < v.top) y = v.top;
    SetWindowRgn(g_subs, shape, FALSE);          // now it belongs to Windows
    SetWindowPos(g_subs, NULL, v.left + (w - wide) / 2, y, wide, high, SWP_NOZORDER | SWP_NOOWNERZORDER | SWP_NOACTIVATE | SWP_NOCOPYBITS);
    if (!g_subsUp) ShowWindow(g_subs, SW_SHOWNA);
    g_subsUp = true;
    RedrawWindow(g_subs, NULL, NULL, RDW_INVALIDATE | RDW_UPDATENOW);
}

// Ten times a second while there is a video, and when the window moves.
static void SubsTick() {
    bool on = g_subTrack >= 0 && !g_cues.empty() && g_playerView && g_started && !g_ended && !IsIconic(g_main) &&
              IsWindowEnabled(g_main) && !SavingInFront();      // it would be drawn over a question or that window
    Str text;
    if (on) {
        // An answer of the player can be a little behind what was counted. The lines must not flicker because of that.
        double now = SubsNow();
        if (now > g_subShown || now < g_subShown - 0.3) g_subShown = now;
        int ms = (int)(g_subShown * 1000);
        Str last;
        for (size_t i = 0; i < g_cues.size() && g_cues[i].from <= ms; i++) {
            if (g_cues[i].to <= ms || g_cues[i].text == last) continue;     // some draw the same twice, for a shadow
            last = g_cues[i].text;
            text += (text.empty() ? Str() : Str(1, (wchar_t)SUB_NEXT)) + last;
        }
    }
    if (text.empty()) { HideSubs(); return; }
    RECT v;
    GetWindowRect(g_video, &v);
    if (g_fullscreen && g_barShown) {            // the controls cover the lower part of it
        RECT m;
        GetWindowRect(g_main, &m);
        if (v.bottom > m.bottom - BAR_HEIGHT) v.bottom = m.bottom - BAR_HEIGHT;
    }
    if (g_subsUp && text == g_subText && EqualRect(&v, &g_subVideo)) return;
    g_subText = text;
    g_subVideo = v;
    PlaceSubs(v);
}

static LRESULT CALLBACK SubsProc(HWND h, UINT m, WPARAM wp, LPARAM lp) {
    switch (m) {
    case WM_PAINT: {
        PAINTSTRUCT ps;
        RECT rc;
        HDC dc = BeginPaint(h, &ps);
        GetClientRect(h, &rc);
        int state = SaveDC(dc);
        SelectObject(dc, g_subFont);
        SetBkMode(dc, TRANSPARENT);
        SetTextColor(dc, SUB_COLOR);
        SetDCBrushColor(dc, SUB_BACK);
        FillRect(dc, &rc, (HBRUSH)GetStockObject(DC_BRUSH));
        for (size_t i = 0; i < g_subLines.size(); i++) {
            const SubLine& l = g_subLines[i];
            bool rtl = false;
            for (size_t k = 0; k < l.text.size() && !rtl; k++) rtl = l.text[k] >= 0x590 && l.text[k] < 0x900;
            Text(dc, l.text, l.place.left, l.place.top + 1, l.place.right - l.place.left, l.place.bottom - l.place.top - 1,
                 DT_SINGLELINE | DT_CENTER | (rtl ? DT_RTLREADING : 0));
        }
        RestoreDC(dc, state);
        EndPaint(h, &ps);
        return 0; }
    case WM_ERASEBKGND: return 1;
    case WM_MOUSEACTIVATE: return MA_NOACTIVATE;
    // For the mouse it is a part of the video.
    case WM_LBUTTONDOWN: case WM_LBUTTONDBLCLK: case WM_SETCURSOR: return SendMessageW(g_video, m, wp, lp);
    case WM_CLOSE: return SendMessageW(g_main, m, 0, 0);
    }
    return DefWindowProcW(h, m, wp, lp);
}

// ---------------------------------------------------------------- choosing

static void SaveSubs(const wchar_t* key, const Str& value) { WritePrivateProfileStringW(L"Subtitles", key, value.c_str(), g_ini.c_str()); }

// The key C: on and off.
static void ToggleSubs() {
    if (g_subTracks.empty()) {
        Status(g_live ? L"Live videos have no subtitles here." : g_busyText.empty() ? L"This video has no subtitles." : L"The subtitles are not known yet.");
        return;
    }
    bool on = g_subTrack < 0;
    SaveSubs(L"Show", on ? L"1" : L"0");
    UseTrack(on ? BestTrack() : -1);
    Status(on ? L"Subtitles: " + g_subTracks[g_subTrack].name : Str(L"Subtitles off"));
}

// The button: a menu with all of them.
static void PressSubs() {
    enum { OFF = 1, TRACK };
    HMENU menu = CreatePopupMenu();
    AppendMenuW(menu, MF_STRING, OFF, L"&Off");
    AppendMenuW(menu, MF_SEPARATOR, 0, NULL);
    for (size_t i = 0; i < g_subTracks.size(); i++) {
        Str name;
        for (size_t k = 0; k < g_subTracks[i].name.size(); k++) name += g_subTracks[i].name[k] == L'&' ? Str(L"&&") : Str(1, g_subTracks[i].name[k]);
        AppendMenuW(menu, MF_STRING | (i && i % 25 == 0 ? MF_MENUBARBREAK : 0), TRACK + i, name.c_str());
    }
    CheckMenuRadioItem(menu, OFF, TRACK + (UINT)g_subTracks.size(), g_subTrack < 0 ? OFF : TRACK + g_subTrack, MF_BYCOMMAND);
    RECT r;
    GetWindowRect(g_subButton, &r);
    int serial = g_extraSerial;                  // the next video can begin while the menu is open
    int pick = TrackPopupMenu(menu, TPM_RETURNCMD | TPM_NONOTIFY | TPM_BOTTOMALIGN, r.left, r.top, 0, g_main, NULL);
    DestroyMenu(menu);
    if (!pick || serial != g_extraSerial || pick - TRACK >= (int)g_subTracks.size()) return;
    int track = pick - TRACK;                    // -1 for off
    SaveSubs(L"Show", track >= 0 ? L"1" : L"0");
    if (track >= 0) SaveSubs(L"Language", g_subTracks[track].code);
    if (track != g_subTrack) UseTrack(track);
    Status(track >= 0 ? L"Subtitles: " + g_subTracks[track].name : Str(L"Subtitles off"));
}

// The user has changed something about them in the options.
static void SubsChanged() {
    int track = SubsWanted() ? BestTrack() : -1;
    if (track != g_subTrack) UseTrack(track);
    HideSubs();                                  // the size can be another one
}
