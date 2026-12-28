#pragma once
// Parity item 231: Windows
// `lsm compositor-verify`
// discarded the
// create_or_update_window
// result and guessed with a
// fixed Sleep(150) that the
// compositor pump thread had
// created the window before
// presenting. On Linux the
// create is synchronous and
// checked ("window creation
// failed", exit 1, before any
// present). On Windows the
// create only queues a
// message to the pump thread,
// which inserts the window
// entry (and can still fail
// CreateWindowExW, inserting
// nothing), so the fixed
// sleep misjudged both ways:
// a slow pump thread made a
// healthy compositor report
// "Presented hardware frame:
// FAIL" and exit 1, and a
// create that never queued
// (compositor not running,
// no control window, full
// message queue) or a window
// that never appeared was
// reported as that same
// generic present failure
// instead of being named.
// The verdict arithmetic
// lives here so both OSes
// pin it; the Windows CLI
// polls the actual window
// list for the verify window
// instead of sleeping a
// fixed guess. Linux
// behaviour/strings
// unchanged.
#include <string>

namespace lsm::runtime {

// How long the Windows CLI
// waits for the queued
// create to land in the
// compositor's window list:
// poll every 10 ms for up
// to 5 s. The old fixed
// 150 ms was a guess about
// pump-thread scheduling
// (first DirectComposition
// window creation on a
// loaded machine), not a
// property of the
// compositor being
// verified.
inline constexpr int
    kCompositorVerifyWindowWaitAttempts = 500;
inline constexpr int
    kCompositorVerifyWindowWaitIntervalMs = 10;

enum class CompositorVerifyOutcome {
    Presented,
    CreateFailed,
    WindowNeverAppeared,
    PresentFailed,
};

// The create must queue, the
// window must actually
// appear in the compositor's
// list, and the frame must
// present. Each stage is
// judged on its own result,
// in order: a stage that was
// never reached does not
// mask the one that failed.
inline CompositorVerifyOutcome
compositor_verify_outcome(bool create_queued,
                          bool window_appeared,
                          bool presented) {
    if (!create_queued)
        return CompositorVerifyOutcome::CreateFailed;
    if (!window_appeared)
        return CompositorVerifyOutcome::
            WindowNeverAppeared;
    if (!presented)
        return CompositorVerifyOutcome::PresentFailed;
    return CompositorVerifyOutcome::Presented;
}

// Exit 0 only when a frame
// was presented to a window
// that exists, the contract
// the Linux command follows
// (create failure exits 1
// before presenting).
inline int compositor_verify_exit_code(
    CompositorVerifyOutcome outcome) {
    return outcome ==
                   CompositorVerifyOutcome::Presented
               ? 0
               : 1;
}

// The refusal naming the
// stage that failed; empty
// on success, whose
// "Presented hardware
// frame: OK" line is
// unchanged.
inline std::string compositor_verify_failure_message(
    CompositorVerifyOutcome outcome) {
    switch (outcome) {
        case CompositorVerifyOutcome::CreateFailed:
            return "Error: could not create "
                   "DirectComposition window.\n";
        case CompositorVerifyOutcome::
            WindowNeverAppeared:
            return "Error: DirectComposition "
                   "window did not appear.\n";
        case CompositorVerifyOutcome::PresentFailed:
            return "Error: could not present "
                   "DirectComposition frame.\n";
        case CompositorVerifyOutcome::Presented:
            return "";
    }
    return "";
}

}  // namespace lsm::runtime
