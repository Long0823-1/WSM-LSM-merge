// Parity item 194: the update install
// gate is decided before anything is
// stopped. Linux refuses at once and
// never touches the running macOS;
// the Windows daemon shut macOS down
// first and only then learned there
// was no update (or an install was
// already running). The shared
// decision and its strings are pinned
// here.
#include "lsm/update_install_answers.hpp"

#include <cassert>
#include <iostream>

int main() {
    using namespace lsm::runtime;

    // Linux: unsupported whatever the
    // state, with its refusal verbatim.
    for (bool available : {false, true})
        for (bool installing : {false, true}) {
            const auto gate = update_install_gate(
                false, available, installing);
            assert(!gate.proceed);
            assert(gate.error ==
                   "Automatic self-update is not "
                   "available on Arch Linux; "
                   "update the local "
                   "checkout/package and "
                   "reinstall LSM. Runtime data "
                   "is preserved.");
        }

    // Windows, no update: refused before
    // any shutdown, even while an
    // install flag is somehow set (the
    // updater's order).
    for (bool installing : {false, true}) {
        const auto gate = update_install_gate(
            true, false, installing);
        assert(!gate.proceed);
        assert(gate.error == "WSM is up to date.");
    }

    // Windows, update available but an
    // install already running: refused.
    {
        const auto gate =
            update_install_gate(true, true, true);
        assert(!gate.proceed);
        assert(gate.error ==
               "The update is already being "
               "installed.");
    }

    // Windows, update available and idle:
    // the only proceed.
    {
        const auto gate =
            update_install_gate(true, true, false);
        assert(gate.proceed);
        assert(gate.error.empty());
    }

    std::cout << "update install answers ok\n";
    return 0;
}
