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

// Parity item 246: whether a
// POST /api/settings/idle-shutdown
// toggle actually persisted on
// Windows. The setting is the
// idle-shutdown marker file:
// present means on (the GET and
// the idle loop both read it
// that way), absent means off.
// The Windows handler discarded
// the marker write/remove result
// and answered {"ok":true}
// regardless, so turning idle
// shutdown on could silently
// stay off (and turning it off
// could silently stay on). The
// verdict is the marker state
// read back after the write, not
// the write call's own result:
// on needs the marker verifiably
// present, off needs it
// verifiably absent, and a
// marker that cannot even be
// stat'ed proves neither. There
// is no separate in-memory state
// to keep following the request:
// the idle loop reads the marker
// itself, so the session follows
// the persisted state either way.
// Only the success claim is
// withheld, as a 500 carrying
// the error like the Windows
// auto-start apply failure
// (parity item 100) and the share
// toggle (parity item 244). The
// success bytes above are
// unchanged.
inline bool idle_shutdown_toggle_persisted(
    bool enabled, bool marker_present,
    bool marker_read_ok) {
    return marker_read_ok &&
           enabled == marker_present;
}

inline int idle_shutdown_toggle_http_code(
    bool persisted) {
    return persisted ? 200 : 500;
}

// The POST answer for a toggle
// whose persistence was verified
// (or not).
inline std::string idle_shutdown_toggle_answer_json(
    bool persisted) {
    if (persisted)
        return daemon_toggle_success_json();
    return daemon_toggle_error_json(
        "Could not change idle shutdown "
        "settings.");
}

// Parity item 277: whether a
// POST /api/update/auto toggle
// actually persisted. Both
// daemons discarded the save
// result (Windows: the
// auto-update marker write/remove,
// present = on at the next start;
// Linux: the update-auto.txt
// on/off write) and answered
// {"ok":true} regardless, with the
// in-memory state following the
// request, so the toggle could
// silently reverse at the next
// start -- automatic updates
// staying on after being turned
// off, or never turning on. The
// verdict is the persisted state
// read back after the write (the
// same value the next start
// reads), not the write call's
// own result; a state that cannot
// be read back proves neither.
// Only a verified toggle earns
// the {"ok":true} answer, as
// with idle-shutdown above
// (parity item 246); the success
// bytes are unchanged.
inline bool update_auto_toggle_persisted(
    bool enabled, bool readback_enabled,
    bool readback_ok) {
    return readback_ok &&
           enabled == readback_enabled;
}

inline int update_auto_toggle_http_code(
    bool persisted) {
    return persisted ? 200 : 500;
}

inline std::string update_auto_toggle_answer_json(
    bool persisted) {
    if (persisted)
        return daemon_toggle_success_json();
    return daemon_toggle_error_json(
        "Could not change automatic update "
        "settings.");
}

}  // namespace lsm::runtime
