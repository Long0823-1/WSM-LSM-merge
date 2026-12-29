// Parity item 90: the USB attach/detach answers
// (POST /api/usb/attach|detach) follow the Linux
// contract on both OSes: pending/attached/detached
// success JSON, 404 not-found/ambiguous, 409
// not-plugged-in. Linux bytes are pinned verbatim.
#include "lsm/usb_daemon_answers.hpp"

#include <cassert>
#include <iostream>
#include <string>

int main() {
    using namespace lsm::runtime;

    // Success answers, byte-identical to Linux.
    assert(usb_attach_pending_json() ==
           "{\"ok\":true,\"selected\":true,"
           "\"attached\":false,\"pending\":true,"
           "\"message\":\"Selected. It will be "
           "connected to macOS when the VM starts.\"}");
    assert(usb_attach_attached_json() ==
           "{\"ok\":true,\"selected\":true,"
           "\"attached\":true}");
    assert(usb_detach_success_json() ==
           "{\"ok\":true,\"selected\":false,"
           "\"attached\":false}");

    // Resolution failures are 404 with the Linux
    // texts, never the old generic Windows 400.
    assert(kUsbResolveFailureHttpCode == 404);
    assert(usb_not_found_error("05ac:1234") ==
           "USB device not found: 05ac:1234 "
           "(see 'lsm usb list')");
    assert(usb_ambiguous_error("05ac:1234") ==
           "More than one USB device matches "
           "'05ac:1234'; use the full key from "
           "'lsm usb list'.");
    assert(usb_error_json(usb_not_found_error("1:2")) ==
           "{\"ok\":false,\"error\":\"USB device "
           "not found: 1:2 (see 'lsm usb list')\"}");

    // Attaching an absent remembered selection is
    // the Linux 409, verbatim.
    assert(kUsbNotPluggedInHttpCode == 409);
    assert(std::string(kUsbNotPluggedInError) ==
           "That USB device is not plugged in "
           "right now.");

    // Failure prefixes verbatim; the detail is
    // per-OS (Linux QMP error + LSM retry note,
    // Windows item 82 driver text).
    assert(usb_attach_failure_error(
               "qmp failed LSM will keep retrying "
               "while macOS is running.") ==
           "Selected, but connecting now failed: "
           "qmp failed LSM will keep retrying "
           "while macOS is running.");
    assert(usb_detach_failure_error(
               "the device is still connected "
               "to macOS.") ==
           "USB disconnect failed: the device is "
           "still connected to macOS.");

    // Error JSON escaping matches the Linux esc().
    assert(usb_error_json("say \"hi\"\\\n") ==
           "{\"ok\":false,\"error\":"
           "\"say \\\"hi\\\"\\\\\\n\"}");

    // Parity item 141: the body reading is the
    // Linux usb_trim(): trailing space/tab/CR/LF
    // drop, only leading space/tab. A leading
    // newline/CR stays and names no device.
    assert(usb_body_selector("05ac:1234") ==
           "05ac:1234");
    assert(usb_body_selector(" 05ac:1234 \r\n\t") ==
           "05ac:1234");
    assert(usb_body_selector("\t05ac:1234\n") ==
           "05ac:1234");
    assert(usb_body_selector("\n05ac:1234") ==
           "\n05ac:1234");
    assert(usb_body_selector("\r\n05ac:1234") ==
           "\r\n05ac:1234");
    assert(usb_body_selector("\n") == "");
    assert(usb_body_selector(" \t\r\n") == "");
    assert(usb_body_selector("") == "");

    // Parity item 142: the route dispatch is
    // the Linux one -- devices reads with any
    // method, attach/detach are POST-only, and
    // no other path/method pair dispatches.
    assert(usb_route_action("/api/usb/devices", "GET") ==
           UsbRouteAction::List);
    assert(usb_route_action("/api/usb/devices", "POST") ==
           UsbRouteAction::List);
    assert(usb_route_action("/api/usb/devices", "PUT") ==
           UsbRouteAction::List);
    assert(usb_route_action("/api/usb/devices", "DELETE") ==
           UsbRouteAction::List);
    assert(usb_route_action("/api/usb/attach", "POST") ==
           UsbRouteAction::Attach);
    assert(usb_route_action("/api/usb/detach", "POST") ==
           UsbRouteAction::Detach);
    assert(usb_route_action("/api/usb/attach", "GET") ==
           UsbRouteAction::None);
    assert(usb_route_action("/api/usb/detach", "PUT") ==
           UsbRouteAction::None);
    assert(usb_route_action("/api/usb/grant-permission",
                            "POST") ==
           UsbRouteAction::None);
    assert(usb_route_action("/api/usb", "POST") ==
           UsbRouteAction::None);

    // Parity item 170: the legacy numeric
    // selector reading is the Linux daemon's:
    // "<bus> <address> <product> [vendor]" by
    // stream extraction, a missing/non-numeric
    // vendor defaults to Apple, and tokens
    // after the vendor are ignored. Fewer than
    // three numeric fields does not parse.
    UsbLegacySelector legacy;
    assert(usb_legacy_selector_parse("1 7 4779", legacy));
    assert(legacy.bus == 1 && legacy.address == 7 &&
           legacy.product == 4779 && legacy.vendor == 0x05ac);
    assert(usb_legacy_selector_parse("2 15 8719 2578", legacy));
    assert(legacy.vendor == 2578);
    assert(usb_legacy_selector_parse("1 7 4779 1452 extra", legacy));
    assert(legacy.vendor == 1452);
    assert(usb_legacy_selector_parse("1 7 4779 junk", legacy));
    assert(legacy.vendor == 0x05ac);
    assert(!usb_legacy_selector_parse("1 7", legacy));
    assert(!usb_legacy_selector_parse("05ac:12ab", legacy));
    assert(!usb_legacy_selector_parse("", legacy));

    // Parity item 254: the selection save
    // verdict is the file read back raw,
    // byte-identical to the serialized
    // selection (empty after the last
    // detach); anything else -- the previous
    // selection still on disk, a truncated
    // write -- proves nothing landed and
    // answers the named 500 instead of the
    // pending/attached/detached success.
    assert(usb_selection_persisted(
        "05ac:1234:vp\tKeyboard\n",
        "05ac:1234:vp\tKeyboard\n"));
    assert(usb_selection_persisted("", ""));
    assert(!usb_selection_persisted(
        "05ac:1234:vp\tKeyboard\n", ""));
    assert(!usb_selection_persisted(
        "", "05ac:1234:vp\tKeyboard\n"));
    assert(!usb_selection_persisted(
        "05ac:1234:vp\tKeyboard\n",
        "05ac:1234:vp\tKeyboar"));
    assert(kUsbSelectionPersistFailureHttpCode ==
           500);
    assert(std::string(kUsbSelectionPersistError) ==
           "Could not save the USB selection.");
    assert(usb_error_json(
               kUsbSelectionPersistError) ==
           "{\"ok\":false,\"error\":\"Could not "
           "save the USB selection.\"}");

    std::cout << "lsm_usb_daemon_answers_tests: ok\n";
    return 0;
}
