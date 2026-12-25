#pragma once
// Portable USB passthrough selection: the persistent
// runtime/config/usb-passthrough.txt format shared by the Linux and
// Windows daemons, plus the re-attach planning both need. No OS
// headers: unit-testable on both platforms.
//
// Identity: Linux keys carry a serial or physical port
// ("vvvv:pppp:s:<serial>", "vvvv:pppp:p:<port>", "05ac:ecid:<ECID>").
// Windows reads the serial from the PnP instance id (parity item 34)
// and mints the same serial/ECID keys; a device with no usable
// serial, or one whose serial cannot be assigned unambiguously
// (two present devices share the vendor:product), falls back to
// vendor:product alone ("vvvv:pppp:vp"). That is weaker: when two
// present devices share a vendor:product a vp selection is ambiguous
// and must not auto-attach either of them (a manual attach still
// picks one). A Linux port ("p:") key has no Windows counterpart and
// never matches a present Windows device.
#include <cctype>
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

// Serial identity rules, shared verbatim by both daemons (the Linux
// sysfs serial and the Windows PnP instance-id serial go through the
// same meaningfulness check, so a selection file means the same on
// either OS).
inline bool usb_serial_meaningful(const std::string& serial) {
    if (serial.size() < 4) return false;
    // VIA/Generic hubs and many cheap devices report placeholder
    // serials; those collide across devices and must not be used as
    // identity. Measured placeholders: all-zero, all-same-character,
    // zero-padded tiny counters ("0000000000000001" on a USB-C PD
    // device) and the Realtek generic "00e04c000001".
    if (serial.find_first_not_of(serial[0]) == std::string::npos) return false;
    std::string lower;
    for (char c : serial) lower += static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    if (lower == "00e04c000001") return false;
    size_t first = serial.find_first_not_of('0');
    if (first != std::string::npos && first >= 6 && serial.size() - first <= 2) return false;
    return true;
}
// Apple DFU/Recovery devices report a descriptor string as the
// serial, and both the product id (1227 DFU / 1281 Recovery) and the
// descriptor change with the mode. The ECID inside it is the stable
// per-device identity across modes and replugs.
inline std::string usb_apple_ecid(const std::string& text) {
    size_t pos = text.find("ECID:");
    if (pos == std::string::npos) return {};
    std::string ecid;
    for (size_t i = pos + 5; i < text.size() && std::isxdigit(static_cast<unsigned char>(text[i])); ++i)
        ecid += static_cast<char>(std::toupper(static_cast<unsigned char>(text[i])));
    return ecid.size() >= 8 ? ecid : std::string{};
}

// Windows remembered identity when no serial identity is available
// (see header note).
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

// The persistent key for a present device whose serial is known
// (empty when it is not): the Linux forms -- "05ac:ecid:<ECID>" for
// an Apple device whose serial carries an ECID, else
// "vvvv:pppp:s:<serial>" for a meaningful serial -- falling back to
// the vp key. Linux additionally falls back to the physical port;
// Windows has no port identity to fall back to.
inline std::string usb_selection_key_for_serial(unsigned vendor,
                                                unsigned product,
                                                const std::string& serial) {
    if (vendor == 0x05ac) {
        std::string ecid = usb_apple_ecid(serial);
        if (!ecid.empty()) return "05ac:ecid:" + ecid;
    }
    if (usb_serial_meaningful(serial)) {
        std::string s;
        for (char c : serial) s += (c == '\t' || c == '\n' || c == '\r') ? '_' : c;
        return usb_selection_detail::hex4(vendor) + ":" +
               usb_selection_detail::hex4(product) + ":s:" + s;
    }
    return usb_selection_vp_key(vendor, product);
}

// One present host device, as much as re-attach planning needs. key
// is the device's own persistent key (serial/ECID form when its
// serial could be assigned, else the vp key); empty in older callers
// reads as the vp key.
struct UsbPresentDevice {
    unsigned bus = 0, address = 0, vendor = 0, product = 0;
    std::string key;
};

// Does a remembered selection key name this present device? Exact
// key equality, a legacy vp key naming its vendor:product, or the
// same Apple ECID on both sides (a DFU-mode key must still match the
// same device in Recovery mode, and vice versa). A Linux port key
// never matches: Windows cannot tell which physical port a present
// device sits on.
// The ECID a key carries, in either form: "05ac:ecid:<ECID>" or a
// legacy serial key whose serial text contains "ECID:<ECID>".
inline std::string usb_selection_ecid(const std::string& key) {
    if (key.rfind("05ac:ecid:", 0) == 0) {
        std::string ecid;
        for (size_t i = 10; i < key.size() &&
                            std::isxdigit(static_cast<unsigned char>(key[i]));
             ++i)
            ecid += static_cast<char>(
                std::toupper(static_cast<unsigned char>(key[i])));
        return ecid.size() >= 8 ? ecid : std::string{};
    }
    return usb_apple_ecid(key);
}

inline bool usb_selection_matches_present(const std::string& key,
                                          const UsbPresentDevice& d) {
    const std::string present_key =
        d.key.empty() ? usb_selection_vp_key(d.vendor, d.product) : d.key;
    if (key == present_key) return true;
    if (usb_selection_is_vp_key(key))
        return usb_selection_vendor(key) == d.vendor &&
               usb_selection_product(key) == d.product;
    if (d.vendor != 0x05ac) return false;
    std::string a = usb_selection_ecid(key), b = usb_selection_ecid(present_key);
    return !a.empty() && a == b;
}
struct UsbReattachPlan {
    // Selection key -> index into the present list, safe to attach now.
    std::vector<std::pair<std::string, size_t>> attach;
    // Attached selection keys whose device is gone: device_del them so
    // a replug can re-attach under the same QEMU id.
    std::vector<std::string> detach_gone;
    // Selected keys present more than once: ambiguous, never guessed.
    std::vector<std::string> ambiguous;
};
// Plan one reconcile tick. A selection attaches only when exactly
// one present device matches it (usb_selection_matches_present):
// serial/ECID selections name one physical device even beside a
// same-vendor:product twin, while a vp selection beside a twin --
// or a serial selection whose device's serial could not be assigned
// this tick -- is ambiguous/absent and never guessed. A Linux port
// key matches nothing here and is left alone (not detached either:
// its device may be present under an identity Windows cannot see).
inline UsbReattachPlan usb_reattach_plan(
        const std::map<std::string, std::string>& selected,
        const std::vector<UsbPresentDevice>& present,
        const std::set<std::string>& attached) {
    UsbReattachPlan plan;
    for (auto& [key, name] : selected) {
        (void)name;
        if (key.size() > 12 && key.compare(10, 2, "p:") == 0) continue;
        size_t found = present.size();
        size_t matches = 0;
        for (size_t i = 0; i < present.size(); ++i) {
            if (usb_selection_matches_present(key, present[i])) {
                found = i;
                ++matches;
            }
        }
        if (matches == 0) {
            // A present device that could be this one (same
            // vendor:product, or any Apple device for an ECID key)
            // whose serial could not be assigned this tick is not
            // "gone": never detach a working attach on a guess.
            bool possible = false;
            for (const auto& d : present) {
                if (d.vendor != usb_selection_vendor(key)) continue;
                const std::string present_key =
                    d.key.empty() ? usb_selection_vp_key(d.vendor, d.product)
                                  : d.key;
                // A twin whose own serial is known and differs is
                // definitively not this device; only an unassigned
                // (vp-key) twin, or an Apple device whose ECID is
                // not visible in its current mode, could be it.
                if (usb_selection_product(key) == 0
                        ? usb_selection_ecid(present_key).empty()
                        : d.product == usb_selection_product(key) &&
                              usb_selection_is_vp_key(present_key))
                    possible = true;
            }
            if (possible)
                plan.ambiguous.push_back(key);
            else if (attached.count(key))
                plan.detach_gone.push_back(key);
        } else if (matches > 1) {
            plan.ambiguous.push_back(key);
        } else if (!attached.count(key)) {
            plan.attach.push_back({key, found});
        }
    }
    return plan;
}

} // namespace lsm::runtime
