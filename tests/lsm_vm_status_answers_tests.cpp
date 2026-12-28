// Parity item 94: the VM status answer follows the
// Linux contract on both OSes -- GET
// /api/vm/status?name=<vm> answers that VM's own
// state/vm_name/current/installed/pid/exit_code/
// uptime_ms/qmp_reachable/guest_connected/
// open_windows/last_error/qemu_log_tail/vcpus/
// ram_mb/working_set_mb/platform (Linux field
// order/spelling), with the Windows diagnostics
// after the Linux fields. Linux JSON bytes are
// pinned verbatim.
#include "lsm/vm_status_answers.hpp"

#include <cassert>
#include <iostream>
#include <string>

int main() {
    using namespace lsm::runtime;

    // State decision, Linux verbatim.
    assert(vm_status_state(false, false, false) ==
           "not_installed");
    assert(vm_status_state(false, true, false) ==
           "booting");
    assert(vm_status_state(true, true, true) == "ready");
    assert(vm_status_state(true, true, false) ==
           "booting");
    assert(vm_status_state(true, false, false) ==
           "stopped");
    assert(vm_status_state(true, false, true) ==
           "stopped");

    // Defaults: Linux bytes verbatim.
    assert(vm_status_json(VmStatus{}) ==
           "{\"state\":\"stopped\",\"vm_name\":\"\","
           "\"current\":false,\"installed\":false,"
           "\"pid\":0,\"exit_code\":0,\"uptime_ms\":0,"
           "\"qmp_reachable\":false,"
           "\"guest_connected\":false,"
           "\"open_windows\":0,\"last_error\":\"\","
           "\"qemu_log_tail\":\"\",\"vcpus\":0,"
           "\"ram_mb\":0,\"working_set_mb\":0,"
           "\"platform\":\"linux\"}");

    // A running current VM, escaping included.
    VmStatus vs;
    vs.state = "ready";
    vs.vm_name = "tahoe\"1";
    vs.current = true;
    vs.installed = true;
    vs.pid = 4242;
    vs.exit_code = -1;
    vs.uptime_ms = 123456;
    vs.qmp_reachable = true;
    vs.guest_connected = true;
    vs.open_windows = 3;
    vs.last_error = "boom\\nnext";
    vs.qemu_log_tail = "line1\nline2\r";
    vs.vcpus = 4;
    vs.ram_mb = 8192;
    assert(vm_status_json(vs) ==
           "{\"state\":\"ready\","
           "\"vm_name\":\"tahoe\\\"1\","
           "\"current\":true,\"installed\":true,"
           "\"pid\":4242,\"exit_code\":-1,"
           "\"uptime_ms\":123456,"
           "\"qmp_reachable\":true,"
           "\"guest_connected\":true,"
           "\"open_windows\":3,"
           "\"last_error\":\"boom\\\\nnext\","
           "\"qemu_log_tail\":\"line1\\nline2\\r\","
           "\"vcpus\":4,\"ram_mb\":8192,"
           "\"working_set_mb\":0,"
           "\"platform\":\"linux\"}");

    // Windows: platform + working set + diagnostics
    // after the Linux fields.
    vs.platform = "windows";
    vs.working_set_mb = 2048;
    const std::string win = vm_status_json(
        vs, ",\"legacy_state\":\"running\","
            "\"headless\":false");
    assert(win.find("\"working_set_mb\":2048,"
                    "\"platform\":\"windows\","
                    "\"legacy_state\":\"running\","
                    "\"headless\":false}") !=
           std::string::npos);

    // Another VM: not current, counters zeroed.
    VmStatus other;
    other.state = vm_status_state(true, false, false);
    other.vm_name = "sonoma";
    other.installed = true;
    other.vcpus = 2;
    other.ram_mb = 4096;
    other.platform = "windows";
    assert(vm_status_json(other) ==
           "{\"state\":\"stopped\","
           "\"vm_name\":\"sonoma\","
           "\"current\":false,\"installed\":true,"
           "\"pid\":0,\"exit_code\":0,\"uptime_ms\":0,"
           "\"qmp_reachable\":false,"
           "\"guest_connected\":false,"
           "\"open_windows\":0,\"last_error\":\"\","
           "\"qemu_log_tail\":\"\",\"vcpus\":2,"
           "\"ram_mb\":4096,\"working_set_mb\":0,"
           "\"platform\":\"windows\"}");

    // Item 221: installed is both disks, and a
    // not-running served VM answers the Linux
    // state instead of vm.toml-only "stopped".
    assert(vm_disks_installed(true, true));
    assert(!vm_disks_installed(true, false));
    assert(!vm_disks_installed(false, true));
    assert(!vm_disks_installed(false, false));
    assert(vm_status_served_state(
               false, false, "stopped") ==
           "not_installed");
    assert(vm_status_served_state(
               true, false, "not_installed") ==
           "stopped");
    // A running served VM keeps the Windows
    // runtime vocabulary, disks or not.
    assert(vm_status_served_state(
               true, true, "waiting_for_guest") ==
           "waiting_for_guest");
    assert(vm_status_served_state(
               false, true, "paused") == "paused");

    std::cout << "lsm_vm_status_answers_tests ok\n";
    return 0;
}
