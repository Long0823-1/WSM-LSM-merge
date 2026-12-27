// Parity item 77: Windows gains the Linux `lsm display-backend`
// command and GET/POST /api/settings/display-backend endpoint.
// "auto" (DirectComposition) is selectable; x11/wayland keep the
// per-VM settings form's 409 wording; anything else is the Linux
// 400. Linux behaviour/strings unchanged.
// Parity item 147: the endpoint body is the bare backend only;
// the per-VM settings form's "rootless_backend=auto" spelling
// (that belongs to /api/vm/settings) is refused 400 like Linux,
// not stripped and accepted.
// Parity item 148: the per-VM settings form's rootless_backend
// value is decided exactly (no trailing-whitespace drop), so
// "auto " is the Linux 400; only the endpoint body reading
// drops trailing newline/CR/space.
#include "lsm/display_backend.hpp"

#include <cassert>
#include <iostream>

int main() {
    using namespace lsm::runtime;

    // Valid names are exactly the Linux set.
    assert(display_backend_valid("auto"));
    assert(display_backend_valid("x11"));
    assert(display_backend_valid("wayland"));
    assert(!display_backend_valid(""));
    assert(!display_backend_valid("directcomposition"));
    assert(!display_backend_valid("AUTO"));

    // Body reading (item 147): bare CLI value and trailing
    // newline/CR/space only; the settings form's key=value
    // spelling stays whole and is not a valid backend.
    assert(display_backend_from_body("auto") == "auto");
    assert(display_backend_from_body("auto\n") == "auto");
    assert(display_backend_from_body("auto \r\n") == "auto");
    assert(display_backend_from_body("rootless_backend=x11\r\n") ==
           "rootless_backend=x11");
    assert(!display_backend_valid(
        display_backend_from_body("rootless_backend=auto")));
    assert(display_backend_from_body("") == "");

    // auto is accepted (resolves to DirectComposition).
    auto d = display_backend_windows_decision("auto\n");
    assert(d.code == 200 && d.backend == "auto" && d.error.empty());
    // Item 147: the key=value spelling is the Linux 400, for
    // auto and for x11 alike (not 200 / 409).
    d = display_backend_windows_decision("rootless_backend=auto");
    assert(d.code == 400 && d.backend == "rootless_backend=auto");
    assert(d.error ==
           "rootless backend must be auto, x11 or wayland");
    d = display_backend_windows_decision("rootless_backend=x11\n");
    assert(d.code == 400 && d.backend == "rootless_backend=x11");

    // x11/wayland are refused, naming the requested backend.
    d = display_backend_windows_decision("x11");
    assert(d.code == 409 && d.backend == "x11");
    assert(d.error ==
           "Windows WindowMode uses DirectComposition; the x11 "
           "backend is Linux-only.");
    d = display_backend_windows_decision("wayland");
    assert(d.code == 409 && d.backend == "wayland");
    assert(d.error ==
           "Windows WindowMode uses DirectComposition; the wayland "
           "backend is Linux-only.");

    // Anything else is the Linux 400, including empty.
    for (const char* bad : {"", "gtk", "AUTO", "auto " "x"}) {
        d = display_backend_windows_decision(bad);
        assert(d.code == 400);
        assert(d.error ==
               "rootless backend must be auto, x11 or wayland");
    }

    // Item 148: the settings-form value is exact. Trailing
    // space / tab / carriage return are not dropped, for auto
    // (not 200) and x11 alike (400, not the 409).
    for (const char* bad :
         {"auto ", "auto\t", "auto\r", "x11 ", " wayland"}) {
        d = display_backend_windows_decision_for_value(bad);
        assert(d.code == 400 && d.backend == bad);
        assert(d.error ==
               "rootless backend must be auto, x11 or wayland");
    }
    d = display_backend_windows_decision_for_value("auto");
    assert(d.code == 200 && d.backend == "auto" && d.error.empty());
    d = display_backend_windows_decision_for_value("x11");
    assert(d.code == 409 && d.backend == "x11");
    // The endpoint body reading still drops the trailing
    // newline/CR/space the CLI sends.
    d = display_backend_windows_decision("auto \r\n");
    assert(d.code == 200 && d.backend == "auto");

    std::cout << "lsm_display_backend_tests ok\n";
    return 0;
}
