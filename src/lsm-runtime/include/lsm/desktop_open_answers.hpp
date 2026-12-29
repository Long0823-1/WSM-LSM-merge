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

// Parity item 252: opening the desktop
// persists display_mode=desktop (the global
// file and the per-VM lsm-settings.conf the
// next daemon start reads) but the press is
// session-first on both daemons: the desktop
// is shown now even when that save fails, and
// the success answers above are unchanged.
// What was missing is any trace of the
// failure -- Windows discarded the per-VM
// save result at all four desktop sites
// (desktop/open and the current-VM vm/action
// desktop, running and stopped) and Linux
// discarded set_display_mode's combined
// verdict, so a desktop that never persisted
// silently reverted to window at the next
// daemon start (the saved per-VM mode wins
// there) with nothing in the log naming the
// VM. The log line is shared so both daemons
// name it the same way; empty when the save
// persisted, so callers log only failures.
inline std::string desktop_open_mode_persist_log(
    const std::string& vm_name, bool persisted) {
    if (persisted) return "";
    return "could not persist display mode "
           "desktop for " +
           vm_name +
           "; the desktop is shown for this "
           "session only and the saved mode "
           "returns at the next daemon start";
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

// Parity item 236: the Windows daemon's
// show_runtime_windows_once set raised=true
// unconditionally after discarding every
// Win32 result (class read, rect read, style
// read/write, SetWindowPos,
// SetForegroundWindow), so a QEMU window
// that stayed parked off-screen -- or came
// on-screen still toolwindow / no-activate /
// click-through because the style write
// failed -- was answered already_open with
// raised:true, claiming a desktop nobody
// could see or click. A window now counts
// as raised only when the whole unpark is
// verified: the class was read (so the IME
// skip is decided, not guessed), the rect
// was read (the move needs a real size),
// the extended style was read and rewritten
// (a shown window that kept
// WS_EX_TRANSPARENT would pass clicks
// through), and SetWindowPos moved it
// on-screen. SetForegroundWindow is
// deliberately not part of the outcome: it
// is activation only, and the Windows
// foreground lock can refuse it for a
// background daemon even when the window is
// shown at HWND_TOP, so gating on it would
// answer needs_restart -- and restart a VM
// whose desktop is already visible. It is
// still attempted, best-effort, after the
// verified move. A window that closed
// mid-enumeration is neither raised nor
// failed: there is nothing left to show,
// and a QEMU window closing must not turn
// a shown desktop into a refusal. Linux
// has no runtime window to unpark (its
// raised answer is the headless flag), so
// only the Windows daemon feeds this
// predicate; the answers above are
// unchanged on both OSes.
enum class RuntimeWindowRaiseOutcome {
    Raised,
    Gone,
    Failed,
};

inline RuntimeWindowRaiseOutcome
runtime_window_raise_outcome(bool class_read,
                             bool rect_read,
                             bool style_read,
                             bool style_written,
                             bool moved,
                             bool window_gone) {
    if (class_read && rect_read && style_read &&
        style_written && moved)
        return RuntimeWindowRaiseOutcome::Raised;
    return window_gone
               ? RuntimeWindowRaiseOutcome::Gone
               : RuntimeWindowRaiseOutcome::Failed;
}

struct RuntimeWindowRaiseResult {
    int raised = 0;
    int failed = 0;
};

inline void runtime_window_raise_record(
    RuntimeWindowRaiseResult& result,
    RuntimeWindowRaiseOutcome outcome) {
    if (outcome ==
        RuntimeWindowRaiseOutcome::Raised)
        ++result.raised;
    else if (outcome ==
             RuntimeWindowRaiseOutcome::Failed)
        ++result.failed;
}

// The desktop is open when at least one
// runtime window was verifiably unparked;
// another window failing (or closing) does
// not hide the one already shown.
inline bool runtime_windows_raised(
    const RuntimeWindowRaiseResult& result) {
    return result.raised > 0;
}

}  // namespace lsm::runtime
