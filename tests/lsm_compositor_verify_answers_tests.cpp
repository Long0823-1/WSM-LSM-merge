#include <cassert>
#include <iostream>

#include "lsm/compositor_verify_answers.hpp"

using namespace lsm::runtime;

int main() {
    // Parity item 231: Windows
    // `lsm compositor-verify`
    // discarded the create
    // result and guessed with a
    // fixed Sleep(150) that the
    // pump thread had created
    // the window, so a slow
    // pump thread failed a
    // healthy compositor and a
    // create/window failure was
    // misreported as a present
    // failure. Each stage is
    // now judged on its own
    // result, in order.
    assert(compositor_verify_outcome(true, true, true) ==
           CompositorVerifyOutcome::Presented);
    assert(compositor_verify_outcome(false, false, false) ==
           CompositorVerifyOutcome::CreateFailed);
    // A create that never queued
    // is named even if a stale
    // window/present result is
    // passed along.
    assert(compositor_verify_outcome(false, true, true) ==
           CompositorVerifyOutcome::CreateFailed);
    assert(compositor_verify_outcome(true, false, false) ==
           CompositorVerifyOutcome::WindowNeverAppeared);
    assert(compositor_verify_outcome(true, false, true) ==
           CompositorVerifyOutcome::WindowNeverAppeared);
    assert(compositor_verify_outcome(true, true, false) ==
           CompositorVerifyOutcome::PresentFailed);

    // Exit 0 only for a frame
    // presented to a window
    // that exists.
    assert(compositor_verify_exit_code(
               CompositorVerifyOutcome::Presented) == 0);
    assert(compositor_verify_exit_code(
               CompositorVerifyOutcome::CreateFailed) == 1);
    assert(compositor_verify_exit_code(
               CompositorVerifyOutcome::
                   WindowNeverAppeared) == 1);
    assert(compositor_verify_exit_code(
               CompositorVerifyOutcome::PresentFailed) == 1);

    // Failures name their stage;
    // success has no refusal.
    assert(compositor_verify_failure_message(
               CompositorVerifyOutcome::Presented)
               .empty());
    assert(compositor_verify_failure_message(
               CompositorVerifyOutcome::CreateFailed) ==
           "Error: could not create "
           "DirectComposition window.\n");
    assert(compositor_verify_failure_message(
               CompositorVerifyOutcome::
                   WindowNeverAppeared) ==
           "Error: DirectComposition "
           "window did not appear.\n");
    assert(compositor_verify_failure_message(
               CompositorVerifyOutcome::PresentFailed) ==
           "Error: could not present "
           "DirectComposition frame.\n");

    // The wait polls the window
    // list on a bounded budget
    // instead of one fixed
    // sleep: 500 x 10 ms = 5 s.
    assert(kCompositorVerifyWindowWaitAttempts *
               kCompositorVerifyWindowWaitIntervalMs ==
           5000);

    std::cout
        << "lsm_compositor_verify_answers_tests ok\n";
    return 0;
}
