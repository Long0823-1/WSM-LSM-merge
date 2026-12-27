// Parity item 124: the daemon
// setup storage answers
// (POST /api/setup/storage/validate,
// POST /api/setup/storage,
// POST /api/setup/import/inspect)
// follow the Linux contract
// on both OSes, with the
// Linux escaping; each OS
// keeps its own storage
// inspection, picker, busy
// guard and switch mechanics.
#include "lsm/setup_storage_answers.hpp"

#include <cassert>
#include <iostream>
#include <string>

namespace {
using lsm::runtime::
    setup_import_inspect_disk_image_json;
using lsm::runtime::
    setup_import_inspect_empty_json;
using lsm::runtime::
    setup_import_inspect_vm_folder_json;
using lsm::runtime::
    setup_storage_changed_inspect_path;
using lsm::runtime::
    setup_storage_changed_json;
using lsm::runtime::
    setup_storage_error_json;
using lsm::runtime::
    setup_storage_json_escape;
using lsm::runtime::
    setup_storage_validate_empty_json;
using lsm::runtime::
    setup_storage_validate_failed_json;
using lsm::runtime::
    setup_storage_gate;
using lsm::runtime::
    setup_storage_validate_ok_json;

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
    expect(setup_storage_json_escape(
               "a\"b\\c\nd\re\tf\x01g"),
           "a\\\"b\\\\c\\nd\\re\tf\x01g",
           "escape");

    expect(setup_storage_error_json(
               "bad\r\n\t\x01"),
           "{\"ok\":false,\"error\":"
           "\"bad\\r\\n\t\x01\"}",
           "error");

    expect(
        setup_storage_validate_empty_json(),
        "{\"ok\":false,\"error\":"
        "\"Enter a folder path or "
        "choose one.\"}",
        "validate empty");

    expect(
        setup_storage_validate_failed_json(
            "no\r\n\t\x01",
            "{\"path\":\"D:\\\\x\"}"),
        "{\"ok\":false,\"error\":"
        "\"no\\r\\n\t\x01\","
        "\"storage\":"
        "{\"path\":\"D:\\\\x\"}}",
        "validate failed");

    expect(setup_storage_validate_ok_json(
               "{\"path\":\"D:\\\\x\"}"),
           "{\"ok\":true,\"storage\":"
           "{\"path\":\"D:\\\\x\"}}",
           "validate ok");

    expect(setup_storage_changed_json(
               "D:\\LSM-Runtime\r\n\t\x01",
               "{\"free_bytes\":7}"),
           "{\"ok\":true,"
           "\"storage_path\":"
           "\"D:\\\\LSM-Runtime"
           "\\r\\n\t\x01\","
           "\"storage\":"
           "{\"free_bytes\":7}}",
           "storage changed");

    expect(setup_import_inspect_empty_json(),
           "{\"ok\":false,\"error\":"
           "\"Choose a disk image or "
           "an LSM VM folder first.\"}",
           "import inspect empty");

    expect(
        setup_import_inspect_vm_folder_json(
            "[{\"name\":\"Tahoe\"}]",
            "{\"free_bytes\":7}",
            "D:\\root\r\n\t\x01"),
        "{\"ok\":true,"
        "\"kind\":\"vm-folder\","
        "\"candidates\":"
        "[{\"name\":\"Tahoe\"}],"
        "\"storage\":"
        "{\"free_bytes\":7},"
        "\"storage_path\":"
        "\"D:\\\\root\\r\\n\t\x01\"}",
        "import inspect vm folder");

    expect(
        setup_import_inspect_disk_image_json(
            "{\"format\":\"qcow2\"}",
            123456789012ULL,
            "{\"free_bytes\":7}",
            "D:\\root\r\n\t\x01"),
        "{\"ok\":true,"
        "\"kind\":\"disk-image\","
        "\"info\":"
        "{\"format\":\"qcow2\"},"
        "\"required_bytes\":"
        "123456789012,"
        "\"storage\":"
        "{\"free_bytes\":7},"
        "\"storage_path\":"
        "\"D:\\\\root\\r\\n\t\x01\"}",
        "import inspect disk image");

    // Parity item 177: the storage
    // object in a successful
    // storage-change answer
    // describes the new location
    // answered as storage_path
    // (Linux inspects the new
    // root), never the old root
    // being left.
    expect(setup_storage_changed_inspect_path(
               "D:\\LSM-Runtime"),
           "D:\\LSM-Runtime",
           "changed inspect new");
    expect(setup_storage_changed_inspect_path(
               "/mnt/data/LSM-Runtime"),
           "/mnt/data/LSM-Runtime",
           "changed inspect linux new");
    expect(setup_storage_changed_inspect_path(""),
           "",
           "changed inspect empty");

    // Parity item 153: the storage
    // change gate refuses in the
    // Linux order (setup, then the
    // import, then macOS), each
    // naming what to stop; the
    // path/picker come before the
    // gate in both daemons.
    {
        const auto gate =
            setup_storage_gate(
                false, false, false);
        assert(gate.proceed);
        assert(gate.error.empty());
    }
    expect(setup_storage_gate(
               true, true, true)
               .error,
           "Stop setup before "
           "changing its storage "
           "location.",
           "gate setup first");
    expect(setup_storage_gate(
               false, true, true)
               .error,
           "Stop the import before "
           "changing its storage "
           "location.",
           "gate import second");
    expect(setup_storage_gate(
               false, false, true)
               .error,
           "Stop macOS before "
           "changing its storage "
           "location.",
           "gate macos third");
    assert(!setup_storage_gate(
                true, false, false)
                .proceed);
    assert(!setup_storage_gate(
                false, true, false)
                .proceed);
    assert(!setup_storage_gate(
                false, false, true)
                .proceed);

    std::cout
        << "lsm_setup_storage_"
           "answers_tests ok\n";
    return 0;
}
