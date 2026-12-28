#pragma once
// Parity item 224: the fs/open
// answer. `POST /api/fs/open` is
// the Manager's "Show in Finder"
// button. On Linux the answer is
// decided synchronously: the
// shared folder is created, and
// when xdg-open is available the
// open is dispatched and the
// answer is 200 {"ok":true};
// when it is not, the answer is
// 409 naming that. The Windows
// route opens Finder at the
// Windows drives inside macOS
// instead, so it first needs the
// share on and macOS running --
// both already 409s naming the
// reason -- but then it answered
// 200 {"ok":true} at once and
// waited in a detached thread
// for the guest watcher, up to
// 60 s, silently discarding the
// request when the watcher never
// came up: the Manager saw
// success, no Finder opened, and
// no error was ever shown. The
// reveal's own result was
// discarded the same way. The
// outcome is now decided before
// the answer, in the Linux
// shape: the same 60 s wait, then
// the reveal, and only an open
// that was actually dispatched
// answers 200 {"ok":true};
// every other outcome is a 409
// naming it, which the Manager
// toasts. The wait runs in the
// request, like the other-VM
// restart's 100 s stop wait
// (item 196); the success answer
// and the share-off/start
// refusals are unchanged.
namespace lsm::runtime {

// An open that cannot be
// dispatched is a 409, the Linux
// code for an unavailable opener
// and the code the Windows
// share-off/start refusals
// already used.
inline constexpr int
    kFsOpenRefusalHttpCode = 409;
// The guest-watcher wait budget,
// unchanged from the detached
// thread this replaces.
inline constexpr int
    kFsOpenGuestWaitSeconds = 60;
// The pre-existing Windows
// share-off wording, verbatim.
inline constexpr const char*
    kFsOpenShareOffError =
        "Turn on Windows drives in "
        "macOS first.";
// New wording: no existing
// refusal says the guest never
// became ready for this open.
inline constexpr const char*
    kFsOpenGuestNotReadyError =
        "macOS did not become ready "
        "in time to open Finder.";
// New wording, the item 211/213
// "could not ..." shape: the
// guest command that opens
// Finder failed.
inline constexpr const char*
    kFsOpenRevealError =
        "could not open Finder at "
        "the Windows drives";
// The Linux opener-unavailable
// wording, verbatim.
inline constexpr const char*
    kFsOpenOpenerUnavailableError =
        "xdg-open is not available";

// How the open ended, in the
// order the Windows route
// decides it: share gate, start,
// guest-watcher wait, reveal.
// Linux decides only Opened /
// OpenerUnavailable.
enum class FsOpenOutcome {
    Opened,
    ShareOff,
    StartFailed,
    GuestNotReady,
    RevealFailed,
    OpenerUnavailable,
};

struct FsOpenAnswer {
    int code = 200;
    // nullptr on success, and on
    // StartFailed, where the
    // caller answers with the
    // start error it already has.
    const char* error = nullptr;
};

inline FsOpenAnswer fs_open_answer(
    FsOpenOutcome outcome) {
    switch (outcome) {
    case FsOpenOutcome::Opened:
        return {};
    case FsOpenOutcome::ShareOff:
        return {kFsOpenRefusalHttpCode,
                kFsOpenShareOffError};
    case FsOpenOutcome::StartFailed:
        return {kFsOpenRefusalHttpCode,
                nullptr};
    case FsOpenOutcome::GuestNotReady:
        return {kFsOpenRefusalHttpCode,
                kFsOpenGuestNotReadyError};
    case FsOpenOutcome::RevealFailed:
        return {kFsOpenRefusalHttpCode,
                kFsOpenRevealError};
    case FsOpenOutcome::OpenerUnavailable:
        return {kFsOpenRefusalHttpCode,
                kFsOpenOpenerUnavailableError};
    }
    return {};
}

}  // namespace lsm::runtime
