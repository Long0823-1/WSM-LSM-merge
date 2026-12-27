#pragma once
// Parity item 89: the VM power answers follow the
// Linux contract. POST /api/vm/start, /api/vm/sleep
// and /api/vm/stop answer {"ok":true} on success
// (Linux adds its action/display_mode/agent_forward
// fields on start) and 409 {"ok":false,"error":...}
// on failure, so the Manager's toast path
// (r.error) and any status-code check see the same
// shape on both OSes. The Windows daemon answered
// start/stop failures with 500, and a failed sleep
// with 200 {"ok":false} and no error at all -- the
// pause error was discarded, so a sleep that never
// happened looked like a success to every caller
// that checks the status code. The shapes live here
// so both OSes pin them; Linux bytes are unchanged.
// Windows keeps its state/ms diagnostic fields after
// the Linux fields, as in item 87.
#include <string>

namespace lsm::runtime {

// The Linux daemon's esc(), verbatim.
inline std::string vm_power_json_escape(
    const std::string& s) {
    std::string o;
    for (char c : s) {
        if (c == '"' || c == '\\') o += '\\';
        if (c == '\n') o += "\\n";
        else if (c == '\r') o += "\\r";
        else o += c;
    }
    return o;
}

// Every Linux power failure is a 409, never a 500
// and never a 200 with ok:false.
inline constexpr int kVmPowerFailureHttpCode = 409;

// The Linux sleep/stop failure texts, verbatim.
// Windows passes its own sleep fallback (its pause
// error text) so the LSM wording stays on Linux.
inline constexpr const char* kVmSleepFailureError =
    "QMP stop failed; macOS is not running through LSM.";
inline constexpr const char* kVmStopFailureError =
    "could not stop macOS";

// The Linux success answer, verbatim. `extra` is
// appended after the Linux fields (per-OS
// diagnostics); on Linux it carries the existing
// action/display_mode/agent_forward fields, so its
// bytes are unchanged.
inline std::string vm_power_success_json(
    const std::string& extra = "") {
    return "{\"ok\":true" + extra + "}";
}

// The Linux err_json(), verbatim. An empty detail
// falls back to the endpoint's Linux failure text
// instead of answering an empty error.
inline std::string vm_power_error_json(
    const std::string& error,
    const std::string& fallback = "") {
    return "{\"ok\":false,\"error\":\"" +
           vm_power_json_escape(error.empty() ? fallback
                                              : error) +
           "\"}";
}

// Parity item 139: the POST /api/vm/action gate
// follows the Linux contract. Linux validates the
// VM name, then the action, and never asks whether
// the VM folder exists: an action naming a VM that
// is not there still answers by state -- stop is
// the 200 already_stopped (nothing is running),
// start/restart/desktop reach the runtime and fail
// as the 409 "VM <action> failed for <name>: ...",
// and an unknown action is the 400 below. The
// Windows daemon inserted a folder check between
// the name and action checks, so the same request
// answered 404 "VM not found: <name>" -- including
// stop, which Linux answers 200, and an unknown
// action, which Linux answers 400. Both daemons
// now decide through this gate (the Linux rule and
// texts verbatim); existence is deliberately not
// an input.
struct VmActionGate {
    bool proceed = false;
    int code = 200;
    const char* error = "";
};

inline VmActionGate vm_action_gate(
    bool valid_name, const std::string& action) {
    if (!valid_name)
        return {false, 400, "invalid VM name"};
    if (action != "start" && action != "stop" &&
        action != "restart" && action != "desktop")
        return {false, 400,
                "action must be start, stop, restart, "
                "or desktop"};
    return {true, 200, ""};
}

// Parity item 178: a queued SIP change lands
// before the next start, for every VM. On Linux
// POST /api/vm/action applies the queued change
// before a stopped VM's start, desktop or
// restart -- whichever VM it names -- and a
// failure refuses the start as the 409 below
// instead of booting with the old settings. The
// Windows daemon applied it on the current VM's
// start path (RuntimeHost) and in its periodic
// tick, but its other-VM branch started the VM
// directly, so a start issued before the tick
// booted that VM without the queued change (and
// never answered the 409). Both daemons now
// decide through this rule (the Linux condition
// and text verbatim); a running VM and the stop
// action never apply here, exactly as on Linux.
inline bool vm_action_applies_queued_sip(
    bool running, const std::string& action) {
    return !running &&
           (action == "start" ||
            action == "desktop" ||
            action == "restart");
}

inline std::string vm_action_queued_sip_error(
    const std::string& name,
    const std::string& detail) {
    return "Queued SIP settings could not be "
           "applied before starting " +
           name + ": " + detail;
}


// Parity item 196: a restart never starts a VM
// that has not stopped. On Linux POST
// /api/vm/action restart stops a running VM,
// waits up to 100 s for it to actually stop,
// and only then starts it; a VM still running
// after the wait is the 409 below and no start
// is issued. The Windows daemon's other-VM
// branch waited at most 30 s and then issued
// the start unconditionally, so a slow-stopping
// VM got a start against the still-running
// instance and could answer 200
// {"ok":true,"action":"restart"} for a restart
// that never happened. Both daemons now decide
// through this rule (the Linux wait, condition
// and text verbatim); a restart of a stopped VM
// and a failed stop never reach the wait,
// exactly as on Linux.
inline constexpr int kVmActionRestartStopWaitSeconds =
    100;

inline bool vm_action_restart_stop_timeout(
    bool stop_succeeded, bool was_running,
    bool stopped) {
    return stop_succeeded && was_running &&
           !stopped;
}

// The Linux restart stop-timeout refusal,
// verbatim (409, the err_json() bytes).
inline constexpr const char*
    kVmActionRestartStopTimeoutError =
        "VM did not stop in time; restart was "
        "not completed.";

// Parity item 207: the current VM's stop
// failure text follows the Linux contract.
// On Linux POST /api/vm/action stop on the
// current VM answers the bare 409 "could not
// stop macOS" with no detail, while a restart
// whose stop fails answers the shared action
// failure below, "VM restart failed for
// <name>: <detail>", exactly like a failed
// start. The Windows daemon answered both
// with one shared "could not stop macOS:
// <detail>", so a stop leaked a detail Linux
// never sends and a restart named neither
// the action nor the VM. Both daemons now
// decide through these rules (the Linux
// texts verbatim); the other-VM branch and
// the start failures already used the shared
// action text and keep it through the same
// helper.
inline std::string vm_action_failure_error(
    const std::string& action,
    const std::string& name,
    const std::string& detail) {
    return "VM " + action + " failed for " +
           name + ": " + detail;
}

inline std::string vm_action_current_stop_error(
    const std::string& action,
    const std::string& name,
    const std::string& detail) {
    if (action == "restart")
        return vm_action_failure_error(action,
                                       name, detail);
    return kVmStopFailureError;
}

}  // namespace lsm::runtime
