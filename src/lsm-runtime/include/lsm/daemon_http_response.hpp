#pragma once
// Parity item 111: the daemon HTTP
// response head. On Linux every
// daemon answer is "HTTP/1.1 <code>
// X" with Content-Length first, a
// default Content-Type of
// "application/json; charset=utf-8",
// and CORS limited to the Manager
// origin (http://127.0.0.1:<manager
// port>, methods GET, POST,
// OPTIONS). The Windows daemon
// built its own head: a spelled-out
// reason phrase, Content-Type
// first with a charset-less
// "application/json" default (so a
// client decoding the body as text
// could mangle the UTF-8 in VM/app
// names), Access-Control-Allow-
// Origin "*" (any web page the user
// had open could read the daemon's
// answers cross-origin), and DELETE
// among the allowed methods even
// though no route answers it. Both
// daemons now build the response
// here (the Linux head, verbatim);
// the Manager is served from the
// daemon's own origin, so the
// narrower CORS changes nothing for
// it.
#include <cstdint>
#include <sstream>
#include <string>

namespace lsm::runtime {

// The Linux response head, verbatim:
// the reason phrase is always "X",
// Content-Length precedes
// Content-Type, and the CORS origin
// is the Manager origin on the
// resolved manager port.
inline std::string daemon_http_response(
    int code, const std::string& body,
    std::uint16_t manager_port,
    const std::string& type =
        "application/json; charset=utf-8") {
    std::ostringstream o;
    o << "HTTP/1.1 " << code
      << " X\r\nContent-Length: " << body.size()
      << "\r\nContent-Type: " << type
      << "\r\nAccess-Control-Allow-Origin: "
         "http://127.0.0.1:"
      << manager_port
      << "\r\nAccess-Control-Allow-Methods: "
         "GET, POST, OPTIONS"
         "\r\nAccess-Control-Allow-Headers: "
         "Content-Type\r\nConnection: close\r\n\r\n"
      << body;
    return o.str();
}

}  // namespace lsm::runtime
