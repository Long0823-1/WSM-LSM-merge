// Parity item 87: the app-launch contract carries
// vm_name and the queued-launch starting hint on both
// OSes, and an unregistered app is the Linux 409 error
// naming the VM. Linux JSON bytes are pinned verbatim.
#include "lsm/app_launch_status.hpp"

#include <cassert>
#include <iostream>
#include <string>

int main() {
    using namespace lsm::runtime;

    // Success answer, Linux field order and spelling.
    assert(app_launch_success_json("lsm-default", "") ==
           "{\"ok\":true,\"vm_name\":\"lsm-default\"}");
    assert(app_launch_success_json(
               "tahoe-1", app_launch_starting_hint("Safari")) ==
           "{\"ok\":true,\"vm_name\":\"tahoe-1\",\"hint\":"
           "\"macOS is starting; Safari will open when the "
           "guest agent connects.\"}");
    // Windows diagnostics ride after the Linux fields.
    assert(app_launch_success_json(
               "tahoe-1", "", ",\"dispatched\":true,\"ms\":12") ==
           "{\"ok\":true,\"vm_name\":\"tahoe-1\","
           "\"dispatched\":true,\"ms\":12}");
    // Quotes and newlines escape the Linux way.
    assert(app_launch_success_json("a\"b", "x\ny") ==
           "{\"ok\":true,\"vm_name\":\"a\\\"b\","
           "\"hint\":\"x\\ny\"}");

    // Hint choice: queued behind a starting macOS says so
    // even for Xcode; dispatched Xcode under 8 GB keeps
    // the Windows memory hint; anything else is silent.
    assert(app_launch_hint(false, "com.apple.dt.Xcode",
                           "Xcode", 5120) ==
           app_launch_starting_hint("Xcode"));
    assert(app_launch_hint(true, "com.apple.dt.Xcode",
                           "Xcode", 5120) ==
           std::string(app_launch_xcode_hint()));
    assert(app_launch_hint(true, "com.apple.dt.Xcode",
                           "Xcode", 8192)
               .empty());
    assert(app_launch_hint(true, "com.apple.Safari",
                           "Safari", 5120)
               .empty());

    // Unregistered app: Linux error text and err_json.
    assert(app_launch_not_registered_error(
               "tahoe-1", "com.example.Missing") ==
           "App is not registered in tahoe-1: "
           "com.example.Missing. Use Refresh apps in Mac "
           "Apps to fetch that VM's installed list.");
    assert(app_launch_error_json("nope \"x\"") ==
           "{\"ok\":false,\"error\":\"nope \\\"x\\\"\"}");

    std::cout << "lsm_app_launch_status_tests: ok\n";
    return 0;
}
