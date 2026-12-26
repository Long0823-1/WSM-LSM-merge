#pragma once
// Parity item 116: the daemon
// USB devices answer
// (GET /api/usb/devices). On
// Linux each device carries
// bus, address, vendor,
// product, kind, name,
// manufacturer, serial, speed,
// port, key, writable,
// selected and attached (plus
// error when the last attach
// failed), a remembered
// selection whose device is
// absent stays listed with
// present:false, and the
// answer closes with
// permission_needed, all with
// the Linux escaping (quote,
// backslash, newline and
// carriage return; a tab or
// another control character
// stays raw). The Windows
// daemon swapped vendor and
// product, omitted speed and
// port, added present:true to
// plugged-in devices, left
// kind unescaped and escaped
// its other strings its own
// way (a carriage return or a
// control character dropped, a
// tab escaped), so the same
// device did not read back the
// same on Windows. Both
// daemons now build the answer
// here (the Linux bytes
// verbatim); Windows passes
// empty speed/port (it has no
// sysfs), writable:true and
// permission_needed:false
// (writability there is a
// driver question), as before.
// The Manager and CLI already
// treat a missing present
// field as plugged in, as on
// Linux.
#include <sstream>
#include <string>
#include <vector>

namespace lsm::runtime {

// The Linux daemon's esc(),
// verbatim.
inline std::string
usb_devices_json_escape(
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

// One device row, in the Linux
// field order. `present` is
// only emitted when false (a
// remembered selection whose
// device is not plugged in);
// `error` only when has_error.
struct UsbDeviceAnswer {
    unsigned bus = 0;
    unsigned address = 0;
    unsigned vendor = 0;
    unsigned product = 0;
    std::string kind;
    std::string name;
    std::string manufacturer;
    std::string serial;
    std::string speed;
    std::string port;
    std::string key;
    bool writable = false;
    bool selected = false;
    bool attached = false;
    bool has_error = false;
    std::string error;
    bool present = true;
};

// The Linux answer, byte for
// byte for the same inputs.
inline std::string usb_devices_json(
    bool vm_running,
    const std::vector<UsbDeviceAnswer>& devices,
    bool permission_needed) {
    std::ostringstream o;
    o << "{\"ok\":true,\"vm_running\":"
      << (vm_running ? "true" : "false")
      << ",\"devices\":[";
    bool first = true;
    for (const auto& d : devices) {
        if (!first) o << ',';
        first = false;
        o << "{\"bus\":" << d.bus
          << ",\"address\":" << d.address
          << ",\"vendor\":" << d.vendor
          << ",\"product\":" << d.product
          << ",\"kind\":\""
          << usb_devices_json_escape(d.kind)
          << "\",\"name\":\""
          << usb_devices_json_escape(d.name)
          << "\",\"manufacturer\":\""
          << usb_devices_json_escape(
                 d.manufacturer)
          << "\",\"serial\":\""
          << usb_devices_json_escape(d.serial)
          << "\",\"speed\":\""
          << usb_devices_json_escape(d.speed)
          << "\",\"port\":\""
          << usb_devices_json_escape(d.port)
          << "\",\"key\":\""
          << usb_devices_json_escape(d.key)
          << "\",\"writable\":"
          << (d.writable ? "true" : "false")
          << ",\"selected\":"
          << (d.selected ? "true" : "false")
          << ",\"attached\":"
          << (d.attached ? "true" : "false");
        if (d.has_error)
            o << ",\"error\":\""
              << usb_devices_json_escape(d.error)
              << "\"";
        if (!d.present)
            o << ",\"present\":false";
        o << "}";
    }
    o << "],\"permission_needed\":"
      << (permission_needed ? "true" : "false")
      << "}";
    return o.str();
}

}  // namespace lsm::runtime
