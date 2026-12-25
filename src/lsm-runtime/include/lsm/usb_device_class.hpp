#pragma once
// OS-free USB device classification shared by the Windows enumeration
// (usb_passthrough.hpp, libusb descriptors) and its tests. The rules
// mirror the Linux enumeration in usb_devices_linux.hpp so both
// daemons offer the same devices with the same "kind" strings:
// every non-hub device kind is offered (storage, HID, audio, camera,
// Apple devices, Bluetooth adapters, ...); hubs, root hubs and USB-C
// Billboard devices never are. One distinction cannot be made from
// descriptors alone: Wi-Fi adapters are recognised on Linux by their
// ieee80211 sysfs child, so the descriptor kind of a vendor-specific
// Wi-Fi adapter is "other" here; the Windows enumeration then
// upgrades it to "wifi" from PnP Net-class/NDIS-medium evidence
// (usb_kind_with_pnp_wifi in usb_device_name.hpp, parity item 33).
#include <algorithm>
#include <string>
#include <vector>

namespace lsm::runtime {

struct UsbInterfaceClass {
    unsigned cls = 0, subclass = 0, protocol = 0;
};

// True when a device may be offered for passthrough. Passing a hub
// through would take every device behind it away from the host at
// once, so hubs are excluded by device class and by interface class
// (some hubs report device class 00 and only expose the hub function
// at interface level), as are root hubs (Linux Foundation vendor id)
// and USB-C Billboard devices (class 11, the PD alternate-mode
// descriptor) -- the same exclusions as the Linux enumeration.
inline bool usb_device_offered(unsigned vendor, unsigned device_class,
                               const std::vector<UsbInterfaceClass>& interfaces) {
    if (!vendor || vendor == 0x1d6b) return false;
    if (device_class == 0x09 || device_class == 0x11) return false;
    for (const auto& i : interfaces)
        if (i.cls == 0x09) return false;
    return true;
}

// The "kind" string both daemons report, from the device descriptor
// class triple plus the interface classes of the active
// configuration. Composite devices (class 00/ef) are classified by
// the most specific interface present, not whichever interface
// enumerated first -- identical priority to Linux usb_kind().
inline std::string usb_kind_from_classes(
        unsigned vendor, unsigned device_class, unsigned device_subclass,
        unsigned device_protocol,
        const std::vector<UsbInterfaceClass>& interfaces) {
    if (vendor == 0x05ac) return "apple";
    unsigned interface_class = 0;
    bool bluetooth_interface = false;
    std::vector<unsigned> classes;
    for (const auto& i : interfaces) {
        if (i.cls && !interface_class) interface_class = i.cls;
        if (i.cls) classes.push_back(i.cls);
        if (i.cls == 0xe0 && i.subclass == 0x01 && i.protocol == 0x01)
            bluetooth_interface = true;
    }
    unsigned cls = device_class ? device_class : interface_class;
    if (bluetooth_interface ||
        (cls == 0xe0 && device_subclass == 0x01 && device_protocol == 0x01))
        return "bluetooth";
    if (!device_class || device_class == 0xef) {
        for (unsigned want : {0x03u, 0x08u, 0x01u, 0x0eu, 0x02u, 0x0au, 0x07u}) {
            if (std::find(classes.begin(), classes.end(), want) == classes.end())
                continue;
            cls = want;
            break;
        }
    }
    switch (cls) {
        case 0x01: return "audio";
        case 0x02: case 0x0a: return "network";
        case 0x03: return "hid";
        case 0x07: return "printer";
        case 0x08: return "storage";
        case 0x0e: return "video";
        case 0xe0: return "wireless";
        default: return "other";
    }
}

// Human-readable name stored with a remembered selection when the
// host cannot read the device's own name strings (Windows libusb
// enumeration does not open devices). The Apple/Bluetooth labels are
// the ones earlier Windows builds already stored.
inline std::string usb_kind_label(const std::string& kind) {
    if (kind == "apple") return "Apple device";
    if (kind == "bluetooth") return "Bluetooth adapter";
    if (kind == "wifi") return "Wi-Fi adapter";
    if (kind == "storage") return "USB storage device";
    if (kind == "hid") return "USB input device";
    if (kind == "audio") return "USB audio device";
    if (kind == "video") return "USB camera";
    if (kind == "network") return "USB network adapter";
    if (kind == "printer") return "USB printer";
    if (kind == "wireless") return "USB wireless adapter";
    return "USB device";
}

} // namespace lsm::runtime
