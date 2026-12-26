// Parity items 102/127: daemon answers that
// used to discard why they failed --
// the app-icon invalid-VM 400 and the
// picker-cancelled error field. The
// shared answer shapes (Linux bytes,
// including its escaping and its
// zenity/kdialog wording; Windows
// wording without the Linux picker
// names) are pinned here.
#include "lsm/daemon_error_answers.hpp"

#include <cassert>
#include <iostream>
#include <string>

int main() {
    using namespace lsm::runtime;

    // The per-VM apps routes' 400,
    // byte-identical to the Linux
    // err_json("invalid VM name").
    assert(invalid_vm_name_json() ==
           "{\"ok\":false,\"error\":"
           "\"invalid VM name\"}");

    // Picker cancelled, Linux texts
    // byte-identical to the answers the
    // Linux daemon always gave.
    assert(picker_cancelled_json(
               kStoragePickerCancelledErrorLinux) ==
           "{\"ok\":false,\"cancelled\":true,"
           "\"error\":\"Selection cancelled, "
           "or no folder picker "
           "(zenity/kdialog) is available. "
           "Type the path instead.\"}");
    assert(picker_cancelled_json(
               kAppPickerCancelledErrorLinux) ==
           "{\"ok\":false,\"cancelled\":true,"
           "\"error\":\"No file picker "
           "(zenity/kdialog) available or "
           "selection cancelled.\"}");

    // Windows texts: same shape and
    // remedy, no Linux picker names.
    assert(picker_cancelled_json(
               kStoragePickerCancelledErrorWindows) ==
           "{\"ok\":false,\"cancelled\":true,"
           "\"error\":\"Selection cancelled, "
           "or no folder picker is "
           "available. Type the path "
           "instead.\"}");
    assert(picker_cancelled_json(
               kAppPickerCancelledErrorWindows) ==
           "{\"ok\":false,\"cancelled\":true,"
           "\"error\":\"No file picker "
           "available or selection "
           "cancelled.\"}");
    assert(std::string(
               kStoragePickerCancelledErrorWindows)
               .find("zenity") ==
           std::string::npos);
    assert(std::string(
               kAppPickerCancelledErrorWindows)
               .find("kdialog") ==
           std::string::npos);

    // Escaping is the Linux esc():
    // quote/backslash escaped, newline
    // and CR as \n / \r, tab passed
    // through.
    assert(picker_cancelled_json("a\"b\\c\nd\re\tf") ==
           "{\"ok\":false,\"cancelled\":true,"
           "\"error\":\"a\\\"b\\\\c\\nd\\re\tf\"}");

    // Parity item 127: the generic
    // daemon error answer, the Linux
    // err_json() bytes verbatim,
    // with the Linux escaping.
    assert(daemon_error_json(
               "VM not found: Tahoe") ==
           "{\"ok\":false,\"error\":"
           "\"VM not found: Tahoe\"}");
    assert(daemon_error_json("") ==
           "{\"ok\":false,\"error\":\"\"}");
    assert(daemon_error_json(
               "a\"b\\c\nd\re\tf\x01g") ==
           "{\"ok\":false,\"error\":"
           "\"a\\\"b\\\\c\\nd\\re\tf\x01g\"}");

    std::cout << "daemon error answers ok\n";
    return 0;
}
