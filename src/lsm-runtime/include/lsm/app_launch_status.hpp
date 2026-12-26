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

// The Linux err_json(), verbatim.
inline std::string app_launch_error_json(const std::string& error) {
    return "{\"ok\":false,\"error\":\"" +
           app_launch_json_escape(error) + "\"}";
}

}  // namespace lsm::runtime
