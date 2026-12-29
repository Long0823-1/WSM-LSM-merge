#pragma once
// Parity item 260: secret files were
// written and then tightened
// best-effort, with the result
// discarded. On Linux the chmod
// 0600/0700 results for the fresh
// payload (password/kcpassword),
// the private guest SSH key and its
// folder, the repair key, and both
// WebDAV tokens were thrown away,
// and an existing token was never
// re-tightened, so a loose secret
// stayed readable by other local
// accounts behind a success answer
// or silence. On Windows the
// tokens, the payload and the saved
// password relied on inherited ACLs
// alone; only the SSH key was
// restricted and read back. Both
// OSes now tighten through the
// shared lsm/secret_file.hpp and
// decide through these verdicts:
// payload/key tightening failure
// stops the flow with the named
// error (the plaintext payload is
// erased), token/password-record
// failure logs the shared line.
// The secret value itself is never
// logged or put in an error.
#include <string>

namespace lsm::runtime {

// A POSIX mode is tightened only
// when it is exactly the expected
// owner-only mode; a filesystem
// that fakes chmod (FAT/exFAT
// reporting 0777) does not pass.
inline bool secret_mode_tightened(
    unsigned mode, unsigned expected) {
    return (mode & 0777u) == expected;
}

inline std::string secret_permissions_log(
    const std::string& label,
    bool tightened) {
    if (tightened) return "";
    return "could not restrict the " +
           label +
           " to this account; other "
           "local accounts may be able "
           "to read it";
}

inline std::string secret_permissions_error(
    const std::string& label) {
    return "Could not restrict the " +
           label +
           " to this account, so setup "
           "stopped instead of leaving "
           "it readable by other local "
           "accounts.";
}

}  // namespace lsm::runtime
