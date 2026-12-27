// Portable tests for `lsm usb …` selector handling (lsm/usb_cli.hpp)
// and the shared BTM notifications profile (lsm/btm_profile.hpp).
// Runs on Linux and Windows CI: both headers are OS-free.
#include "lsm/btm_profile.hpp"
#include "lsm/usb_cli.hpp"
#include "lsm/usb_device_class.hpp"
#include "lsm/usb_device_name.hpp"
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

    // Parity item 170: the legacy numeric
    // reading is the Linux daemon's -- tokens
    // after the vendor are ignored and a
    // non-numeric vendor defaults to Apple, as
    // on Linux. The identity gate stays: a
    // wrong vendor or an out-of-range field
    // still names no device.
    CHECK(usb_cli_resolve(devices, "1 7 4779 1452 extra", dev, err));
    CHECK(dev.bus == 1 && dev.address == 7 && dev.vendor == 1452);
    CHECK(usb_cli_resolve(devices, "1 7 4779 junk", dev, err));
    CHECK(dev.vendor == 1452);
    CHECK(usb_cli_resolve(devices, "2 15 8719 2578 extra tokens", dev, err));
    CHECK(dev.vendor == 2578);
    CHECK(!usb_cli_resolve(devices, "1 7 4779 9999 extra", dev, err));
    CHECK(!usb_cli_resolve(devices, "300 7 4779 1452", dev, err));
    CHECK(!usb_cli_resolve(devices, "1 7 4779 70000", dev, err));

    // Parity item 167: attach/detach without a selector is
    // the usage error decided before any device-list fetch;
    // list needs no selector.
    CHECK(usb_cli_missing_selector("attach", false));
    CHECK(usb_cli_missing_selector("detach", false));
    CHECK(!usb_cli_missing_selector("attach", true));
    CHECK(!usb_cli_missing_selector("detach", true));
    CHECK(!usb_cli_missing_selector("list", false));
    CHECK(usb_cli_selector_usage("attach") ==
          "usage: lsm usb attach <key|vvvv:pppp|bus:address>\n");
    CHECK(usb_cli_selector_usage("detach") ==
          "usage: lsm usb detach <key|vvvv:pppp|bus:address>\n");

    // Parity item 143: selector trimming follows the Linux
    // daemon's usb_trim() (item 141), not a generic
    // all-whitespace trim: leading space/tab and trailing
    // space/tab/CR/LF are dropped, but a leading newline/CR
    // (or vertical tab/form feed at either end) names no
    // device, as on Linux.
    CHECK(usb_cli_resolve(devices, " 05ac:12ab", dev, err));
    CHECK(usb_cli_resolve(devices, "\t05ac:12ab \t\r\n", dev, err));
    CHECK(!usb_cli_resolve(devices, "\n05ac:12ab", dev, err));
    CHECK(err.find("\n05ac:12ab") != std::string::npos);
    CHECK(!usb_cli_resolve(devices, "\r05ac:12ab", dev, err));
    CHECK(!usb_cli_resolve(devices, "\v05ac:12ab", dev, err));
    CHECK(!usb_cli_resolve(devices, "\f05ac:12ab", dev, err));
    CHECK(!usb_cli_resolve(devices, "05ac:12ab\v", dev, err));
    CHECK(!usb_cli_resolve(devices, "05ac:12ab\f", dev, err));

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

    // Parity item 82: daemon-reported attach error / writability
    // parse and format like the Linux CLI, and the list footer
    // carries the Linux permission / VM-not-running lines.
    const std::string err_json =
        "{\"ok\":true,\"vm_running\":false,\"devices\":[{"
        "\"bus\":1,\"address\":7,\"vendor\":1452,\"product\":4779,"
        "\"kind\":\"apple\",\"key\":\"05ac:12ab:vp\","
        "\"writable\":false,\"selected\":true,\"attached\":false,"
        "\"present\":true,\"error\":\"Could not connect the device.\"}],"
        "\"permission_needed\":true}";
    std::vector<UsbCliDevice> err_devices;
    CHECK(usb_cli_parse_devices(err_json, err_devices));
    CHECK(err_devices.size() == 1);
    CHECK(!err_devices[0].writable);
    CHECK(err_devices[0].error == "Could not connect the device.");
    const std::string err_line = usb_cli_format(err_devices[0]);
    CHECK(err_line.find("(no permission)") != std::string::npos);
    CHECK(err_line.find("error: Could not connect the device.") !=
          std::string::npos);
    CHECK(err_line.find("key: 05ac:12ab:vp") != std::string::npos);
    const std::string footer = usb_cli_list_footer(err_json);
    CHECK(footer.find("run 'lsm usb grant-permission'") !=
          std::string::npos);
    CHECK(footer.find("macOS is not running; selected devices "
                      "connect when it starts.") != std::string::npos);
    CHECK(usb_cli_list_footer(
              "{\"ok\":true,\"vm_running\":true,\"devices\":[],"
              "\"permission_needed\":false}")
              .empty());
    // Absent selected device: no permission note, as on Linux.
    UsbCliDevice absent_dev = err_devices[0];
    absent_dev.present = false;
    absent_dev.error.clear();
    CHECK(usb_cli_format(absent_dev).find("(not plugged in)") !=
          std::string::npos);
    CHECK(usb_cli_format(absent_dev).find("(no permission)") ==
          std::string::npos);
    CHECK(std::string(usb_cli_windows_attach_error())
              .find("WSM will keep retrying") != std::string::npos);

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
    // through usb_kind() (Wi-Fi excepted: neither OS recognises it
    // from descriptors -- Linux uses sysfs, Windows PnP, item 33).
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

    // Windows PnP device names (lsm/usb_device_name.hpp, parity item
    // 29): hardware-id parsing, candidate choice, generic-description
    // and placeholder-manufacturer cleanup, duplicate ambiguity.
    unsigned vid = 0, pid = 0;
    int mi = -2;
    CHECK(usb_parse_hardware_id("USB\\VID_046D&PID_C52B", vid, pid, mi));
    CHECK(vid == 0x046d && pid == 0xc52b && mi == -1);
    CHECK(usb_parse_hardware_id("usb\\vid_05ac&pid_12ab&mi_02", vid, pid, mi));
    CHECK(vid == 0x05ac && pid == 0x12ab && mi == 2);
    CHECK(!usb_parse_hardware_id("USB\\Class_03&SubClass_01", vid, pid, mi));
    CHECK(!usb_parse_hardware_id("USB\\VID_046&PID_C52B", vid, pid, mi));
    CHECK(!usb_parse_hardware_id("", vid, pid, mi));

    const std::vector<UsbNameCandidate> pnp = {
        // Composite receiver: interface nodes plus the device node.
        {0x046d, 0xc52b, 1, "Logitech USB Input Device", "USB Input Device",
         "Logitech"},
        {0x046d, 0xc52b, 0, "", "USB Input Device", "Logitech"},
        {0x046d, 0xc52b, -1, "Logitech  USB Receiver", "USB Composite Device",
         "Logitech"},
        // Generic class description only: no name is invented.
        {0x0781, 0x5581, -1, "", "USB Mass Storage Device",
         "(Standard USB Host Controller)"},
        // Description used when there is no friendly name.
        {0x0a12, 0x0001, -1, "", "Generic Bluetooth Radio", "Cambridge Silicon Radio"},
        // Two different devices sharing one vendor:product.
        {0x1234, 0x5678, -1, "Widget A", "", "Acme"},
        {0x1234, 0x5678, -1, "Widget B", "", "Acme"},
        // Same device node reported twice with the same name.
        {0x05ac, 0x12ab, -1, "iPhone", "", "Apple Inc."},
        {0x05ac, 0x12ab, -1, "iPhone", "", "Apple Inc."},
    };
    UsbDeviceName chosen = usb_choose_device_name(pnp, 0x046d, 0xc52b);
    CHECK(chosen.name == "Logitech USB Receiver");
    // The name already carries the manufacturer; do not repeat it.
    CHECK(chosen.manufacturer.empty());
    CHECK(usb_selection_label(chosen, "hid") == "Logitech USB Receiver");
    chosen = usb_choose_device_name(pnp, 0x0781, 0x5581);
    CHECK(chosen.name.empty() && chosen.manufacturer.empty());
    CHECK(usb_selection_label(chosen, "storage") == "USB storage device");
    chosen = usb_choose_device_name(pnp, 0x0a12, 0x0001);
    CHECK(chosen.name == "Generic Bluetooth Radio");
    CHECK(chosen.manufacturer == "Cambridge Silicon Radio");
    CHECK(usb_selection_label(chosen, "bluetooth") ==
          "Cambridge Silicon Radio Generic Bluetooth Radio");
    chosen = usb_choose_device_name(pnp, 0x1234, 0x5678);
    CHECK(chosen.name.empty() && chosen.manufacturer.empty());
    chosen = usb_choose_device_name(pnp, 0x05ac, 0x12ab);
    CHECK(chosen.name == "iPhone" && chosen.manufacturer == "Apple Inc.");
    CHECK(usb_selection_label(chosen, "apple") == "Apple Inc. iPhone");
    chosen = usb_choose_device_name(pnp, 0x9999, 0x9999);
    CHECK(chosen.name.empty() && chosen.manufacturer.empty());
    CHECK(usb_selection_label(chosen, "other") == "USB device");

    // Windows PnP Wi-Fi recognition (lsm/usb_device_name.hpp, parity
    // item 33): Net setup class plus a declared wireless NDIS medium
    // is the counterpart of Linux's ieee80211 sysfs child. Names are
    // never guessed from, wired Net evidence vetoes, and conflicting
    // evidence under one vendor:product is not guessed either.
    const std::vector<UsbNameCandidate> pnp_net = {
        // Vendor-specific Wi-Fi adapter: Net class, Native802_11.
        {0x0bda, 0x8812, -1, "802.11ac NIC", "", "Realtek", "Net", 9, 16},
        // Legacy wireless medium declaration.
        {0x148f, 0x7601, -1, "802.11n NIC", "", "MediaTek", "net", 1, -1},
        // MediaType only (no physical medium declared).
        {0x2357, 0x0101, -1, "Wireless Adapter", "", "TP-Link", "Net", -1, 16},
        // Wired USB Ethernet: Net class, 802.3 medium.
        {0x0bda, 0x8153, -1, "USB GbE", "", "Realtek", "Net", 14, 0},
        // Net class but the driver declares no medium: unknown.
        {0x1234, 0x0001, -1, "Mystery NIC", "", "Acme", "Net", -1, -1},
        // Wireless medium values on a non-Net node prove nothing.
        {0x1234, 0x0002, -1, "Widget", "", "Acme", "Bluetooth", 9, 16},
        // Two physical devices, one vendor:product, conflicting media.
        {0x1234, 0x0003, -1, "Wi-Fi dongle", "", "Acme", "Net", 9, 16},
        {0x1234, 0x0003, -1, "Ethernet dongle", "", "Acme", "Net", 14, 0},
        // Combo adapter: Wi-Fi interface node beside a Bluetooth one.
        {0x0bda, 0xc811, 0, "802.11ac NIC", "", "Realtek", "Net", 9, 16},
        {0x0bda, 0xc811, 1, "", "Generic Bluetooth Radio", "Realtek",
         "Bluetooth", -1, -1},
    };
    CHECK(usb_pnp_is_wifi(pnp_net, 0x0bda, 0x8812));
    CHECK(usb_pnp_is_wifi(pnp_net, 0x148f, 0x7601));
    CHECK(usb_pnp_is_wifi(pnp_net, 0x2357, 0x0101));
    CHECK(!usb_pnp_is_wifi(pnp_net, 0x0bda, 0x8153));
    CHECK(!usb_pnp_is_wifi(pnp_net, 0x1234, 0x0001));
    CHECK(!usb_pnp_is_wifi(pnp_net, 0x1234, 0x0002));
    CHECK(!usb_pnp_is_wifi(pnp_net, 0x1234, 0x0003));
    CHECK(usb_pnp_is_wifi(pnp_net, 0x0bda, 0xc811));
    CHECK(!usb_pnp_is_wifi(pnp_net, 0x9999, 0x9999));
    // Kind precedence matches Linux usb_kind(): Apple, then Wi-Fi
    // (a combo adapter reads "wifi", not "bluetooth"), else the
    // descriptor kind unchanged.
    CHECK(usb_kind_with_pnp_wifi("other", 0x0bda, pnp_net, 0x8812) == "wifi");
    CHECK(usb_kind_with_pnp_wifi("bluetooth", 0x0bda, pnp_net, 0xc811) ==
          "wifi");
    CHECK(usb_kind_with_pnp_wifi("network", 0x0bda, pnp_net, 0x8153) ==
          "network");
    CHECK(usb_kind_with_pnp_wifi("apple", 0x05ac, pnp_net, 0x8812) == "apple");
    CHECK(usb_kind_label("wifi") == "Wi-Fi adapter");
    CHECK(usb_selection_label({}, "wifi") == "Wi-Fi adapter");

    // Windows USB serial/ECID identity (parity item 34): the PnP
    // instance id's last segment is the serial when the device
    // reports one; a generated location id (with '&') is not.
    CHECK(usb_pnp_instance_serial("USB\\VID_046D&PID_C52B\\9F3A2B1C") ==
          "9F3A2B1C");
    CHECK(usb_pnp_instance_serial("USB\\VID_046D&PID_C52B\\6&2f3a1b2c&0&3")
              .empty());
    CHECK(usb_pnp_instance_serial("USB\\VID_046D&PID_C52B").empty());
    CHECK(usb_pnp_instance_serial("").empty());
    CHECK(usb_pnp_instance_serial(
              "USB\\VID_05AC&PID_1227\\CPID:8015 ECID:00123456789ABCDE") ==
          "CPID:8015 ECID:00123456789ABCDE");

    // Serial assignment is never guessed beside a twin or between
    // disagreeing device nodes; interface nodes carry no serial.
    const std::vector<UsbNameCandidate> pnp_serial = {
        {0x046d, 0xc52b, -1, "Receiver", "", "Logitech", "", -1, -1,
         "USB\\VID_046D&PID_C52B\\9F3A2B1C"},
        {0x046d, 0xc52b, 0, "", "", "Logitech", "", -1, -1,
         "USB\\VID_046D&PID_C52B&MI_00\\7&11111111&0&0000"},
        {0x1234, 0x5678, -1, "Widget A", "", "Acme", "", -1, -1,
         "USB\\VID_1234&PID_5678\\AAAA1111"},
        {0x1234, 0x5678, -1, "Widget B", "", "Acme", "", -1, -1,
         "USB\\VID_1234&PID_5678\\BBBB2222"},
        {0x0781, 0x5581, -1, "", "", "", "", -1, -1,
         "USB\\VID_0781&PID_5581\\6&2f3a1b2c&0&3"},
    };
    CHECK(usb_choose_device_serial(pnp_serial, 0x046d, 0xc52b, 1) ==
          "9F3A2B1C");
    CHECK(usb_choose_device_serial(pnp_serial, 0x046d, 0xc52b, 2).empty());
    CHECK(usb_choose_device_serial(pnp_serial, 0x1234, 0x5678, 1).empty());
    CHECK(usb_choose_device_serial(pnp_serial, 0x0781, 0x5581, 1).empty());
    CHECK(usb_choose_device_serial(pnp_serial, 0x9999, 0x9999, 1).empty());

    // Minted keys are the Linux forms; placeholder serials and a
    // missing serial keep the vp key.
    CHECK(usb_selection_key_for_serial(0x046d, 0xc52b, "9F3A2B1C") ==
          "046d:c52b:s:9F3A2B1C");
    CHECK(usb_selection_key_for_serial(
              0x05ac, 0x1227, "CPID:8015 ECID:00123456789abcdef") ==
          "05ac:ecid:00123456789ABCDEF");
    CHECK(usb_selection_key_for_serial(0x046d, 0xc52b, "000000000001") ==
          "046d:c52b:vp");
    CHECK(usb_selection_key_for_serial(0x046d, 0xc52b, "") ==
          "046d:c52b:vp");
    CHECK(!usb_serial_meaningful("00e04c000001"));
    CHECK(usb_selection_ecid("05ac:ecid:00123456789ABCDE") ==
          "00123456789ABCDE");

    // Selection matching: exact serial/ECID, legacy vp, ECID across
    // Apple modes; a Linux port key and a twin's serial never match.
    const UsbPresentDevice twin_a{1, 7, 0x1234, 0x5678,
                                  "1234:5678:s:AAAA1111"};
    const UsbPresentDevice twin_b{1, 9, 0x1234, 0x5678,
                                  "1234:5678:s:BBBB2222"};
    const UsbPresentDevice unassigned{1, 7, 0x1234, 0x5678,
                                      "1234:5678:vp"};
    const UsbPresentDevice recovery{1, 7, 0x05ac, 0x1281,
                                    "05ac:ecid:00123456789ABCDE"};
    CHECK(usb_selection_matches_present("1234:5678:s:AAAA1111", twin_a));
    CHECK(!usb_selection_matches_present("1234:5678:s:AAAA1111", twin_b));
    CHECK(!usb_selection_matches_present("1234:5678:s:AAAA1111",
                                         unassigned));
    CHECK(usb_selection_matches_present("1234:5678:vp", twin_a));
    CHECK(usb_selection_matches_present("05ac:ecid:00123456789ABCDE",
                                        recovery));
    CHECK(usb_selection_matches_present(
        "05ac:1227:s:CPID:8015 ECID:00123456789ABCDE", recovery));
    CHECK(!usb_selection_matches_present("046d:c52b:p:1-8", twin_a));

    // Re-attach planning with serial identity: a serial selection
    // picks its device beside a twin, a vp selection beside twins
    // stays ambiguous, an unassigned twin never detaches a working
    // attach, and a definitively different twin lets it go.
    const std::map<std::string, std::string> sel_serial{
        {"1234:5678:s:AAAA1111", "Widget A"}};
    plan = usb_reattach_plan(sel_serial, {twin_b, twin_a}, {});
    CHECK(plan.attach.size() == 1 && plan.attach[0].second == 1);
    plan = usb_reattach_plan(sel_serial, {unassigned, twin_b},
                             {"1234:5678:s:AAAA1111"});
    CHECK(plan.attach.empty() && plan.detach_gone.empty());
    CHECK(plan.ambiguous.size() == 1);
    plan = usb_reattach_plan(sel_serial, {twin_b},
                             {"1234:5678:s:AAAA1111"});
    CHECK(plan.detach_gone.size() == 1);
    const std::map<std::string, std::string> sel_ecid{
        {"05ac:ecid:00123456789ABCDE", "iPhone"}};
    plan = usb_reattach_plan(sel_ecid, {recovery}, {});
    CHECK(plan.attach.size() == 1 && plan.attach[0].second == 0);
    plan = usb_reattach_plan(sel, {twin_a, twin_b}, {});
    CHECK(plan.attach.empty());


    if (failures) {
        std::cerr << failures << " check(s) failed\n";
        return 1;
    }
    std::cout << "lsm_usb_cli_tests: all checks passed\n";
    return 0;
}
