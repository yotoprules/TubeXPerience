// A small JavaScript program runner around QuickJS, for yt-dlp: it needs one to read YouTube's player.
// yt-dlp calls it as it calls QuickJS's own qjs: --help for the version, --script FILE to run a file.
// Unlike that one it uses nothing newer than Windows XP, and gives scripts no files, network or programs.
#include <fcntl.h>
#include <io.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <windows.h>
#include "quickjs/quickjs.h"

// What the script prints. It goes to yt-dlp only at the end, as a second try may be needed.
typedef struct Text { char* p; size_t n, room; } Text;
static Text g_out;

static int Add(Text* t, const char* p, size_t n) {
    if (n > t->room - t->n) {
        size_t room = (t->n + n) * 2;
        char* q = (char*)realloc(t->p, room);
        if (!q) return 0;
        t->p = q;
        t->room = room;
    }
    memcpy(t->p + t->n, p, n);
    t->n += n;
    return 1;
}

static JSValue Print(JSContext* c, JSValueConst self, int n, JSValueConst* v) {
    (void)self;
    for (int i = 0; i < n; i++) {
        size_t len;
        const char* s = JS_ToCStringLen(c, &len, v[i]);
        if (!s) return JS_EXCEPTION;
        int ok = (!i || Add(&g_out, " ", 1)) && Add(&g_out, s, len);
        JS_FreeCString(c, s);
        if (!ok) return JS_ThrowOutOfMemory(c);
    }
    return Add(&g_out, "\n", 1) ? JS_UNDEFINED : JS_ThrowOutOfMemory(c);
}

static int Failed(JSContext* c) {
    JSValue e = JS_GetException(c), stack = JS_GetPropertyStr(c, e, "stack");
    const char* s = JS_ToCString(c, e);
    fprintf(stderr, "%s\n", s ? s : "unknown error");
    if (s) JS_FreeCString(c, s);
    if (!JS_IsUndefined(stack) && (s = JS_ToCString(c, stack)) != NULL) { fputs(s, stderr); JS_FreeCString(c, s); }
    return 1;
}

static char* ReadAll(const wchar_t* name, size_t* size) {
    FILE* f = _wfopen(name, L"rb");
    if (!f) return NULL;
    fseek(f, 0, SEEK_END);
    long n = ftell(f);
    rewind(f);
    char* b = n < 0 ? NULL : (char*)malloc(n + 1);
    if (b && fread(b, 1, n, f) != (size_t)n) { free(b); b = NULL; }
    fclose(f);
    if (b) b[*size = n] = 0;           // QuickJS wants a zero after the end
    return b;
}

// Runs a script. Returns 0 if it went well. Windows takes the memory back faster than we could, at the end.
static int Run(const char* text, size_t size) {
    JSRuntime* r = JS_NewRuntime();
    JSContext* c = r ? JS_NewContext(r) : NULL;
    if (!c) { fputs("Not enough memory\n", stderr); return 1; }
    JS_SetMaxStackSize(r, 12 << 20);   // build-helpers.sh gives us 16 MB: the player's script is deeply nested
    JSValue all = JS_GetGlobalObject(c), console = JS_NewObject(c);
    JS_SetPropertyStr(c, console, "log", JS_NewCFunction(c, Print, "log", 1));
    JS_SetPropertyStr(c, all, "console", console);
    JS_FreeValue(c, all);

    g_out.n = 0;
    JSValue v = JS_Eval(c, text, size, "script", JS_EVAL_TYPE_GLOBAL);
    int bad = JS_IsException(v) ? Failed(c) : 0;
    JSContext* at = c;
    for (int more = 1; !bad && more; ) {
        more = JS_ExecutePendingJob(r, &at);
        if (more < 0) bad = Failed(at);
    }
    return bad;
}

// Most of the work is the same for every video: yt-dlp's script looks for the few parts it needs in the 3 MB of
// YouTube's player. It can give these parts back and take them instead of the player, but yt-dlp does not use that.
// So we keep them, for the last few versions of the player, in files next to us.
#define PLAYER "\"type\": \"player\", \"player\": "
#define READY "\"type\": \"preprocessed\", \"preprocessed_player\": "
#define RESULT "\"preprocessed_player\":"
enum { KEEP = 3 };

// The end of a JSON string that begins at p, or NULL.
static const char* StringEnd(const char* p) {
    if (*p != '"') return NULL;
    for (p++; *p && *p != '"'; p++) if (*p == '\\' && !*++p) return NULL;
    return *p ? p + 1 : NULL;
}

// Where the parts of this player are kept. The name depends on everything in front of p: the player and yt-dlp's script.
static int KeptName(wchar_t* name, const char* text, const char* p) {
    unsigned long long h = 14695981039346656037ULL;
    for (; text < p; text++) h = (h ^ (unsigned char)*text) * 1099511628211ULL;
    DWORD n = GetModuleFileNameW(NULL, name, MAX_PATH);
    if (!n || n >= MAX_PATH) return 0;
    wchar_t* s = wcsrchr(name, L'\\');
    if (!s || s - name > MAX_PATH - 40) return 0;
    wsprintfW(s + 1, L"qjs-%08x%08x.cache", (unsigned)(h >> 32), (unsigned)h);
    return 1;
}

// Deletes the oldest of these files if there are too many.
static void DropOld(const wchar_t* name) {
    wchar_t path[MAX_PATH];
    lstrcpyW(path, name);
    wchar_t* file = wcsrchr(path, L'\\') + 1;
    for (int tries = 0; tries < 10; tries++) {
        WIN32_FIND_DATAW d, old;
        int n = 0;
        lstrcpyW(file, L"qjs-*.cache");
        HANDLE f = FindFirstFileW(path, &d);
        if (f == INVALID_HANDLE_VALUE) return;
        do if (!n++ || CompareFileTime(&d.ftLastWriteTime, &old.ftLastWriteTime) < 0) old = d; while (FindNextFileW(f, &d));
        FindClose(f);
        if (n <= KEEP || lstrlenW(old.cFileName) >= path + MAX_PATH - file) return;
        lstrcpyW(file, old.cFileName);
        if (!DeleteFileW(path)) return;
    }
}

static void Keep(const wchar_t* name, const char* p, size_t n) {
    wchar_t fresh[MAX_PATH];
    lstrcpyW(fresh, name);
    lstrcpyW(wcsrchr(fresh, L'.'), L".new");
    FILE* f = _wfopen(fresh, L"wb");
    if (!f) return;                    // then the next video takes as long as this one
    int ok = fwrite(p, 1, n, f) == n;
    if (fclose(f) || !ok || !MoveFileExW(fresh, name, MOVEFILE_REPLACE_EXISTING)) { DeleteFileW(fresh); return; }
    DropOld(name);
}

// Whether the script printed what yt-dlp wants to see.
static int Good(void) {
    static const char start[] = "{\"type\":\"result\"";
    return Add(&g_out, "", 1) && g_out.n-- && !strncmp(g_out.p, start, sizeof start - 1) && !strstr(g_out.p, "\"type\":\"error\"");
}

static int RunFast(const char* text, size_t size) {
    wchar_t name[MAX_PATH];
    const char* at = strstr(text, PLAYER);
    const char* player = at ? at + sizeof PLAYER - 1 : NULL;
    const char* end = player ? StringEnd(player) : NULL;
    if (!end || strncmp(end, ", \"requests\": ", 14) || !KeptName(name, text, end)) return Run(text, size);

    size_t n = 0;
    char* kept = ReadAll(name, &n);
    if (kept && StringEnd(kept) == kept + n) {
        Text t = { 0 };
        if (Add(&t, text, at - text) && Add(&t, READY, sizeof READY - 1) && Add(&t, kept, n) &&
            Add(&t, end, text + size - end + 1) && !Run(t.p, t.n - 1) && Good()) return 0;
        free(t.p);
    }
    free(kept);

    int bad = Run(text, size);
    if (bad || !Good()) return bad;
    const char* p = strstr(g_out.p, RESULT);
    const char* e = p ? StringEnd(p + sizeof RESULT - 1) : NULL;
    if (e) Keep(name, p + sizeof RESULT - 1, e - p - (sizeof RESULT - 1));
    return 0;
}

int wmain(int argc, wchar_t** argv) {
    if (argc != 3 || wcscmp(argv[1], L"--script")) {
        puts("QuickJS version " CONFIG_VERSION "\nusage: qjs --script FILE");
        return 1;
    }
    size_t size = 0;
    char* text = ReadAll(argv[2], &size);
    if (!text) { fputs("The script cannot be read\n", stderr); return 1; }
    _setmode(_fileno(stdout), _O_BINARY);
    // The user can still use the PC while this works. On an old one it takes a while.
    SetPriorityClass(GetCurrentProcess(), BELOW_NORMAL_PRIORITY_CLASS);
    int bad = RunFast(text, size);
    fwrite(g_out.p, 1, g_out.n, stdout);
    fflush(stdout);
    return bad;
}
