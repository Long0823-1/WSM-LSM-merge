#pragma once
// Parity item 100: the daemon's on/off
// setting toggles -- POST
// /api/settings/auto-start,
// /api/settings/idle-shutdown and
// /api/update/auto -- read the request body
// the Linux way: a body containing "on"
// switches the setting on, anything else
// switches it off, and the answer is
// {"ok":true}. The Manager posts exactly
// "on"/"off", but a script posting "on\n"
// (echo, a form field, a JSON-ish body)
// worked on Linux and was a bare
// 400 {"ok":false} -- no error field -- on
// Windows; a failed Windows auto-start
// apply was likewise a bare 500
// {"ok":false}. Both daemons now parse and
// answer through here (Linux bytes
// unchanged); Windows keeps its 500 for an
// apply failure, now carrying the error.
#include <string>

namespace lsm::runtime {

// The Linux body rule, verbatim:
// body.find("on") != npos.
inline bool daemon_toggle_on(
    const std::string& body) {
    return body.find("on") !=
           std::string::npos;
}

// {"ok":true} -- the Linux ok_json(true)
// answer, byte-identical.
inline std::string daemon_toggle_success_json() {
    return "{\"ok\":true}";
}

// {"enabled":true|false<extra>} -- the
// Linux GET answer for auto-start and
// idle-shutdown (the latter's extra is
// ,"host_mib":N), byte-identical.
inline std::string daemon_toggle_enabled_json(
    bool enabled,
    const std::string& extra = "") {
    return std::string("{\"enabled\":") +
           (enabled ? "true" : "false") + extra +
           "}";
}

// The Linux daemon's esc(), verbatim:
// quote/backslash escaped, newline and
// carriage return as \n / \r, everything
// else (tab included) passed through.
inline std::string daemon_toggle_escape(
    const std::string& s) {
    std::string o;
    for (char c : s) {
        if (c == '"' || c == '\\') o += '\\';
        if (c == '\n') o += "\\n";
        else if (c == '\r') o += "\\r";
        else o += c;
    }
    return o;
}

// {"ok":false,"error":"..."} -- the Linux
// err_json() shape, byte-identical.
inline std::string daemon_toggle_error_json(
    const std::string& error) {
    return "{\"ok\":false,\"error\":\"" +
           daemon_toggle_escape(error) + "\"}";
}

}  // namespace lsm::runtime
