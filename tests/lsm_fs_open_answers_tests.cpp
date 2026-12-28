// Parity item 224: the fs/open
// answer. Linux decides
// POST /api/fs/open synchronously
// (200 {"ok":true} once the open
// is dispatched, 409 naming an
// unavailable xdg-open); Windows
// answered 200 at once and let a
// detached thread discard the
// request silently when the
// guest watcher never came up
// within 60 s, and discarded the
// reveal result the same way.
#include "lsm/fs_open_answers.hpp"

#include <cassert>
#include <iostream>
#include <string>

int main() {
    using namespace lsm::runtime;

    // The wait budget is the one
    // the detached thread had.
    assert(kFsOpenGuestWaitSeconds == 60);
    assert(kFsOpenRefusalHttpCode == 409);

    // An open that was actually
    // dispatched is the previous
    // 200 {"ok":true} on both OSes.
    const auto opened =
        fs_open_answer(FsOpenOutcome::Opened);
    assert(opened.code == 200);
    assert(opened.error == nullptr);

    // Every other outcome is a 409
    // naming it, in the order the
    // Windows route decides them.
    const auto share_off =
        fs_open_answer(FsOpenOutcome::ShareOff);
    assert(share_off.code == 409);
    assert(std::string(share_off.error) ==
           "Turn on Windows drives in "
           "macOS first.");

    // A failed start keeps the
    // caller's own start error.
    const auto start_failed = fs_open_answer(
        FsOpenOutcome::StartFailed);
    assert(start_failed.code == 409);
    assert(start_failed.error == nullptr);

    const auto not_ready = fs_open_answer(
        FsOpenOutcome::GuestNotReady);
    assert(not_ready.code == 409);
    assert(std::string(not_ready.error) ==
           "macOS did not become ready "
           "in time to open Finder.");

    const auto reveal_failed = fs_open_answer(
        FsOpenOutcome::RevealFailed);
    assert(reveal_failed.code == 409);
    assert(std::string(reveal_failed.error) ==
           "could not open Finder at "
           "the Windows drives");

    // The Linux refusal, verbatim.
    const auto unavailable = fs_open_answer(
        FsOpenOutcome::OpenerUnavailable);
    assert(unavailable.code == 409);
    assert(std::string(unavailable.error) ==
           "xdg-open is not available");

    std::cout << "fs open answers "
                 "tests passed\n";
    return 0;
}
