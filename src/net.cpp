#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <stdlib.h>
#include <string.h>
#include "mbedtls/ssl.h"
#include "mbedtls/entropy.h"
#include "mbedtls/ctr_drbg.h"
#include "net.h"
#include "roots.h"
#include "roots-extras.h"

enum { CONNECTIONS = 3, MAX_BODY = 4 << 20, TIMEOUT_MS = 15000 };

struct Connection {
    std::string host;
    SOCKET sock;
    mbedtls_ssl_context ssl;
    DWORD used;
};

struct Net {
    mbedtls_entropy_context entropy;
    mbedtls_ctr_drbg_context random;
    mbedtls_ssl_config config;
    mbedtls_x509_crt roots;
    mbedtls_x509_crt others;           // for EXTRA_HOSTS, read when the first of them is asked
    bool othersRead;
    Connection c[CONNECTIONS];
};

static int Send(void* p, const unsigned char* b, size_t n) {
    int r = send(((Connection*)p)->sock, (const char*)b, (int)n, 0);
    return r > 0 ? r : MBEDTLS_ERR_SSL_CONN_EOF;
}

static int Receive(void* p, unsigned char* b, size_t n) {
    int r = recv(((Connection*)p)->sock, (char*)b, (int)n, 0);
    return r > 0 ? r : r == 0 ? MBEDTLS_ERR_SSL_CONN_EOF : MBEDTLS_ERR_SSL_TIMEOUT;
}

Net* NetOpen() {
    // Google's servers take either cipher. ChaCha20 is the quicker one without AES hardware.
    static const int ciphers[] = {
        MBEDTLS_TLS_ECDHE_ECDSA_WITH_CHACHA20_POLY1305_SHA256, MBEDTLS_TLS_ECDHE_RSA_WITH_CHACHA20_POLY1305_SHA256,
        MBEDTLS_TLS_ECDHE_ECDSA_WITH_AES_128_GCM_SHA256, MBEDTLS_TLS_ECDHE_RSA_WITH_AES_128_GCM_SHA256, 0 };
    WSADATA wd;
    if (WSAStartup(MAKEWORD(2, 2), &wd)) return NULL;
    Net* n = new Net;
    for (int i = 0; i < CONNECTIONS; i++) n->c[i].sock = INVALID_SOCKET, n->c[i].used = 0;
    mbedtls_entropy_init(&n->entropy);
    mbedtls_ctr_drbg_init(&n->random);
    mbedtls_ssl_config_init(&n->config);
    mbedtls_x509_crt_init(&n->roots);
    mbedtls_x509_crt_init(&n->others);
    n->othersRead = false;
    if (mbedtls_ctr_drbg_seed(&n->random, mbedtls_entropy_func, &n->entropy, NULL, 0) ||
        mbedtls_x509_crt_parse(&n->roots, (const unsigned char*)ROOTS, sizeof ROOTS) ||
        mbedtls_ssl_config_defaults(&n->config, MBEDTLS_SSL_IS_CLIENT, MBEDTLS_SSL_TRANSPORT_STREAM,
                                    MBEDTLS_SSL_PRESET_DEFAULT)) return NULL;
    mbedtls_ssl_conf_authmode(&n->config, MBEDTLS_SSL_VERIFY_REQUIRED);
    mbedtls_ssl_conf_ca_chain(&n->config, &n->roots, NULL);
    mbedtls_ssl_conf_rng(&n->config, mbedtls_ctr_drbg_random, &n->random);
    mbedtls_ssl_conf_ciphersuites(&n->config, ciphers);
    return n;
}

static void Close(Connection* c) {
    if (c->sock == INVALID_SOCKET) return;
    mbedtls_ssl_free(&c->ssl);
    closesocket(c->sock);
    c->sock = INVALID_SOCKET;
}

void NetClose(Net* n) {
    for (int i = 0; i < CONNECTIONS; i++) Close(&n->c[i]);
    mbedtls_ssl_config_free(&n->config);
    mbedtls_x509_crt_free(&n->roots);
    mbedtls_x509_crt_free(&n->others);
    mbedtls_ctr_drbg_free(&n->random);
    mbedtls_entropy_free(&n->entropy);
    delete n;
}

static std::string Code(const char* what, int e) {
    char b[80];
    wsprintfA(b, "%s (%s%x)", what, e < 0 ? "-" : "", e < 0 ? -e : e);
    return b;
}

// Google's servers must have a certificate from one of the few that Google uses, the others from a wider choice.
static bool IsExtra(const std::string& host) {
    for (size_t i = 0; i < sizeof EXTRA_HOSTS / sizeof *EXTRA_HOSTS; i++) {
        const char* e = EXTRA_HOSTS[i];
        size_t n = strlen(e);
        if (host == e || (*e == '.' && (host == e + 1 || (host.size() > n && host.compare(host.size() - n, n, e) == 0)))) return true;
    }
    return false;
}

static bool Connect(Net* n, Connection* c, const std::string& host, std::string* error) {
    addrinfo want, *list = NULL;
    ZeroMemory(&want, sizeof want);
    want.ai_family = AF_INET;
    want.ai_socktype = SOCK_STREAM;
    int e = getaddrinfo(host.c_str(), "443", &want, &list);
    if (e) { *error = Code("no address found for the server", e); return false; }
    for (addrinfo* a = list; a && c->sock == INVALID_SOCKET; a = a->ai_next) {
        SOCKET s = socket(AF_INET, SOCK_STREAM, 0);
        DWORD ms = TIMEOUT_MS;
        setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, (char*)&ms, sizeof ms);
        setsockopt(s, SOL_SOCKET, SO_SNDTIMEO, (char*)&ms, sizeof ms);
        if (connect(s, a->ai_addr, (int)a->ai_addrlen) == 0) c->sock = s;
        else { e = WSAGetLastError(); closesocket(s); }
    }
    freeaddrinfo(list);
    if (c->sock == INVALID_SOCKET) { *error = Code("no connection to the server", e); return false; }
    c->host = host;
    mbedtls_ssl_init(&c->ssl);
    e = mbedtls_ssl_setup(&c->ssl, &n->config);
    if (!e) e = mbedtls_ssl_set_hostname(&c->ssl, host.c_str());
    if (!e && IsExtra(host)) {
        if (!n->othersRead) e = mbedtls_x509_crt_parse(&n->others, (const unsigned char*)EXTRA_ROOTS, sizeof EXTRA_ROOTS);
        n->othersRead = !e;
        if (!e) mbedtls_ssl_set_hs_ca_chain(&c->ssl, &n->others, NULL);
    }
    if (!e) {
        mbedtls_ssl_set_bio(&c->ssl, c, Send, Receive, NULL);
        e = mbedtls_ssl_handshake(&c->ssl);
    }
    if (!e) return true;
    *error = Code(e == MBEDTLS_ERR_X509_CERT_VERIFY_FAILED ? "the server's certificate is not one that we trust"
                                                          : "no secure connection to the server", e);
    Close(c);
    return false;
}

// Reads more of the answer into *in. False when the connection has ended.
static bool More(Connection* c, std::string* in) {
    static const int SIZE = 16384;
    size_t at = in->size();
    in->resize(at + SIZE);
    int r;
    do r = mbedtls_ssl_read(&c->ssl, (unsigned char*)&(*in)[at], SIZE);
    while (r == MBEDTLS_ERR_SSL_WANT_READ || r == MBEDTLS_ERR_SSL_WANT_WRITE);
    in->resize(at + (r > 0 ? r : 0));
    return r > 0;
}

// Finds a header in lower-cased header text and returns its value.
static std::string Header(const std::string& head, const char* name) {
    size_t p = head.find(std::string("\r\n") + name + ":");
    if (p == std::string::npos) return std::string();
    p = head.find_first_not_of(' ', p + 3 + strlen(name));
    return head.substr(p, head.find('\r', p) - p);
}

enum Result { DONE, FAILED, STALE };    // STALE: the server had closed the old connection

static Result Exchange(Connection* c, const std::string& request, std::string* body, std::string* error,
                       NetAnswer* answer) {
    for (size_t sent = 0; sent < request.size(); ) {
        int r = mbedtls_ssl_write(&c->ssl, (const unsigned char*)request.data() + sent, request.size() - sent);
        if (r <= 0) return STALE;
        sent += r;
    }
    std::string in;
    size_t end;
    while ((end = in.find("\r\n\r\n")) == std::string::npos) {
        if (in.size() > 65536) { *error = "the server's answer made no sense"; return FAILED; }
        if (!More(c, &in)) { *error = "the server did not answer"; return in.empty() ? STALE : FAILED; }
    }
    std::string head = in.substr(0, end + 2);
    in.erase(0, end + 4);
    std::string plain = head;          // addresses keep their capitals
    for (size_t i = 0; i < head.size(); i++) if (head[i] >= 'A' && head[i] <= 'Z') head[i] += 32;
    int status = head.size() > 12 ? atoi(head.c_str() + 9) : 0;
    std::string length = Header(head, "content-length"), range = Header(head, "content-range");
    answer->status = status;
    answer->total = range.find('/') == std::string::npos ? 0 : _atoi64(range.c_str() + range.find('/') + 1);
    answer->newest = atoi(Header(head, "x-head-seqnum").c_str());
    size_t to = head.find("\r\nlocation:");
    if (status >= 301 && status <= 308 && to != std::string::npos) {
        to = plain.find_first_not_of(' ', to + 11);
        answer->location = plain.substr(to, plain.find('\r', to) - to);
    }
    const char* cut = "the connection broke off";

    bool stream = answer->sink && (status == 200 || status == 206);
    body->clear();
    if (status == 204 || status == 304) {}       // these never have a body
    else if (Header(head, "transfer-encoding").find("chunked") != std::string::npos) {
        for (;;) {
            size_t eol;
            while ((eol = in.find("\r\n")) == std::string::npos)
                if (!More(c, &in)) { *error = cut; return FAILED; }
            size_t size = strtoul(in.c_str(), NULL, 16);
            if (stream && size) {
                in.erase(0, eol + 2);
                for (size_t left = size; ; ) {
                    size_t n = in.size() < left ? in.size() : left;
                    if (n && !answer->sink(answer->context, status, 0, in.data(), n)) { *error = "not wanted any more"; return FAILED; }
                    in.erase(0, n);
                    if (!(left -= n)) break;
                    if (!More(c, &in)) { *error = cut; return FAILED; }
                }
                while (in.size() < 2) if (!More(c, &in)) { *error = cut; return FAILED; }
                in.erase(0, 2);
                continue;
            }
            if (size > MAX_BODY || body->size() + size > MAX_BODY) { *error = "the answer is too long"; return FAILED; }
            while (in.size() < eol + 2 + size + 2)
                if (!More(c, &in)) { *error = cut; return FAILED; }
            body->append(in, eol + 2, size);
            in.erase(0, eol + 2 + size + 2);
            if (!size) break;
        }
    } else if (!length.empty()) {
        size_t size = strtoul(length.c_str(), NULL, 10);
        if (stream) {
            for (size_t got = 0; ; ) {
                if (in.size() > size - got) in.resize(size - got);
                got += in.size();
                if (!in.empty() && !answer->sink(answer->context, status, size, in.data(), in.size())) { *error = "not wanted any more"; return FAILED; }
                in.clear();
                if (got >= size) break;
                if (!More(c, &in)) { *error = cut; return FAILED; }
            }
            if (Header(head, "connection").find("close") != std::string::npos) Close(c);
            return DONE;
        }
        if (size > MAX_BODY) { *error = "the answer is too long"; return FAILED; }
        while (in.size() < size) if (!More(c, &in)) { *error = cut; return FAILED; }
        body->assign(in, 0, size);
    } else if (stream) {
        do {
            if (!in.empty() && !answer->sink(answer->context, status, 0, in.data(), in.size())) { *error = "not wanted any more"; return FAILED; }
            in.clear();
        } while (More(c, &in));
        Close(c);
    } else {
        while (in.size() < MAX_BODY && More(c, &in)) {}
        body->swap(in);
        Close(c);
    }
    if (Header(head, "connection").find("close") != std::string::npos) Close(c);
    if (status == 200 || status == 204 || status == 206) return DONE;
    char b[48];
    wsprintfA(b, "the server answered with error %d", status);
    *error = b;
    return FAILED;
}

bool NetGet(Net* n, const std::string& host, const std::string& path, const std::string& headers,
            const std::string& json, std::string* body, std::string* error, NetAnswer* answer) {
    NetAnswer unwanted;
    if (!answer) answer = &unwanted;
    std::string request = (json.empty() ? "GET " : "POST ") + path + " HTTP/1.1\r\nHost: " + host + "\r\n" + headers;
    if (!json.empty()) {
        char b[80];
        wsprintfA(b, "Content-Type: application/json\r\nContent-Length: %u\r\n", (unsigned)json.size());
        request += b;
    }
    request += "\r\n" + json;

    Connection* c = &n->c[0];
    for (int i = 0; i < CONNECTIONS; i++) {
        Connection* k = &n->c[i];
        if (k->sock != INVALID_SOCKET && k->host == host) { c = k; break; }
        if (k->used < c->used) c = k;
    }
    // An old connection may turn out to be closed, and then the request is sent again.
    if (c->sock != INVALID_SOCKET && (c->host != host || answer->once)) Close(c);
    c->used = GetTickCount();
    bool reused = c->sock != INVALID_SOCKET;
    for (;;) {
        answer->status = 0;
        answer->total = 0;
        answer->location.clear();
        if (c->sock == INVALID_SOCKET && !Connect(n, c, host, error)) return false;
        Result r = Exchange(c, request, body, error, answer);
        if (r == DONE) return true;
        // After an error the server's next answer would be read wrongly, so start afresh.
        Close(c);
        if (r != STALE || !reused) {
            if (error->empty()) *error = "the connection broke off";
            return false;
        }
        reused = false;
    }
}
