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

}  // namespace lsm::runtime
