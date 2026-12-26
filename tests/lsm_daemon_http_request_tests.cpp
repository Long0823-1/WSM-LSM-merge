// Parity item 109: the daemon HTTP
// request head parsing follows the
// Linux contract on both OSes: the
// length comes from the header of
// exactly that name (the last valid
// value wins, an invalid or
// overflowing value keeps the
// previous one), headers share the
// 128 KiB budget and 431 answer,
// and the body is everything after
// the header terminator.
#include "lsm/daemon_http_request.hpp"

#include <cassert>
#include <iostream>
#include <limits>
#include <string>

namespace {
using lsm::runtime::daemon_http_body;
using lsm::runtime::daemon_http_header_end;
using lsm::runtime::daemon_http_headers_too_large_json;
using lsm::runtime::daemon_http_parse_head;
using lsm::runtime::kDaemonHttpHeaderLimit;
using lsm::runtime::kDaemonHttpHeadersTooLargeCode;
using lsm::runtime::kDaemonHttpRecvTimeoutSeconds;

void expect_head(const std::string& head,
                 const std::string& method,
                 const std::string& path,
                 const std::string& query,
                 std::size_t content_length,
                 const char* what) {
    const auto got = daemon_http_parse_head(head);
    if (got.method != method || got.path != path ||
        got.query != query ||
        got.content_length != content_length) {
        std::cerr << what << ": got " << got.method
                  << " " << got.path << " ?" << got.query
                  << " len=" << got.content_length
                  << " want " << method << " " << path
                  << " ?" << query
                  << " len=" << content_length << "\n";
        assert(false);
    }
}

void expect_str(const std::string& got,
                const std::string& want,
                const char* what) {
    if (got != want) {
        std::cerr << what << ": got [" << got
                  << "] want [" << want << "]\n";
        assert(false);
    }
}
}  // namespace

int main() {
    // Shared constants: the Linux
    // 128 KiB header budget, 431 and
    // 15 s receive timeout.
    assert(kDaemonHttpHeaderLimit == 131072);
    assert(kDaemonHttpHeadersTooLargeCode == 431);
    assert(kDaemonHttpRecvTimeoutSeconds == 15);
    expect_str(daemon_http_headers_too_large_json(),
               "{\"ok\":false,\"error\":"
               "\"headers too large\"}",
               "431 body");

    // Plain requests, with and
    // without a query.
    expect_head("GET /api/health HTTP/1.1\r\n"
                "Host: 127.0.0.1\r\n",
                "GET", "/api/health", "", 0,
                "plain get");
    expect_head("GET /api/vm/status?name=Tahoe&x=1 "
                "HTTP/1.1\r\n",
                "GET", "/api/vm/status",
                "name=Tahoe&x=1", 0, "query split");
    expect_head("GET /api/health? HTTP/1.1\r\n",
                "GET", "/api/health", "", 0,
                "empty query");
    expect_head("POST /api/vm/start HTTP/1.1\r\n"
                "Content-Type: application/json\r\n"
                "Content-Length: 2\r\n",
                "POST", "/api/vm/start", "", 2,
                "plain post");

    // The header name matches
    // case-insensitively and the
    // value may be tabbed.
    expect_head("POST /x HTTP/1.1\r\n"
                "cOnTeNt-LeNgTh:\t17\r\n",
                "POST", "/x", "", 17,
                "case and tab");

    // Only the exact header name
    // counts: an X-Content-Length, a
    // header value mentioning it, or
    // the request target mentioning
    // it never sets the length (the
    // old Windows substring search
    // read all three).
    expect_head("POST /x HTTP/1.1\r\n"
                "X-Content-Length: 999\r\n",
                "POST", "/x", "", 0,
                "x-content-length ignored");
    expect_head("POST /x HTTP/1.1\r\n"
                "X-Note: content-length: 999\r\n"
                "Content-Length: 5\r\n",
                "POST", "/x", "", 5,
                "value mention ignored");
    expect_head("POST /x?content-length:999 "
                "HTTP/1.1\r\n"
                "Content-Length: 5\r\n",
                "POST", "/x", "content-length:999",
                5, "target mention ignored");
    expect_head("POST /x HTTP/1.1\r\n"
                "Content-Length : 999\r\n",
                "POST", "/x", "", 0,
                "space before colon ignored");

    // The last valid header wins; a
    // value std::stoull rejects
    // (empty, non-numeric,
    // overflowing) keeps the
    // previous length instead of
    // saturating.
    expect_head("POST /x HTTP/1.1\r\n"
                "Content-Length: 5\r\n"
                "Content-Length: 9\r\n",
                "POST", "/x", "", 9,
                "last valid wins");
    expect_head("POST /x HTTP/1.1\r\n"
                "Content-Length: 5\r\n"
                "Content-Length: abc\r\n",
                "POST", "/x", "", 5,
                "invalid keeps previous");
    expect_head("POST /x HTTP/1.1\r\n"
                "Content-Length: abc\r\n",
                "POST", "/x", "", 0,
                "invalid alone is zero");
    expect_head("POST /x HTTP/1.1\r\n"
                "Content-Length:\r\n",
                "POST", "/x", "", 0,
                "empty value is zero");
    expect_head(
        "POST /x HTTP/1.1\r\n"
        "Content-Length: "
        "99999999999999999999999999\r\n",
        "POST", "/x", "", 0,
        "overflow keeps zero");
    expect_head(
        "POST /x HTTP/1.1\r\n"
        "Content-Length: 5\r\n"
        "Content-Length: "
        "99999999999999999999999999\r\n",
        "POST", "/x", "", 5,
        "overflow keeps previous");

    // std::stoull quirks, pinned as
    // on Linux: trailing junk is
    // ignored and a negative value
    // wraps.
    expect_head("POST /x HTTP/1.1\r\n"
                "Content-Length: 12abc\r\n",
                "POST", "/x", "", 12,
                "trailing junk");
    expect_head("POST /x HTTP/1.1\r\n"
                "Content-Length: -5\r\n",
                "POST", "/x", "",
                std::numeric_limits<std::size_t>::max() -
                    4,
                "negative wraps");

    // Header terminator and body
    // slice.
    const std::string req =
        "POST /x HTTP/1.1\r\n"
        "Content-Length: 4\r\n\r\n"
        "body\r\n\r\nmore";
    assert(daemon_http_header_end(req) ==
           req.find("\r\n\r\n"));
    expect_str(daemon_http_body(req),
               "body\r\n\r\nmore", "body slice");
    assert(daemon_http_header_end(
               "GET /x HTTP/1.1\r\n") ==
           std::string::npos);
    expect_str(daemon_http_body("GET /x HTTP/1.1\r\n"),
               "", "no terminator, no body");

    std::cout << "daemon http request tests passed\n";
    return 0;
}
