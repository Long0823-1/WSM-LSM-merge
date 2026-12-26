// Parity item 100: the daemon on/off
// toggles (settings/auto-start,
// settings/idle-shutdown, update/auto)
// read the body the Linux way -- a body
// containing "on" is on, anything else
// off, answered {"ok":true}. Windows
// demanded exactly "on"/"off" and
// answered a bare 400 {"ok":false} (and a
// bare 500 {"ok":false} when auto-start
// failed to apply). The shared body rule
// and answer shapes (Linux bytes,
// including its escaping) are pinned here.
#include "lsm/daemon_toggle_answers.hpp"

#include <cassert>
#include <iostream>
#include <string>

int main() {
    using namespace lsm::runtime;

    // The Manager's exact bodies.
    assert(daemon_toggle_on("on"));
    assert(!daemon_toggle_on("off"));
    // Script bodies Linux accepts: trailing
    // newline, padding, JSON-ish.
    assert(daemon_toggle_on("on\n"));
    assert(daemon_toggle_on(" on "));
    assert(daemon_toggle_on("{\"on\":true}"));
    // Anything without "on" is off.
    assert(!daemon_toggle_on(""));
    assert(!daemon_toggle_on("off\n"));
    assert(!daemon_toggle_on("false"));

    assert(daemon_toggle_success_json() ==
           "{\"ok\":true}");
    assert(daemon_toggle_enabled_json(true) ==
           "{\"enabled\":true}");
    assert(daemon_toggle_enabled_json(false) ==
           "{\"enabled\":false}");
    assert(daemon_toggle_enabled_json(
               true, ",\"host_mib\":8192") ==
           "{\"enabled\":true,"
           "\"host_mib\":8192}");
    assert(daemon_toggle_error_json(
               "Could not change startup "
               "settings.") ==
           "{\"ok\":false,\"error\":\"Could "
           "not change startup settings.\"}");
    // Linux esc() verbatim: quote/backslash
    // escaped, newline/carriage return as
    // \n / \r, tab passed through raw.
    assert(daemon_toggle_escape(
               "a\"b\\c\nd\re\tf") ==
           "a\\\"b\\\\c\\nd\\re\tf");

    std::cout << "daemon toggle answers ok\n";
    return 0;
}
