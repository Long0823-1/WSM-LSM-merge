#pragma once
// Parity item 102: daemon answers that
// used to discard why they failed.
// On Linux an app-icon request naming
// an invalid VM is a 400
// {"ok":false,"error":"invalid VM
// name"} -- the same answer every other
// per-VM apps route gives -- and a
// cancelled picker (POST
// /api/dialog/pick-app, or POST
// /api/setup/storage with no path, so
// the daemon opens its folder picker)
// answers {"ok":false,"cancelled":true,
// "error":"..."} naming the cancel /
// missing-picker remedy. The Windows
// daemon answered the icon request
// with an empty 404 (indistinguishable
// from a missing icon; it was the only
// per-VM apps route without the 400)
// and both pickers with a bare
// {"ok":false,"cancelled":true}, so a
// caller could not tell a cancel from
// a picker that never opened. Both
// daemons now answer through here
// (Linux bytes unchanged, including
// its zenity/kdialog wording; the
// Windows picker is the native dialog,
// so its wording drops the Linux
// picker names but keeps the shape
// and the type-the-path remedy).
//
// Parity item 127: the generic
// daemon error answer itself.
// On Linux every route refusal
// built through err_json() is
// {"ok":false,"error":"..."}
// with the Linux escaping
// (quote, backslash, newline
// and carriage return; a tab
// or another control character
// stays raw). The Windows
// daemon built the same shape
// but escaped its message its
// own way (a carriage return
// or a control character
// dropped, a tab escaped), in
// its err_json lambda and in
// the inline copies of it, so
// an error carrying one (tool
// output, a path, a VM name)
// did not read back the same
// on Windows. Both daemons
// now build the answer here
// (the Linux bytes verbatim);
// each keeps its own error
// texts and status codes.
#include <string>

namespace lsm::runtime {

// The Linux daemon's esc(), verbatim:
// quote/backslash escaped, newline and
// carriage return as \n / \r, everything
// else (tab included) passed through.
inline std::string daemon_error_escape(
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

// {"ok":false,"error":"..."} --
// the Linux err_json() answer
// verbatim (parity item 127).
inline std::string daemon_error_json(
    const std::string& error) {
    return std::string(
               "{\"ok\":false,\"error\":\"") +
           daemon_error_escape(error) + "\"}";
}

// {"ok":false,"error":"invalid VM name"}
// -- the Linux err_json() answer every
// per-VM apps route gives, byte-
// identical.
inline std::string invalid_vm_name_json() {
    return "{\"ok\":false,\"error\":"
           "\"invalid VM name\"}";
}

// {"ok":false,"cancelled":true,
// "error":"..."} -- the Linux picker-
// cancelled answer, byte-identical for
// the Linux texts below.
inline std::string picker_cancelled_json(
    const std::string& error) {
    return std::string(
               "{\"ok\":false,"
               "\"cancelled\":true,"
               "\"error\":\"") +
           daemon_error_escape(error) + "\"}";
}

// The Linux texts, verbatim: the picker
// there is zenity/kdialog, which may
// not be installed at all.
inline constexpr const char*
    kStoragePickerCancelledErrorLinux =
        "Selection cancelled, or no folder "
        "picker (zenity/kdialog) is "
        "available. Type the path instead.";
inline constexpr const char*
    kAppPickerCancelledErrorLinux =
        "No file picker (zenity/kdialog) "
        "available or selection cancelled.";

// The Windows texts: the picker is the
// native dialog, so only the cancel /
// unavailable distinction and the
// type-the-path remedy carry over.
inline constexpr const char*
    kStoragePickerCancelledErrorWindows =
        "Selection cancelled, or no folder "
        "picker is available. Type the path "
        "instead.";
inline constexpr const char*
    kAppPickerCancelledErrorWindows =
        "No file picker available or "
        "selection cancelled.";

}  // namespace lsm::runtime
