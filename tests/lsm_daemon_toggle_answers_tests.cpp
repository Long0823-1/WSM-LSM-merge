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

    // Parity item 246: the Windows
    // idle-shutdown toggle persists as
    // the marker file (present = on),
    // read back after the write; only
    // a verified marker earns the
    // {"ok":true} answer.
    assert(idle_shutdown_toggle_persisted(
        true, true, true));
    assert(idle_shutdown_toggle_persisted(
        false, false, true));
    assert(!idle_shutdown_toggle_persisted(
        true, false, true));
    assert(!idle_shutdown_toggle_persisted(
        false, true, true));
    // A marker that cannot be stat'ed
    // proves neither state.
    assert(!idle_shutdown_toggle_persisted(
        true, true, false));
    assert(!idle_shutdown_toggle_persisted(
        false, false, false));
    assert(idle_shutdown_toggle_http_code(
               true) == 200);
    assert(idle_shutdown_toggle_http_code(
               false) == 500);
    // Success bytes unchanged; failure
    // names the setting like the
    // auto-start apply failure.
    assert(idle_shutdown_toggle_answer_json(
               true) == "{\"ok\":true}");
    assert(idle_shutdown_toggle_answer_json(
               false) ==
           "{\"ok\":false,\"error\":\"Could "
           "not change idle shutdown "
           "settings.\"}");

    // Parity item 277: the
    // update/auto toggle persists
    // as the Windows auto-update
    // marker (present = on) / the
    // Linux update-auto.txt value,
    // read back after the write;
    // only a verified state earns
    // the {"ok":true} answer.
    assert(update_auto_toggle_persisted(
        true, true, true));
    assert(update_auto_toggle_persisted(
        false, false, true));
    assert(!update_auto_toggle_persisted(
        true, false, true));
    assert(!update_auto_toggle_persisted(
        false, true, true));
    // A state that cannot be read
    // back proves neither.
    assert(!update_auto_toggle_persisted(
        true, true, false));
    assert(!update_auto_toggle_persisted(
        false, false, false));
    assert(update_auto_toggle_http_code(
               true) == 200);
    assert(update_auto_toggle_http_code(
               false) == 500);
    // Success bytes unchanged; failure
    // names the setting.
    assert(update_auto_toggle_answer_json(
               true) == "{\"ok\":true}");
    assert(update_auto_toggle_answer_json(
               false) ==
           "{\"ok\":false,\"error\":\"Could "
           "not change automatic update "
           "settings.\"}");

    std::cout << "daemon toggle answers ok\n";
    return 0;
}
