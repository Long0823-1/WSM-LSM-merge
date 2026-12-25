#pragma once
// Portable USB passthrough selection: the persistent
// runtime/config/usb-passthrough.txt format shared by the Linux and
// Windows daemons, plus the re-attach planning both need. No OS
// headers: unit-testable on both platforms.
//
// Identity: Linux keys carry a serial or physical port
// ("vvvv:pppp:s:<serial>", "vvvv:pppp:p:<port>", "05ac:ecid:<ECID>").
// The Windows enumeration (libusb descriptor only) has neither, so a
// Windows selection is remembered by vendor:product alone
// ("vvvv:pppp:vp"). That is weaker: when two present devices share a
// vendor:product the remembered selection is ambiguous and must not
// auto-attach either of them (a manual attach still picks one).
#include <cstdint>
#include <cstdio>
#include <map>
#include <set>
#include <sstream>
#include <string>
#include <vector>

namespace lsm::runtime {

namespace usb_selection_detail {
inline std::string trim(std::string s) {
    while (!s.empty() && (s.back() == '\n' || s.back() == '\r' || s.back() == ' ' || s.back() == '\t')) s.pop_back();
    size_t b = 0;
    while (b < s.size() && (s[b] == ' ' || s[b] == '\t')) ++b;
    return s.substr(b);
}
inline std::string hex4(unsigned v) {
    char b[8]; std::snprintf(b, sizeof(b), "%04x", v & 0xffff); return b;
}
inline unsigned parse_hex(const std::string& s) {
    try { return s.empty() ? 0 : static_cast<unsigned>(std::stoul(s, nullptr, 16)); } catch (...) { return 0; }
}
} // namespace usb_selection_detail

// Persistent selection file: one "key<TAB>display name" per line.
// Lines starting with '#' are comments and are preserved by callers
// only in spirit; the file is owned by LSM.
inline std::map<std::string, std::string> usb_selection_parse(const std::string& text) {
    std::map<std::string, std::string> out;
    std::istringstream in(text);
    std::string line;
    while (std::getline(in, line)) {
        line = usb_selection_detail::trim(line);
        if (line.empty() || line[0] == '#') continue;
        auto tab = line.find('\t');
        std::string key = usb_selection_detail::trim(line.substr(0, tab));
        std::string name = tab == std::string::npos ? "" : usb_selection_detail::trim(line.substr(tab + 1));
        if (key.size() >= 11 && key[4] == ':' && key[9] == ':') out[key] = name;
    }
    return out;
}
inline std::string usb_selection_serialize(const std::map<std::string, std::string>& sel) {
    std::string out = "# LSM USB passthrough selection (key<TAB>name). Managed by LSM Manager / 'lsm usb'.\n";
    for (auto& [key, name] : sel) out += key + "\t" + name + "\n";
    return out;
}

// QEMU device id for a selection key: stable across replug and VM
// restarts, so detach/re-attach always name the same device.
inline std::string usb_qid_for_key(const std::string& key) {
    uint64_t h = 1469598103934665603ull;
    for (unsigned char c : key) { h ^= c; h *= 1099511628211ull; }
    char b[32]; std::snprintf(b, sizeof(b), "lsmusb_%016llx", static_cast<unsigned long long>(h));
    return b;
}

// Windows remembered identity (vendor:product only; see header note).
inline std::string usb_selection_vp_key(unsigned vendor, unsigned product) {
    return usb_selection_detail::hex4(vendor) + ":" +
           usb_selection_detail::hex4(product) + ":vp";
}
inline bool usb_selection_is_vp_key(const std::string& key) {
    return key.size() == 12 && key[4] == ':' && key[9] == ':' &&
           key.compare(10, 2, "vp") == 0;
}
// Vendor/product encoded in any selection key ("vvvv:pppp:..." and
// the Apple ECID form, whose product varies by mode and reads as 0).
inline unsigned usb_selection_vendor(const std::string& key) {
    return key.size() >= 4 ? usb_selection_detail::parse_hex(key.substr(0, 4)) : 0;
}
inline unsigned usb_selection_product(const std::string& key) {
    if (key.size() < 9 || key.compare(5, 4, "ecid") == 0) return 0;
    return usb_selection_detail::parse_hex(key.substr(5, 4));
}

// One present host device, as much as re-attach planning needs.
struct UsbPresentDevice {
    unsigned bus = 0, address = 0, vendor = 0, product = 0;
};
struct UsbReattachPlan {
    // Selection key -> index into the present list, safe to attach now.
    std::vector<std::pair<std::string, size_t>> attach;
    // Attached selection keys whose device is gone: device_del them so
    // a replug can re-attach under the same QEMU id.
    std::vector<std::string> detach_gone;
    // Selected keys present more than once: ambiguous, never guessed.
    std::vector<std::string> ambiguous;
};
// Plan one reconcile tick for vendor:product ("vp") selections.
// Non-vp keys (a selection file written by Linux) are ignored here:
// this planner cannot match them to a present device safely.
inline UsbReattachPlan usb_reattach_plan(
        const std::map<std::string, std::string>& selected,
        const std::vector<UsbPresentDevice>& present,
        const std::set<std::string>& attached) {
    UsbReattachPlan plan;
    for (auto& [key, name] : selected) {
        (void)name;
        if (!usb_selection_is_vp_key(key)) continue;
        const unsigned vendor = usb_selection_vendor(key);
        const unsigned product = usb_selection_product(key);
        size_t found = present.size();
        size_t matches = 0;
        for (size_t i = 0; i < present.size(); ++i) {
            if (present[i].vendor == vendor && present[i].product == product) {
                found = i;
                ++matches;
            }
        }
        if (matches == 0) {
            if (attached.count(key)) plan.detach_gone.push_back(key);
        } else if (matches > 1) {
            plan.ambiguous.push_back(key);
        } else if (!attached.count(key)) {
            plan.attach.push_back({key, found});
        }
    }
    return plan;
}

} // namespace lsm::runtime
