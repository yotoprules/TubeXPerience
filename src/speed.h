// How fast the video plays: the list at the right end of the second row of controls, and the keys + and -.
// Included once, by main.cpp.
//
// The sound keeps its pitch. mpv does that by itself. MPlayer has a filter for it, scaletempo, which is only put in
// when a speed other than 1 is wanted, so that nothing changes for everyone else. It gets the sound as whole numbers:
// with floating point ones a Pentium 4 has several times the work, and in quiet parts so much that pictures are lost.
//
// While MPlayer waits for data it throws away what it is told. So it is asked for its speed first. The answer shows
// that it listens, and then it is told the right one. That goes on until it answers with that.

static void PlayerCmd(const Str& s);
static void SubsHold();                // see subtitles.h
static HWND Child(const wchar_t* cls, const wchar_t* text, DWORD style, int id, DWORD ex);

static const struct { double speed; const wchar_t *text, *number; } SPEEDS[] = {
    { 0.25, L"0.25x", L"0.25" }, { 0.5, L"0.5x", L"0.5" }, { 0.75, L"0.75x", L"0.75" }, { 1, L"1x", L"1" },
    { 1.25, L"1.25x", L"1.25" }, { 1.5, L"1.5x", L"1.5" }, { 1.75, L"1.75x", L"1.75" }, { 2, L"2x", L"2" } };
enum { SPEED_COUNT = sizeof SPEEDS / sizeof *SPEEDS, NORMAL_SPEED = 3, IDC_SPEED = 960 };
static const wchar_t TEMPO[] = L"format=s16le,scaletempo";

static HWND g_speedList;
static int g_speedPicked = NORMAL_SPEED;       // stays for the next videos, until the program ends
static bool g_speedAsk;                // MPlayer has not confirmed the speed yet
static bool g_tempo;                   // MPlayer has the filter
static int g_speedTold = -1;           // what MPlayer was told last, and when
static DWORD g_speedToldAt;

static int SpeedNow() { return g_live ? (int)NORMAL_SPEED : g_speedPicked; }

static void ShowSpeed() {
    g_speed = SPEEDS[SpeedNow()].speed;
    SendMessageW(g_speedList, CB_SETCURSEL, SpeedNow(), 0);
    EnableWindow(g_speedList, !g_live);
}

// For the command line of a player that is about to start.
static Str SpeedOptions() {
    ShowSpeed();
    int i = SpeedNow();
    g_speedAsk = false;
    g_speedTold = -1;
    g_tempo = i != NORMAL_SPEED;
    if (i == NORMAL_SPEED) return Str();
    if (g_mpv) return Str(L" --speed=") + SPEEDS[i].number;
    return Str(L" -af-add ") + TEMPO + L" -speed " + SPEEDS[i].number;
}

// Called whenever the player is asked for the time.
static void AskSpeed() {
    if (g_speedAsk && !g_mpv) PlayerCmd(L"pausing_keep_force get_property speed");
}

static void TellSpeed() {
    if (!g_started) return;            // it is told once it plays
    g_speedAsk = true;
    if (g_mpv) PlayerCmd(Str(L"speed ") + SPEEDS[SpeedNow()].number);
    else AskSpeed();
}

// The player says that it has started. The speed may have been changed since its command line was made.
static void SpeedStarted() { if (g_mpv || SpeedNow() != NORMAL_SPEED) TellSpeed(); }

// Whether this is MPlayer's answer.
static bool SpeedAnswered(const std::string& line) {
    if (line.compare(0, 10, "ANS_speed=")) return false;
    double off = strtod(line.c_str() + 10, NULL) - g_speed;
    if (off > -0.01 && off < 0.01) { g_speedAsk = false; return true; }
    g_speedAsk = true;                 // asked again with the next question for the time
    // After a wait, the answers to several questions come at once.
    if (g_speedTold == SpeedNow() && GetTickCount() - g_speedToldAt < 500) return true;
    g_speedTold = SpeedNow();
    g_speedToldAt = GetTickCount();
    if (!g_tempo) PlayerCmd(Str(L"pausing_keep af_add ") + TEMPO);
    g_tempo = true;
    PlayerCmd(Str(L"pausing_keep speed_set ") + SPEEDS[SpeedNow()].number);
    return true;
}

static void SetSpeed(int i) {
    if (g_live || i < 0 || i >= SPEED_COUNT || i == g_speedPicked) return;
    SubsHold();                        // they count on from here at the new speed
    g_speedPicked = i;
    ShowSpeed();
    Log(Str(L"Speed ") + SPEEDS[i].text);
    if (g_started) Status(Str(L"Speed: ") + SPEEDS[i].text);
    TellSpeed();
}

// ---------------------------------------------------------------- the list

static void CreateSpeed() {
    g_speedList = Child(L"COMBOBOX", L"", CBS_DROPDOWNLIST | WS_VSCROLL, IDC_SPEED, 0);
    for (int i = 0; i < SPEED_COUNT; i++) SendMessageW(g_speedList, CB_ADDSTRING, 0, (LPARAM)SPEEDS[i].text);
    ShowSpeed();
}

// from, w: where there is room for the list, y: the top of the second row. In the smallest windows it gets a little
// narrower, and if that is not enough it is left out: the keys still work. Returns where the text before it has to end.
static int LayoutSpeed(int from, int w, int y) {
    int room = w - T(8) - from, wide = room < T(62) ? T(52) : T(62);
    bool fits = room >= wide;
    if (fits) MoveWindow(g_speedList, w - T(8) - wide, y + S(1), wide, S(260), TRUE);      // the height is for the open list
    ShowWindow(g_speedList, g_playerView && fits ? SW_SHOW : SW_HIDE);
    return w - T(8) - (fits ? wide + T(8) : 0);
}

static bool SpeedOpen() { return SendMessageW(g_speedList, CB_GETDROPPEDSTATE, 0, 0) != 0; }

static bool SpeedCommand(WPARAM wp) {
    if (LOWORD(wp) != IDC_SPEED) return false;
    if (HIWORD(wp) == CBN_SELENDOK) SetSpeed((int)SendMessageW(g_speedList, CB_GETCURSEL, 0, 0));
    if (HIWORD(wp) == CBN_CLOSEUP) SetFocus(g_video);
    return true;
}

static bool SpeedKey(WPARAM key) {
    if (key == VK_ADD || key == VK_OEM_PLUS) { SetSpeed(g_speedPicked + 1); return true; }
    if (key == VK_SUBTRACT || key == VK_OEM_MINUS) { SetSpeed(g_speedPicked - 1); return true; }
    return false;
}
