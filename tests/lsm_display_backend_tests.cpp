// Parity item 77: Windows gains the Linux `lsm display-backend`
// command and GET/POST /api/settings/display-backend endpoint.
// "auto" (DirectComposition) is selectable; x11/wayland keep the
// per-VM settings form's 409 wording; anything else is the Linux
// 400. Linux behaviour/strings unchanged.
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

    // Body normalisation: bare CLI value, trailing newline, and
    // the settings form's key=value spelling.
    assert(display_backend_from_body("auto") == "auto");
    assert(display_backend_from_body("auto\n") == "auto");
    assert(display_backend_from_body("rootless_backend=x11\r\n") ==
           "x11");
    assert(display_backend_from_body("") == "");

    // auto is accepted (resolves to DirectComposition).
    auto d = display_backend_windows_decision("auto\n");
    assert(d.code == 200 && d.backend == "auto" && d.error.empty());
    d = display_backend_windows_decision("rootless_backend=auto");
    assert(d.code == 200 && d.backend == "auto");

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
