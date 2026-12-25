#pragma once
#include <windows.h>
#include <setupapi.h>
#include <cstdint>
#include <cstring>
#include <cwchar>
#include <utility>
#include <string>
#include <vector>
#include "lsm/usb_device_class.hpp"
#include "lsm/usb_device_name.hpp"
#include "lsm/usb_selection.hpp"

namespace lsm::runtime {
// One host USB device offered for passthrough. Like the Linux
// enumeration, every device kind is offered (storage, HID, audio,
// camera, Apple devices, Bluetooth adapters, ...); hubs, root hubs
// and USB-C Billboard devices never are (usb_device_offered). A
// device given to macOS is unavailable to Windows meanwhile, and
// whether macOS can drive it depends on the device (for Bluetooth,
// only Apple-compatible Broadcom chips work by themselves).
struct UsbWindowsDevice {
    unsigned bus, address, product, vendor;
    std::string kind;  // same strings as the Linux daemon
    // PnP friendly name / manufacturer (parity item 29), empty when
    // Windows only has a generic class description for the device.
    std::string name, manufacturer;
    // Serial from the PnP instance id (parity item 34), assigned
    // only when it cannot belong to a same-vendor:product twin;
    // empty otherwise. key is the persistent identity minted from
    // it (the Linux serial/ECID forms, else the vp key).
    std::string serial, key;
};

namespace usb_windows_detail {

inline std::string wide_to_utf8(const std::wstring& wide) {
    if (wide.empty()) return {};
    const int size = WideCharToMultiByte(CP_UTF8, 0, wide.data(),
                                         static_cast<int>(wide.size()),
                                         nullptr, 0, nullptr, nullptr);
    if (size <= 0) return {};
    std::string out(static_cast<size_t>(size), '\0');
    WideCharToMultiByte(CP_UTF8, 0, wide.data(),
                        static_cast<int>(wide.size()), out.data(), size,
                        nullptr, nullptr);
    return out;
}

inline std::wstring device_property(HDEVINFO set, SP_DEVINFO_DATA& data,
                                    DWORD property) {
    DWORD type = 0, bytes = 0;
    SetupDiGetDeviceRegistryPropertyW(set, &data, property, &type, nullptr, 0,
                                      &bytes);
    if (!bytes) return {};
    std::vector<wchar_t> buffer(bytes / sizeof(wchar_t) + 1, L'\0');
    if (!SetupDiGetDeviceRegistryPropertyW(
            set, &data, property, &type,
            reinterpret_cast<PBYTE>(buffer.data()), bytes, nullptr))
        return {};
    return std::wstring(buffer.data());
}

// One integer driver-registry value ("*PhysicalMediaType" /
// "*MediaType" on a Net-class node; drivers declare them as REG_SZ,
// occasionally REG_DWORD). -1 when absent or unparseable. Read-only.
inline int driver_registry_int(HDEVINFO set, SP_DEVINFO_DATA& data,
                               const wchar_t* name) {
    HKEY key = SetupDiOpenDevRegKey(set, &data, DICS_FLAG_GLOBAL, 0,
                                    DIREG_DRV, KEY_READ);
    if (key == INVALID_HANDLE_VALUE) return -1;
    int value = -1;
    DWORD type = 0, bytes = 0;
    if (RegQueryValueExW(key, name, nullptr, &type, nullptr, &bytes) ==
            ERROR_SUCCESS &&
        bytes) {
        if (type == REG_DWORD && bytes >= sizeof(DWORD)) {
            DWORD dword = 0;
            DWORD size = sizeof(dword);
            if (RegQueryValueExW(key, name, nullptr, nullptr,
                                 reinterpret_cast<PBYTE>(&dword), &size) ==
                ERROR_SUCCESS)
                value = static_cast<int>(dword);
        } else if (type == REG_SZ) {
            std::vector<wchar_t> buffer(bytes / sizeof(wchar_t) + 1, L'\0');
            DWORD size = bytes;
            if (RegQueryValueExW(key, name, nullptr, nullptr,
                                 reinterpret_cast<PBYTE>(buffer.data()),
                                 &size) == ERROR_SUCCESS) {
                wchar_t* end = nullptr;
                const long parsed = wcstol(buffer.data(), &end, 10);
                if (end != buffer.data() && parsed >= 0 && parsed < 1000)
                    value = static_cast<int>(parsed);
            }
        }
    }
    RegCloseKey(key);
    return value;
}

// Present USB device nodes with their PnP names. This only reads PnP
// properties: no device is opened, rebound, or given a driver, so
// listing stays side-effect free like the libusb enumeration below.
inline std::vector<UsbNameCandidate> pnp_name_candidates() {
    std::vector<UsbNameCandidate> out;
    HDEVINFO set = SetupDiGetClassDevsW(nullptr, L"USB", nullptr,
                                        DIGCF_PRESENT | DIGCF_ALLCLASSES);
    if (set == INVALID_HANDLE_VALUE) return out;
    for (DWORD index = 0;; ++index) {
        SP_DEVINFO_DATA data{};
        data.cbSize = sizeof(data);
        if (!SetupDiEnumDeviceInfo(set, index, &data)) break;
        // SPDRP_HARDWAREID is a REG_MULTI_SZ; the first id that carries
        // a VID/PID pair identifies the node.
        DWORD type = 0, bytes = 0;
        SetupDiGetDeviceRegistryPropertyW(set, &data, SPDRP_HARDWAREID,
                                          &type, nullptr, 0, &bytes);
        if (!bytes) continue;
        std::vector<wchar_t> ids(bytes / sizeof(wchar_t) + 1, L'\0');
        if (!SetupDiGetDeviceRegistryPropertyW(
                set, &data, SPDRP_HARDWAREID, &type,
                reinterpret_cast<PBYTE>(ids.data()), bytes, nullptr))
            continue;
        UsbNameCandidate candidate;
        bool identified = false;
        for (const wchar_t* id = ids.data(); *id; id += wcslen(id) + 1) {
            if (usb_parse_hardware_id(wide_to_utf8(id), candidate.vendor,
                                      candidate.product,
                                      candidate.interface_number)) {
                identified = true;
                break;
            }
        }
        if (!identified) continue;
        candidate.friendly_name =
            wide_to_utf8(device_property(set, data, SPDRP_FRIENDLYNAME));
        candidate.description =
            wide_to_utf8(device_property(set, data, SPDRP_DEVICEDESC));
        candidate.manufacturer =
            wide_to_utf8(device_property(set, data, SPDRP_MFG));
        // Wi-Fi recognition (parity item 33): a Net-class node's
        // driver declares its NDIS medium in the registry; that is
        // the Windows counterpart of Linux's ieee80211 sysfs child.
        // Only Net nodes are probed, and only read.
        candidate.device_class =
            wide_to_utf8(device_property(set, data, SPDRP_CLASS));
        // Instance id for the serial identity (parity item 34):
        // read-only, like every property above.
        {
            wchar_t instance_id[512] = {};
            if (SetupDiGetDeviceInstanceIdW(set, &data, instance_id,
                                            512, nullptr))
                candidate.instance_id = wide_to_utf8(instance_id);
        }
        if (_stricmp(candidate.device_class.c_str(), "Net") == 0) {
            candidate.physical_media_type =
                driver_registry_int(set, data, L"*PhysicalMediaType");
            candidate.media_type =
                driver_registry_int(set, data, L"*MediaType");
        }
        out.push_back(std::move(candidate));
    }
    SetupDiDestroyDeviceInfoList(set);
    return out;
}

} // namespace usb_windows_detail

// Enumerate host USB devices using the same libusb shipped with QEMU.
// Listing does not open or rebind a device: the device descriptor and
// the active configuration descriptor (for interface classes) are
// read from libusb's enumeration cache. Attaching still requires a
// suitable Windows driver and an explicit user action.
inline bool enumerate_usb_windows(const std::string& root,
                                  std::vector<UsbWindowsDevice>& result) {
    const std::string dll = root + "\\runtime\\reims-ctl\\qemu\\current\\bin\\libusb-1.0.dll";
    HMODULE lib = LoadLibraryA(dll.c_str());
    if (!lib) return false;
    struct Descriptor { uint8_t len, type; uint16_t usb; uint8_t cls, sub, protocol, packet;
        uint16_t vendor, product, release; uint8_t manufacturer, name, serial, configs; };
    static_assert(sizeof(Descriptor) == 18, "libusb descriptor layout");
    // libusb_config_descriptor / libusb_interface /
    // libusb_interface_descriptor, up to the fields read here.
    struct InterfaceDescriptor { uint8_t len, type, number, alt, endpoints;
        uint8_t cls, sub, protocol, name; const void* endpoint; const uint8_t* extra;
        int extra_length; };
    struct UsbInterface { const InterfaceDescriptor* altsetting; int num_altsetting; };
    struct ConfigDescriptor { uint8_t len, type; uint16_t total_length;
        uint8_t num_interfaces, value, name, attributes, max_power;
        const UsbInterface* interfaces;  // libusb field name is an MSVC keyword
        const uint8_t* extra; int extra_length; };
    using Init = int (*)(void**); using Exit = void (*)(void*);
    using List = intptr_t (*)(void*, void***); using Free = void (*)(void**, int);
    using Desc = int (*)(void*, Descriptor*); using Number = uint8_t (*)(void*);
    using Config = int (*)(void*, ConfigDescriptor**);
    using FreeConfig = void (*)(ConfigDescriptor*);
    auto init = reinterpret_cast<Init>(GetProcAddress(lib, "libusb_init"));
    auto exit = reinterpret_cast<Exit>(GetProcAddress(lib, "libusb_exit"));
    auto list = reinterpret_cast<List>(GetProcAddress(lib, "libusb_get_device_list"));
    auto free_list = reinterpret_cast<Free>(GetProcAddress(lib, "libusb_free_device_list"));
    auto desc = reinterpret_cast<Desc>(GetProcAddress(lib, "libusb_get_device_descriptor"));
    auto bus = reinterpret_cast<Number>(GetProcAddress(lib, "libusb_get_bus_number"));
    auto address = reinterpret_cast<Number>(GetProcAddress(lib, "libusb_get_device_address"));
    auto config = reinterpret_cast<Config>(
        GetProcAddress(lib, "libusb_get_active_config_descriptor"));
    auto free_config = reinterpret_cast<FreeConfig>(
        GetProcAddress(lib, "libusb_free_config_descriptor"));
    // QEMU's usb-host turns on libusb's UsbDk backend on Windows (LIBUSB_OPTION_USE_USBDK = 1)
    // when UsbDk is installed. UsbDk numbers buses and addresses differently from the default
    // WinUSB backend (a Bluetooth adapter: bus 1 addr 7 here, bus 2 addr 15 for QEMU), so the
    // list must use the same backend or device_add looks for the wrong device: iPhones never
    // connected. UsbDk also opens devices that Apple's own Windows driver holds.
    using SetOption = int (*)(void*, int, ...);
    auto set_option = reinterpret_cast<SetOption>(GetProcAddress(lib, "libusb_set_option"));
    bool ok = init && exit && list && free_list && desc && bus && address;
    void* context = nullptr; void** devices = nullptr;
    if (ok) ok = init(&context) == 0;
    if (ok && set_option) set_option(context, 1 /*LIBUSB_OPTION_USE_USBDK*/);   // fails harmlessly without UsbDk
    if (ok) {
        intptr_t count = list(context, &devices); ok = count >= 0;
        for (intptr_t i = 0; i < count; ++i) {
            Descriptor d{};
            if (desc(devices[i], &d) != 0) continue;
            // Interface classes classify composite devices (class
            // 00/ef) and expose hub functions hidden behind a
            // class-00 device descriptor. A device whose active
            // configuration cannot be read is still offered on its
            // device class alone, unless that already excludes it.
            std::vector<UsbInterfaceClass> interfaces;
            ConfigDescriptor* cfg = nullptr;
            if (config && free_config && config(devices[i], &cfg) == 0 && cfg) {
                for (int n = 0; n < cfg->num_interfaces; ++n) {
                    const UsbInterface& iface = cfg->interfaces[n];
                    if (iface.num_altsetting < 1 || !iface.altsetting) continue;
                    const InterfaceDescriptor& a = iface.altsetting[0];
                    interfaces.push_back({a.cls, a.sub, a.protocol});
                }
                free_config(cfg);
            }
            if (!usb_device_offered(d.vendor, d.cls, interfaces)) continue;
            UsbWindowsDevice device;
            device.bus = bus(devices[i]);
            device.address = address(devices[i]);
            device.product = d.product;
            device.vendor = d.vendor;
            device.kind = usb_kind_from_classes(d.vendor, d.cls, d.sub,
                                                d.protocol, interfaces);
            device.key = usb_selection_vp_key(device.vendor, device.product);
            result.push_back(std::move(device));
        }
        if (devices) free_list(devices, 1);
        exit(context);
    }
    FreeLibrary(lib);
    if (ok && !result.empty()) {
        // Attach the PnP name/manufacturer each device is known by on
        // Windows (the Linux daemon reports the sysfs strings). A
        // device Windows only describes generically keeps empty
        // fields and the Manager/CLI fall back to the kind label.
        const auto candidates = usb_windows_detail::pnp_name_candidates();
        for (auto& device : result) {
            const UsbDeviceName name = usb_choose_device_name(
                candidates, device.vendor, device.product);
            device.name = name.name;
            device.manufacturer = name.manufacturer;
            // Descriptors cannot tell a vendor-specific Wi-Fi adapter
            // from any other vendor device; PnP Net-class/NDIS-medium
            // evidence upgrades the kind like Linux's ieee80211
            // check does (parity item 33).
            device.kind = usb_kind_with_pnp_wifi(
                device.kind, device.vendor, candidates, device.product);
            // Serial identity (parity item 34): the PnP instance
            // id's serial, assigned only when no same-vendor:product
            // twin makes the assignment a guess. The key is then
            // the Linux serial/ECID form; without a serial it stays
            // the vp key.
            size_t present_count = 0;
            for (const auto& other : result)
                if (other.vendor == device.vendor &&
                    other.product == device.product)
                    ++present_count;
            device.serial = usb_choose_device_serial(
                candidates, device.vendor, device.product, present_count);
            device.key = usb_selection_key_for_serial(
                device.vendor, device.product, device.serial);
        }
    }
    return ok;
}
}
