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

}  // namespace lsm::runtime
