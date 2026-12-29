#pragma once
// Parity item 264: the Windows legacy
// (fixed-account) payload writer in
// Provisioner::make_payload streamed
// authorized_keys, password and
// kcpassword into the offline payload
// -- and a freshly minted saved
// password and a re-derived SSH public
// key beside it -- without ever
// checking the stream. Item 260 added
// tighten-and-verify on the secret
// files, but tightening an empty or
// half-written file succeeds, so a
// full disk or a locked destination
// still answered payload success and
// the guest was set up with an empty
// authorized_keys (no SSH login), an
// empty password/kcpassword (no
// auto-login), or a saved password
// that never matched the payload one.
// A payload write now counts only when
// the stream is still good after close
// and the file reads back byte-for-byte
// what was written (never logged: the
// error names the file only); a failure
// removes the partial payload and stops
// setup with the named error instead of
// installing over it. The fresh-install
// payload writer already verified its
// writes (write_file in
// fresh_install_linux.cpp); success
// answers are unchanged.
#include <string>

namespace lsm::runtime {

inline bool payload_write_landed(
    bool stream_good_after_close,
    bool readback_matches) {
    return stream_good_after_close &&
           readback_matches;
}

// Names the payload file only, never
// its contents (password/kcpassword
// are secrets) and never a host path.
inline std::string payload_write_error(
    const std::string& filename) {
    return "Could not write the setup "
           "payload file " +
           filename +
           ". Check that the WSM drive "
           "has free space and try again.";
}

} // namespace lsm::runtime
