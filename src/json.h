// Just enough JSON to pick values out of YouTube's answers, without building a tree in memory.
#pragma once
#include <string.h>
#include <string>

inline const char* JsonBlank(const char* p) { while (*p == ' ' || *p == '\n' || *p == '\r' || *p == '\t') p++; return p; }

// Goes from an opening quote to just after the closing one.
inline const char* JsonSkipString(const char* p) {
    for (p++; *p && *p != '"'; p++) if (*p == '\\' && p[1]) p++;
    return *p ? p + 1 : p;
}

// Goes to just after the value at p.
inline const char* JsonSkip(const char* p) {
    int depth = 0;
    for (p = JsonBlank(p); *p; ) {
        if (*p == '"') { p = JsonSkipString(p); if (!depth) return p; continue; }
        if (*p == '{' || *p == '[') depth++;
        else if (*p == '}' || *p == ']') { if (!depth) return p; if (!--depth) return p + 1; }
        else if (*p == ',' && !depth) return p;
        p++;
    }
    return p;
}

// Returns the value of a member of the object at p, or NULL.
inline const char* JsonGet(const char* p, const char* key) {
    if (!p || *(p = JsonBlank(p)) != '{') return NULL;
    size_t n = strlen(key);
    for (p = JsonBlank(p + 1); *p == '"'; ) {
        const char* k = p + 1;
        p = JsonBlank(JsonSkipString(p));
        if (*p != ':') return NULL;
        p = JsonBlank(p + 1);
        if (!strncmp(k, key, n) && k[n] == '"') return p;
        p = JsonBlank(JsonSkip(p));
        if (*p == ',') p = JsonBlank(p + 1);
    }
    return NULL;
}

// Returns the first element of the array at p, or the one after the element at p. NULL at the end.
inline const char* JsonFirst(const char* p) {
    if (!p || *(p = JsonBlank(p)) != '[') return NULL;
    p = JsonBlank(p + 1);
    return *p && *p != ']' ? p : NULL;
}
inline const char* JsonNext(const char* p) {
    p = JsonBlank(JsonSkip(p));
    return *p == ',' ? JsonBlank(p + 1) : NULL;
}

// Returns the string at p as UTF-8. Line ends become spaces, unless lines is set.
inline std::string JsonString(const char* p, bool lines = false) {
    std::string s;
    if (!p || *(p = JsonBlank(p)) != '"') return s;
    unsigned high = 0;
    for (p++; *p && *p != '"'; p++) {
        if (*p != '\\') { s += *p; continue; }
        if (!*++p) break;
        if (*p == 'n' && lines) { s += '\n'; continue; }
        if (*p != 'u') { s += *p == 'n' || *p == 'r' || *p == 't' ? ' ' : *p; continue; }
        unsigned c = 0;
        for (int i = 0; i < 4 && p[1]; i++) {
            char d = *++p;
            c = c * 16 + (d <= '9' ? d - '0' : (d | 32) - 'a' + 10);
        }
        if (c >= 0xD800 && c < 0xDC00) { high = c; continue; }
        if (c >= 0xDC00 && c < 0xE000) c = 0x10000 + ((high & 0x3FF) << 10) + (c & 0x3FF);
        if (c < 0x80) s += (char)c;
        else if (c < 0x800) { s += (char)(0xC0 | c >> 6); s += (char)(0x80 | (c & 63)); }
        else if (c < 0x10000) { s += (char)(0xE0 | c >> 12); s += (char)(0x80 | (c >> 6 & 63)); s += (char)(0x80 | (c & 63)); }
        else { s += (char)(0xF0 | c >> 18); s += (char)(0x80 | (c >> 12 & 63)); s += (char)(0x80 | (c >> 6 & 63)); s += (char)(0x80 | (c & 63)); }
    }
    return s;
}

// YouTube writes texts as {"simpleText":"..."} or {"runs":[{"text":"..."},...]}.
inline std::string JsonText(const char* p, bool lines = false) {
    if (const char* t = JsonGet(p, "simpleText")) return JsonString(t, lines);
    std::string s;
    for (const char* r = JsonFirst(JsonGet(p, "runs")); r; r = JsonNext(r)) s += JsonString(JsonGet(r, "text"), lines);
    return s;
}
