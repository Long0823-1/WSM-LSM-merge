#pragma once
// Parity item 109: the daemon HTTP
// request head parsing. On Linux a
// request is read until the header
// terminator within a 128 KiB header
// budget (past that, 431 "headers
// too large"; a connection that dies
// or stalls mid-headers for 15 s is
// closed without running a handler),
// then exactly Content-Length body
// bytes are read, with the length
// taken from the header of that
// exact name (case-insensitive, the
// last valid value wins, an invalid
// or overflowing value keeps the
// previous one). The Windows daemon
// had its own reader: it searched
// the whole header block for the
// substring "content-length:" (an
// X-Content-Length header, a header
// value or the request target
// mentioning it won over the real
// header, and the first match won),
// saturated an overflowing length
// instead of ignoring it, capped
// headers and body together at
// 256 KiB (a larger body was
// silently truncated, oversized
// headers ran the handler with an
// empty body instead of answering
// 431), gave up after 2 s, and ran
// the handler on a partial request
// when the connection died
// mid-headers. Both daemons now
// parse the request head here (the
// Linux parser, verbatim) and share
// the header budget, the 431 answer
// and the receive timeout.
#include <algorithm>
#include <cctype>
#include <cstddef>
#include <sstream>
#include <string>

namespace lsm::runtime {

// The Linux header budget: headers
// are read while the request so far
// is smaller than this and the
// terminator has not been seen.
inline constexpr std::size_t
    kDaemonHttpHeaderLimit = 131072;
inline constexpr int
    kDaemonHttpHeadersTooLargeCode = 431;
// The Linux per-recv timeout, in
// seconds, for headers and body.
inline constexpr int
    kDaemonHttpRecvTimeoutSeconds = 15;

inline std::size_t daemon_http_header_end(
    const std::string& req) {
    return req.find("\r\n\r\n");
}

// The Linux 431 body, byte for byte
// (its err_json of "headers too
// large").
inline std::string
daemon_http_headers_too_large_json() {
    return "{\"ok\":false,\"error\":"
           "\"headers too large\"}";
}

struct DaemonHttpRequestHead {
    std::string method;
    std::string path;
    std::string query;
    std::size_t content_length = 0;
};

// The Linux parser, verbatim: the
// request line is split on
// whitespace, the target is split
// at the first '?', and each
// following line whose name before
// the first ':' lowercases to
// exactly "content-length" sets the
// length via std::stoull (a value
// stoull rejects keeps the previous
// length, so the last valid header
// wins).
inline DaemonHttpRequestHead
daemon_http_parse_head(
    const std::string& head) {
    std::istringstream hs(head);
    std::string method, raw, version;
    hs >> method >> raw >> version;
    std::size_t content_length = 0;
    std::string line;
    while (std::getline(hs, line)) {
        auto p = line.find(':');
        if (p == std::string::npos) continue;
        std::string k = line.substr(0, p);
        std::transform(
            k.begin(), k.end(), k.begin(),
            [](unsigned char c) {
                return std::tolower(c);
            });
        if (k == "content-length") {
            try {
                content_length =
                    static_cast<std::size_t>(
                        std::stoull(
                            line.substr(p + 1)));
            } catch (...) {
            }
        }
    }
    DaemonHttpRequestHead out;
    out.method = method;
    out.content_length = content_length;
    std::string path = raw, query;
    auto q = raw.find('?');
    if (q != std::string::npos) {
        path = raw.substr(0, q);
        query = raw.substr(q + 1);
    }
    out.path = path;
    out.query = query;
    return out;
}

// Everything after the header
// terminator, or empty when there
// is none (the Linux body slice).
inline std::string daemon_http_body(
    const std::string& req) {
    auto pos = daemon_http_header_end(req);
    if (pos == std::string::npos) return {};
    return req.substr(pos + 4);
}

}  // namespace lsm::runtime
