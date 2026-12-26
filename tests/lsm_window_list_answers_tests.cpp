// Parity item 92: the WindowMode window list follows
// the Linux contract on both OSes -- /api/windows and
// its /api/stream/windows alias answer the same
// window-summary array (Linux field order/spelling,
// titles escaped the Linux way), empty outside window
// mode, while the rootless windows are hidden, or
// while the guest bridge is not connected for the
// named VM. Linux JSON bytes are pinned verbatim.
#include "lsm/window_list_answers.hpp"

#include <cassert>
#include <iostream>
#include <string>
#include <vector>

int main() {
    using namespace lsm::runtime;

    // No windows: the empty array both daemons answer
    // when the gating hides the list.
    assert(window_list_json({}) == "[]");

    // One window, Linux field order and spelling; a
    // quote/newline in the title escapes the Linux
    // way instead of breaking the JSON.
    WindowListEntry w;
    w.window_id = 42;
    w.pid = 1234;
    w.title = "Safari \"private\"\nwindow";
    w.x = 10;
    w.y = 20;
    w.width = 800;
    w.height = 600;
    w.visible = true;
    w.focused = true;
    w.frames_presented = 987;
    w.monitor = "DP-1";
    w.host_scale = 1.25;
    w.zoom = 2;
    w.minimized = false;
    w.frame_width = 1600;
    w.frame_height = 1200;
    assert(window_list_json({w}) ==
           "[{\"window_id\":42,\"pid\":1234,"
           "\"title\":\"Safari \\\"private\\\"\\nwindow\","
           "\"x\":10,\"y\":20,\"width\":800,\"height\":600,"
           "\"visible\":true,\"focused\":true,"
           "\"frames_presented\":987,\"monitor\":\"DP-1\","
           "\"host_scale\":1.25,\"zoom\":2,"
           "\"minimized\":false,\"frame_width\":1600,"
           "\"frame_height\":1200}]");

    // Two windows are comma-joined with no trailing
    // comma; defaults keep the Linux number spelling.
    WindowListEntry other;
    other.window_id = 43;
    other.title = "Finder";
    const std::string two = window_list_json({w, other});
    assert(two.find("},{\"window_id\":43") !=
           std::string::npos);
    assert(two.find("\"host_scale\":1,\"zoom\":1") !=
           std::string::npos);
    assert(two.back() == ']');

    // Item 92: the endpoint set, Linux verbatim; the
    // stream alias is the same list, not debug JSON.
    assert(window_list_endpoint("/api/windows"));
    assert(window_list_endpoint("/api/stream/windows"));
    assert(!window_list_endpoint("/api/stream/status"));
    assert(!window_list_endpoint("/api/vm/status"));

    // Item 92: the gating, Linux verbatim -- shown
    // only in window mode with visible rootless
    // windows and the bridge connected for the VM.
    assert(window_list_shown("window", true, true));
    assert(!window_list_shown("desktop", true, true));
    assert(!window_list_shown("window", false, true));
    assert(!window_list_shown("window", true, false));
    assert(!window_list_shown("", true, true));

    std::cout << "window list answers tests passed\n";
    return 0;
}
