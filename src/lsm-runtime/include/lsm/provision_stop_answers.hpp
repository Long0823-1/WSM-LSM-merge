#pragma once
// Parity item 213: the provision-stop
// answer. `POST /api/provision/stop`
// is Windows-only (Linux has no such
// route and no Manager/CLI caller
// uses it). It cancelled the legacy
// provisioning job -- today only the
// template-save copy runs there --
// and answered 200 {"ok":true}
// unconditionally, even while a real
// macOS setup, import or app
// installation was running, none of
// which this route can stop: the
// caller was told the work had
// stopped when it had not. The
// decision and the refusal wording
// now live here; the success answer
// 200 {"ok":true} is unchanged.
//
// The wording is new: the existing
// busy refusals ("macOS setup is
// already running.", the item 206
// "Wait until setup, import or the
// app installation has finished.")
// say work is running, not that this
// route cannot stop it, which is
// the fact the caller needs.
#include <string>

namespace lsm::runtime {

// A stop this route cannot deliver
// is a 409, the daemon's failure
// shape (items 89/209/211).
inline constexpr int
    kProvisionStopRefusalHttpCode = 409;
inline constexpr const char*
    kProvisionStopSetupError =
        "macOS setup is running and "
        "cannot be stopped from here.";
inline constexpr const char*
    kProvisionStopImportError =
        "An import is running and "
        "cannot be stopped from here.";
inline constexpr const char*
    kProvisionStopAppInstallError =
        "An app installation is running "
        "and cannot be stopped from "
        "here.";
inline constexpr const char*
    kProvisionStopCancelError =
        "could not stop the provisioning "
        "job";

struct ProvisionStopDecision {
    // Cancel the legacy job first:
    // it is the one thing this route
    // can stop, and stopping it is
    // still right when real work also
    // runs (the template-save copy is
    // independent of setup/import/app
    // installation, and its gate
    // already refuses to start while
    // they run, so the overlap is a
    // race, not a state to preserve).
    bool cancel_legacy = false;
    // The answer once the cancel (if
    // any) has succeeded: 200 with no
    // error, or the 409 naming the
    // real work still running. A
    // failed cancel is the caller's
    // 409 kProvisionStopCancelError
    // instead, decided after the
    // cancel attempt.
    int code = 200;
    std::string error;
};

// Order follows the precedents
// (setup, then import, then app
// installation, as the item 206/209
// busy gates read them). Nothing
// running at all stays the
// idempotent 200 {"ok":true}:
// stopping when there is nothing to
// stop has already reached the
// requested state, so it is a
// success, not a refusal.
inline ProvisionStopDecision
provision_stop_decision(
    bool legacy_running, bool setup_busy,
    bool import_busy,
    bool app_install_busy) {
    ProvisionStopDecision decision;
    decision.cancel_legacy = legacy_running;
    const char* busy_error =
        setup_busy ? kProvisionStopSetupError
        : import_busy
            ? kProvisionStopImportError
        : app_install_busy
            ? kProvisionStopAppInstallError
            : nullptr;
    if (busy_error) {
        decision.code =
            kProvisionStopRefusalHttpCode;
        decision.error = busy_error;
    }
    return decision;
}

}  // namespace lsm::runtime
