#pragma once
// Parity item 250: whether a
// Linux daemon settings change
// actually persisted. Every
// Linux setting (idle-shutdown,
// auto-start, display mode /
// backend / scale, ui-scale,
// resources, rootless backend /
// scale, cpu pinning, current
// VM) lives in the one
// runtime/config/
// linux-settings.txt the next
// daemon start reads, and
// save_settings() was void: it
// discarded the tmp-file open,
// write and rename results, so
// every handler answered 200
// success even when nothing was
// written and the change
// silently reverted at the
// next daemon start. The
// Windows handlers for the same
// settings verify the persisted
// marker/file read back before
// claiming success (share item
// 244, idle-shutdown item 246,
// display mode/scale item 248,
// Linux share item 249); the
// Linux saver now reads the
// settings file back raw after
// the rename and only a
// byte-identical read-back
// proves the change persisted
// (raw, not the interpreted
// settings, so preserved
// unknown lines verify as
// written). The current
// session still follows the
// request; only the success
// claim is withheld, as a 500
// carrying the error like the
// toggles above. Success bytes
// are unchanged; Windows
// behaviour and strings are
// unchanged.
#include <string>

namespace lsm::runtime {

inline bool linux_settings_persisted(
    const std::string& expected,
    const std::string& read_back,
    bool read_ok) {
    return read_ok && read_back == expected;
}

inline int linux_settings_http_code(
    bool persisted) {
    return persisted ? 200 : 500;
}

// The 500 answer for a change
// that did not persist; the
// label is a daemon constant
// naming the setting, in the
// "Could not change ...
// settings." shape of items
// 244/246/248/249.
inline std::string linux_settings_error_json(
    const std::string& label) {
    return "{\"ok\":false,\"error\":\"Could "
           "not change " +
           label + " settings.\"}";
}

}  // namespace lsm::runtime
