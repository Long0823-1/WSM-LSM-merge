// Parity item 111: the daemon HTTP
// response head follows the Linux
// contract on both OSes: reason
// phrase always "X", Content-Length
// before Content-Type, the JSON
// default carries charset=utf-8,
// and CORS is limited to the
// Manager origin with methods GET,
// POST, OPTIONS (no "*", no
// DELETE).
#include "lsm/daemon_http_response.hpp"

#include <cassert>
#include <iostream>
#include <string>

namespace {
using lsm::runtime::daemon_http_response;

void expect(const std::string& got,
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
    // Default JSON answer on the
    // default Manager port.
    expect(daemon_http_response(
               200, "{\"ok\":true}", 17421),
           "HTTP/1.1 200 X\r\n"
           "Content-Length: 11\r\n"
           "Content-Type: application/json; "
           "charset=utf-8\r\n"
           "Access-Control-Allow-Origin: "
           "http://127.0.0.1:17421\r\n"
           "Access-Control-Allow-Methods: "
           "GET, POST, OPTIONS\r\n"
           "Access-Control-Allow-Headers: "
           "Content-Type\r\n"
           "Connection: close\r\n\r\n"
           "{\"ok\":true}",
           "default json");
    // An error code keeps the same
    // head shape and the "X" reason.
    expect(daemon_http_response(
               409, "{\"ok\":false}", 17421),
           "HTTP/1.1 409 X\r\n"
           "Content-Length: 12\r\n"
           "Content-Type: application/json; "
           "charset=utf-8\r\n"
           "Access-Control-Allow-Origin: "
           "http://127.0.0.1:17421\r\n"
           "Access-Control-Allow-Methods: "
           "GET, POST, OPTIONS\r\n"
           "Access-Control-Allow-Headers: "
           "Content-Type\r\n"
           "Connection: close\r\n\r\n"
           "{\"ok\":false}",
           "error code");
    // The CORS origin follows the
    // resolved manager port (an
    // explicit --port, item 110).
    expect(daemon_http_response(
               204, "", 27828),
           "HTTP/1.1 204 X\r\n"
           "Content-Length: 0\r\n"
           "Content-Type: application/json; "
           "charset=utf-8\r\n"
           "Access-Control-Allow-Origin: "
           "http://127.0.0.1:27828\r\n"
           "Access-Control-Allow-Methods: "
           "GET, POST, OPTIONS\r\n"
           "Access-Control-Allow-Headers: "
           "Content-Type\r\n"
           "Connection: close\r\n\r\n",
           "explicit port, empty body");
    // An explicit type is carried
    // verbatim (UI files, icons,
    // plain text), and Content-Length
    // counts body bytes, UTF-8
    // included.
    const std::string body = "\xe3\x83\x86";  // one kana
    expect(daemon_http_response(
               200, body, 17421,
               "text/plain"),
           "HTTP/1.1 200 X\r\n"
           "Content-Length: 3\r\n"
           "Content-Type: text/plain\r\n"
           "Access-Control-Allow-Origin: "
           "http://127.0.0.1:17421\r\n"
           "Access-Control-Allow-Methods: "
           "GET, POST, OPTIONS\r\n"
           "Access-Control-Allow-Headers: "
           "Content-Type\r\n"
           "Connection: close\r\n\r\n" +
               body,
           "explicit type, utf-8 body");
    std::cout << "daemon http response tests ok\n";
    return 0;
}
