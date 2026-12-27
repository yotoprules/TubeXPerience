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

static JSValue Print(JSContext* c, JSValueConst self, int n, JSValueConst* v) {
    (void)self;
    for (int i = 0; i < n; i++) {
        size_t len;
        const char* s = JS_ToCStringLen(c, &len, v[i]);
        if (!s) return JS_EXCEPTION;
        if (i) fputc(' ', stdout);
        fwrite(s, 1, len, stdout);
        JS_FreeCString(c, s);
    }
    fputc('\n', stdout);
    return JS_UNDEFINED;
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

    JSRuntime* r = JS_NewRuntime();
    JSContext* c = r ? JS_NewContext(r) : NULL;
    if (!c) { fputs("Not enough memory\n", stderr); return 1; }
    JS_SetMaxStackSize(r, 12 << 20);   // build.sh gives us 16 MB: the player's script is deeply nested
    JSValue all = JS_GetGlobalObject(c), console = JS_NewObject(c);
    JS_SetPropertyStr(c, console, "log", JS_NewCFunction(c, Print, "log", 1));
    JS_SetPropertyStr(c, all, "console", console);
    JS_FreeValue(c, all);

    JSValue v = JS_Eval(c, text, size, "script", JS_EVAL_TYPE_GLOBAL);
    int bad = JS_IsException(v) ? Failed(c) : 0;
    JSContext* at = c;
    for (int more = 1; !bad && more; ) {
        more = JS_ExecutePendingJob(r, &at);
        if (more < 0) bad = Failed(at);
    }
    fflush(stdout);
    // Windows takes the memory back faster than we could.
    return bad;
}
