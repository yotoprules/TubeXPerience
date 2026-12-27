// HTTPS requests. XP's own TLS is too old for YouTube, so this brings its own.
#pragma once
#include <string>

struct Net;             // the connections of one thread, kept open between requests
Net* NetOpen();         // NULL if Windows has no network or no random numbers
void NetClose(Net* n);

struct NetAnswer {
    int status;              // the server's number, 0 if it did not answer
    long long total;         // length of the whole file, if a part of it was asked for
    std::string location;    // where to ask instead
    int newest;              // number of the newest piece of a live video, 0 if there is none
    // If set, the body goes here as it arrives and not to *body. Returning false breaks it off.
    // length is that of the whole answer, 0 if the server does not say.
    bool (*sink)(void* context, int status, size_t length, const char* data, size_t size);
    void* context;
    bool once;               // never send it twice, for what must not happen twice
    NetAnswer() : status(0), total(0), newest(0), sink(NULL), context(NULL), once(false) {}
};
// Sends a GET, or a POST of json if that is not empty. Returns false with a reason in *error.
// headers: extra header lines, each ending in \r\n.
bool NetGet(Net* n, const std::string& host, const std::string& path, const std::string& headers,
            const std::string& json, std::string* body, std::string* error,
            NetAnswer* answer = NULL);
