#pragma once
// Parity item 90: the USB attach/detach answers
// follow the Linux contract. POST /api/usb/attach
// and /api/usb/detach resolve the selector (the
// persistent key, "vvvv:pppp", "bus:address", or
// the legacy "<bus> <address> <product> [vendor]"
// form) and answer the Linux shapes: pending /
// attached / detached success JSON, 404 with the
// not-found or ambiguous text when the selector
// names no device (or more than one), and 409
// "That USB device is not plugged in right now."
// when attaching a remembered selection whose
// device is absent. The Windows daemon answered
// every resolution failure with one 400 "Device
// unavailable. Refresh the list and start
// macOS." -- misleading twice over: starting macOS
// is never required (attach is remembered and
// pending while the VM is stopped, on both OSes),
// and an ambiguous selector needs the full key,
// not a refresh. It also never accepted the
// "bus:address" form its own CLI usage names.
// The shapes live here so both OSes pin them;
// Linux bytes are unchanged. Windows keeps its
// own attach-failure detail text (item 82).
#include <sstream>
#include <string>

namespace lsm::runtime {

// The Linux daemon's esc(), verbatim.
inline std::string usb_daemon_json_escape(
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

// Parity item 141: the attach/detach body
// reading follows the Linux contract. The
// Linux daemon reads the selector with
// usb_trim(): trailing space/tab/CR/LF are
// dropped, but only leading space/tab -- a
// body starting with a newline ("\n05ac:1234")
// names no device and answers the 404
// not-found refusal. The Windows daemon
// trimmed leading CR/LF too, so the same
// body attached/detached there. This is the
// Linux reading verbatim; both daemons use
// it for the attach/detach body.
inline std::string usb_body_selector(
    std::string s) {
    while (!s.empty() &&
           (s.back() == '\n' || s.back() == '\r' ||
            s.back() == ' ' || s.back() == '\t'))
        s.pop_back();
    size_t b = 0;
    while (b < s.size() &&
           (s[b] == ' ' || s[b] == '\t'))
        ++b;
    return s.substr(b);
}

// Parity item 142: the USB route dispatch
// follows the Linux contract. On Linux
// /api/usb/devices is matched on the path
// alone (any method reads the device list;
// OPTIONS is answered 204 before routing on
// both daemons) and attach/detach are
// separate POST routes. The Windows daemon
// shared one branch for the three paths but
// gated the list on GET, so every other
// method on /api/usb/devices fell through to
// the detach handling: POST with an empty
// body answered the 404 not-found refusal
// instead of the list, and PUT with a
// selected device key detached and forgot
// that selection. This is the Linux
// dispatch verbatim; both daemons use it.
enum class UsbRouteAction { None, List, Attach, Detach };
inline UsbRouteAction usb_route_action(
    const std::string& path,
    const std::string& method) {
    if (path == "/api/usb/devices")
        return UsbRouteAction::List;
    if (method == "POST" &&
        path == "/api/usb/attach")
        return UsbRouteAction::Attach;
    if (method == "POST" &&
        path == "/api/usb/detach")
        return UsbRouteAction::Detach;
    return UsbRouteAction::None;
}

// Parity item 170: the legacy numeric selector
// reading follows the Linux contract. The Linux
// daemon reads "<bus> <address> <product>
// [vendor]" with stream extraction and nothing
// after it: a missing or non-numeric vendor
// defaults to Apple (0x05ac) and any further
// tokens are ignored, so "1 7 4779 1452 extra"
// and "1 7 4779 junk" name the same device as
// "1 7 4779". The Windows daemon rejected the
// extra token, and its failed vendor extraction
// left vendor 0, so both bodies answered the
// 404 not-found refusal there while the Windows
// CLI (which already defaulted the vendor)
// accepted the junk form. The identity gate is
// unchanged on both OSes: the parsed bus,
// address, product and vendor must still match
// a present device exactly, and the Windows
// range checks stay at its callers. This is the
// Linux reading verbatim; both daemons and the
// CLI resolve through it.
struct UsbLegacySelector {
    unsigned bus = 0, address = 0, product = 0,
             vendor = 0;
};
inline bool usb_legacy_selector_parse(
    const std::string& want, UsbLegacySelector& out) {
    std::istringstream in(want);
    if (!(in >> out.bus >> out.address >> out.product))
        return false;
    if (!(in >> out.vendor)) out.vendor = 0x05ac;
    return true;
}

// A selector naming no device, or more than one,
// is a 404 on Linux, never a 400.
inline constexpr int kUsbResolveFailureHttpCode = 404;

// Attaching a remembered selection whose device
// is not plugged in is a 409 on Linux.
inline constexpr int kUsbNotPluggedInHttpCode = 409;

// The Linux resolution failure texts, verbatim.
inline std::string usb_not_found_error(
    const std::string& want) {
    return "USB device not found: " + want +
           " (see 'lsm usb list')";
}
inline std::string usb_ambiguous_error(
    const std::string& want) {
    return "More than one USB device matches '" +
           want +
           "'; use the full key from 'lsm usb list'.";
}
inline constexpr const char* kUsbNotPluggedInError =
    "That USB device is not plugged in right now.";

// The Linux err_json(), verbatim.
inline std::string usb_error_json(
    const std::string& error) {
    return "{\"ok\":false,\"error\":\"" +
           usb_daemon_json_escape(error) + "\"}";
}

// The Linux success answers, verbatim: selected
// and pending while macOS is stopped (the Manager
// toasts the message), attached, and detached.
inline std::string usb_attach_pending_json() {
    return "{\"ok\":true,\"selected\":true,"
           "\"attached\":false,\"pending\":true,"
           "\"message\":\"Selected. It will be "
           "connected to macOS when the VM starts.\"}";
}
inline std::string usb_attach_attached_json() {
    return "{\"ok\":true,\"selected\":true,"
           "\"attached\":true}";
}
inline std::string usb_detach_success_json() {
    return "{\"ok\":true,\"selected\":false,"
           "\"attached\":false}";
}

// The Linux attach/detach failure prefixes,
// verbatim. `detail` is per-OS: Linux appends its
// retry note to the QMP error, Windows passes its
// item 82 driver text (which carries the WSM retry
// note itself).
inline std::string usb_attach_failure_error(
    const std::string& detail) {
    return "Selected, but connecting now failed: " +
           detail;
}
inline std::string usb_detach_failure_error(
    const std::string& detail) {
    return "USB disconnect failed: " + detail;
}

// Parity item 254: whether an attach/detach
// selection change actually persisted. The
// selection file (usb-passthrough.txt) is the
// only record both daemons reload at start
// and the tick re-attaches from, but both
// saves discarded their result: Windows
// usb_save_selection and Linux
// save_usb_selection_locked returned void on
// open/write/rename failure, so attach
// answered pending/attached and detach
// answered detached regardless -- an attach
// was silently forgotten at the next daemon
// start (never auto-attached) and a detach
// silently resurrected (the tick re-attached
// a device the user had removed). The
// verdict is the file read back raw after
// the rename, byte-identical to the
// serialized selection (the header line
// alone after the last detach); a
// read-back that differs proves
// nothing landed. Unlike the settings
// toggles (items 244/249/250) the session
// does not follow the request on failure:
// the in-memory selection is only a cache
// of this file, and an absent device whose
// detach was erased from the session could
// no longer be resolved to retry the save.
// Both daemons roll the session selection
// back to the persisted one and answer the
// named 500 below; the success bytes above
// are unchanged.
inline bool usb_selection_persisted(
    const std::string& expected,
    const std::string& read_back) {
    return read_back == expected;
}
inline constexpr int
    kUsbSelectionPersistFailureHttpCode = 500;
inline constexpr const char*
    kUsbSelectionPersistError =
        "Could not save the USB selection.";

}  // namespace lsm::runtime
