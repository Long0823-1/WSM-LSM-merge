// Parity item 116: the daemon
// USB devices answer
// (GET /api/usb/devices)
// follows the Linux contract
// on both OSes: bus, address,
// vendor, product, kind, name,
// manufacturer, serial, speed,
// port, key, writable,
// selected, attached (error
// when the last attach
// failed), present:false only
// on a remembered selection
// whose device is absent, and
// permission_needed, with the
// Linux escaping.
#include "lsm/usb_devices_answers.hpp"

#include <cassert>
#include <iostream>
#include <string>
#include <vector>

namespace {
using lsm::runtime::UsbDeviceAnswer;
using lsm::runtime::usb_devices_json;
using lsm::runtime::
    usb_devices_json_escape;

void expect(const std::string& got,
            const std::string& want,
            const char* what) {
    if (got != want) {
        std::cerr << what << ": got ["
                  << got << "] want ["
                  << want << "]\n";
        assert(false);
    }
}
}  // namespace

int main() {
    // The Linux escaping: quote,
    // backslash, newline and
    // carriage return escape; a
    // tab and another control
    // character stay raw.
    expect(usb_devices_json_escape(
               "a\"b\\c\nd\re\tf\x01g"),
           "a\\\"b\\\\c\\nd\\re\tf\x01g",
           "escape");

    // No devices, VM stopped.
    expect(usb_devices_json(false, {}, false),
           "{\"ok\":true,"
           "\"vm_running\":false,"
           "\"devices\":[],"
           "\"permission_needed\":false}",
           "empty");

    UsbDeviceAnswer present;
    present.bus = 1;
    present.address = 7;
    present.vendor = 0x05ac;
    present.product = 0x12a8;
    present.kind = "apple";
    present.name = "iPhone\r\n\t\x01\"x\"";
    present.manufacturer = "Apple Inc.";
    present.serial = "00008110";
    present.speed = "480";
    present.port = "1-2";
    present.key = "05ac:12a8:00008110";
    present.writable = false;
    present.selected = true;
    present.attached = false;
    present.has_error = true;
    present.error = "denied\r\n";

    UsbDeviceAnswer absent;
    absent.vendor = 0x0a5c;
    absent.product = 0x21e8;
    absent.kind = "other";
    absent.name = "BT\tadapter";
    absent.key = "0a5c:21e8";
    absent.selected = true;
    absent.present = false;

    // Byte for byte as on Linux:
    // vendor before product,
    // speed/port present, no
    // present:true on the
    // plugged-in device,
    // present:false on the
    // absent selection.
    expect(
        usb_devices_json(true,
                         {present, absent},
                         true),
        "{\"ok\":true,"
        "\"vm_running\":true,"
        "\"devices\":["
        "{\"bus\":1,\"address\":7,"
        "\"vendor\":1452,\"product\":4776,"
        "\"kind\":\"apple\","
        "\"name\":\"iPhone\\r\\n\t\x01\\\"x\\\"\","
        "\"manufacturer\":\"Apple Inc.\","
        "\"serial\":\"00008110\","
        "\"speed\":\"480\","
        "\"port\":\"1-2\","
        "\"key\":\"05ac:12a8:00008110\","
        "\"writable\":false,"
        "\"selected\":true,"
        "\"attached\":false,"
        "\"error\":\"denied\\r\\n\"},"
        "{\"bus\":0,\"address\":0,"
        "\"vendor\":2652,\"product\":8680,"
        "\"kind\":\"other\","
        "\"name\":\"BT\tadapter\","
        "\"manufacturer\":\"\","
        "\"serial\":\"\",\"speed\":\"\","
        "\"port\":\"\","
        "\"key\":\"0a5c:21e8\","
        "\"writable\":false,"
        "\"selected\":true,"
        "\"attached\":false,"
        "\"present\":false}],"
        "\"permission_needed\":true}",
        "devices");

    std::cout
        << "usb devices answers ok\n";
    return 0;
}
