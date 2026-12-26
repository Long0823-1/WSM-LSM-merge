#pragma once
// Parity item 104: the update status
// answer. On Linux `GET
// /api/update/status` answers
// current/latest/available/checking/
// installing/automatic/winget, then
// `platform:"linux"`, then `error`
// and `checked_at`, with the Linux
// escaping. The Windows updater
// answered the same fields without
// `platform` and with `checked_at`
// before `error`, and dropped
// control characters instead of
// escaping a newline, so the two
// daemons' status JSON did not have
// the same shape. Both updaters now
// build the answer here (Linux bytes
// unchanged, including its hardcoded
// installing/winget false; Windows
// keeps its real installing/winget
// values and answers
// `platform:"windows"`).
#include <cstdint>
#include <string>

namespace lsm::runtime {

// The Linux updater's escaping,
// verbatim: quote and backslash are
// backslash-escaped, a newline
// becomes \n, everything else is
// copied as-is.
inline std::string update_status_escape(
    const std::string& s) {
    std::string o;
    for (char c : s) {
        if (c == '"' || c == '\\') o += '\\';
        if (c == '\n') o += "\\n";
        else o += c;
    }
    return o;
}

// The update status JSON, in the
// Linux field order: platform
// before error, error before
// checked_at.
inline std::string update_status_json(
    const std::string& current,
    const std::string& latest,
    bool available, bool checking,
    bool installing, bool automatic,
    bool winget,
    const std::string& platform,
    const std::string& error,
    int64_t checked_at) {
    return "{\"current\":\"" +
           update_status_escape(current) +
           "\",\"latest\":\"" +
           update_status_escape(latest) +
           "\",\"available\":" +
           (available ? "true" : "false") +
           ",\"checking\":" +
           (checking ? "true" : "false") +
           ",\"installing\":" +
           (installing ? "true" : "false") +
           ",\"automatic\":" +
           (automatic ? "true" : "false") +
           ",\"winget\":" +
           (winget ? "true" : "false") +
           ",\"platform\":\"" +
           update_status_escape(platform) +
           "\",\"error\":\"" +
           update_status_escape(error) +
           "\",\"checked_at\":" +
           std::to_string(checked_at) + "}";
}

}  // namespace lsm::runtime
