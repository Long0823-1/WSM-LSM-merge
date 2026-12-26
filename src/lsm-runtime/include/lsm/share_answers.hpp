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

}  // namespace lsm::runtime
