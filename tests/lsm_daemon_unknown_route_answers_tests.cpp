// Parity item 99: an unmatched daemon route
// is a 404 {"ok":false,"error":"unknown
// route: <method> <path>"} on Linux. The
// Windows daemon answered a bare
// {"error":"not_found"} -- no ok field and
// no method/path naming the miss. The
// shared answer shape (Linux bytes,
// including its escaping) is pinned here.
#include "lsm/daemon_unknown_route_answers.hpp"

#include <cassert>
#include <iostream>
#include <string>

int main() {
    using namespace lsm::runtime;

    assert(kDaemonUnknownRouteHttpCode == 404);
    assert(daemon_unknown_route_json(
               "GET", "/api/nope") ==
           "{\"ok\":false,\"error\":\"unknown "
           "route: GET /api/nope\"}");
    assert(daemon_unknown_route_json(
               "DELETE", "/api/vm/start") ==
           "{\"ok\":false,\"error\":\"unknown "
           "route: DELETE /api/vm/start\"}");
    // Linux esc() verbatim: quote/backslash
    // escaped, newline/carriage return as
    // \n / \r, tab passed through raw.
    assert(daemon_unknown_route_json(
               "GET", "/api/a\"b\\c") ==
           "{\"ok\":false,\"error\":\"unknown "
           "route: GET /api/a\\\"b\\\\c\"}");
    assert(daemon_unknown_route_escape(
               "a\nb\rc\td") == "a\\nb\\rc\td");

    std::cout << "daemon unknown route answers ok\n";
    return 0;
}
