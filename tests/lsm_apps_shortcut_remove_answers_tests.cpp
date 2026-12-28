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
using lsm::runtime::apps_remove_cleanup;
using lsm::runtime::
    apps_remove_guest_bundle_removable;
using lsm::runtime::apps_remove_json;
using lsm::runtime::
    apps_shortcut_create_failed_json;
using lsm::runtime::
    apps_shortcut_icon_failed_json;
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

    // Parity item 233: the
    // Windows-only icon
    // conversion refusal.
    expect(apps_shortcut_icon_failed_json(),
           "{\"ok\":false,\"error\":"
           "\"could not convert app "
           "icon\"}",
           "shortcut icon failed");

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

    // Parity item 220: nothing is
    // deleted unless the registry
    // removal succeeded (the Linux
    // order). A failed save leaves
    // shortcuts, guest bundle, icon
    // cache and the hidden record
    // all untouched, however
    // removable the app looked.
    {
        const auto failed = apps_remove_cleanup(
            false, true, true, true, true);
        assert(!failed.shortcuts);
        assert(!failed.guest_bundle);
        assert(!failed.icon_cache);
        assert(!failed.record_hidden);
        const auto not_found = apps_remove_cleanup(
            false, false, true, true, true);
        assert(!not_found.shortcuts);
        assert(!not_found.guest_bundle);
        assert(!not_found.icon_cache);
        assert(!not_found.record_hidden);
        (void)failed;
        (void)not_found;
    }
    // A successful removal of the
    // current VM's app cleans up
    // everything it may.
    {
        const auto done = apps_remove_cleanup(
            true, true, true, true, true);
        assert(done.shortcuts);
        assert(done.guest_bundle);
        assert(done.icon_cache);
        assert(done.record_hidden);
        (void)done;
    }
    // Another VM's app: shortcuts
    // and the hidden record only;
    // its guest bundle and the
    // shared icon cache stay.
    {
        const auto other = apps_remove_cleanup(
            true, true, false, true, true);
        assert(other.shortcuts);
        assert(!other.guest_bundle);
        assert(!other.icon_cache);
        assert(other.record_hidden);
        (void)other;
    }
    // An app listed in another VM
    // keeps its icon; a bundle that
    // may not be removed from the
    // guest (Apple's own, say)
    // keeps the bundle. The
    // shortcuts still go.
    {
        const auto kept = apps_remove_cleanup(
            true, true, true, false, false);
        assert(kept.shortcuts);
        assert(!kept.guest_bundle);
        assert(!kept.icon_cache);
        assert(kept.record_hidden);
        (void)kept;
    }
    // Removed but not found cannot
    // happen through remove_app
    // (it only saves after erasing
    // an entry); the hidden record
    // still follows the removal,
    // as the Windows daemon did.
    {
        const auto odd = apps_remove_cleanup(
            true, false, true, true, true);
        assert(!odd.shortcuts);
        assert(!odd.guest_bundle);
        assert(!odd.icon_cache);
        assert(odd.record_hidden);
        (void)odd;
    }

    // The guest-bundle guard,
    // verbatim: only a non-Apple
    // bundle under /Applications/
    // with a name past the prefix,
    // no parent reference and no
    // quote for the single-quoted
    // guest shell command.
    assert(apps_remove_guest_bundle_removable(
        "com.example.App",
        "/Applications/Example.app"));
    assert(!apps_remove_guest_bundle_removable(
        "com.apple.Safari",
        "/Applications/Safari.app"));
    assert(!apps_remove_guest_bundle_removable(
        "com.example.App",
        "/System/Applications/Example.app"));
    assert(!apps_remove_guest_bundle_removable(
        "com.example.App", "/Applications/"));
    assert(!apps_remove_guest_bundle_removable(
        "com.example.App",
        "/Applications/../Example.app"));
    assert(!apps_remove_guest_bundle_removable(
        "com.example.App",
        "/Applications/Ex'ample.app"));
    assert(!apps_remove_guest_bundle_removable(
        "com.example.App", ""));

    std::cout
        << "lsm_apps_shortcut_remove_"
           "answers_tests ok\n";
    return 0;
}
