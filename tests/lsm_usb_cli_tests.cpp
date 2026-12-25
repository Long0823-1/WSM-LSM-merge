// Portable tests for `lsm usb …` selector handling (lsm/usb_cli.hpp)
// and the shared BTM notifications profile (lsm/btm_profile.hpp).
// Runs on Linux and Windows CI: both headers are OS-free.
#include "lsm/btm_profile.hpp"
#include "lsm/usb_cli.hpp"

#include <iostream>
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

    if (failures) {
        std::cerr << failures << " check(s) failed\n";
        return 1;
    }
    std::cout << "lsm_usb_cli_tests: all checks passed\n";
    return 0;
}
