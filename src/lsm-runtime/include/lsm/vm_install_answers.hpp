#pragma once
// Parity item 126: the daemon
// VM install answers
// (the success answer of
// POST /api/vm/install and
// POST /api/guest/offline-repair).
// On Linux the install answer
// carries ok, vm_name and
// progress="/api/setup/progress",
// with the Linux escaping
// (quote, backslash, newline
// and carriage return; a tab
// or another control character
// stays raw), and the offline
// repair answer carries ok,
// repair="started" and the
// same progress. The Windows
// daemon answered the same
// fields in the same order but
// escaped its vm_name its own
// way (a carriage return or a
// control character dropped,
// a tab escaped), so a VM name
// carrying one did not read
// back the same on Windows,
// and built the repair answer
// as a literal string. Both
// daemons now build the
// answers here (the Linux
// bytes verbatim); each keeps
// its own install and repair
// mechanics, error answers
// and status codes.
#include <string>

namespace lsm::runtime {

// The Linux daemon's esc(),
// verbatim.
inline std::string
vm_install_json_escape(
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

// POST /api/vm/install success,
// in the Linux field order.
inline std::string vm_install_json(
    const std::string& vm_name) {
    return "{\"ok\":true,\"vm_name\":\"" +
           vm_install_json_escape(vm_name) +
           "\",\"progress\":"
           "\"/api/setup/progress\"}";
}

// POST /api/guest/offline-repair
// success, in the Linux field
// order.
inline std::string
offline_repair_started_json() {
    return "{\"ok\":true,"
           "\"repair\":\"started\","
           "\"progress\":"
           "\"/api/setup/progress\"}";
}

// Parity item 135: whether an
// install/setup request body
// accepts Apple's license. On
// Linux both spellings count
// everywhere the flag is read
// (POST /api/vm/install for
// Tahoe and GoldenGate, and
// POST /api/setup/begin with
// its /api/provision/start
// alias): the Manager's JSON
// "\"license_accepted\":true"
// and the key=value form
// "license_accepted=true" a
// script posts. The Windows
// daemon read both on
// setup/begin but only the
// JSON spelling on
// vm/install, so the same
// install body was accepted
// on Linux and refused for an
// unaccepted license on
// Windows. Both daemons now
// read the flag here (the
// Linux rule verbatim -- a
// substring match, so spacing
// variants such as
// "\"license_accepted\": true"
// or "license_accepted = true"
// still do not count); each
// keeps its own install and
// setup mechanics, error
// answers and status codes.
inline bool daemon_license_accepted(
    const std::string& body) {
    return body.find(
               "\"license_accepted\":true") !=
               std::string::npos ||
           body.find(
               "license_accepted=true") !=
               std::string::npos;
}

}  // namespace lsm::runtime
