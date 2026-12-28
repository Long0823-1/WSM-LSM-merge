// Parity item 87: the app-launch contract carries
// vm_name and the queued-launch starting hint on both
// OSes, and an unregistered app is the Linux 409 error
// naming the VM. Parity item 130: an invalid VM name is
// the Linux 400 refusal, decided before the Windows
// other-VM restart_required 409. Parity item 195: a
// launch that cannot start macOS is the Linux 409
// refusal (not installed yet / could not start),
// not a queued 200 with the starting hint. Linux
// JSON bytes are pinned verbatim.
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

    // Item 130 gate: invalid beats restart_required;
    // a valid served (or unnamed, resolved to served)
    // name proceeds; a valid other VM is the Windows
    // restart_required refusal. Linux passes served=true.
    assert(app_launch_vm_gate(false, false) ==
           AppLaunchVmGate::InvalidVmName);
    assert(app_launch_vm_gate(false, true) ==
           AppLaunchVmGate::InvalidVmName);
    assert(app_launch_vm_gate(true, false) ==
           AppLaunchVmGate::RestartRequired);
    assert(app_launch_vm_gate(true, true) ==
           AppLaunchVmGate::Proceed);
    assert(kAppLaunchInvalidVmHttpCode == 400);
    assert(app_launch_invalid_vm_json() ==
           "{\"ok\":false,\"error\":\"invalid VM name\"}");

    // Item 195 start failure: the Linux 409 and
    // its two refusal texts verbatim, app named.
    assert(kAppLaunchStartFailureHttpCode == 409);
    assert(app_launch_not_installed_error("Safari") ==
           "macOS is not installed yet. Finish setup "
           "before opening Safari.");
    assert(app_launch_start_error(
               "Safari", "The macOS runtime didn't start.") ==
           "Could not start macOS to open Safari: "
           "The macOS runtime didn't start.");
    assert(app_launch_error_json(
               app_launch_not_installed_error("Safari")) ==
           "{\"ok\":false,\"error\":\"macOS is not "
           "installed yet. Finish setup before "
           "opening Safari.\"}");

    // Item 221: the not-installed launch refusal
    // fires only when not running and the disks
    // are not both there.
    assert(app_launch_refuses_not_installed(
        false, false));
    assert(!app_launch_refuses_not_installed(
        false, true));
    assert(!app_launch_refuses_not_installed(
        true, false));
    assert(!app_launch_refuses_not_installed(
        true, true));

    std::cout << "lsm_app_launch_status_tests: ok\n";
    return 0;
}
