#pragma once
// Parity item 123: the daemon
// apps shortcut/remove
// answers
// (POST /api/apps/shortcut,
// POST /api/apps/remove). On
// Linux a shortcut answers
// ok/path/vm_name, a remove
// answers ok/vm_name, and the
// invalid-VM, not-registered
// and create-failed refusals
// answer ok/error, all with
// the Linux escaping (quote,
// backslash, newline and
// carriage return; a tab or
// another control character
// stays raw). The Windows
// daemon answered the same
// fields in the same order
// but escaped its strings its
// own way (a carriage return
// or a control character
// dropped, a tab escaped), so
// a shortcut path or VM name
// carrying one did not read
// back the same on Windows.
// Both daemons now build the
// answers here (the Linux
// bytes verbatim); Windows
// keeps its 409 refusal for a
// shortcut naming another VM,
// as the daemon still serves
// one VM at a time and live
// switching stays excluded.
#include <string>

namespace lsm::runtime {

// The Linux daemon's esc(),
// verbatim.
inline std::string
apps_shortcut_remove_json_escape(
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

// Both endpoints, in the
// Linux bytes.
inline std::string
apps_invalid_vm_name_json() {
    return "{\"ok\":false,\"error\":"
           "\"invalid VM name\"}";
}

// POST /api/apps/shortcut
// naming an app the VM's
// library does not list, in
// the Linux bytes.
inline std::string
apps_shortcut_not_registered_json(
    const std::string& vm_name) {
    return "{\"ok\":false,\"error\":"
           "\"app is not registered in " +
           apps_shortcut_remove_json_escape(
               vm_name) +
           " yet; refresh apps first\"}";
}

// POST /api/apps/shortcut
// when the shortcut file
// cannot be created, in the
// Linux bytes.
inline std::string
apps_shortcut_create_failed_json() {
    return "{\"ok\":false,\"error\":"
           "\"could not create desktop "
           "shortcut\"}";
}

// POST /api/apps/shortcut, in
// the Linux field order.
inline std::string
apps_shortcut_created_json(
    const std::string& path,
    const std::string& vm_name) {
    return "{\"ok\":true,\"path\":\"" +
           apps_shortcut_remove_json_escape(
               path) +
           "\",\"vm_name\":\"" +
           apps_shortcut_remove_json_escape(
               vm_name) +
           "\"}";
}

// Parity item 140: the app id
// in a shortcut/remove body
// follows the Linux contract.
// On Linux the body is the app
// id literally, matched
// exactly against the VM's
// library: a body carrying a
// trailing newline or spaces
// ("com.example.App\n") names
// no registered app and the
// shortcut answers the 404
// not-registered refusal. The
// Windows daemon trimmed the
// shortcut body (but not the
// remove or launch bodies,
// which both daemons read
// literally), so the same
// body created the shortcut
// there and was refused on
// Linux. Both daemons now
// read the id here (the Linux
// reading verbatim: the body
// as-is, nothing trimmed);
// each keeps its own shortcut
// mechanics, answers and
// status codes, including the
// Windows 409 refusal for a
// shortcut naming another VM.
inline std::string
apps_body_app_id(
    const std::string& body) {
    return body;
}

// POST /api/apps/remove, in
// the Linux field order.
inline std::string apps_remove_json(
    bool removed,
    const std::string& vm_name) {
    return std::string("{\"ok\":") +
           (removed ? "true" : "false") +
           ",\"vm_name\":\"" +
           apps_shortcut_remove_json_escape(
               vm_name) +
           "\"}";
}

}  // namespace lsm::runtime
