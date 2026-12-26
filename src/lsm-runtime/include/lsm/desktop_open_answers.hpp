#pragma once
// Parity item 98: POST /api/desktop/open (and
// the current-VM desktop action, which Linux
// routes through the same handler) answers
// {"ok":true,"display_mode":"desktop",
// "action":"started"|"restarted"|
// "already_open"} -- already_open also carries
// "raised" -- and a headless VM that was not
// asked to restart is a 409 needs_restart
// answer naming display_mode too. The Windows
// /api/desktop/open answer carried
// display_mode, but its current-VM
// /api/vm/action desktop answer -- the same
// press through the per-VM settings page --
// omitted it, so the two Windows routes
// disagreed with each other and with Linux;
// and both Windows start-failure errors did
// not name the VM ("Could not start the macOS
// desktop: ..." where Linux says "... desktop
// for <vm>: ..."), so the failure toast did
// not say which VM failed to start. Both daemons
// now build these answers here (Linux bytes
// unchanged); Windows keeps its seamless
// unpark (already_open for a running VM)
// because it can show the runtime window
// without a restart -- unless the VM was
// started with REIMS_VGPU_WINDOW=0 and has
// no desktop window to raise, which is the
// same needs_restart answer as Linux.
#include <string>

namespace lsm::runtime {

// The not-installed refusal both daemons
// already shared verbatim.
inline constexpr const char*
    kDesktopOpenNotInstalledError =
        "macOS is not installed yet. Finish "
        "setup before opening the desktop.";

// {"ok":true,"display_mode":"desktop",
//  "action":"<action>"} -- action is an
// internal constant ("started"/"restarted"),
// concatenated verbatim as Linux always did.
inline std::string desktop_open_success_json(
    const std::string& action) {
    return "{\"ok\":true,\"display_mode\":"
           "\"desktop\",\"action\":\"" +
           action + "\"}";
}

inline std::string desktop_open_already_open_json(
    bool raised) {
    return "{\"ok\":true,\"display_mode\":"
           "\"desktop\",\"action\":\"already_open\""
           ",\"raised\":" +
           std::string(raised ? "true" : "false") +
           "}";
}

// Windows unparks the runtime window instead
// of asking for a restart, except when the
// VM was started without one
// (REIMS_VGPU_WINDOW=0). Kept here so the
// shape stays the one the Manager's
// needs_restart prompt reads.
inline std::string desktop_open_needs_restart_json() {
    return "{\"ok\":false,\"needs_restart\":true,"
           "\"display_mode\":\"desktop\",\"error\":"
           "\"macOS is running headless; restart "
           "it to open the full desktop "
           "window.\"}";
}

// The start-failure error text, naming the VM
// as Linux always did.
inline std::string desktop_open_start_error(
    const std::string& vm_name,
    const std::string& detail) {
    return "Could not start the macOS desktop "
           "for " +
           vm_name + ": " + detail;
}

}  // namespace lsm::runtime
