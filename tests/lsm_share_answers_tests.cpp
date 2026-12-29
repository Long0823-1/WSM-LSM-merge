// Parity item 129: the share
// answers. The Windows
// GET /api/share dropped the
// guest_url field the Linux
// answer carries; both
// daemons now build the
// answers through the shared
// header (Linux bytes,
// including its escaping:
// quote, backslash, newline
// and carriage return
// escaped, a tab or another
// control character raw),
// pinned here.
#include "lsm/share_answers.hpp"

#include <cassert>
#include <iostream>
#include <string>

int main() {
    using namespace lsm::runtime;

    // CR/tab/control in a string
    // read back as printed: CR
    // escaped, tab and control
    // raw, quote/backslash
    // escaped.
    const std::string tricky =
        "a\rb\tc\x01\"d\\e\nf";
    const std::string escaped =
        "a\\rb\tc\x01\\\"d\\\\e\\nf";
    assert(share_json_escape(
               tricky) == escaped);

    // The Linux GET answer,
    // byte-identical, including
    // the empty guest_url when
    // the WebDAV server is not
    // up.
    assert(share_status_json(
               true, "~/Linux",
               "http://10.0.2.2:17422/"
               "0123abcd/") ==
           "{\"enabled\":true,"
           "\"mac_path\":\"~/Linux\","
           "\"guest_url\":"
           "\"http://10.0.2.2:17422/"
           "0123abcd/\"}");
    assert(share_status_json(
               false, "~/Linux", "") ==
           "{\"enabled\":false,"
           "\"mac_path\":\"~/Linux\","
           "\"guest_url\":\"\"}");

    // The Windows values keep
    // the same fields and order.
    assert(share_status_json(
               true, "~/Windows",
               tricky) ==
           "{\"enabled\":true,"
           "\"mac_path\":\"~/Windows\","
           "\"guest_url\":\"" +
               escaped + "\"}");

    // The POST answer, both
    // ways.
    assert(share_toggle_json(true) ==
           "{\"ok\":true,"
           "\"enabled\":true}");
    assert(share_toggle_json(false) ==
           "{\"ok\":true,"
           "\"enabled\":false}");

    // Parity item 244: a toggle
    // counts as persisted only
    // when the share-off marker
    // read back matches the
    // request (on = marker
    // absent, off = marker
    // present); an unreadable
    // marker proves neither.
    assert(share_toggle_persisted(
        true, false, true));
    assert(!share_toggle_persisted(
        true, true, true));
    assert(share_toggle_persisted(
        false, true, true));
    assert(!share_toggle_persisted(
        false, false, true));
    assert(!share_toggle_persisted(
        true, false, false));
    assert(!share_toggle_persisted(
        false, true, false));

    // A verified toggle keeps
    // the success bytes and the
    // 200; an unpersisted one is
    // a 500 carrying the error,
    // either way round.
    assert(share_toggle_http_code(true) ==
           200);
    assert(share_toggle_http_code(false) ==
           500);
    assert(share_toggle_answer_json(
               true, true) ==
           share_toggle_json(true));
    assert(share_toggle_answer_json(
               false, true) ==
           share_toggle_json(false));
    assert(share_toggle_answer_json(
               true, false) ==
           "{\"ok\":false,\"error\":"
           "\"Could not change sharing "
           "settings.\"}");
    assert(share_toggle_answer_json(
               false, false) ==
           share_toggle_answer_json(
               true, false));

    // Parity item 249: the Linux
    // handler now answers through
    // the same verdict, so its
    // verified success bytes are
    // the exact pre-249 bytes and
    // its unpersisted answer is
    // the same named 500 body as
    // on Windows, either way.
    assert(share_toggle_answer_json(
               true, true) ==
           "{\"ok\":true,"
           "\"enabled\":true}");
    assert(share_toggle_answer_json(
               false, true) ==
           "{\"ok\":true,"
           "\"enabled\":false}");
    assert(share_toggle_answer_json(
               false, false) ==
           "{\"ok\":false,\"error\":"
           "\"Could not change sharing "
           "settings.\"}");

    std::cout << "share answers ok\n";
    return 0;
}
