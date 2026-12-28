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
//
// Parity item 165: the restart the Manager
// asks for after that needs_restart answer
// (it confirms with the user, then resends
// with restart_if_headless) was only honoured
// on Linux. The Windows daemon never read
// the flag on either route, so the confirmed
// resend got the same 409 needs_restart
// forever and a VM started without a desktop
// window could not be opened from the
// Manager at all. The body reading and the
// running-VM decision below are the Linux
// rule verbatim (the two literal spellings
// only -- a spaced JSON spelling does not
// count, as on Linux) and both daemons
// answer through them; Windows keeps its
// seamless unpark when a window can be
// raised, and only a windowless VM whose
// restart was confirmed is restarted.
#include <string>

namespace lsm::runtime {

// The not-installed refusal both daemons
// already shared verbatim.
inline constexpr const char*
    kDesktopOpenNotInstalledError =
        "macOS is not installed yet. Finish "
        "setup before opening the desktop.";

// Parity item 221: the refusal fires when the
// VM's disks are not both there, before any
// display_mode rewrite, as on Linux (which checks
// system_disk/opencore_disk first and only then
// set_display_mode("desktop")). Windows gated
// only on vm.toml existing, so a diskless VM
// folder got its display_mode rewritten to
// "desktop" and then a generic start failure
// instead of this refusal.
inline bool desktop_open_refuses_not_installed(
    bool disks_installed) {
    return !disks_installed;
}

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

// The restart confirmation in a desktop/open
// body, read exactly as Linux always read it:
// either literal spelling anywhere in the
// body. The Manager's JSON.stringify resend
// is the first spelling.
inline bool desktop_open_restart_requested(
    const std::string& body) {
    return body.find("\"restart_if_headless\":true") !=
               std::string::npos ||
           body.find("restart_if_headless=true") !=
               std::string::npos;
}

// The same confirmation as a vm/action
// key=value value: only "true" counts, as
// Linux's current-VM delegation always read
// it.
inline bool desktop_open_restart_kv_requested(
    const std::string& value) {
    return value == "true";
}

// What opening the desktop of a running VM
// does: a desktop window that is there to
// show is already_open; no window and no
// confirmed restart is the needs_restart
// refusal; no window with the restart
// confirmed restarts the VM into the
// desktop. Linux reaches this with
// window_available = !headless, Windows
// with the window it could raise.
enum class DesktopOpenRunningDecision {
    AlreadyOpen,
    NeedsRestart,
    Restart,
};

inline DesktopOpenRunningDecision
desktop_open_running_decision(
    bool window_available,
    bool restart_requested) {
    if (window_available)
        return DesktopOpenRunningDecision::
            AlreadyOpen;
    return restart_requested
               ? DesktopOpenRunningDecision::Restart
               : DesktopOpenRunningDecision::
                     NeedsRestart;
}

// The stop-failure error text of the restart
// path, naming the VM as Linux always did.
inline std::string desktop_open_stop_error(
    const std::string& vm_name,
    const std::string& detail) {
    return "Could not stop " + vm_name +
           " to open the desktop: " + detail;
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
