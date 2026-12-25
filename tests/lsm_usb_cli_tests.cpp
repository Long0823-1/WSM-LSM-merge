// Portable tests for `lsm usb …` selector handling (lsm/usb_cli.hpp)
// and the shared BTM notifications profile (lsm/btm_profile.hpp).
// Runs on Linux and Windows CI: both headers are OS-free.
#include "lsm/btm_profile.hpp"
#include "lsm/usb_cli.hpp"
#include "lsm/usb_device_class.hpp"
#include "lsm/usb_selection.hpp"
#ifndef _WIN32
#include "lsm/usb_devices_linux.hpp"
#endif

#include <iostream>
#include <map>
#include <set>
#include <string>
#include <vector>

static int failures = 0;
#define CHECK(cond)                                                            \
    do {                                                                       \
        if (!(cond)) {                                                         \
            std::cerr << "FAIL " << __FILE__ << ":" << __LINE__ << ": " #cond \
                      << "\n";                                                 \
            ++failures;                                                        \
        }                                                                      \
    } while (0)

int main() {
    using namespace lsm::runtime;

    // Windows daemon shape: no name/manufacturer/key fields.
    const std::string win_json =
        "{\"ok\":true,\"devices\":["
        "{\"bus\":1,\"address\":7,\"product\":4779,\"vendor\":1452,"
        "\"kind\":\"apple\",\"attached\":false},"
        "{\"bus\":2,\"address\":15,\"product\":8719,\"vendor\":2578,"
        "\"kind\":\"bluetooth\",\"attached\":true}]}";
    std::vector<UsbCliDevice> devices;
    CHECK(usb_cli_parse_devices(win_json, devices));
    CHECK(devices.size() == 2);
    CHECK(devices[0].bus == 1 && devices[0].address == 7);
    CHECK(devices[0].vendor == 1452 && devices[0].product == 4779);
    CHECK(devices[0].kind == "apple" && !devices[0].attached);
    CHECK(devices[1].attached);

    // Daemon error body is not a device list.
    std::vector<UsbCliDevice> none;
    CHECK(!usb_cli_parse_devices(
        "{\"ok\":false,\"error\":\"USB support is unavailable in this runtime.\"}",
        none));
    CHECK(none.empty());

    // Empty list still parses.
    CHECK(usb_cli_parse_devices("{\"ok\":true,\"devices\":[]}", none));
    CHECK(none.empty());

    UsbCliDevice dev;
    std::string err;
    // vendor:product hex (1452 = 0x05ac, 4779 = 0x12ab).
    CHECK(usb_cli_resolve(devices, "05ac:12ab", dev, err));
    CHECK(dev.bus == 1 && dev.address == 7);
    // bus:address decimal.
    CHECK(usb_cli_resolve(devices, "2:15", dev, err));
    CHECK(dev.vendor == 2578 && dev.attached);
    // Windows daemon numeric form, vendor defaulting to Apple.
    CHECK(usb_cli_resolve(devices, "1 7 4779", dev, err));
    CHECK(dev.vendor == 1452);
    CHECK(usb_cli_resolve(devices, "2 15 8719 2578", dev, err));
    // Unknown / malformed selectors fail with a list hint.
    CHECK(!usb_cli_resolve(devices, "05ac:ffff", dev, err));
    CHECK(err.find("lsm usb list") != std::string::npos);
    CHECK(!usb_cli_resolve(devices, "", dev, err));
    CHECK(!usb_cli_resolve(devices, "1 7 4779 1452 extra", dev, err));

    // Ambiguous vendor:product must not guess.
    std::vector<UsbCliDevice> dup = devices;
    dup.push_back(devices[0]);
    dup.back().address = 9;
    CHECK(!usb_cli_resolve(dup, "05ac:12ab", dev, err));
    CHECK(err.find("More than one") != std::string::npos);
    CHECK(usb_cli_resolve(dup, "1:9", dev, err));
    CHECK(dev.address == 9);

    // Linux daemon shape: key/name/manufacturer/selected/present.
    const std::string linux_json =
        "{\"ok\":true,\"devices\":[{\"key\":\"046d:c52b:p:1-8\","
        "\"vendor\":1133,\"product\":49963,\"bus\":1,\"address\":8,"
        "\"name\":\"USB Receiver\",\"manufacturer\":\"Logitech\","
        "\"kind\":\"hid\",\"selected\":true,\"attached\":false,"
        "\"present\":true}]}";
    std::vector<UsbCliDevice> linux_devices;
    CHECK(usb_cli_parse_devices(linux_json, linux_devices));
    CHECK(linux_devices.size() == 1);
    CHECK(linux_devices[0].key == "046d:c52b:p:1-8");
    CHECK(usb_cli_resolve(linux_devices, "046d:c52b:p:1-8", dev, err));
    CHECK(dev.selected);

    // Formatting and the Windows daemon body.
    std::string line = usb_cli_format(devices[1]);
    CHECK(line.find("[connected]") != std::string::npos);
    CHECK(line.find("0a12:220f") != std::string::npos); // 2578/8719 hex
    CHECK(line.find("selector: 2:15") != std::string::npos);
    CHECK(usb_cli_windows_body(devices[0]) == "1 7 4779 1452");

    // BTM profile: notifications-only, never servicemanagement (Tahoe
    // rejects that without user-approved MDM), stable identifiers.
    const std::string& profile = btm_notifications_profile();
    CHECK(profile.find("com.apple.notificationsettings") != std::string::npos);
    CHECK(profile.find("com.apple.btmnotificationagent") != std::string::npos);
    CHECK(profile.find("com.apple.servicemanagement") == std::string::npos);
    CHECK(profile.find("com.lsm.btm-notifications") != std::string::npos);
    CHECK(profile.rfind("<?xml", 0) == 0);

    // Remembered selection (lsm/usb_selection.hpp, shared file format).
    CHECK(usb_selection_vp_key(1452, 4779) == "05ac:12ab:vp");
    CHECK(usb_selection_is_vp_key("05ac:12ab:vp"));
    CHECK(!usb_selection_is_vp_key("05ac:12ab:s:ABC123"));
    CHECK(!usb_selection_is_vp_key("05ac:ecid:00123456789ABCDE"));
    CHECK(usb_selection_vendor("05ac:12ab:vp") == 1452);
    CHECK(usb_selection_product("05ac:12ab:vp") == 4779);
    CHECK(usb_selection_product("05ac:ecid:00123456789ABCDE") == 0);
    std::map<std::string, std::string> sel{{"05ac:12ab:vp", "Apple device"},
                                           {"046d:c52b:p:1-8", "USB Receiver"}};
    CHECK(usb_selection_parse(usb_selection_serialize(sel)) == sel);
    CHECK(usb_selection_parse("# comment\n\ngarbage\n").empty());
    CHECK(usb_qid_for_key("05ac:12ab:vp") == usb_qid_for_key("05ac:12ab:vp"));
    CHECK(usb_qid_for_key("05ac:12ab:vp") != usb_qid_for_key("05ac:12ac:vp"));

    // Re-attach planning: unique present attaches, attached is left
    // alone, gone-but-attached is dropped, duplicates never guess,
    // and a Linux serial/port key is not matched by vendor:product.
    const std::vector<UsbPresentDevice> present{{1, 7, 1452, 4779}, {2, 15, 2578, 8719}};
    auto plan = usb_reattach_plan(sel, present, {});
    CHECK(plan.attach.size() == 1 && plan.attach[0].first == "05ac:12ab:vp" &&
          plan.attach[0].second == 0);
    CHECK(plan.detach_gone.empty() && plan.ambiguous.empty());
    plan = usb_reattach_plan(sel, present, {"05ac:12ab:vp"});
    CHECK(plan.attach.empty() && plan.detach_gone.empty());
    plan = usb_reattach_plan(sel, {{2, 15, 2578, 8719}}, {"05ac:12ab:vp"});
    CHECK(plan.attach.empty());
    CHECK(plan.detach_gone.size() == 1 && plan.detach_gone[0] == "05ac:12ab:vp");
    plan = usb_reattach_plan(sel, {{1, 7, 1452, 4779}, {1, 9, 1452, 4779}}, {});
    CHECK(plan.attach.empty());
    CHECK(plan.ambiguous.size() == 1 && plan.ambiguous[0] == "05ac:12ab:vp");

    // A selected-but-absent device round-trips through the CLI: the
    // daemon body is its key, not a meaningless bus/address 0.
    UsbCliDevice absent;
    absent.vendor = 1452; absent.product = 4779;
    absent.key = "05ac:12ab:vp"; absent.selected = true; absent.present = false;
    CHECK(usb_cli_windows_body(absent) == "05ac:12ab:vp");
    CHECK(usb_cli_format(absent).find("(not plugged in)") != std::string::npos);


    // Windows enumeration widening (lsm/usb_device_class.hpp): every
    // non-hub kind is offered with the Linux daemon's kind strings.
    // Cases: vendor, device class/sub/protocol, interfaces, offered,
    // kind. On Linux the same inputs must classify byte-identically
    // through usb_kind() (Wi-Fi excepted: Linux recognises it from
    // sysfs, not descriptors, so it is not in this table).
    struct ClassCase {
        unsigned vendor, cls, sub, proto;
        std::vector<UsbInterfaceClass> ifaces;
        bool offered;
        const char* kind;
    };
    const std::vector<ClassCase> class_cases = {
        {0x05ac, 0x00, 0, 0, {{0xff, 0xfe, 2}}, true, "apple"},
        {0x0a12, 0xe0, 0x01, 0x01, {{0xe0, 0x01, 0x01}}, true, "bluetooth"},
        // Bluetooth only at interface level (composite adapter).
        {0x8087, 0x00, 0, 0, {{0xe0, 0x01, 0x01}, {0xff, 0, 0}}, true, "bluetooth"},
        {0x0781, 0x08, 0x06, 0x50, {{0x08, 0x06, 0x50}}, true, "storage"},
        {0x046d, 0x00, 0, 0, {{0xff, 0, 0}, {0x03, 1, 2}}, true, "hid"},
        {0x046d, 0xef, 0x02, 0x01, {{0x0e, 1, 0}, {0x01, 1, 0}}, true, "audio"},
        {0x046d, 0xef, 0x02, 0x01, {{0x0e, 1, 0}}, true, "video"},
        {0x0bda, 0x02, 0x06, 0, {{0x02, 0x06, 0}, {0x0a, 0, 0}}, true, "network"},
        {0x04f9, 0x07, 0x01, 0x02, {{0x07, 0x01, 0x02}}, true, "printer"},
        {0x0bda, 0xe0, 0x02, 0x01, {{0xe0, 0x02, 0x01}}, true, "wireless"},
        {0x1234, 0xff, 0, 0, {{0xff, 0, 0}}, true, "other"},
        // No readable configuration descriptor: device class alone.
        {0x0781, 0x08, 0x06, 0x50, {}, true, "storage"},
        {0x1234, 0x00, 0, 0, {}, true, "other"},
        // Never offered: hubs (device or interface class), root hub
        // vendor, USB-C Billboard, vendor 0.
        {0x05e3, 0x09, 0, 1, {{0x09, 0, 0}}, false, "other"},
        {0x05e3, 0x00, 0, 0, {{0x09, 0, 0}}, false, "other"},
        {0x1d6b, 0x09, 0, 0, {{0x09, 0, 0}}, false, "other"},
        {0x1234, 0x11, 0, 0, {{0x11, 0, 0}}, false, "other"},
        {0x0000, 0x08, 0x06, 0x50, {{0x08, 0x06, 0x50}}, false, "storage"},
    };
    for (const auto& c : class_cases) {
        CHECK(usb_device_offered(c.vendor, c.cls, c.ifaces) == c.offered);
        CHECK(usb_kind_from_classes(c.vendor, c.cls, c.sub, c.proto, c.ifaces) ==
              c.kind);
#ifndef _WIN32
        UsbHostDevice host;
        host.vendor = c.vendor;
        host.device_class = c.cls;
        host.device_subclass = c.sub;
        host.device_protocol = c.proto;
        for (const auto& i : c.ifaces) {
            if (i.cls && !host.interface_class) host.interface_class = i.cls;
            if (i.cls) host.interface_classes.push_back(i.cls);
            if (i.cls == 0xe0 && i.subclass == 0x01 && i.protocol == 0x01)
                host.bluetooth_interface = true;
        }
        CHECK(usb_kind(host) == c.kind);
#endif
    }
    // Remembered-selection labels: Apple/Bluetooth keep the exact
    // strings earlier Windows builds stored.
    CHECK(usb_kind_label("apple") == "Apple device");
    CHECK(usb_kind_label("bluetooth") == "Bluetooth adapter");
    CHECK(usb_kind_label("storage") == "USB storage device");
    CHECK(usb_kind_label("other") == "USB device");

    if (failures) {
        std::cerr << failures << " check(s) failed\n";
        return 1;
    }
    std::cout << "lsm_usb_cli_tests: all checks passed\n";
    return 0;
}
