// The cookies of YouTube from a browser on this PC, for the website sign-in (see website.h). Only browsers that are
// made from Firefox: they keep their cookies in a file that is not encrypted. Nothing is read before the user asks for it.
#pragma once
#include <windows.h>
#include <string>
#include <vector>

struct BrowserSignIn {
    std::wstring browser, profile;     // for the user, such as Firefox and default-release
    std::string cookies;               // as the text of a cookies.txt file, only YouTube's
    FILETIME changed;
};

bool IsCookieBase(const std::string& start);          // whether a file that starts like this is a cookies.sqlite
// The sign-ins at YouTube in a cookies.sqlite. There can be several, as Firefox has containers. False if it cannot be read.
bool ReadCookieBase(const std::wstring& path, std::vector<BrowserSignIn>* to);
// Those in all browsers of this Windows user, the one that was used last first. Returns how many profiles there are.
int FindBrowserSignIns(std::vector<BrowserSignIn>* to);
