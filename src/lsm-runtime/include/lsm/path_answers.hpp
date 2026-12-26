#pragma once
// Parity item 125: the daemon
// path answers
// (POST /api/diagnostics/export
// and the success answer of
// POST /api/dialog/pick-app).
// On Linux both answer ok and
// path, with the Linux
// escaping (quote, backslash,
// newline and carriage
// return; a tab or another
// control character stays
// raw). The Windows daemon
// answered the same fields in
// the same order but escaped
// its path its own way (a
// carriage return or a
// control character dropped,
// a tab escaped), so a path
// carrying one did not read
// back the same on Windows.
// Both daemons now build the
// answers here (the Linux
// bytes verbatim); each keeps
// its own export and picker
// mechanics, the Windows
// diagnostics failure still
// answers ok false, and the
// picker cancelled answer
// stays with item 102.
#include <string>

namespace lsm::runtime {

// The Linux daemon's esc(),
// verbatim.
inline std::string
path_json_escape(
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

// POST /api/diagnostics/export,
// in the Linux field order.
// Linux always answers ok
// true; the Windows export
// can fail and keeps its ok
// false.
inline std::string
diagnostics_export_json(
    bool ok, const std::string& path) {
    return std::string("{\"ok\":") +
           (ok ? "true" : "false") +
           ",\"path\":\"" +
           path_json_escape(path) +
           "\"}";
}

// POST /api/dialog/pick-app
// success, in the Linux field
// order. The cancelled answer
// is picker_cancelled_json
// (item 102).
inline std::string pick_app_json(
    const std::string& path) {
    return "{\"ok\":true,\"path\":\"" +
           path_json_escape(path) +
           "\"}";
}

}  // namespace lsm::runtime
