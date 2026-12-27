// Parity item 77: Windows gains the Linux `lsm display-backend`
// command and GET/POST /api/settings/display-backend endpoint.
// "auto" (DirectComposition) is selectable; x11/wayland keep the
// per-VM settings form's 409 wording; anything else is the Linux
// 400. Linux behaviour/strings unchanged.
// Parity item 147: the endpoint body is the bare backend only;
// the per-VM settings form's "rootless_backend=auto" spelling
// (that belongs to /api/vm/settings) is refused 400 like Linux,
// not stripped and accepted.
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

    std::cout << "lsm_display_backend_tests ok\n";
    return 0;
}
