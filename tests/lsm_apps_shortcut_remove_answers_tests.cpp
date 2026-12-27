// Parity item 123: the daemon
// apps shortcut/remove
// answers
// (POST /api/apps/shortcut,
// POST /api/apps/remove)
// follow the Linux contract
// on both OSes, with the
// Linux escaping; Windows
// keeps its 409 refusal for a
// shortcut naming another VM.
#include "lsm/apps_shortcut_remove_answers.hpp"

#include <cassert>
#include <iostream>
#include <string>

namespace {
using lsm::runtime::apps_body_app_id;
using lsm::runtime::
    apps_invalid_vm_name_json;
using lsm::runtime::apps_remove_json;
using lsm::runtime::
    apps_shortcut_create_failed_json;
using lsm::runtime::
    apps_shortcut_created_json;
using lsm::runtime::
    apps_shortcut_not_registered_json;
using lsm::runtime::
    apps_shortcut_remove_json_escape;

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
    expect(apps_shortcut_remove_json_escape(
               "a\"b\\c\nd\re\tf\x01g"),
           "a\\\"b\\\\c\\nd\\re\tf\x01g",
           "escape");

    expect(apps_invalid_vm_name_json(),
           "{\"ok\":false,\"error\":"
           "\"invalid VM name\"}",
           "invalid VM name");

    expect(apps_shortcut_not_registered_json(
               "Tahoe\r\n\t\x01"),
           "{\"ok\":false,\"error\":"
           "\"app is not registered in "
           "Tahoe\\r\\n\t\x01 yet; "
           "refresh apps first\"}",
           "shortcut not registered");

    expect(apps_shortcut_create_failed_json(),
           "{\"ok\":false,\"error\":"
           "\"could not create desktop "
           "shortcut\"}",
           "shortcut create failed");

    expect(apps_shortcut_created_json(
               "C:\\Users\\x\\Desktop\\"
               "Safari (Tahoe).lnk\r\n",
               "Tahoe\t\x01"),
           "{\"ok\":true,\"path\":"
           "\"C:\\\\Users\\\\x\\\\Desktop\\\\"
           "Safari (Tahoe).lnk\\r\\n\","
           "\"vm_name\":\"Tahoe\t\x01\"}",
           "shortcut created");

    expect(apps_remove_json(true,
                            "Tahoe\r\n\t\x01"),
           "{\"ok\":true,\"vm_name\":"
           "\"Tahoe\\r\\n\t\x01\"}",
           "remove removed");
    expect(apps_remove_json(false, "Tahoe"),
           "{\"ok\":false,"
           "\"vm_name\":\"Tahoe\"}",
           "remove not removed");

    // Parity item 140: the body
    // is the app id literally,
    // nothing trimmed, so a
    // trailing newline or spaces
    // name no registered app.
    expect(apps_body_app_id(
               "com.example.App"),
           "com.example.App", "body app id");
    expect(apps_body_app_id(
               "com.example.App\n"),
           "com.example.App\n",
           "body app id newline kept");
    expect(apps_body_app_id(
               " com.example.App \r\n\t"),
           " com.example.App \r\n\t",
           "body app id spaces kept");
    expect(apps_body_app_id(""), "",
           "body app id empty");

    std::cout
        << "lsm_apps_shortcut_remove_"
           "answers_tests ok\n";
    return 0;
}
