// Parity item 121: the daemon
// agent-ISO and disk answers
// (POST /api/vm/agent-iso,
// POST /api/disk/import,
// POST /api/disk/resize)
// follow the Linux contract on
// both OSes, with the Linux
// escaping.
#include "lsm/disk_answers.hpp"

#include <cassert>
#include <iostream>
#include <map>
#include <string>

namespace {
using lsm::runtime::agent_iso_answer_json;
using lsm::runtime::disk_import_answer_json;
using lsm::runtime::disk_import_target;
using lsm::runtime::disk_json_escape;
using lsm::runtime::disk_resize_answer_json;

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
    expect(disk_json_escape(
               "a\"b\\c\nd\re\tf\x01g"),
           "a\\\"b\\\\c\\nd\\re\tf\x01g",
           "escape");

    // Agent ISO: SSH route first
    // (the Linux order), then the
    // ISO route; the SSH-target
    // environment name is the
    // caller's own.
    expect(agent_iso_answer_json(
               "mount",
               "mounted\r\n\t\x01",
               "LSM_GUEST_SSH_TARGET"),
           "{\"ok\":true,"
           "\"action\":\"mount\","
           "\"output\":\"mounted"
           "\\r\\n\t\x01\","
           "\"applies\":\"next-start\","
           "\"auto_run_in_macos\":false,"
           "\"install_routes\":[\"ssh: lsm "
           "guest-agent install (Remote "
           "Login + "
           "LSM_GUEST_SSH_TARGET)\","
           "\"iso: double-click "
           "install.command on the "
           "LSM_AGENT volume\"]}",
           "agent-iso linux");
    expect(agent_iso_answer_json(
               "status", "fresh",
               "WSM_GUEST_SSH_TARGET"),
           "{\"ok\":true,"
           "\"action\":\"status\","
           "\"output\":\"fresh\","
           "\"applies\":\"next-start\","
           "\"auto_run_in_macos\":false,"
           "\"install_routes\":[\"ssh: lsm "
           "guest-agent install (Remote "
           "Login + "
           "WSM_GUEST_SSH_TARGET)\","
           "\"iso: double-click "
           "install.command on the "
           "LSM_AGENT volume\"]}",
           "agent-iso windows");

    // Disk import: the next_step
    // names both routes.
    expect(disk_import_answer_json(
               "wrap-gpt",
               "C:\\vms\\Tahoe\t1\\disk.qcow2",
               "",
               "wrapped\r\n",
               true, true, false,
               "iso failed\t\x01",
               "{\"format\":\"qcow2\"}",
               "WSM_GUEST_SSH_TARGET"),
           "{\"ok\":true,"
           "\"mode\":\"wrap-gpt\","
           "\"output\":\"C:\\\\vms\\\\"
           "Tahoe\t1\\\\disk.qcow2\","
           "\"wrapped\":\"\","
           "\"note\":\"wrapped\\r\\n\","
           "\"imported_state_recorded\":"
           "true,"
           "\"agent_iso\":{"
           "\"attempted\":true,"
           "\"ok\":false,"
           "\"output\":\"iso failed"
           "\t\x01\","
           "\"applies\":\"next-start\","
           "\"auto_run_in_macos\":false},"
           "\"next_step\":\"After booting "
           "the imported macOS: run 'lsm "
           "guest-agent install' over SSH "
           "(Remote Login + "
           "WSM_GUEST_SSH_TARGET), or "
           "double-click install.command "
           "on the LSM_AGENT volume. "
           "macOS does not auto-run the "
           "ISO.\","
           "\"info\":{\"format\":"
           "\"qcow2\"}}",
           "disk import");

    expect(disk_resize_answer_json(
               "grew\r\n\t\x01"),
           "{\"ok\":true,"
           "\"note\":\"grew\\r\\n\t\x01\"}",
           "disk resize");

    // Parity item 138: the disk
    // import target is read by
    // presence -- absent keys
    // take the defaults, present
    // values win, and a present-
    // but-empty dest=/name= is
    // the literal empty target.
    {
        const std::map<std::string,
                       std::string>
            absent;
        const auto t = disk_import_target(
            absent, "/vms/Tahoe/imported");
        expect(t.dest, "/vms/Tahoe/imported",
               "import dest default");
        expect(t.name, "imported",
               "import name default");
    }
    {
        const std::map<std::string,
                       std::string>
            kv{{"dest", "/data/in"},
               {"name", "Other"}};
        const auto t = disk_import_target(
            kv, "/vms/Tahoe/imported");
        expect(t.dest, "/data/in",
               "import dest present");
        expect(t.name, "Other",
               "import name present");
    }
    {
        const std::map<std::string,
                       std::string>
            kv{{"dest", ""}, {"name", ""}};
        const auto t = disk_import_target(
            kv, "/vms/Tahoe/imported");
        expect(t.dest, "",
               "import dest empty literal");
        expect(t.name, "",
               "import name empty literal");
    }
    {
        const std::map<std::string,
                       std::string>
            kv{{"name", ""}};
        const auto t = disk_import_target(
            kv, "C:\\vms\\Tahoe\\imported");
        expect(t.dest,
               "C:\\vms\\Tahoe\\imported",
               "import dest default windows");
        expect(t.name, "",
               "import name empty windows");
    }

    std::cout
        << "lsm_disk_answers_tests ok\n";
    return 0;
}
