#pragma once
// Parity item 200: `lsm qmp-reset-hold <combo> <seconds>` is
// a Windows-only upstream dev aid (reset the runtime and keep
// a key combination pressed through firmware start, e.g.
// "meta_l+r" for OpenCore's Recovery hotkey); Linux has no
// counterpart, so the contract pinned here is the one every
// other CLI command already follows: validate the arguments
// before acting, and never claim success for work that did
// not happen. The Windows CLI instead interpolated the combo
// into the send-key JSON unvalidated (an empty segment, a
// quote or a backslash produced invalid QMP), read the hold
// time with atof (junk became 0, a negative or huge value
// wrapped the DWORD deadline), issued system_reset before
// any of that was checked, discarded every QMP result, and
// printed "reset, held ..." with exit 0 even when QMP was
// unreachable and nothing was reset or held. The parsing and
// answer arithmetic live here so both OSes pin it; QEMU stays
// the authority on whether a well-formed qcode name exists,
// and a send-key it refuses is now a reported failure, not a
// success line. Linux behaviour/strings unchanged.
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <string>
#include <vector>

namespace lsm::runtime {

// Splits "meta_l+r" into its qcodes. Every segment must be a
// well-formed QKeyCode name -- lowercase letters, digits and
// underscores, starting with a letter or digit ("meta_l",
// "f12", "1") -- so the send-key JSON built from the result
// needs no escaping and cannot be broken out of. An empty
// combo, an empty segment ("meta_l+", "+r", "meta_l++r") or
// any other character rejects the whole combo before any
// reset is issued.
inline bool qmp_reset_hold_parse_combo(
    const std::string& combo, std::vector<std::string>& keys) {
    keys.clear();
    if (combo.empty()) return false;
    size_t start = 0;
    while (start <= combo.size()) {
        size_t plus = combo.find('+', start);
        std::string key = combo.substr(
            start, plus == std::string::npos
                       ? std::string::npos
                       : plus - start);
        if (key.empty()) return false;
        for (size_t i = 0; i < key.size(); ++i) {
            char c = key[i];
            bool lower = c >= 'a' && c <= 'z';
            bool digit = c >= '0' && c <= '9';
            if (!lower && !digit && !(c == '_' && i > 0))
                return false;
        }
        keys.push_back(key);
        if (plus == std::string::npos) break;
        start = plus + 1;
    }
    return !keys.empty();
}

// Strict hold-time reading: the whole argument must be one
// finite number of seconds, greater than zero and at most
// an hour (a firmware hotkey hold is seconds; the cap keeps
// the deadline arithmetic from wrapping). Junk, trailing
// text, zero, a negative value and an overflow all reject
// before any reset is issued, where atof silently read
// them as 0 or a wrapped deadline.
inline bool qmp_reset_hold_parse_seconds(
    const std::string& text, uint64_t& hold_ms) {
    hold_ms = 0;
    if (text.empty()) return false;
    char* end = nullptr;
    double seconds = std::strtod(text.c_str(), &end);
    if (end != text.c_str() + text.size()) return false;
    if (!std::isfinite(seconds) || seconds <= 0.0 ||
        seconds > 3600.0)
        return false;
    hold_ms = static_cast<uint64_t>(std::llround(seconds * 1000.0));
    return hold_ms > 0;
}

// The send-key command for one press of the validated
// combo, hold-time unchanged from the upstream dev aid.
inline std::string qmp_reset_hold_send_key_command(
    const std::vector<std::string>& keys) {
    std::string cmd =
        "{\"execute\":\"send-key\",\"arguments\":{\"keys\":[";
    for (size_t i = 0; i < keys.size(); ++i) {
        if (i > 0) cmd += ",";
        cmd += "{\"type\":\"qcode\",\"data\":\"" + keys[i] + "\"}";
    }
    cmd += "],\"hold-time\":250}}";
    return cmd;
}

// Invalid arguments are a usage error (exit 2, like every
// other subcommand handler), answered before QMP is touched.
inline const char* qmp_reset_hold_usage() {
    return "usage: lsm qmp-reset-hold <combo> <seconds>\n";
}

// A refused or unreachable reset is a runtime failure
// (exit 1) and no key press follows it.
inline std::string qmp_reset_hold_reset_failure_message(
    const std::string& resp) {
    return "QMP reset failed: " + resp + "\n";
}

// The exit code is the work's result: 0 only when the reset
// succeeded and every press was accepted (at least one).
// A press QEMU refused -- an unknown qcode name, a dropped
// socket -- makes the run a failure even though the reset
// itself happened, so a script never reads a held hotkey
// that was not held.
inline int qmp_reset_hold_exit_code(bool reset_ok, int sent,
                                    int failed) {
    return reset_ok && sent > 0 && failed == 0 ? 0 : 1;
}

}  // namespace lsm::runtime
