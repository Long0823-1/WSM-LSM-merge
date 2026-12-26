// Parity item 119: the daemon
// VM SIP answers
// (GET /api/vm/sip,
// POST /api/vm/sip,
// POST /api/vm/sip/restore)
// follow the Linux contract on
// both OSes, with the Linux
// escaping.
#include "lsm/vm_sip_answers.hpp"

#include <cassert>
#include <iostream>
#include <string>

namespace {
using lsm::runtime::VmSipStatusAnswer;
using lsm::runtime::vm_sip_applied_json;
using lsm::runtime::vm_sip_get_json;
using lsm::runtime::vm_sip_json_escape;
using lsm::runtime::vm_sip_needs_stop_json;
using lsm::runtime::vm_sip_queued_json;
using lsm::runtime::vm_sip_restored_json;
using lsm::runtime::vm_sip_status_json;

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
    expect(vm_sip_json_escape(
               "a\"b\\c\nd\re\tf\x01g"),
           "a\\\"b\\\\c\\nd\\re\tf\x01g",
           "escape");

    VmSipStatusAnswer a;
    a.ok = false;
    a.error = "read failed\r\n\t\x01";
    a.csr_value = 4095;
    a.csr_value_hex = "0xFFF";
    a.csr_present = true;
    a.profile = "oclp";
    a.boot_args = "-v keepsyms=1\t";
    a.running = true;
    a.temporary_active = true;
    a.pending_apply = false;
    a.pending_restore = true;
    a.pending_csr_hex = "";
    a.original_csr_hex = "0x0";
    a.original_boot_args = "orig\r\n";
    a.backup_path = "C:\\vms\\Tahoe\t1\\"
                    "opencore.qcow2.bak";
    a.can_restore = true;
    a.options_json = "{\"profile\":\"oclp\"}";
    const std::string status =
        vm_sip_status_json(a);
    expect(status,
           "{\"ok\":false,"
           "\"error\":\"read failed"
           "\\r\\n\t\x01\","
           "\"csr_value\":4095,"
           "\"csr_value_hex\":\"0xFFF\","
           "\"csr_present\":true,"
           "\"profile\":\"oclp\","
           "\"boot_args\":\"-v "
           "keepsyms=1\t\","
           "\"running\":true,"
           "\"temporary_active\":true,"
           "\"pending_apply\":false,"
           "\"pending_restore\":true,"
           "\"pending_csr_hex\":\"\","
           "\"original_csr_hex\":\"0x0\","
           "\"original_boot_args\":"
           "\"orig\\r\\n\","
           "\"backup_path\":\"C:\\\\vms\\\\"
           "Tahoe\t1\\\\opencore.qcow2.bak\","
           "\"can_restore\":true,"
           "\"options\":"
           "{\"profile\":\"oclp\"},"
           "\"applies\":\"next-start\"}",
           "sip status");

    expect(vm_sip_status_json(
               VmSipStatusAnswer{}),
           "{\"ok\":false,\"error\":\"\","
           "\"csr_value\":0,"
           "\"csr_value_hex\":\"\","
           "\"csr_present\":false,"
           "\"profile\":\"\","
           "\"boot_args\":\"\","
           "\"running\":false,"
           "\"temporary_active\":false,"
           "\"pending_apply\":false,"
           "\"pending_restore\":false,"
           "\"pending_csr_hex\":\"\","
           "\"original_csr_hex\":\"\","
           "\"original_boot_args\":\"\","
           "\"backup_path\":\"\","
           "\"can_restore\":false,"
           "\"options\":,"
           "\"applies\":\"next-start\"}",
           "sip status empty");

    expect(vm_sip_get_json("Tahoe\r\n", "{}"),
           "{\"ok\":true,"
           "\"name\":\"Tahoe\\r\\n\","
           "\"sip\":{}}",
           "sip get");

    expect(vm_sip_queued_json("{}"),
           "{\"ok\":true,\"queued\":true,"
           "\"applies\":\"next-start\","
           "\"sip\":{}}",
           "sip queued");

    expect(vm_sip_applied_json(
               "D:\\o\r\n\t", "{}"),
           "{\"ok\":true,\"queued\":false,"
           "\"applies\":\"next-start\","
           "\"backup_path\":\"D:\\\\o"
           "\\r\\n\t\",\"sip\":{}}",
           "sip applied");

    expect(vm_sip_restored_json(true, "{}"),
           "{\"ok\":true,\"queued\":false,"
           "\"restored\":true,"
           "\"applies\":\"next-start\","
           "\"sip\":{}}",
           "sip restored");
    expect(vm_sip_restored_json(false, "{}"),
           "{\"ok\":true,\"queued\":false,"
           "\"restored\":false,"
           "\"applies\":\"next-start\","
           "\"sip\":{}}",
           "sip not restored");

    expect(vm_sip_needs_stop_json(
               "Tahoe\t1", false),
           "{\"ok\":false,"
           "\"needs_stop\":true,"
           "\"error\":\"VM 'Tahoe\t1' is "
           "running. Stop it to apply SIP "
           "settings now, or queue them "
           "for the next start.\"}",
           "sip needs stop apply");
    expect(vm_sip_needs_stop_json(
               "Tahoe\r", true),
           "{\"ok\":false,"
           "\"needs_stop\":true,"
           "\"error\":\"VM 'Tahoe\\r' is "
           "running. Stop it to restore "
           "SIP settings now, or queue "
           "the restore for the next "
           "start.\"}",
           "sip needs stop restore");

    std::cout << "vm sip answers ok\n";
    return 0;
}
