// Our own two helper programs: which ones belong to this TubeXPerience, and where they are.
// Included once, by updates.h, which downloads them together with yt-dlp and the player.
//
// qjs.exe runs a part of YouTube's player for age-restricted videos, see restricted.h, and join.exe puts downloaded
// videos together, see saving.h. They were inside TubeXPerience.exe in 0.18. Now they are a release of their own at
// GitHub, because they change less often than TubeXPerience and most people never need a new copy.
//
// The right ones are those with the checksums below, not simply the newest: both talk to TubeXPerience and have to fit it.
// After a change to qjs.c, join.c or what they are made of, raise the number in HELPERS_TAG and put in the new checksums.
// .github/workflows/helpers.yml then publishes them, and TubeXPerience offers them to everyone who has the old ones.

static const char HELPERS_TAG[] = "helpers-1";
static const char QJS_SUM[] = "04898cb5bc3584fe83faf12e98dfa39e90a60fce8326e07a86b6114741e12208";
static const char JOIN_SUM[] = "ac009080704be75f47959256e6db8d05b224cadb7b41e64629e4e0b3f28c1928";

enum Helper { QJS, JOIN };
static const struct { const wchar_t* name; const char* sum; } HELPER_FILES[] = { { L"qjs.exe", QJS_SUM }, { L"join.exe", JOIN_SUM } };

static std::string HelpersFile() { return std::string(HELPERS_TAG) + ".zip"; }

static bool RightHelper(int which, const Str& folder) { return FileSum((folder + HELPER_FILES[which].name).c_str()) == HELPER_FILES[which].sum; }

// Where the right one is, or empty. 0.18 put them next to TubeXPerience.exe, and those are as good if they are the same.
static Str HelperHere(int which) {
    Str folders[] = { g_dir + L"helpers\\", g_dir };
    for (int i = 0; i < 2; i++) if (RightHelper(which, folders[i])) return folders[i] + HELPER_FILES[which].name;
    return Str();
}

static bool AnyHelper() {
    for (int i = 0; i < 2; i++) if (Exists(g_dir + L"helpers\\" + HELPER_FILES[i].name) || Exists(g_dir + HELPER_FILES[i].name)) return true;
    return false;
}

// What qjs.exe has worked out about YouTube's player lies next to it. A Pentium 4 needs a minute for it, so it moves along.
static void MovePlayers(const Str& from, const Str& to) {
    WIN32_FIND_DATAW d;
    HANDLE h = FindFirstFileW((from + L"\\qjs-*.cache").c_str(), &d);
    if (h == INVALID_HANDLE_VALUE) return;
    do MoveFileExW((from + L"\\" + d.cFileName).c_str(), (to + L"\\" + d.cFileName).c_str(), MOVEFILE_REPLACE_EXISTING);
    while (FindNextFileW(h, &d));
    FindClose(h);
}

// Deletes what came with the helpers. If the user has put something else there, that stays.
static void DeleteHelpers(const Str& folder) {
    static const wchar_t* const FILES[] = { L"qjs.exe", L"join.exe", L"README.txt", L"LICENSE", L"COPYRIGHT.txt",
                                            L"THIRD-PARTY.txt", L"LICENSE-FFmpeg.txt", L"LICENSE-LAME.txt" };
    for (size_t i = 0; i < sizeof FILES / sizeof *FILES; i++) DeleteFileW((folder + L"\\" + FILES[i]).c_str());
    RemoveDirectoryW(folder.c_str());
}
