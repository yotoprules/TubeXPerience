// Unpacks .zip and .7z files. Windows XP can only do the first, and not from a program.
#pragma once
#include <string>
#include <vector>

struct UnpackOptions {
    bool dropTop;                      // leave out the first folder of every name in the archive
    const char* const* skip;           // file names that are not wanted, ends with NULL. May be NULL
    // Called now and then with how much is done, in bytes. Returning false breaks it off.
    bool (*progress)(void* context, long long done, long long total);
    void* context;
    UnpackOptions() : dropTop(false), skip(NULL), progress(NULL), context(NULL) {}
};
// folder is made if it is not there. Everything in it that has the same name is replaced. Every file's
// checksum is verified. Returns false with a reason in *error, and what was unpacked until then stays.
bool Unpack(const wchar_t* archive, const wchar_t* folder, const UnpackOptions& options, std::string* error);

// Unpacks raw deflate data that is all in memory, and gives exactly size bytes. For the pictures in app.rc.
bool Inflated(const void* in, size_t packed, void* out, size_t size);
