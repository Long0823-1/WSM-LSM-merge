#pragma once
// Parity item 132: the
// compositor test-window
// answers. On Linux
// POST /api/compositor/test-window
// answers {"ok":true} once the
// synthetic rootless window is
// created, and a failure to
// start the compositor or to
// create the window is a 409
// {"ok":false,"error":"..."}
// carrying why. The Windows
// daemon ignored the
// create_or_update_window
// result entirely and answered
// a failed frame present with
// 200 {"ok":false} and no
// error, so a script probing
// the rootless surface could
// not tell a broken compositor
// from a working one by the
// status code, and got no
// reason either way. Both
// daemons now answer through
// here (the Linux bytes
// verbatim); each keeps its
// own window mechanics and
// error texts.
#include <string>

#include "lsm/compositor_verify_answers.hpp"
#include "lsm/daemon_error_answers.hpp"

namespace lsm::runtime {

// A test-window failure is a
// 409 carrying the error, as
// on Linux, not a 200
// {"ok":false}.
inline constexpr int
    kCompositorTestFailureHttpCode = 409;

// POST /api/compositor/test-window
// success, and the close-test
// answer, the Linux bytes
// verbatim.
inline std::string
compositor_test_success_json() {
    return "{\"ok\":true}";
}

// POST /api/compositor/test-window
// failure: the Linux error
// answer (item 127 escaping),
// carrying each OS's own
// reason.
inline std::string
compositor_test_error_json(
    const std::string& error) {
    return daemon_error_json(error);
}

// Parity item 242: the Windows
// daemon still guessed with a
// fixed Sleep(120) that the
// compositor pump thread had
// created the test window
// before presenting -- the
// same fixed-sleep guess item
// 231 removed from the CLI.
// On Linux the create is
// synchronous, so the window
// exists before the present.
// On Windows the create only
// queues a message to the
// pump thread, which inserts
// the window entry (and can
// still fail CreateWindowExW,
// inserting nothing), so a
// slow pump thread made a
// healthy compositor answer
// 409 "could not present test
// frame", and a window that
// never appeared was
// misreported as that same
// present failure. The daemon
// now polls the actual window
// list with the item 231 wait
// budget and judges each stage
// through
// compositor_verify_outcome;
// this maps the verdict to the
// daemon's error text. The
// create and present texts are
// the pre-existing ones
// verbatim, the success bytes
// and the 409 are unchanged,
// and only the never-appeared
// stage is newly named.
// Parity item 287: POST
// /api/compositor/close-test
// discarded destroy_window's
// result and always answered
// the success bytes. On Linux
// the destroy is synchronous
// and false means the test
// window is already gone, so
// success is right there. On
// Windows false while the
// compositor runs means the
// destroy PostMessage never
// landed (the window, or a
// still-queued create of it,
// may stay), which is the
// same 409 failure shape as
// test-window; false while it
// is not running is silent
// success, as the pump exit
// cleanup destroys every
// tracked window. The daemon
// retries the destroy once
// before judging. Success
// bytes are unchanged.
inline bool
compositor_close_test_succeeded(
    bool destroyed,
    bool compositor_running) {
    return destroyed ||
           !compositor_running;
}

inline std::string
compositor_close_test_error_text() {
    return "could not close test window";
}

inline std::string
compositor_test_error_text(
    CompositorVerifyOutcome outcome) {
    switch (outcome) {
        case CompositorVerifyOutcome::CreateFailed:
            return "could not create "
                   "DirectComposition window";
        case CompositorVerifyOutcome::
            WindowNeverAppeared:
            return "DirectComposition window "
                   "did not appear";
        case CompositorVerifyOutcome::PresentFailed:
            return "could not present test frame";
        case CompositorVerifyOutcome::Presented:
            return "";
    }
    return "";
}

}  // namespace lsm::runtime
