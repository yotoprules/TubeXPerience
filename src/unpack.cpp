#include <windows.h>
#include <stdlib.h>
#include <string.h>
#include "unpack.h"
#define Z_SOLO
#include "zlib/zlib.h"
extern "C" {
#include "lzma/7z.h"
#include "lzma/7zAlloc.h"
#include "lzma/7zCrc.h"
}

typedef std::wstring Str;

static const char* const DAMAGED = "the downloaded file is damaged";
static const char* const STOPPED = "stopped";

struct Job {
    const UnpackOptions* o;
    Str folder;
    long long done, total;
    std::string* error;
};

static bool Fail(Job* j, const char* why) { *j->error = why; return false; }

static bool Tell(Job* j, size_t more) {
    j->done += more;
    return !j->o->progress || j->o->progress(j->o->context, j->done, j->total) || Fail(j, STOPPED);
}

// Turns a name from the archive into one below our folder, and makes the folders on the way.
// Names that would lead anywhere else are refused. An empty *path means that it is not wanted.
static bool Place(Job* j, Str name, bool folder, Str* path) {
    path->clear();
    for (size_t i = 0; i < name.size(); i++) if (name[i] == L'/') name[i] = L'\\';
    while (!name.empty() && name[name.size() - 1] == L'\\') name.erase(name.size() - 1);
    if (j->o->dropTop) {
        size_t p = name.find(L'\\');
        if (p == Str::npos) return true;
        name.erase(0, p + 1);
    }
    if (name.empty()) return true;
    for (size_t p = 0; p <= name.size(); ) {
        size_t q = name.find(L'\\', p);
        if (q == Str::npos) q = name.size();
        Str part = name.substr(p, q - p);
        if (part.empty() || part == L"." || part == L".." || part.find_first_of(L":*?\"<>|") != Str::npos)
            return Fail(j, "the downloaded file has names in it that do not belong there");
        p = q + 1;
    }
    size_t last = name.rfind(L'\\');
    Str file = last == Str::npos ? name : name.substr(last + 1);
    if (!folder && j->o->skip) for (const char* const* s = j->o->skip; *s; s++) {
        size_t n = strlen(*s), i = 0;
        while (i < n && i < file.size() && (file[i] | 32) == ((unsigned char)(*s)[i] | 32)) i++;
        if (i == n && n == file.size()) return true;
    }
    for (size_t p = name.find(L'\\'); p != Str::npos; p = name.find(L'\\', p + 1))
        CreateDirectoryW((j->folder + name.substr(0, p)).c_str(), NULL);
    *path = j->folder + name;
    if (folder) { CreateDirectoryW(path->c_str(), NULL); path->clear(); }
    return true;
}

static HANDLE Create(const Str& path) {
    SetFileAttributesW(path.c_str(), FILE_ATTRIBUTE_NORMAL);
    return CreateFileW(path.c_str(), GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, 0, NULL);
}

// In pieces, because one large write to a network drive can fail on XP.
static bool Write(Job* j, HANDLE f, const BYTE* d, size_t n) {
    while (n) {
        DWORD part = n > 65536 ? 65536 : (DWORD)n, w = 0;
        if (!WriteFile(f, d, part, &w, NULL) || w != part)
            return Fail(j, GetLastError() == ERROR_DISK_FULL ? "the disk is full" : "a file could not be written");
        d += part;
        n -= part;
        if (!Tell(j, part)) return false;
    }
    return true;
}

// ---------------------------------------------------------------- zip

static unsigned U16(const BYTE* p) { return p[0] | p[1] << 8; }
static unsigned U32(const BYTE* p) { return U16(p) | U16(p + 2) << 16; }

static void* ZAlloc(void*, unsigned n, unsigned size) { return calloc(n, size); }
static void ZFree(void*, void* p) { free(p); }

static bool Inflate(Job* j, HANDLE f, const BYTE* in, unsigned packed, unsigned size, unsigned crc, int method) {
    unsigned long sum = crc32(0, NULL, 0);
    if (method == 0) {
        if (packed != size) return Fail(j, DAMAGED);
        for (unsigned at = 0; at < size; at += 65536) {
            unsigned n = size - at < 65536 ? size - at : 65536;
            sum = crc32(sum, in + at, n);
            if (!Write(j, f, in + at, n)) return false;
        }
        return sum == crc || Fail(j, DAMAGED);
    }
    if (method != 8) return Fail(j, "the downloaded file is packed in an unknown way");
    static const unsigned PIECE = 65536;
    BYTE* out = (BYTE*)malloc(PIECE);
    if (!out) return Fail(j, "there is not enough memory");
    z_stream z;
    ZeroMemory(&z, sizeof z);
    z.zalloc = ZAlloc;
    z.zfree = ZFree;
    z.next_in = (BYTE*)in;
    z.avail_in = packed;
    bool ok = inflateInit2(&z, -15) == Z_OK || Fail(j, "there is not enough memory");
    for (int r = Z_OK; ok && r != Z_STREAM_END; ) {
        z.next_out = out;
        z.avail_out = PIECE;
        r = inflate(&z, Z_NO_FLUSH);
        unsigned n = PIECE - z.avail_out;
        if ((r != Z_OK && r != Z_STREAM_END) || z.total_out > size || (r == Z_OK && !n && !z.avail_in)) { ok = Fail(j, DAMAGED); break; }
        sum = crc32(sum, out, n);
        ok = Write(j, f, out, n);
    }
    if (ok && (z.total_out != size || sum != crc)) ok = Fail(j, DAMAGED);
    inflateEnd(&z);
    free(out);
    return ok;
}

bool Inflated(const void* in, size_t packed, void* out, size_t size) {
    z_stream z;
    ZeroMemory(&z, sizeof z);
    z.zalloc = ZAlloc;
    z.zfree = ZFree;
    z.next_in = (BYTE*)in;
    z.avail_in = (unsigned)packed;
    z.next_out = (BYTE*)out;
    z.avail_out = (unsigned)size;
    if (inflateInit2(&z, -15) != Z_OK) return false;
    bool ok = inflate(&z, Z_FINISH) == Z_STREAM_END && z.total_out == size;
    inflateEnd(&z);
    return ok;
}

static bool UnpackZip(Job* j, const BYTE* d, size_t size) {
    // The list of files is at the end, before a comment of up to 64 KB.
    size_t end = size - 22, low = end > 65535 ? end - 65535 : 0;
    while (U32(d + end) != 0x06054B50) if (end-- == low) return Fail(j, DAMAGED);
    unsigned count = U16(d + end + 10), at = U32(d + end + 16);
    for (int pass = 0; pass < 2; pass++) {             // the first one adds up the sizes
        size_t p = at;
        for (unsigned i = 0; i < count; i++) {
            if (p > size || size - p < 46 || U32(d + p) != 0x02014B50) return Fail(j, DAMAGED);
            const BYTE* e = d + p;
            unsigned flags = U16(e + 8), method = U16(e + 10), crc = U32(e + 16), packed = U32(e + 20), full = U32(e + 24),
                     n = U16(e + 28), start = U32(e + 42);
            if (size - p - 46 < n) return Fail(j, DAMAGED);
            p += 46 + n + U16(e + 30) + U16(e + 32);
            if (!pass) { j->total += full; continue; }

            wchar_t name[1024];
            int len = n ? MultiByteToWideChar(flags & 0x800 ? CP_UTF8 : CP_OEMCP, 0, (const char*)e + 46, n, name, 1023) : 0;
            if (len <= 0) return Fail(j, DAMAGED);
            bool folder = name[len - 1] == L'/' || name[len - 1] == L'\\';
            Str path;
            if (!Place(j, Str(name, len), folder, &path)) return false;
            if (path.empty()) { if (!Tell(j, full)) return false; continue; }
            if (flags & 1) return Fail(j, "the downloaded file has a password");
            if (start > size || size - start < 30 || U32(d + start) != 0x04034B50) return Fail(j, DAMAGED);
            size_t data = (size_t)start + 30 + U16(d + start + 26) + U16(d + start + 28);
            if (data > size || size - data < packed) return Fail(j, DAMAGED);
            HANDLE f = Create(path);
            if (f == INVALID_HANDLE_VALUE) return Fail(j, "a file could not be written");
            bool ok = Inflate(j, f, d + data, packed, full, crc, method);
            FILETIME local, utc;
            if (ok && DosDateTimeToFileTime(U16(e + 14), U16(e + 12), &local) && LocalFileTimeToFileTime(&local, &utc))
                SetFileTime(f, NULL, NULL, &utc);
            CloseHandle(f);
            if (!ok) { DeleteFileW(path.c_str()); return false; }
        }
    }
    return true;
}

// ---------------------------------------------------------------- 7z

struct Memory { ISeekInStream vt; const BYTE* d; size_t size, at; };

static SRes MemoryRead(ISeekInStreamPtr p, void* buf, size_t* n) {
    Memory* m = (Memory*)p;
    if (*n > m->size - m->at) *n = m->size - m->at;
    memcpy(buf, m->d + m->at, *n);
    m->at += *n;
    return SZ_OK;
}

static SRes MemorySeek(ISeekInStreamPtr p, Int64* pos, ESzSeek origin) {
    Memory* m = (Memory*)p;
    Int64 to = *pos + (origin == SZ_SEEK_SET ? 0 : origin == SZ_SEEK_CUR ? (Int64)m->at : (Int64)m->size);
    if (to < 0 || to > (Int64)m->size) return SZ_ERROR_READ;
    m->at = (size_t)to;
    *pos = to;
    return SZ_OK;
}

static bool Seven(Job* j, SRes r) {
    if (r == SZ_OK) return true;
    return Fail(j, r == SZ_ERROR_MEM ? "there is not enough memory. Close other programs and try again" :
                   r == SZ_ERROR_UNSUPPORTED ? "the downloaded file is packed in an unknown way" : DAMAGED);
}

// The files of a block are packed as one, so a whole block is in memory at a time.
static bool Unpack7z(Job* j, const BYTE* d, size_t size) {
    ISzAlloc alloc = { SzAlloc, SzFree }, temp = { SzAllocTemp, SzFreeTemp };
    Memory m;
    m.vt.Read = MemoryRead;
    m.vt.Seek = MemorySeek;
    m.d = d;
    m.size = size;
    m.at = 0;
    CLookToRead2 look;
    LookToRead2_CreateVTable(&look, False);
    BYTE* buf = (BYTE*)malloc(1 << 16);
    if (!buf) return Seven(j, SZ_ERROR_MEM);
    look.buf = buf;
    look.bufSize = 1 << 16;
    look.realStream = &m.vt;
    LookToRead2_INIT(&look);
    CrcGenerateTable();
    CSzArEx db;
    SzArEx_Init(&db);
    bool ok = Seven(j, SzArEx_Open(&db, &look.vt, &alloc, &temp));
    for (UInt32 i = 0; ok && i < db.NumFiles; i++) j->total += SzArEx_GetFileSize(&db, i);
    UInt32 block = 0xFFFFFFFF;
    BYTE* out = NULL;
    size_t outSize = 0;
    for (UInt32 i = 0; ok && i < db.NumFiles; i++) {
        size_t len = SzArEx_GetFileNameUtf16(&db, i, NULL);       // with the zero at the end
        if (len < 2 || len > 1024) { ok = Fail(j, DAMAGED); break; }
        UInt16 name[1024];
        SzArEx_GetFileNameUtf16(&db, i, name);
        bool folder = SzArEx_IsDir(&db, i);
        Str path;
        ok = Place(j, Str((const wchar_t*)name, len - 1), folder, &path);
        if (!ok) break;
        if (path.empty()) { ok = Tell(j, (size_t)SzArEx_GetFileSize(&db, i)); continue; }
        size_t offset = 0, n = 0;
        ok = Tell(j, 0) && Seven(j, SzArEx_Extract(&db, &look.vt, i, &block, &out, &outSize, &offset, &n, &alloc, &temp));
        if (!ok) break;
        HANDLE f = Create(path);
        if (f == INVALID_HANDLE_VALUE) { ok = Fail(j, "a file could not be written"); break; }
        ok = Write(j, f, out + offset, n);
        if (ok && SzBitWithVals_Check(&db.MTime, i)) {
            FILETIME t = { db.MTime.Vals[i].Low, db.MTime.Vals[i].High };
            SetFileTime(f, NULL, NULL, &t);
        }
        CloseHandle(f);
        if (!ok) DeleteFileW(path.c_str());
    }
    ISzAlloc_Free(&alloc, out);
    SzArEx_Free(&db, &alloc);
    free(buf);
    return ok;
}

bool Unpack(const wchar_t* archive, const wchar_t* folder, const UnpackOptions& options, std::string* error) {
    Job j = { &options, folder, 0, 0, error };
    if (j.folder.empty() || j.folder[j.folder.size() - 1] != L'\\') j.folder += L'\\';
    CreateDirectoryW(j.folder.c_str(), NULL);
    HANDLE f = CreateFileW(archive, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
    if (f == INVALID_HANDLE_VALUE) return Fail(&j, "the downloaded file is gone");
    DWORD size = GetFileSize(f, NULL);
    HANDLE m = size >= 32 && size != INVALID_FILE_SIZE ? CreateFileMappingW(f, NULL, PAGE_READONLY, 0, 0, NULL) : NULL;
    const BYTE* d = m ? (const BYTE*)MapViewOfFile(m, FILE_MAP_READ, 0, 0, 0) : NULL;
    static const BYTE SEVEN[] = { '7', 'z', 0xBC, 0xAF, 0x27, 0x1C };
    bool ok = !d ? Fail(&j, DAMAGED) : !memcmp(d, SEVEN, sizeof SEVEN) ? Unpack7z(&j, d, size) :
              !memcmp(d, "PK", 2) ? UnpackZip(&j, d, size) : Fail(&j, DAMAGED);
    if (d) UnmapViewOfFile(d);
    if (m) CloseHandle(m);
    CloseHandle(f);
    return ok;
}
