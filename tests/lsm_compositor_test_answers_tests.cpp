// Parity item 132: the
// compositor test-window
// answers. The Windows daemon
// ignored the window-create
// result and answered a failed
// frame present with 200
// {"ok":false} and no error,
// where Linux answers a
// failure with a 409 carrying
// the error; both daemons now
// build the answers through
// the shared header (Linux
// bytes, including its error
// escaping), pinned here.
#include "lsm/compositor_test_answers.hpp"

#include <cassert>
#include <iostream>
#include <string>

int main() {
    using namespace lsm::runtime;

    // A failure is a 409, as on
    // Linux, not a 200.
    assert(kCompositorTestFailureHttpCode ==
           409);

    // The Linux success answer,
    // byte-identical; the
    // close-test answer is the
    // same bytes.
    assert(compositor_test_success_json() ==
           "{\"ok\":true}");

    // The Linux create-failure
    // answer, byte-identical.
    assert(compositor_test_error_json(
               "could not create X11 window") ==
           "{\"ok\":false,\"error\":"
           "\"could not create X11 window\"}");

    // The Windows reasons keep
    // the same shape.
    assert(compositor_test_error_json(
               "could not create "
               "DirectComposition window") ==
           "{\"ok\":false,\"error\":"
           "\"could not create "
           "DirectComposition window\"}");
    assert(compositor_test_error_json(
               "could not present test frame") ==
           "{\"ok\":false,\"error\":"
           "\"could not present test frame\"}");

    // CR/tab/control in a reason
    // read back as printed: CR
    // escaped, tab and control
    // raw, quote/backslash
    // escaped (item 127).
    const std::string tricky =
        "a\rb\tc\x01\"d\\e\nf";
    assert(compositor_test_error_json(
               tricky) ==
           "{\"ok\":false,\"error\":"
           "\"a\\rb\tc\x01\\\"d\\\\e\\nf\"}");

    // Parity item 242: the daemon
    // judges create queue -> window
    // appearance -> present through
    // the item 231 outcome and maps
    // it to the daemon error text.
    // The create and present texts
    // are the pre-existing ones
    // verbatim; only the
    // never-appeared stage is newly
    // named, instead of being
    // misreported as a present
    // failure after a fixed
    // Sleep(120) guess.
    assert(compositor_test_error_text(
               CompositorVerifyOutcome::CreateFailed) ==
           "could not create "
           "DirectComposition window");
    assert(compositor_test_error_text(
               CompositorVerifyOutcome::
                   WindowNeverAppeared) ==
           "DirectComposition window "
           "did not appear");
    assert(compositor_test_error_text(
               CompositorVerifyOutcome::PresentFailed) ==
           "could not present test frame");
    assert(compositor_test_error_text(
               CompositorVerifyOutcome::Presented) ==
           "");
    assert(compositor_test_error_json(
               compositor_test_error_text(
                   CompositorVerifyOutcome::
                       WindowNeverAppeared)) ==
           "{\"ok\":false,\"error\":"
           "\"DirectComposition window "
           "did not appear\"}");
    // The daemon waits with the
    // item 231 budget: poll every
    // 10 ms for up to 5 s.
    assert(kCompositorVerifyWindowWaitAttempts *
               kCompositorVerifyWindowWaitIntervalMs ==
           5000);

    // Parity item 287: close-test judges the
    // destroy instead of always answering the
    // success bytes. A landed destroy succeeds; a
    // destroy that never landed while the
    // compositor runs is the 409 failure; while
    // it is not running the pump cleanup owns the
    // windows, so it stays silent success.
    assert(compositor_close_test_succeeded(true, true));
    assert(compositor_close_test_succeeded(true, false));
    assert(!compositor_close_test_succeeded(false, true));
    assert(compositor_close_test_succeeded(false, false));
    assert(compositor_close_test_error_text() ==
           "could not close test window");
    assert(compositor_test_error_json(
               compositor_close_test_error_text()) ==
           "{\"ok\":false,\"error\":"
           "\"could not close test window\"}");

    std::cout << "compositor test answers ok\n";
    return 0;
}
