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
#include <string>

namespace {
using lsm::runtime::agent_iso_answer_json;
using lsm::runtime::disk_import_answer_json;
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

    std::cout
        << "lsm_disk_answers_tests ok\n";
    return 0;
}
