// Parity item 98: POST /api/desktop/open and
// the current-VM desktop action answer
// {"ok":true,"display_mode":"desktop",
// "action":...} on Linux (the action routes
// through the desktop/open handler). The
// Windows vm/action desktop answer omitted
// display_mode, disagreeing with its own
// desktop/open answer, and both Windows
// start-failure errors omitted the VM name.
// The shared answer shapes are pinned here.
#include "lsm/desktop_open_answers.hpp"

#include <cassert>
#include <iostream>
#include <string>

int main() {
    using namespace lsm::runtime;

    assert(desktop_open_success_json("started") ==
           "{\"ok\":true,\"display_mode\":"
           "\"desktop\",\"action\":\"started\"}");
    assert(desktop_open_success_json("restarted") ==
           "{\"ok\":true,\"display_mode\":"
           "\"desktop\",\"action\":\"restarted\"}");
    assert(desktop_open_already_open_json(true) ==
           "{\"ok\":true,\"display_mode\":"
           "\"desktop\",\"action\":\"already_open\""
           ",\"raised\":true}");
    assert(desktop_open_already_open_json(false) ==
           "{\"ok\":true,\"display_mode\":"
           "\"desktop\",\"action\":\"already_open\""
           ",\"raised\":false}");
    assert(desktop_open_needs_restart_json() ==
           "{\"ok\":false,\"needs_restart\":true,"
           "\"display_mode\":\"desktop\",\"error\":"
           "\"macOS is running headless; restart "
           "it to open the full desktop "
           "window.\"}");
    assert(desktop_open_start_error(
               "lsm-default", "boom") ==
           "Could not start the macOS desktop "
           "for lsm-default: boom");
    assert(std::string(
               kDesktopOpenNotInstalledError) ==
           "macOS is not installed yet. Finish "
           "setup before opening the desktop.");

    std::cout << "desktop open answers ok\n";
    return 0;
}
