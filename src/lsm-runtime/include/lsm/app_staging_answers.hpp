#pragma once
// Parity item 262: register_app staged
// the original package into
// fs/Applications for native guest-side
// installation and discarded the result.
// The create_directories and copy_file
// shared one error_code that nothing
// read, so a staging folder blocked by
// a plain file, a full disk or a locked
// destination still registered the app
// and answered success with nothing
// staged for the guest; worse, the
// no-.app-inside error claimed the
// original was "(staged original in
// fs/Applications for native macOS
// installation)" even when that copy
// had failed, sending the user to a
// folder that did not hold the package.
// Staging now counts only when the
// folder is ready and the destination
// is the source itself (importing a
// package already staged) or the copy
// reported success and the staged file
// matches the source size; a partial
// copy is removed instead of left
// looking staged, and a failure stops
// the registration with an error
// naming the package. The no-app error
// text is unchanged and now only
// reachable after a verified staging.
// Success bytes, stage texts and exit
// codes are unchanged.
#include <string>

namespace lsm::runtime {

inline bool app_staging_copy_landed(
    bool staging_dir_ready, bool already_staged,
    bool copy_reported, bool dest_size_matches) {
    return staging_dir_ready &&
           (already_staged ||
            (copy_reported && dest_size_matches));
}

// Names the package only, never a full
// host path.
inline std::string app_staging_copy_error(
    const std::string& filename) {
    return "Could not stage " + filename +
           " in fs/Applications for native "
           "macOS installation.";
}

// The pre-existing no-app error text,
// verbatim; its staged claim is only
// made after app_staging_copy_landed.
inline std::string app_staging_no_app_error() {
    return "No valid macOS .app bundle found "
           "inside extracted package (staged "
           "original in fs/Applications for "
           "native macOS installation).";
}

} // namespace lsm::runtime
