// Emoji. Windows XP has no pictures for them, so we bring our own (see art/emoji.py).
// Part of the window, included once, by main.cpp.
//
// Rich() turns each emoji of a text into one character from the range that Unicode leaves free for
// private use. DrawRich() then draws a small picture for it. A text without emoji never gets there.

static const Px EMOJI_SIZE = { 16 }, EMOJI_STEP = { 18 }, EMOJI_LINE = { 17 };
enum { EMOJI_FIRST = 0xE000, EMOJI_LAST = 0xF8FF, EMOJI_SLOTS = 128,
       // As they are in the program: 16 colors, then 4 bits for each dot. Each one is packed by itself.
       EMOJI_LARGE = 32, EMOJI_BYTES = 16 * 4 + EMOJI_LARGE * EMOJI_LARGE / 2 };

// These lie in the program file. Windows only reads the parts of it that are looked at.
static int g_emojiCount;
static const WORD* g_emojiStart;       // where the text of each one starts
static const wchar_t* g_emojiText;     // sorted, without the mark U+FE0F
static const BYTE* g_emojiAt;         // where each picture starts, 32 bit but not aligned
static const BYTE* g_emojiPixels;

static const void* Resource(int id) {
    HRSRC r = FindResourceW(g_inst, MAKEINTRESOURCEW(id), (LPCWSTR)RT_RCDATA);
    HGLOBAL h = r ? LoadResource(g_inst, r) : NULL;
    return h ? LockResource(h) : NULL;
}

static bool IsEmoji(wchar_t c) { return c >= EMOJI_FIRST && c <= EMOJI_LAST; }

static bool HasEmoji(const Str& s) {
    for (size_t i = 0; i < s.size(); i++) if (IsEmoji(s[i])) return true;
    return false;
}

// These are pictures by themselves. The other old symbols are letters unless U+FE0F follows.
static bool OldEmoji(wchar_t c) {
    return c == 0x231A || c == 0x231B || (c >= 0x23E9 && c <= 0x23EC) || c == 0x23F0 || c == 0x23F3 || c == 0x25FD || c == 0x25FE;
}

// The longest emoji that starts at a place in a text, or -1. Many consist of several characters.
static int FindEmoji(const Str& s, size_t at, size_t* end) {
    int lo = 0, hi = g_emojiCount, found = -1;
    size_t length = 0;
    for (size_t i = at; i < s.size() && lo < hi; ) {
        wchar_t c = s[i++];
        if (c == 0xFE0F && length) continue;
        // Narrows lo to hi down to those that have this character here.
        for (int side = 0; side < 2; side++) {
            int a = lo, b = hi;
            while (a < b) {
                int m = (a + b) / 2;
                size_t start = g_emojiStart[m], size = g_emojiStart[m + 1] - start;
                int have = size > length ? g_emojiText[start + length] : -1;
                if (side ? have <= c : have < c) a = m + 1; else b = m;
            }
            (side ? hi : lo) = a;
        }
        length++;
        if (lo < hi && g_emojiStart[lo + 1] - g_emojiStart[lo] == (int)length) { found = lo; *end = i; }
    }
    if (found < 0) return -1;
    bool mark = *end < s.size() && s[*end] == 0xFE0F;
    if (*end == at + 1 && s[at] < 0x2600 && !mark && !OldEmoji(s[at])) return -1;
    if (mark) ++*end;
    return found;
}

// Like Plain(), but keeps the emoji. The result is only for Text() and DrawRich().
static Str Rich(const Str& s) {
    if (!g_emojiCount) {
        const WORD* p = (const WORD*)Resource(EMOJI_DATA);
        if (!p) return Plain(s);
        g_emojiStart = p + 1;
        g_emojiText = (const wchar_t*)(p + 2 + p[0]);
        g_emojiAt = (const BYTE*)(g_emojiText + g_emojiStart[p[0]]);
        g_emojiPixels = g_emojiAt + (p[0] + 1) * 4;
        g_emojiCount = p[0];
    }
    Str r;
    for (size_t i = 0; i < s.size(); ) {
        wchar_t c = s[i];
        // Hebrew and Arabic run from right to left, which only Windows can draw properly.
        if ((c >= 0x590 && c < 0x900) || (c >= 0xFB1D && c < 0xFE00) || (c >= 0xFE70 && c < 0xFEFF)) return Plain(s);
        size_t end;
        int n = c >= 0xA9 || (i + 1 < s.size() && (s[i + 1] == 0xFE0F || s[i + 1] == 0x20E3)) ? FindEmoji(s, i, &end) : -1;
        if (n >= 0) { r += (wchar_t)(EMOJI_FIRST + n); i = end; continue; }
        if (!IsEmoji(c)) r += c;
        i++;
    }
    return r.empty() ? r : Plain(r);
}

// For the places where Windows draws the text itself.
static Str NoEmoji(const Str& s) {
    Str r;
    for (size_t i = 0; i < s.size(); i++)
        if (!IsEmoji(s[i]) && (s[i] != L' ' || (!r.empty() && r[r.size() - 1] != L' '))) r += s[i];
    return r;
}

static void DrawEmoji(HDC dc, int n, int x, int y) {
    // The ones used last are kept unpacked, below each other in one picture.
    // made: the size that they have there.
    static struct { HDC mem; HBITMAP bmp; DWORD* bits; int slots[EMOJI_SLOTS], next, made; } kept[2];
    auto& k = kept[g_sizeNow];
    HDC& mem = k.mem;
    HBITMAP& bmp = k.bmp;
    DWORD*& bits = k.bits;
    int *slots = k.slots, &next = k.next, &made = k.made;
    int side = EMOJI_SIZE;
    if (n >= g_emojiCount) return;
    if (made != side) {
        BITMAPINFO bi;
        ZeroMemory(&bi, sizeof bi);
        bi.bmiHeader.biSize = sizeof bi.bmiHeader;
        bi.bmiHeader.biWidth = side;
        bi.bmiHeader.biHeight = -side * EMOJI_SLOTS;
        bi.bmiHeader.biPlanes = 1;
        bi.bmiHeader.biBitCount = 32;
        DWORD* fresh;
        HBITMAP b = CreateDIBSection(NULL, &bi, DIB_RGB_COLORS, (void**)&fresh, NULL, 0);
        if (!b) return;
        if (!mem) mem = CreateCompatibleDC(NULL);
        SelectObject(mem, b);
        if (bmp) DeleteObject(bmp);
        bmp = b;
        bits = fresh;
        made = side;
        for (int i = 0; i < EMOJI_SLOTS; i++) slots[i] = -1;
    }
    int slot = 0;
    while (slot < EMOJI_SLOTS && slots[slot] != n) slot++;
    if (slot == EMOJI_SLOTS) {
        DWORD at[2], large[EMOJI_LARGE * EMOJI_LARGE], *to = large;
        struct { DWORD colors[16]; BYTE dots[EMOJI_BYTES - 64]; } p;
        memcpy(at, g_emojiAt + n * 4, sizeof at);
        if (!Inflated(g_emojiPixels + at[0], at[1] - at[0], &p, sizeof p)) return;
        for (size_t i = 0; i < sizeof p.dots; i++) { *to++ = p.colors[p.dots[i] >> 4]; *to++ = p.colors[p.dots[i] & 15]; }
        slot = next;
        next = (next + 1) % EMOJI_SLOTS;
        slots[slot] = n;
        GdiFlush();                    // what was here before may still be waiting to be drawn
        Resample(large, EMOJI_LARGE, bits + slot * side * side, side);
    }
    BLENDFUNCTION f = { AC_SRC_OVER, 0, 255, AC_SRC_ALPHA };
    AlphaBlend(dc, x, y, side, side, mem, 0, slot * side, side, side, f);
}

// Chinese, Japanese and emoji have no spaces between words: a line can end next to any of them.
static bool BreakAt(const Str& s, size_t i) {
    wchar_t a = s[i - 1], b = s[i];
    return a == L' ' || b == L' ' || (a >= 0x2E80 && (a < 0xD800 || a >= 0xDC00)) || (b >= 0x2E80 && (b < 0xDC00 || b >= 0xE000));
}

// DrawText for a text with emoji. Knows DT_WORDBREAK (which also breaks words that are too long),
// DT_SINGLELINE, DT_CENTER, DT_CALCRECT and DT_END_ELLIPSIS, which then keeps to the height of the rectangle.
static void DrawRich(HDC dc, const Str& s, RECT* r, UINT flags, int lineH) {
    int n = (int)s.size(), room = r->right - r->left;
    std::vector<int> x(n + 1);         // where each character would be if all were on one line
    for (int i = 0; i < n; ) {
        if (IsEmoji(s[i])) { x[i + 1] = x[i] + EMOJI_STEP; i++; continue; }
        if (s[i] == L'\n') { x[i + 1] = x[i]; i++; continue; }
        int e = i;
        while (e < n && !IsEmoji(s[e]) && s[e] != L'\n') e++;
        SIZE size;
        GetTextExtentExPointW(dc, &s[i], e - i, 0, NULL, &x[i + 1], &size);
        for (int k = i + 1; k <= e; k++) x[k] += x[i];
        i = e;
    }

    std::vector<POINT> lines;          // the first character of each, and the one after the last
    for (int start = 0; start <= n; ) {
        int stop = start;
        while (stop < n && (s[stop] != L'\n' || (flags & DT_SINGLELINE))) stop++;
        int e = start;
        while (e < stop && x[e + 1] - x[start] <= room) e++;
        if (e < stop && (flags & DT_WORDBREAK)) {
            int b = e;
            while (b > start && !BreakAt(s, b)) b--;
            if (b == start) b = e;     // one long word
            if (b > start && s[b] >= 0xDC00 && s[b] < 0xE000) b--;
            if (b == start) b++;
            POINT line = { start, b };
            lines.push_back(line);
            for (start = b; start < stop && s[start] == L' '; ) start++;
            if (start < stop) continue;
        } else {
            POINT line = { start, stop };
            lines.push_back(line);
        }
        start = stop + 1;
    }

    if (flags & DT_CALCRECT) {
        int w = 0;
        for (size_t i = 0; i < lines.size(); i++) if (x[lines[i].y] - x[lines[i].x] > w) w = x[lines[i].y] - x[lines[i].x];
        r->right = r->left + w;
        r->bottom = r->top + (int)lines.size() * lineH;
        return;
    }
    TEXTMETRICW tm;
    GetTextMetricsW(dc, &tm);
    size_t most = lines.size();
    if (flags & DT_END_ELLIPSIS) most = r->bottom - r->top < 2 * lineH ? 1 : (r->bottom - r->top) / lineH;
    for (size_t i = 0; i < lines.size() && i < most; i++) {
        int start = lines[i].x, e = lines[i].y, y = r->top + (int)i * lineH;
        bool cut = i + 1 == most && most < lines.size();
        if (cut) while (e < n && s[e] != L'\n') e++;
        int width = x[e] - x[start], left = r->left;
        cut = (flags & DT_END_ELLIPSIS) && (cut || width > room);
        if ((flags & DT_CENTER) && !cut) left += (room - width) / 2;
        if (cut) {
            SIZE dots;
            GetTextExtentPoint32W(dc, L"...", 3, &dots);
            while (e > start && x[e] - x[start] + dots.cx > room) e--;
            if (e > start && s[e - 1] >= 0xD800 && s[e - 1] < 0xDC00) e--;
            TextOutW(dc, left + x[e] - x[start], y + (lineH - tm.tmHeight) / 2, L"...", 3);
        }
        for (int k = start; k < e; ) {
            int at = left + x[k] - x[start];
            if (IsEmoji(s[k])) { DrawEmoji(dc, s[k] - EMOJI_FIRST, at + S(1), y + (lineH - EMOJI_SIZE) / 2); k++; continue; }
            int to = k;
            while (to < e && !IsEmoji(s[to])) to++;
            TextOutW(dc, at, y + (lineH - tm.tmHeight) / 2, &s[k], to - k);
            k = to;
        }
    }
}
