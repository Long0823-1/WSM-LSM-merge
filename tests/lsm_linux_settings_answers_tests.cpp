// Parity item 250: the Linux
// daemon settings file
// (runtime/config/
// linux-settings.txt) is read
// back raw after the rename;
// only a byte-identical
// read-back proves a settings
// change persisted, and an
// unpersisted change is a 500
// naming the setting instead
// of the old unconditional 200
// success the next daemon start
// silently reversed.
#include "lsm/linux_settings_answers.hpp"

#include <cassert>
#include <iostream>
#include <string>

int main() {
    using namespace lsm::runtime;

    const std::string expected =
        "settings_version=1\ncpus=4\n"
        "idle_shutdown=on\n"
        "future_setting=keep-me\n";
    // Byte-identical read-back,
    // preserved unknown lines
    // included, proves it.
    assert(linux_settings_persisted(
        expected, expected, true));
    // The old file still in place
    // (rename never landed) does
    // not.
    assert(!linux_settings_persisted(
        expected,
        "settings_version=1\ncpus=4\n"
        "idle_shutdown=off\n",
        true));
    // A truncated or empty
    // read-back does not.
    assert(!linux_settings_persisted(
        expected, expected.substr(0, 10),
        true));
    assert(!linux_settings_persisted(
        expected, "", true));
    // A file that cannot be read
    // back proves nothing, even
    // if the bytes would match.
    assert(!linux_settings_persisted(
        expected, expected, false));
    assert(!linux_settings_persisted(
        expected, "", false));

    assert(linux_settings_http_code(true) ==
           200);
    assert(linux_settings_http_code(false) ==
           500);
    // Failure names the setting
    // like the share (item 244),
    // idle-shutdown (item 246)
    // and display (item 248)
    // persistence failures.
    assert(linux_settings_error_json(
               "idle shutdown") ==
           "{\"ok\":false,\"error\":\"Could "
           "not change idle shutdown "
           "settings.\"}");
    assert(linux_settings_error_json(
               "display mode") ==
           "{\"ok\":false,\"error\":\"Could "
           "not change display mode "
           "settings.\"}");
    assert(linux_settings_error_json("VM") ==
           "{\"ok\":false,\"error\":\"Could "
           "not change VM settings.\"}");

    std::cout << "linux settings answers ok\n";
    return 0;
}
