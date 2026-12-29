#pragma once
// Parity item 129: the share
// answers. On Linux
// GET /api/share answers
// {"enabled":...,
// "mac_path":"~/Linux",
// "guest_url":"..."} with the
// Linux escaping (quote,
// backslash, newline and
// carriage return; a tab or
// another control character
// stays raw), and
// POST /api/share answers
// {"ok":true,"enabled":...}.
// The Windows daemon answered
// the POST the same way but
// its GET dropped the
// guest_url field entirely, so
// a client reading the share
// state the Linux way found no
// guest mount URL on Windows.
// Both daemons now build the
// answers here (the Linux
// bytes verbatim); each keeps
// its own mac_path value
// (~/Linux, ~/Windows), share
// mechanics and status codes.
#include <string>

namespace lsm::runtime {

// The Linux daemon's esc(),
// verbatim.
inline std::string
share_json_escape(
    const std::string& s) {
    std::string o;
    for (char c : s) {
        if (c == '"' || c == '\\')
            o += '\\';
        if (c == '\n') o += "\\n";
        else if (c == '\r') o += "\\r";
        else o += c;
    }
    return o;
}

// GET /api/share, in the
// Linux field order. Linux
// answers an empty guest_url
// when its WebDAV server is
// not up; Windows answers
// its share guest_url.
inline std::string share_status_json(
    bool enabled,
    const std::string& mac_path,
    const std::string& guest_url) {
    return std::string("{\"enabled\":") +
           (enabled ? "true" : "false") +
           ",\"mac_path\":\"" +
           share_json_escape(mac_path) +
           "\",\"guest_url\":\"" +
           share_json_escape(guest_url) +
           "\"}";
}

// POST /api/share, the Linux
// bytes verbatim.
inline std::string share_toggle_json(
    bool enabled) {
    return std::string(
               "{\"ok\":true,\"enabled\":") +
           (enabled ? "true" : "false") +
           "}";
}

// Parity item 244: whether a
// POST /api/share toggle
// actually persisted. The
// setting is the share-off
// marker file: present means
// off at the next daemon
// start, absent means on
// (both daemons read it that
// way). The Windows handler
// discarded the marker
// remove/write result -- and
// never created the config
// folder the Linux handler
// creates -- and answered
// {"ok":true,"enabled":...}
// regardless, so turning the
// Windows drives off could
// silently come back on at
// the next daemon start (and
// turning them on could
// silently revert to off).
// The verdict is the marker
// state read back after the
// write, not the write call's
// own result: on needs the
// marker verifiably absent,
// off needs it verifiably
// present, and a marker that
// cannot even be stat'ed
// proves neither. The
// current session still
// follows the request (off
// stops sharing now); only
// the success claim is
// withheld, as a 500 carrying
// the error like the Windows
// auto-start apply failure
// (parity item 100). The
// success bytes above are
// unchanged. Parity item 249:
// the Linux handler discarded
// the same marker result and
// answered success regardless;
// it now reads the marker back
// through this same verdict,
// so both daemons withhold the
// success claim the same way
// while the current session
// still follows the request.
inline bool share_toggle_persisted(
    bool enabled, bool marker_present,
    bool marker_read_ok) {
    return marker_read_ok &&
           enabled != marker_present;
}

inline int share_toggle_http_code(
    bool persisted) {
    return persisted ? 200 : 500;
}

// The POST answer for a
// toggle whose persistence
// was verified (or not).
inline std::string share_toggle_answer_json(
    bool enabled, bool persisted) {
    if (persisted)
        return share_toggle_json(enabled);
    return std::string(
               "{\"ok\":false,\"error\":\"") +
           share_json_escape(
               "Could not change sharing "
               "settings.") +
           "\"}";
}

}  // namespace lsm::runtime
