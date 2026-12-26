#pragma once
// Parity item 108: the daemon JSON
// boolean/number field readers. On
// Linux a boolean field is read by
// scanning the first four
// characters after the colon for
// "true"/"false", so a stringly
// typed "agent_iso":"false" (or
// "include_runtime":"false") still
// disables the option, and a number
// field that overflows long long
// falls back to the default. The
// Windows daemon had its own
// readers: a quoted "false" read as
// the fallback (the option stayed
// enabled), exactly four spaces
// before true read as true where
// Linux falls back, and an
// overflowing cpus/memory_mib
// saturated to LLONG_MAX and was
// rejected as out of range where
// Linux proceeds with the default.
// Both daemons now read boolean and
// number fields here (the Linux
// readers, verbatim).
#include <string>

namespace lsm::runtime {

// The Linux reader, verbatim: the
// first "key" occurrence, then the
// next ':'; "true"/"false" found
// within the first four characters
// after the colon wins (a quoted
// "false" included), anything else
// (missing key, null, a number,
// four or more spaces) reads as
// the fallback.
inline bool daemon_json_bool(
    const std::string& body,
    const std::string& key, bool fallback) {
    std::string pat = "\"" + key + "\"";
    size_t p = body.find(pat);
    if (p == std::string::npos) return fallback;
    p = body.find(':', p + pat.size());
    if (p == std::string::npos) return fallback;
    std::string rest = body.substr(p + 1, 16);
    if (rest.find("true") != std::string::npos &&
        rest.find("true") < 4)
        return true;
    if (rest.find("false") != std::string::npos &&
        rest.find("false") < 4)
        return false;
    return fallback;
}

// The Linux reader, verbatim: the
// first "key" occurrence, then the
// next ':', then std::stoll on the
// rest (leading whitespace and a
// sign are accepted, trailing junk
// stops the parse); a missing key,
// a non-number value or an
// overflowing number reads as the
// fallback.
inline long long daemon_json_ll(
    const std::string& body,
    const std::string& key,
    long long fallback) {
    std::string pat = "\"" + key + "\"";
    size_t p = body.find(pat);
    if (p == std::string::npos) return fallback;
    p = body.find(':', p + pat.size());
    if (p == std::string::npos) return fallback;
    try {
        return std::stoll(body.substr(p + 1));
    } catch (...) {
        return fallback;
    }
}

}  // namespace lsm::runtime
