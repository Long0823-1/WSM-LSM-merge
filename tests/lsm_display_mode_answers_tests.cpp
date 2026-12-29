// Parity item 146: the display-mode
// endpoint body. Linux reads
// POST /api/settings/display-mode
// literally -- the bare mode with
// trailing newline / carriage
// return / space dropped -- and
// refuses the per-VM settings
// form's "display_mode=window"
// key=value spelling (that belongs
// to /api/vm/settings) with 400.
// The Windows daemon stripped that
// prefix and switched the mode for
// a body Linux refuses. The shared
// Linux reading is pinned here.
#include "lsm/display_mode_answers.hpp"

#include <cassert>
#include <iostream>

int main() {
    using namespace lsm::runtime;

    // The bare bodies the CLI and the
    // Manager post.
    assert(display_mode_from_body("window\n") == "window");
    assert(display_mode_from_body("desktop\n") == "desktop");
    assert(display_mode_from_body("window") == "window");
    assert(display_mode_valid(
        display_mode_from_body("window\n")));
    assert(display_mode_valid(
        display_mode_from_body("desktop\r\n")));

    // Trailing space drops, like Linux.
    assert(display_mode_from_body("window \n") == "window");
    assert(display_mode_valid(
        display_mode_from_body("desktop  ")));

    // The key=value spelling is not
    // stripped: it stays whole and is
    // not a valid mode, so both
    // daemons refuse it 400.
    assert(display_mode_from_body(
               "display_mode=window\n") ==
           "display_mode=window");
    assert(!display_mode_valid(
        display_mode_from_body(
            "display_mode=window\n")));
    assert(!display_mode_valid(
        display_mode_from_body(
            "display_mode=desktop")));

    // Nothing else is stripped:
    // leading whitespace, a trailing
    // tab and other values stay
    // invalid, like Linux.
    assert(!display_mode_valid(
        display_mode_from_body(" window\n")));
    assert(!display_mode_valid(
        display_mode_from_body("\nwindow\n")));
    assert(!display_mode_valid(
        display_mode_from_body("window\t\n")));
    assert(!display_mode_valid(
        display_mode_from_body("")));
    assert(!display_mode_valid(
        display_mode_from_body("Window\n")));
    assert(!display_mode_valid(
        display_mode_from_body("rootless\n")));

    // Parity item 248: persistence
    // is the raw file read back.
    // Only a readable file holding
    // exactly the requested mode
    // proves the change persisted;
    // the old mode still on disk
    // (write discarded/failed) and
    // an unreadable file prove
    // neither, and are answered
    // the named 500 instead of a
    // success that reverts at the
    // next start.
    assert(display_mode_persisted(
        "desktop", "desktop", true));
    assert(display_mode_persisted(
        "window", "window", true));
    assert(!display_mode_persisted(
        "desktop", "window", true));
    assert(!display_mode_persisted(
        "window", "desktop", true));
    assert(!display_mode_persisted(
        "desktop", "", true));
    assert(!display_mode_persisted(
        "desktop", "desktop", false));
    assert(display_mode_persist_http_code(
               true) == 200);
    assert(display_mode_persist_http_code(
               false) == 500);
    assert(display_mode_persist_error_json() ==
           "{\"ok\":false,\"error\":\"Could "
           "not change display mode "
           "settings.\"}");

    std::cout << "display mode answers ok\n";
    return 0;
}
