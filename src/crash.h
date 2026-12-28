// If the program crashes, the log says where. Included once, by main.cpp.
//
// Only numbers are written: what happened, the place in the program, and what on the stack looks like a place in the
// program too, which shows how it got there. With the symbols of the same build they lead to the lines of the source.
// Nothing here may take memory from the heap, because that may be what is broken.

static wchar_t g_crashLog[MAX_PATH];

static bool ProgramAt(DWORD at) {
    MEMORY_BASIC_INFORMATION m;
    const DWORD RUNS = PAGE_EXECUTE | PAGE_EXECUTE_READ | PAGE_EXECUTE_READWRITE | PAGE_EXECUTE_WRITECOPY;
    return VirtualQuery((void*)at, &m, sizeof m) && m.AllocationBase == (void*)g_inst && m.State == MEM_COMMIT && (m.Protect & RUNS);
}

static void RestoreRamp();              // fade.h

static LONG WINAPI OnCrash(EXCEPTION_POINTERS* e) {
    static char b[2048];
    static wchar_t file[MAX_PATH];
    const EXCEPTION_RECORD* r = e->ExceptionRecord;
    const CONTEXT* c = e->ContextRecord;
    MEMORY_BASIC_INFORMATION m;
    DWORD base = VirtualQuery(r->ExceptionAddress, &m, sizeof m) ? (DWORD)m.AllocationBase : 0;
    if (!base || !GetModuleFileNameW((HMODULE)base, file, MAX_PATH)) lstrcpyW(file, L"?");
    const wchar_t* name = file;
    for (const wchar_t* p = file; *p; p++) if (*p == L'\\') name = p + 1;
    int n = wsprintfA(b, "CRASH: %08X at %08X, %ls + %X, about %08X. eax %08X ebx %08X ecx %08X edx %08X esi %08X edi %08X ebp %08X esp %08X\r\nCalled from:",
        r->ExceptionCode, r->ExceptionAddress, name, (DWORD)r->ExceptionAddress - base, r->NumberParameters > 1 ? r->ExceptionInformation[1] : 0,
        c->Eax, c->Ebx, c->Ecx, c->Edx, c->Esi, c->Edi, c->Ebp, c->Esp);
    if (VirtualQuery((void*)c->Esp, &m, sizeof m) && m.State == MEM_COMMIT && !(m.Protect & (PAGE_GUARD | PAGE_NOACCESS))) {
        const DWORD *p = (const DWORD*)(c->Esp & ~3), *end = (const DWORD*)((BYTE*)m.BaseAddress + m.RegionSize);
        for (int found = 0; p < end && found < 60; p++) if (ProgramAt(*p)) { n += wsprintfA(b + n, " %X", *p); found++; }
    }
    n += wsprintfA(b + n, "\r\n");
    HANDLE f = CreateFileW(g_crashLog, GENERIC_WRITE, FILE_SHARE_READ, NULL, OPEN_ALWAYS, 0, NULL);
    if (f != INVALID_HANDLE_VALUE) {
        SetFilePointer(f, 0, NULL, FILE_END);
        DWORD done;
        WriteFile(f, b, n, &done, NULL);
        CloseHandle(f);
    }
    RestoreRamp();                               // or the monitor stays dark
    return EXCEPTION_CONTINUE_SEARCH;            // Windows shows its own message
}

static void WatchForCrashes() {
    lstrcpynW(g_crashLog, g_log.c_str(), MAX_PATH);
    SetUnhandledExceptionFilter(OnCrash);
}
