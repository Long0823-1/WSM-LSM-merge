#pragma once
// Portable helpers for `lsm usb …` (shared by the Linux and Windows
// CLIs): parse the daemon's /api/usb/devices JSON and resolve a user
// selector to exactly one device. The daemon bodies differ per OS
// (Linux takes the selector/key, Windows takes
// "bus address product vendor"), so resolution lives here and each
// CLI sends its own daemon's form. No OS headers: unit-testable on
// both platforms.
#include <cctype>
#include <cstdio>
#include <sstream>
#include <string>
#include <vector>

#include "lsm/usb_daemon_answers.hpp"

namespace lsm::runtime {

struct UsbCliDevice {
    unsigned bus = 0, address = 0, vendor = 0, product = 0;
    std::string kind;         // apple, bluetooth, hid, ... (daemon-provided)
    std::string name;         // may be empty (Windows daemon has no names)
    std::string manufacturer; // may be empty
    std::string key;          // persistent identity (Linux daemon only)
    bool attached = false;
    bool selected = false;
    bool present = true;
    bool writable = true;     // false: present but not openable
    std::string error;        // last attach failure (daemon-reported)
};

inline std::string usb_cli_hex4(unsigned v) {
    char b[8];
    std::snprintf(b, sizeof(b), "%04x", v & 0xffff);
    return b;
}

namespace usb_cli_detail {
inline std::string json_string_field(const std::string& obj, const std::string& key) {
    std::string pat = "\"" + key + "\":\"";
    auto p = obj.find(pat);
    if (p == std::string::npos) return {};
    p += pat.size();
    std::string out;
    for (; p < obj.size(); ++p) {
        if (obj[p] == '\\' && p + 1 < obj.size()) out += obj[++p];
        else if (obj[p] == '"') break;
        else out += obj[p];
    }
    return out;
}
inline unsigned json_number_field(const std::string& obj, const std::string& key) {
    std::string pat = "\"" + key + "\":";
    auto p = obj.find(pat);
    if (p == std::string::npos) return 0;
    p += pat.size();
    size_t e = p;
    while (e < obj.size() && std::isdigit(static_cast<unsigned char>(obj[e]))) ++e;
    if (e == p) return 0;
    try { return static_cast<unsigned>(std::stoul(obj.substr(p, e - p))); } catch (...) { return 0; }
}
inline bool json_bool_field(const std::string& obj, const std::string& key, bool fallback) {
    std::string pat = "\"" + key + "\":";
    auto p = obj.find(pat);
    if (p == std::string::npos) return fallback;
    return obj.compare(p + pat.size(), 4, "true") == 0;
}
} // namespace usb_cli_detail

// Parse {"ok":true,"devices":[{...},...]}. Returns false when the
// daemon did not report ok (caller prints the raw body / its error).
inline bool usb_cli_parse_devices(const std::string& json, std::vector<UsbCliDevice>& out) {
    out.clear();
    if (json.find("\"ok\":true") == std::string::npos) return false;
    auto arr = json.find("\"devices\"");
    if (arr == std::string::npos) return true; // ok, but no list: treat as empty
    for (size_t s = arr;;) {
        auto open = json.find('{', s);
        if (open == std::string::npos) break;
        // Skip the outer object: device objects contain "bus":.
        auto close = json.find('}', open);
        if (close == std::string::npos) break;
        std::string obj = json.substr(open, close - open + 1);
        if (obj.find("\"bus\":") != std::string::npos) {
            UsbCliDevice d;
            d.bus = usb_cli_detail::json_number_field(obj, "bus");
            d.address = usb_cli_detail::json_number_field(obj, "address");
            d.vendor = usb_cli_detail::json_number_field(obj, "vendor");
            d.product = usb_cli_detail::json_number_field(obj, "product");
            d.kind = usb_cli_detail::json_string_field(obj, "kind");
            d.name = usb_cli_detail::json_string_field(obj, "name");
            d.manufacturer = usb_cli_detail::json_string_field(obj, "manufacturer");
            d.key = usb_cli_detail::json_string_field(obj, "key");
            d.attached = usb_cli_detail::json_bool_field(obj, "attached", false);
            d.selected = usb_cli_detail::json_bool_field(obj, "selected", false);
            d.present = usb_cli_detail::json_bool_field(obj, "present", true);
            d.writable = usb_cli_detail::json_bool_field(obj, "writable", true);
            d.error = usb_cli_detail::json_string_field(obj, "error");
            out.push_back(d);
        }
        s = close + 1;
    }
    return true;
}

// Parity item 167: `lsm usb attach|detach` without a selector
// is a usage error (exit 2) decided before any device-list
// fetch, as on Linux. The Windows CLI fetched
// GET /api/usb/devices first, so with the daemon down or USB
// unavailable the same command answered that fetch's error
// (exit 1) instead of the usage line. Both CLIs decide
// through this check; `list` needs no selector.
inline bool usb_cli_missing_selector(const std::string& sub,
                                     bool has_selector) {
    return (sub == "attach" || sub == "detach") && !has_selector;
}
inline std::string usb_cli_selector_usage(const std::string& sub) {
    return "usage: lsm usb " + sub +
           " <key|vvvv:pppp|bus:address>\n";
}

// Resolve a selector to exactly one device. Accepted forms (same as
// the Linux CLI/daemon): the persistent key from `lsm usb list`,
// "vvvv:pppp" (hex vendor:product), "bus:address" (decimal), or
// "bus address product [vendor]" (decimal, the Windows daemon form).
// Parity item 143: the selector is read with the Linux daemon's
// usb_trim() (usb_body_selector, item 141), as the Linux CLI's raw
// argv reaches it: trailing space/tab/CR/LF drop, only leading
// space/tab. The Windows CLI resolved locally with a generic
// all-whitespace trim, so a selector starting with a newline (or
// ending in a vertical tab/form feed) attached/detached there
// while Linux answered not-found.
inline bool usb_cli_resolve(const std::vector<UsbCliDevice>& devices,
                            const std::string& selector,
                            UsbCliDevice& out, std::string& err) {
    std::string want = usb_body_selector(selector);
    if (want.empty()) { err = "empty USB selector (see 'lsm usb list')"; return false; }
    for (auto& d : devices)
        if (!d.key.empty() && d.key == want) { out = d; return true; }
    std::vector<const UsbCliDevice*> matches;
    for (auto& d : devices) {
        std::string vp = usb_cli_hex4(d.vendor) + ":" + usb_cli_hex4(d.product);
        std::string ba = std::to_string(d.bus) + ":" + std::to_string(d.address);
        if (want == vp || want == ba) matches.push_back(&d);
    }
    if (matches.size() == 1) { out = *matches[0]; return true; }
    if (matches.size() > 1) {
        err = "More than one USB device matches '" + want +
              "'; use bus:address from 'lsm usb list'.";
        return false;
    }
    // Parity item 170: the legacy numeric
    // reading is the Linux daemon's
    // (usb_legacy_selector_parse): tokens after
    // the vendor are ignored and a
    // missing/non-numeric vendor defaults to
    // Apple. The range checks and the exact
    // bus/address/product/vendor match stay.
    UsbLegacySelector legacy;
    if (usb_legacy_selector_parse(want, legacy) &&
        legacy.bus <= 255 && legacy.address <= 255 &&
        legacy.product <= 65535 && legacy.vendor <= 65535) {
        for (auto& d : devices)
            if (d.bus == legacy.bus && d.address == legacy.address &&
                d.product == legacy.product &&
                d.vendor == legacy.vendor) { out = d; return true; }
    }
    err = "USB device not found: " + want + " (see 'lsm usb list')";
    return false;
}

// One `lsm usb list` entry, same layout as the Linux CLI.
inline std::string usb_cli_format(const UsbCliDevice& d) {
    std::string label = d.manufacturer.empty() ? d.name
                        : d.name.empty()     ? d.manufacturer
                                             : d.manufacturer + " " + d.name;
    if (label.empty()) label = "(unnamed device)";
    std::string out = d.attached ? "[connected] " : d.selected ? "[selected]  " : "            ";
    out += usb_cli_hex4(d.vendor) + ":" + usb_cli_hex4(d.product) + "  " + label +
           "  bus " + std::to_string(d.bus) + " addr " + std::to_string(d.address);
    if (!d.kind.empty()) out += "  " + d.kind;
    if (!d.present) out += "  (not plugged in)";
    else if (!d.writable) out += "  (no permission)";
    out += "\n            selector: " + std::to_string(d.bus) + ":" +
           std::to_string(d.address) + "  or  " + usb_cli_hex4(d.vendor) + ":" +
           usb_cli_hex4(d.product);
    if (!d.key.empty()) out += "\n            key: " + d.key;
    if (!d.error.empty()) out += "\n            error: " + d.error;
    out += "\n";
    return out;
}

// Body for the Windows daemon's POST /api/usb/attach|detach: the
// remembered-selection key when the daemon reported one (it also
// names a selected device that is not plugged in right now), else
// the legacy numeric form.
inline std::string usb_cli_windows_body(const UsbCliDevice& d) {
    if (!d.key.empty()) return d.key;
    return std::to_string(d.bus) + " " + std::to_string(d.address) + " " +
           std::to_string(d.product) + " " + std::to_string(d.vendor);
}

// Parity item 82: the Windows daemon records the last USB attach
// failure per selection key (as the Linux daemon's usb_errors does)
// and reports it as the device "error" field, so the Manager row
// and `lsm usb list` show why a selected device is not connected
// instead of retrying silently every 30 s. This is that message;
// the attach endpoint's 409 carries the same text.
inline const char* usb_cli_windows_attach_error() {
    return "Could not connect the device. It may need a compatible "
           "WinUSB driver or be in use by Windows. WSM will keep "
           "retrying while macOS is running.";
}

// `lsm usb list` footer, the Linux CLI's lines verbatim, from the
// daemon JSON's top-level flags.
inline std::string usb_cli_list_footer(const std::string& json) {
    std::string out;
    if (json.find("\"permission_needed\":true") != std::string::npos)
        out += "A selected device has no permission yet: run "
               "'lsm usb grant-permission'.\n";
    if (json.find("\"vm_running\":false") != std::string::npos)
        out += "macOS is not running; selected devices connect "
               "when it starts.\n";
    return out;
}

} // namespace lsm::runtime
