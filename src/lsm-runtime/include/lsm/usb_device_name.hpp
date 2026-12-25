#pragma once
// OS-free selection of a USB device's display name/manufacturer from
// Windows PnP properties (parity item 29). The Linux daemon reads the
// sysfs "product"/"manufacturer" strings; Windows enumeration must not
// open the device (libusb listing is cache-only, and opening would
// need a driver), so the Windows daemon reads the PnP friendly name /
// device description / manufacturer through SetupAPI instead and
// matches them to the libusb enumeration by vendor:product. The
// matching and cleanup rules live here so both-OS tests pin them; the
// SetupAPI call itself is in usb_passthrough.hpp.
#include <cctype>
#include <string>
#include <vector>

#include "lsm/usb_device_class.hpp"

namespace lsm::runtime {

// One PnP device node that may describe a USB device. interface_number
// is the MI_xx composite-interface index, or -1 for the device node
// itself (the parent a composite device's interfaces hang under).
struct UsbNameCandidate {
    unsigned vendor = 0, product = 0;
    int interface_number = -1;
    std::string friendly_name;  // SPDRP_FRIENDLYNAME, may be empty
    std::string description;    // SPDRP_DEVICEDESC, may be empty
    std::string manufacturer;   // SPDRP_MFG, may be empty
};

struct UsbDeviceName {
    std::string name;
    std::string manufacturer;
};

namespace usb_name_detail {

inline std::string lower(std::string s) {
    for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

inline bool hex4_at(const std::string& s, size_t pos, unsigned& value) {
    if (pos + 4 > s.size()) return false;
    value = 0;
    for (size_t i = 0; i < 4; ++i) {
        const char c = s[pos + i];
        unsigned digit;
        if (c >= '0' && c <= '9') digit = static_cast<unsigned>(c - '0');
        else if (c >= 'a' && c <= 'f') digit = static_cast<unsigned>(c - 'a' + 10);
        else if (c >= 'A' && c <= 'F') digit = static_cast<unsigned>(c - 'A' + 10);
        else return false;
        value = value * 16 + digit;
    }
    return true;
}

// Trim, collapse runs of whitespace, and drop control characters so a
// PnP string can go into JSON and the selection file as-is.
inline std::string clean(const std::string& in) {
    std::string out;
    bool pending_space = false;
    for (unsigned char c : in) {
        if (c == ' ' || c == '\t' || c == '\r' || c == '\n') {
            pending_space = !out.empty();
            continue;
        }
        if (c < 0x20 || c == 0x7f) continue;
        if (pending_space) out.push_back(' ');
        pending_space = false;
        out.push_back(static_cast<char>(c));
    }
    return out;
}

// Windows class-driver descriptions that say less than the kind label
// the Manager/CLI already fall back to, plus the placeholder
// manufacturer Windows invents for class drivers.
inline bool generic_name(const std::string& cleaned) {
    const std::string s = lower(cleaned);
    return s.empty() || s == "usb composite device" ||
           s == "usb input device" || s == "usb mass storage device" ||
           s == "usb device" || s == "unknown device" ||
           s == "unknown usb device";
}

inline std::string clean_manufacturer(const std::string& in) {
    std::string s = clean(in);
    const std::string l = lower(s);
    if (l.empty() || l.rfind("(standard", 0) == 0 || l == "unknown" ||
        l == "(unknown)")
        return {};
    return s;
}

} // namespace usb_name_detail

// Parse one PnP hardware id ("USB\\VID_046D&PID_C52B",
// "USB\\VID_046D&PID_C52B&MI_00", any case) into vendor/product and the
// composite interface number (-1 when there is no MI_xx). Ids without
// a VID/PID pair (class ids such as "USB\\Class_03") do not parse.
inline bool usb_parse_hardware_id(const std::string& id, unsigned& vendor,
                                  unsigned& product, int& interface_number) {
    using namespace usb_name_detail;
    const std::string s = lower(id);
    const size_t vid = s.find("vid_");
    const size_t pid = s.find("pid_");
    if (vid == std::string::npos || pid == std::string::npos) return false;
    if (!hex4_at(s, vid + 4, vendor) || !hex4_at(s, pid + 4, product))
        return false;
    interface_number = -1;
    const size_t mi = s.find("&mi_");
    if (mi != std::string::npos && mi + 6 <= s.size() &&
        std::isdigit(static_cast<unsigned char>(s[mi + 4])) &&
        std::isdigit(static_cast<unsigned char>(s[mi + 5])))
        interface_number = (s[mi + 4] - '0') * 10 + (s[mi + 5] - '0');
    return true;
}

// Pick the name/manufacturer for one vendor:product from the PnP
// candidates. The device node itself (no MI_xx) describes the whole
// device, so it wins over a composite interface node; among interface
// nodes the lowest MI_xx wins. A friendly name wins over the class
// description, and generic class descriptions are dropped so the
// caller falls back to the kind label. When two device nodes with
// different names share the vendor:product (two different physical
// devices the vp identity cannot tell apart), no name is guessed:
// both fields come back empty, like the duplicate-attach refusal.
inline UsbDeviceName usb_choose_device_name(
        const std::vector<UsbNameCandidate>& candidates, unsigned vendor,
        unsigned product) {
    using namespace usb_name_detail;
    const UsbNameCandidate* best = nullptr;
    std::string best_name;
    bool ambiguous = false;
    for (const auto& c : candidates) {
        if (c.vendor != vendor || c.product != product) continue;
        std::string name = clean(c.friendly_name);
        if (generic_name(name)) name = clean(c.description);
        if (generic_name(name)) name.clear();
        if (!best) {
            best = &c;
            best_name = name;
            continue;
        }
        const bool c_device = c.interface_number < 0;
        const bool best_device = best->interface_number < 0;
        if (c_device && best_device) {
            if (!name.empty() && !best_name.empty() &&
                lower(name) != lower(best_name))
                ambiguous = true;
            if (best_name.empty() && !name.empty()) {
                best = &c;
                best_name = name;
            }
            continue;
        }
        if (c_device != best_device) {
            if (c_device) {
                best = &c;
                best_name = name;
                ambiguous = false;
            }
            continue;
        }
        if (c.interface_number < best->interface_number ||
            (best_name.empty() && !name.empty() &&
             c.interface_number == best->interface_number)) {
            best = &c;
            best_name = name;
        }
    }
    if (!best || ambiguous) return {};
    UsbDeviceName out;
    out.name = best_name;
    out.manufacturer = clean_manufacturer(best->manufacturer);
    // The Manager/CLI label joins manufacturer + name; do not repeat
    // the manufacturer when the name already carries it.
    if (!out.manufacturer.empty() && !out.name.empty() &&
        lower(out.name).find(lower(out.manufacturer)) != std::string::npos)
        out.manufacturer.clear();
    return out;
}

// The label stored with a remembered selection: the device's own
// "manufacturer name" when PnP provided one (the Linux daemon stores
// the same join), otherwise the kind label earlier Windows builds
// stored.
inline std::string usb_selection_label(const UsbDeviceName& device_name,
                                       const std::string& kind) {
    if (!device_name.manufacturer.empty() && !device_name.name.empty())
        return device_name.manufacturer + " " + device_name.name;
    if (!device_name.name.empty()) return device_name.name;
    if (!device_name.manufacturer.empty()) return device_name.manufacturer;
    return usb_kind_label(kind);
}

} // namespace lsm::runtime
