#pragma once
// Parity item 87: the app-launch contract is the Linux
// one -- POST /api/apps/launch answers
// {"ok":true,"vm_name":"<vm>"} plus a "hint" the Manager
// toasts when the launch is queued behind a starting
// macOS ("macOS is starting; <app> will open when the
// guest agent connects."), and an unregistered app is a
// 409 naming the VM and the Refresh-apps remedy. The
// Windows daemon omitted vm_name, never sent the
// starting hint (a cold-boot launch queued in the
// background answered silently, so the Manager showed
// nothing while macOS booted), and answered an
// unregistered app with 404 "App not found". The JSON
// arithmetic lives here so both OSes pin it; the escaping
// and field order are the Linux daemon's verbatim, so
// Linux behaviour/strings are unchanged. Windows keeps
// its extra dispatched/ms/runtime_state fields after the
// Linux fields, and its Xcode low-memory hint when the
// launch was dispatched at once.
#include <cstdint>
#include <string>

namespace lsm::runtime {

// The Linux daemon's esc(), verbatim.
inline std::string app_launch_json_escape(const std::string& s) {
    std::string o;
    for (char c : s) {
        if (c == '"' || c == '\\') o += '\\';
        if (c == '\n') o += "\\n";
        else if (c == '\r') o += "\\r";
        else o += c;
    }
    return o;
}

// The Linux queued-launch hint, verbatim.
inline std::string app_launch_starting_hint(
    const std::string& app_name) {
    return "macOS is starting; " + app_name +
           " will open when the guest agent connects.";
}

// The Windows Xcode low-memory hint, verbatim.
inline const char* app_launch_xcode_hint() {
    return "Xcode works best with at least 8 GB of memory "
           "for macOS. You can change this in Settings > "
           "Resources.";
}

// Which hint a launch answer carries: a launch queued
// behind a starting macOS says so (Linux); a dispatched
// Xcode launch under 8 GB keeps the Windows memory hint.
inline std::string app_launch_hint(bool dispatched,
                                   const std::string& app_id,
                                   const std::string& app_name,
                                   uint64_t memory_mib) {
    if (!dispatched) return app_launch_starting_hint(app_name);
    if (app_id == "com.apple.dt.Xcode" && memory_mib < 8192)
        return app_launch_xcode_hint();
    return "";
}

// The Linux launch success answer, verbatim. `extra` is
// appended after the Linux fields (Windows diagnostics);
// empty on Linux, so its bytes are unchanged.
inline std::string app_launch_success_json(
    const std::string& vm_name, const std::string& hint,
    const std::string& extra = "") {
    return "{\"ok\":true,\"vm_name\":\"" +
           app_launch_json_escape(vm_name) + "\"" +
           (hint.empty()
                ? ""
                : ",\"hint\":\"" + app_launch_json_escape(hint) +
                      "\"") +
           extra + "}";
}

// The Linux unregistered-app error, verbatim.
inline std::string app_launch_not_registered_error(
    const std::string& vm_name, const std::string& app_id) {
    return "App is not registered in " + vm_name + ": " + app_id +
           ". Use Refresh apps in Mac Apps to fetch that VM's "
           "installed list.";
}

// Parity item 130: which refusal a launch naming a VM
// gets. On Linux the named VM is validated first -- an
// invalid name is a 400 {"ok":false,"error":"invalid VM
// name"}, the answer every per-VM apps route gives --
// and a valid name launches in that VM. The Windows
// daemon serves one VM at a time, so a valid name naming
// another VM keeps its 409 restart_required answer, but
// it never validated the name: an invalid name fell into
// that 409, telling the caller to select and restart
// into a VM that cannot exist (the install/add-builtin
// routes already validate before their restart_required
// answer). Both daemons now decide through here, invalid
// first; Linux passes vm_name_is_served=true (it launches
// in the named VM), so its behaviour/bytes are unchanged.
enum class AppLaunchVmGate {
    Proceed,
    InvalidVmName,
    RestartRequired,
};

inline AppLaunchVmGate app_launch_vm_gate(
    bool vm_name_valid, bool vm_name_is_served) {
    if (!vm_name_valid) return AppLaunchVmGate::InvalidVmName;
    if (!vm_name_is_served)
        return AppLaunchVmGate::RestartRequired;
    return AppLaunchVmGate::Proceed;
}

// The Linux invalid-VM-name refusal, verbatim: HTTP 400
// with the err_json() bytes.
inline constexpr int kAppLaunchInvalidVmHttpCode = 400;

inline std::string app_launch_invalid_vm_json() {
    return "{\"ok\":false,\"error\":\"invalid VM name\"}";
}

// The Linux err_json(), verbatim.
inline std::string app_launch_error_json(const std::string& error) {
    return "{\"ok\":false,\"error\":\"" +
           app_launch_json_escape(error) + "\"}";
}

// Parity item 195: a launch that cannot start
// macOS is refused, not queued. On Linux
// launch_app() starts the VM when it is not
// running and a failed start (not installed
// yet, queued SIP settings that could not be
// applied, the runtime start itself) returns
// false, so the endpoint answers 409 with the
// error instead of the starting hint. The
// Windows daemon discarded ensure_running()'s
// result and error, kicked the streamer,
// queued the background launch retry and
// answered 200 with the starting hint even
// when macOS could not start at all, so the
// Manager toasted "macOS is starting" for a
// launch that would never open. Both daemons
// now answer the start failure through here:
// the Linux 409, its not-installed text and
// its could-not-start text verbatim (the
// detail after the colon is each OS's own
// start failure, as on Linux).
inline constexpr int kAppLaunchStartFailureHttpCode = 409;

// The Linux not-installed launch refusal,
// verbatim.
inline std::string app_launch_not_installed_error(
    const std::string& app_name) {
    return "macOS is not installed yet. Finish "
           "setup before opening " +
           app_name + ".";
}

// Parity item 221: the not-installed launch
// refusal fires only when the VM is not running
// and its disks are not both there, as on Linux
// (a running guest still opens apps even if a
// disk file was removed under it). Windows gated
// only on vm.toml existing, so a diskless VM
// folder queued a launch behind a macOS that
// could not start.
inline bool app_launch_refuses_not_installed(
    bool running, bool disks_installed) {
    return !running && !disks_installed;
}

// The Linux start-failure launch refusal,
// verbatim.
inline std::string app_launch_start_error(
    const std::string& app_name,
    const std::string& detail) {
    return "Could not start macOS to open " +
           app_name + ": " + detail;
}

}  // namespace lsm::runtime
