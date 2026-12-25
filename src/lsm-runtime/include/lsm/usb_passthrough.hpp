#pragma once
#include <windows.h>
#include <cstdint>
#include <string>
#include <vector>
#include "lsm/usb_device_class.hpp"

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
};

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
            result.push_back({bus(devices[i]), address(devices[i]), d.product, d.vendor,
                              usb_kind_from_classes(d.vendor, d.cls, d.sub, d.protocol,
                                                    interfaces)});
        }
        if (devices) free_list(devices, 1);
        exit(context);
    }
    FreeLibrary(lib);
    return ok;
}
}
