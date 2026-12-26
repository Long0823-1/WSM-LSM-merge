// Parity item 106: the daemon JSON
// string-field reader. Linux decodes
// \n, \t, \r and \uXXXX (to UTF-8)
// and reads a non-string value as
// empty; the Windows daemon copied
// the character after a backslash
// verbatim and stole the next string
// in the body for a non-string
// value. The shared reader (the
// Linux one, verbatim) is pinned
// here.
#include "lsm/daemon_json_string.hpp"

#include <cassert>
#include <iostream>
#include <string>

int main() {
    using lsm::runtime::daemon_json_string;

    // Plain values, whitespace after
    // the colon, and the escapes both
    // daemons always handled.
    assert(daemon_json_string(
               "{\"path\":\"/tmp/x\"}", "path") == "/tmp/x");
    assert(daemon_json_string(
               "{\"path\" : \t\r\n \"/tmp/x\"}", "path") ==
           "/tmp/x");
    assert(daemon_json_string(
               "{\"path\":\"C:\\\\data\\\"q\\\"\"}", "path") ==
           "C:\\data\"q\"");
    assert(daemon_json_string(
               "{\"path\":\"a\\/b\"}", "path") == "a/b");
    assert(daemon_json_string(
               "{\"other\":\"x\",\"path\":\"y\"}", "path") ==
           "y");

    // The escapes Windows used to
    // copy verbatim: a script's
    // ASCII-escaped JSON names the
    // same value as raw UTF-8.
    assert(daemon_json_string(
               "{\"text\":\"a\\nb\\tc\\rd\"}", "text") ==
           "a\nb\tc\rd");
    assert(daemon_json_string(
               "{\"path\":\"\\u0041\"}", "path") == "A");
    assert(daemon_json_string(
               "{\"path\":\"caf\\u00e9\"}", "path") ==
           "caf\xc3\xa9");
    assert(daemon_json_string(
               "{\"path\":\"D:\\\\\\u30c7\\u30fc\\u30bf\"}",
               "path") == "D:\\\xe3\x83\x87\xe3\x83\xbc"
                          "\xe3\x82\xbf");
    // Uppercase hex decodes too.
    assert(daemon_json_string(
               "{\"path\":\"\\u30C7\"}", "path") ==
           "\xe3\x83\x87");

    // Linux quirks, kept verbatim: an
    // invalid \u escape emits nothing
    // and skips four characters (a
    // truncated one at the end of the
    // string likewise swallows the
    // closing quote), and a surrogate
    // pair is
    // encoded as two three-byte
    // sequences.
    assert(daemon_json_string(
               "{\"path\":\"a\\u00zzb\"}", "path") == "ab");
    assert(daemon_json_string(
               "{\"path\":\"a\\u12\"}", "path") == "a");
    assert(daemon_json_string(
               "{\"path\":\"\\ud83d\\ude00\"}", "path") ==
           "\xed\xa0\xbd\xed\xb8\x80");

    // A non-string value reads as
    // empty; it never steals the next
    // string in the body (the Windows
    // reader returned "x" here, so a
    // numeric path validated another
    // field's folder).
    assert(daemon_json_string(
               "{\"path\":123,\"other\":\"x\"}", "path")
               .empty());
    assert(daemon_json_string(
               "{\"path\":true,\"other\":\"x\"}", "path")
               .empty());
    assert(daemon_json_string(
               "{\"path\":null,\"other\":\"x\"}", "path")
               .empty());
    assert(daemon_json_string(
               "{\"password\":123}", "password").empty());

    // No key, no colon, an empty
    // string, and an unterminated
    // string (what was accumulated).
    assert(daemon_json_string("{\"other\":\"x\"}", "path")
               .empty());
    assert(daemon_json_string("{\"path\"}", "path").empty());
    assert(daemon_json_string("{\"path\":\"\"}", "path")
               .empty());
    assert(daemon_json_string("{\"path\":\"abc", "path") ==
           "abc");
    assert(daemon_json_string("", "path").empty());

    std::cout << "daemon json string tests passed\n";
    return 0;
}
