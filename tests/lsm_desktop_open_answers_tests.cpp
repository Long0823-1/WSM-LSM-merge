// Parity item 98: POST /api/desktop/open and
// the current-VM desktop action answer
// {"ok":true,"display_mode":"desktop",
// "action":...} on Linux (the action routes
// through the desktop/open handler). The
// Windows vm/action desktop answer omitted
// display_mode, disagreeing with its own
// desktop/open answer, and both Windows
// start-failure errors omitted the VM name.
// The shared answer shapes are pinned here.
//
// Parity item 165: the restart_if_headless
// confirmation the Manager resends after
// needs_restart was only honoured on Linux;
// Windows answered the same 409 forever. The
// body reading (the two Linux literal
// spellings only) and the running-VM
// decision are pinned here.
//
// Parity item 236: the Windows daemon
// claimed raised=true after discarding
// every Win32 unpark result; the verified
// raise outcome is pinned here.
//
// Parity item 252: the desktop press is
// session-first but a display_mode save that
// did not persist is logged naming the VM;
// the shared log line is pinned here.
#include "lsm/desktop_open_answers.hpp"

#include <cassert>
#include <iostream>
#include <string>

int main() {
    using namespace lsm::runtime;

    assert(desktop_open_success_json("started") ==
           "{\"ok\":true,\"display_mode\":"
           "\"desktop\",\"action\":\"started\"}");
    assert(desktop_open_success_json("restarted") ==
           "{\"ok\":true,\"display_mode\":"
           "\"desktop\",\"action\":\"restarted\"}");
    assert(desktop_open_already_open_json(true) ==
           "{\"ok\":true,\"display_mode\":"
           "\"desktop\",\"action\":\"already_open\""
           ",\"raised\":true}");
    assert(desktop_open_already_open_json(false) ==
           "{\"ok\":true,\"display_mode\":"
           "\"desktop\",\"action\":\"already_open\""
           ",\"raised\":false}");
    assert(desktop_open_needs_restart_json() ==
           "{\"ok\":false,\"needs_restart\":true,"
           "\"display_mode\":\"desktop\",\"error\":"
           "\"macOS is running headless; restart "
           "it to open the full desktop "
           "window.\"}");
    assert(desktop_open_start_error(
               "lsm-default", "boom") ==
           "Could not start the macOS desktop "
           "for lsm-default: boom");
    assert(std::string(
               kDesktopOpenNotInstalledError) ==
           "macOS is not installed yet. Finish "
           "setup before opening the desktop.");

    // Item 165: restart confirmation reading.
    assert(desktop_open_restart_requested(
        "{\"restart_if_headless\":true}"));
    assert(desktop_open_restart_requested(
        "restart_if_headless=true"));
    assert(!desktop_open_restart_requested("{}"));
    assert(!desktop_open_restart_requested(""));
    // The spaced JSON spelling does not count,
    // as on Linux.
    assert(!desktop_open_restart_requested(
        "{\"restart_if_headless\": true}"));
    assert(!desktop_open_restart_requested(
        "{\"restart_if_headless\":false}"));
    assert(desktop_open_restart_kv_requested(
        "true"));
    assert(!desktop_open_restart_kv_requested(
        "false"));
    assert(!desktop_open_restart_kv_requested(
        ""));
    assert(!desktop_open_restart_kv_requested(
        "True"));
    // Item 165: running-VM decision.
    assert(desktop_open_running_decision(
               true, false) ==
           DesktopOpenRunningDecision::AlreadyOpen);
    assert(desktop_open_running_decision(
               true, true) ==
           DesktopOpenRunningDecision::AlreadyOpen);
    assert(desktop_open_running_decision(
               false, false) ==
           DesktopOpenRunningDecision::NeedsRestart);
    assert(desktop_open_running_decision(
               false, true) ==
           DesktopOpenRunningDecision::Restart);
    assert(desktop_open_stop_error(
               "lsm-default", "boom") ==
           "Could not stop lsm-default to open "
           "the desktop: boom");

    // Item 221: the not-installed refusal fires
    // when the disks are not both there (before
    // any display_mode rewrite).
    assert(desktop_open_refuses_not_installed(
        false));
    assert(!desktop_open_refuses_not_installed(
        true));

    // Item 236: a runtime window counts as
    // raised only when the whole unpark is
    // verified; each failed step alone is a
    // failure, not an already_open desktop.
    assert(runtime_window_raise_outcome(
               true, true, true, true, true,
               false) ==
           RuntimeWindowRaiseOutcome::Raised);
    assert(runtime_window_raise_outcome(
               false, true, true, true, true,
               false) ==
           RuntimeWindowRaiseOutcome::Failed);
    assert(runtime_window_raise_outcome(
               true, false, true, true, true,
               false) ==
           RuntimeWindowRaiseOutcome::Failed);
    assert(runtime_window_raise_outcome(
               true, true, false, true, true,
               false) ==
           RuntimeWindowRaiseOutcome::Failed);
    // A shown window that kept its parked
    // click-through style is not a desktop.
    assert(runtime_window_raise_outcome(
               true, true, true, false, true,
               false) ==
           RuntimeWindowRaiseOutcome::Failed);
    assert(runtime_window_raise_outcome(
               true, true, true, true, false,
               false) ==
           RuntimeWindowRaiseOutcome::Failed);
    // A window that closed mid-enumeration is
    // neither raised nor failed.
    assert(runtime_window_raise_outcome(
               true, true, true, true, false,
               true) ==
           RuntimeWindowRaiseOutcome::Gone);
    assert(runtime_window_raise_outcome(
               false, false, false, false, false,
               true) ==
           RuntimeWindowRaiseOutcome::Gone);

    RuntimeWindowRaiseResult raise;
    assert(!runtime_windows_raised(raise));
    runtime_window_raise_record(
        raise, RuntimeWindowRaiseOutcome::Failed);
    runtime_window_raise_record(
        raise, RuntimeWindowRaiseOutcome::Gone);
    assert(!runtime_windows_raised(raise));
    assert(raise.raised == 0 && raise.failed == 1);
    runtime_window_raise_record(
        raise, RuntimeWindowRaiseOutcome::Raised);
    // One verifiably shown window opens the
    // desktop even if another failed.
    assert(runtime_windows_raised(raise));
    assert(raise.raised == 1 && raise.failed == 1);

    // Item 252: no log line when the desktop
    // mode persisted; a failed save names the
    // VM and says the desktop is session-only.
    assert(desktop_open_mode_persist_log(
               "lsm-default", true)
               .empty());
    assert(desktop_open_mode_persist_log(
               "lsm-default", false) ==
           "could not persist display mode "
           "desktop for lsm-default; the "
           "desktop is shown for this session "
           "only and the saved mode returns "
           "at the next daemon start");

    std::cout << "desktop open answers ok\n";
    return 0;
}
