#pragma once
// Parity item 261: the app library save
// claimed success it had not earned.
// AppRegistry::save() (shared by both
// OSes) created the parent folder with
// the throwing create_directories -- a
// parent path blocked by a plain file
// threw out of the daemon/CLI instead
// of answering failure -- then truncated
// the library file in place and returned
// true without checking the stream
// after the write or close, so a failed
// flush (full disk, dropped share)
// destroyed the previous library and
// still read as saved. And the Windows
// install job discarded save()'s result
// outright, finishing "is installed" /
// ok:true over a library record that
// never landed, where the Linux job
// fails with "could not save app
// registry". The save now writes a
// sibling temp file, verifies the
// stream after close, renames it over
// the library and reads the result
// back; only that whole chain counts
// as persisted, and a failure leaves
// the previous library untouched. The
// Windows job fails with the Linux
// error text instead of claiming the
// install. Success bytes, stage texts
// and exit codes are unchanged.
#include <string>

namespace lsm::runtime {

inline bool app_library_save_persisted(
    bool parent_ready, bool stream_good_after_close,
    bool renamed, bool readback_matches) {
    return parent_ready && stream_good_after_close &&
           renamed && readback_matches;
}

// The Linux install job's error text,
// verbatim.
inline std::string app_library_save_error() {
    return "could not save app registry";
}

} // namespace lsm::runtime
