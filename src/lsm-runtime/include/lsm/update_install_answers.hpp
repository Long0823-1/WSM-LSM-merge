#pragma once
// Parity item 194: the update install
// gate, decided before anything is
// stopped. On Linux
// `POST /api/update/install` answers
// the refusal at once -- self-update
// install is not available there --
// and never touches the running
// macOS. The Windows daemon shut
// macOS down first and only then
// asked the updater, so a request
// with no update available (or with
// an install already running) still
// stopped the user's macOS and then
// answered the same 409. Both
// daemons and both updaters now
// decide the refusal here, before
// any shutdown; the Windows strings
// and the Linux refusal are verbatim.
#include <string>

namespace lsm::runtime {

// The Linux refusal, verbatim.
inline constexpr const char*
    kUpdateInstallUnsupportedLinuxError =
        "Automatic self-update is not "
        "available on Arch Linux; update "
        "the local checkout/package and "
        "reinstall LSM. Runtime data is "
        "preserved.";

struct UpdateInstallGate {
    bool proceed = false;
    std::string error;
};

// Whether an update install may start
// at all, in the Windows updater's
// order: unsupported platform first
// (the Linux refusal, whatever the
// state), then no update available,
// then an install already running.
inline UpdateInstallGate
update_install_gate(bool self_update_supported,
                    bool available,
                    bool installing) {
    if (!self_update_supported)
        return {false,
                kUpdateInstallUnsupportedLinuxError};
    if (!available)
        return {false, "WSM is up to date."};
    if (installing)
        return {false,
                "The update is already being "
                "installed."};
    return {true, {}};
}

}  // namespace lsm::runtime
