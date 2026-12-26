// Parity item 107: the daemon query
// string reader follows the Linux
// contract on both OSes: only a
// '%' followed by two hex digits
// decodes, '+' is a space, other
// '%' sequences stay literal (no
// throw, no partial parse), and
// the key is matched literally.
#include "lsm/daemon_query.hpp"

#include <cassert>
#include <iostream>
#include <string>

namespace {
using lsm::runtime::daemon_query_get;
using lsm::runtime::daemon_url_decode;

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
    // Plain and encoded values.
    expect(daemon_query_get("name=Tahoe", "name"),
           "Tahoe", "plain");
    expect(daemon_query_get("name=My%20VM", "name"),
           "My VM", "percent space");
    expect(daemon_query_get("name=My+VM", "name"),
           "My VM", "plus space");
    expect(daemon_query_get("path=C%3A%5CVMs", "path"),
           "C:\\VMs", "encoded path");
    expect(daemon_url_decode("%e3%83%86"),
           "\xe3\x83\x86", "utf8 bytes");

    // Non-hex or truncated '%' stays
    // literal instead of throwing or
    // partially parsing (the old
    // Windows reader threw on %zz
    // and read %2G as byte 0x02).
    expect(daemon_query_get("name=%zz", "name"),
           "%zz", "non-hex percent");
    expect(daemon_query_get("name=%2G", "name"),
           "%2G", "half-hex percent");
    expect(daemon_query_get("name=100%", "name"),
           "100%", "trailing percent");
    expect(daemon_query_get("name=100%2", "name"),
           "100%2", "truncated percent");

    // The key is matched literally:
    // an encoded key selects nothing.
    expect(daemon_query_get("%6eame=Tahoe", "name"),
           "", "encoded key");
    expect(daemon_query_get("na+me=Tahoe", "name"),
           "", "plus key");

    // First match wins, even empty;
    // parts without '=' never match;
    // a missing key reads empty.
    expect(daemon_query_get("name=&name=Tahoe", "name"),
           "", "first empty wins");
    expect(daemon_query_get("name&name=Tahoe", "name"),
           "Tahoe", "bare part skipped");
    expect(daemon_query_get("vm=Tahoe", "name"),
           "", "missing key");
    expect(daemon_query_get("", "name"), "", "empty");
    expect(daemon_query_get("a=1&name=x%3Dy&b=2", "name"),
           "x=y", "encoded equals in value");

    std::cout << "lsm_daemon_query_tests ok\n";
    return 0;
}
