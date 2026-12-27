// Parity item 89: the VM power answers
// (POST /api/vm/start|sleep|stop) follow the Linux
// contract on both OSes: {"ok":true} on success,
// 409 {"ok":false,"error":...} on failure. Linux
// bytes are pinned verbatim.
#include "lsm/vm_power_answers.hpp"

#include <cassert>
#include <iostream>
#include <string>

int main() {
    using namespace lsm::runtime;

    // Success: bare Linux answer, and the per-OS
    // fields appended after it (Linux start fields,
    // Windows state/ms diagnostics).
    assert(vm_power_success_json() == "{\"ok\":true}");
    assert(vm_power_success_json(
               ",\"action\":\"already_running\"") ==
           "{\"ok\":true,\"action\":\"already_running\"}");
    assert(vm_power_success_json(
               ",\"display_mode\":\"window\","
               "\"agent_forward\":true") ==
           "{\"ok\":true,\"display_mode\":\"window\","
           "\"agent_forward\":true}");
    assert(vm_power_success_json(
               ",\"state\":\"stopped\"") ==
           "{\"ok\":true,\"state\":\"stopped\"}");

    // Failure: 409 with the Linux error shape and
    // escaping, never 500 or 200 ok:false.
    assert(kVmPowerFailureHttpCode == 409);
    assert(vm_power_error_json("could not stop macOS") ==
           "{\"ok\":false,\"error\":"
           "\"could not stop macOS\"}");
    assert(vm_power_error_json("say \"hi\"\\\n") ==
           "{\"ok\":false,\"error\":"
           "\"say \\\"hi\\\"\\\\\\n\"}");

    // An empty detail falls back to the endpoint's
    // failure text instead of an empty error; the
    // Linux sleep/stop texts are verbatim.
    assert(std::string(kVmSleepFailureError) ==
           "QMP stop failed; macOS is not running "
           "through LSM.");
    assert(std::string(kVmStopFailureError) ==
           "could not stop macOS");
    assert(vm_power_error_json("", kVmSleepFailureError) ==
           "{\"ok\":false,\"error\":\"QMP stop failed; "
           "macOS is not running through LSM.\"}");
    assert(vm_power_error_json("detail", kVmStopFailureError) ==
           "{\"ok\":false,\"error\":\"detail\"}");

    // Parity item 139: the POST /api/vm/action
    // gate is the VM name, then the action --
    // existence is not an input, so an action
    // naming a VM that is not there proceeds to
    // answer by state instead of a 404.
    for (const char* action :
         {"start", "stop", "restart", "desktop"}) {
        const auto gate = vm_action_gate(true, action);
        assert(gate.proceed);
        assert(gate.code == 200);
    }
    {
        const auto gate = vm_action_gate(false, "start");
        assert(!gate.proceed);
        assert(gate.code == 400);
        assert(std::string(gate.error) ==
               "invalid VM name");
    }
    // The name is decided before the action, as
    // on Linux.
    {
        const auto gate = vm_action_gate(false, "bogus");
        assert(!gate.proceed);
        assert(std::string(gate.error) ==
               "invalid VM name");
    }
    for (const char* action :
         {"", "bogus", "Start", " start", "start "}) {
        const auto gate = vm_action_gate(true, action);
        assert(!gate.proceed);
        assert(gate.code == 400);
        assert(std::string(gate.error) ==
               "action must be start, stop, restart, "
               "or desktop");
    }

    // Parity item 178: a queued SIP change is
    // applied before a stopped VM's start,
    // desktop or restart -- whichever VM the
    // action names -- and never for a running VM
    // or the stop action, exactly as on Linux.
    for (const char* action :
         {"start", "desktop", "restart"}) {
        assert(vm_action_applies_queued_sip(
            false, action));
        assert(!vm_action_applies_queued_sip(
            true, action));
    }
    assert(!vm_action_applies_queued_sip(
        false, "stop"));
    assert(!vm_action_applies_queued_sip(
        true, "stop"));
    for (const char* action :
         {"", "bogus", "Start", " start"}) {
        assert(!vm_action_applies_queued_sip(
            false, action));
    }
    // The refusal text is the Linux bytes
    // verbatim.
    assert(vm_action_queued_sip_error(
               "Other", "disk gone") ==
           "Queued SIP settings could not be "
           "applied before starting Other: "
           "disk gone");

    std::cout << "lsm_vm_power_answers_tests: ok\n";
    return 0;
}
