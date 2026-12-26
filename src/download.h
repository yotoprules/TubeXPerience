// Files from GitHub and SourceForge. Nothing here knows the window or the programs that are fetched.
// All of it waits for the network, so it belongs in a thread of its own, with a Net of its own.
// The hosts must be in EXTRA_HOSTS in roots-extras.h, those that they send us on to as well.
#pragma once
#include <string>
#include "net.h"

// The tag of the newest release of a GitHub repository, such as "nicolaasjan/yt-dlp". It is read from
// where github.com/<repo>/releases/latest leads, which is one short answer and has no limit per hour.
bool LatestRelease(Net* n, const std::string& repo, std::string* tag, std::string* error);

// The address of a file of a release.
std::string ReleaseFile(const std::string& repo, const std::string& tag, const std::string& file);

// Fetches a short text, following the server to other addresses.
bool FetchText(Net* n, const std::string& url, std::string* text, std::string* error);

// The SHA-256 of a file in a list like SHA2-256SUMS, as 64 small letters and digits. Empty if it is not there.
std::string SumOf(const std::string& list, const std::string& file);

// Fetches a file. If the connection breaks off it goes on where it was, up to three times.
// sha256: what the file must have, as above, or it is deleted and the answer is false.
// progress: total is 0 if the server does not say. Returning false stops it, with "stopped" in *error.
typedef bool (*DownloadProgress)(void* context, long long done, long long total);
bool Download(Net* n, const std::string& url, const wchar_t* file, const std::string& sha256,
              DownloadProgress progress, void* context, std::string* error);

// The SHA-256 of a file, as above. Empty if it cannot be read.
std::string FileSum(const wchar_t* file);

// Compares numbers with dots, such as 2026.12.25.090211 and 2026.12.9, field by field. A letter in front
// is skipped and a field that is not there counts as 0. Below 0: a is older, 0: the same.
int CompareVersions(const char* a, const char* b);
