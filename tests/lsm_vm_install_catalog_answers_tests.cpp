// Parity item 115: the daemon
// VM install catalog answer
// (GET /api/vm/install/catalog)
// follows the Linux contract on
// both OSes: ok, free_bytes,
// storage_path, existing_vms
// and the os catalog with the
// Linux escaping, so a storage
// path or VM name containing a
// carriage return, a tab or a
// control character reads back
// as on Linux.
#include "lsm/vm_install_catalog_answers.hpp"

#include <cassert>
#include <iostream>
#include <string>
#include <vector>

namespace {
using lsm::runtime::vm_install_catalog_json;
using lsm::runtime::
    vm_install_catalog_json_escape;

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

bool contains(const std::string& hay,
              const std::string& needle) {
    return hay.find(needle) !=
           std::string::npos;
}
}  // namespace

int main() {
    // The Linux escaping: quote,
    // backslash, newline and
    // carriage return escape; a
    // tab and another control
    // character stay raw.
    expect(vm_install_catalog_json_escape(
               "a\"b\\c\nd\re\tf\x01g"),
           "a\\\"b\\\\c\\nd\\re\tf\x01g",
           "escape");

    const std::string json =
        vm_install_catalog_json(
            123456789,
            "C:\\WSM\r\n\t\x01\"root\"",
            {"Tahoe", "vm\tone"},
            424242);

    // Head fields, byte for byte
    // as on Linux, including the
    // raw tab/control bytes.
    const std::string head =
        "{\"ok\":true,"
        "\"free_bytes\":123456789,"
        "\"storage_path\":"
        "\"C:\\\\WSM\\r\\n\t\x01\\\"root\\\"\","
        "\"existing_vms\":"
        "[\"Tahoe\",\"vm\tone\"],"
        "\"os\":[";
    expect(json.substr(0, head.size()),
           head, "head");

    // Tahoe is installable and
    // its suggested name avoids
    // the existing "Tahoe".
    assert(contains(
        json,
        "\"id\":\"tahoe\","
        "\"label\":\"macOS Tahoe\","
        "\"version\":\"26\""));
    assert(contains(
        json,
        "\"suggested_name\":"
        "\"Tahoe-2\""));

    // Golden Gate carries the
    // caller-supplied required
    // figure.
    assert(contains(
        json,
        "\"id\":\"goldengate\""));
    assert(contains(
        json,
        "\"required_bytes\":424242"));

    // A planned legacy release
    // stays catalog-only and
    // carries its legacy_profile.
    assert(contains(
        json, "\"id\":\"mojave\""));
    assert(contains(
        json,
        "\"installable\":false"));
    assert(contains(
        json, "\"legacy_profile\":{"));
    assert(contains(
        json,
        "\"promotion_blockers\":"));

    // The macrecovery command
    // field is present and the
    // answer closes as on Linux.
    assert(contains(
        json,
        "\"macrecovery_command\":\""));
    // Item 268: substr(size - 3) is three chars; this
    // compared it to the two-char "]}" while assert()
    // was compiled out in Release CI.
    expect(json.substr(json.size() - 3),
           "}]}", "tail");

    // No existing VMs: empty
    // array, default suggested
    // names.
    const std::string empty =
        vm_install_catalog_json(0, "/root",
                                {}, 1);
    assert(contains(
        empty, "\"existing_vms\":[],"));
    assert(contains(
        empty,
        "\"suggested_name\":\"Tahoe\""));

    std::cout
        << "vm_install_catalog_answers "
           "ok\n";
    return 0;
}
