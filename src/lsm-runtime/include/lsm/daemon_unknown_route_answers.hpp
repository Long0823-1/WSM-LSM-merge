#pragma once
// Parity item 99: an unmatched daemon route
// (unknown path, or a known path with the
// wrong method) is a 404
// {"ok":false,"error":"unknown route:
// <method> <path>"} on Linux, so a caller
// hitting a mistyped or not-yet-existing
// endpoint learns which route missed. The
// Windows daemon instead answered a bare
// {"error":"not_found"} -- no ok field for
// the Manager's error handling and no
// method/path naming the miss, so its toast
// could only say "not_found". Both daemons
// now build the answer here (Linux bytes
// unchanged, including its escaping).
#include <string>

namespace lsm::runtime {

inline constexpr int kDaemonUnknownRouteHttpCode =
    404;

// The Linux daemon's esc(), verbatim:
// quote/backslash escaped, newline and
// carriage return as \n / \r, everything
// else (tab included) passed through.
inline std::string daemon_unknown_route_escape(
    const std::string& s) {
    std::string o;
    for (char c : s) {
        if (c == '"' || c == '\\') o += '\\';
        if (c == '\n') o += "\\n";
        else if (c == '\r') o += "\\r";
        else o += c;
    }
    return o;
}

// {"ok":false,"error":"unknown route:
// <method> <path>"} -- the Linux err_json()
// shape, byte-identical.
inline std::string daemon_unknown_route_json(
    const std::string& method,
    const std::string& path) {
    return "{\"ok\":false,\"error\":\"" +
           daemon_unknown_route_escape(
               "unknown route: " + method + " " +
               path) +
           "\"}";
}

}  // namespace lsm::runtime
