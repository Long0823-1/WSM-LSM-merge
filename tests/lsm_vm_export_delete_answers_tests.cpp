// Parity items 118/120: the
// daemon VM export/delete
// answers (GET
// /api/vm/export-info, POST
// /api/vm/export, GET
// /api/vm/export/progress,
// GET /api/vm/delete-info,
// POST /api/vm/delete and its
// needs_stop refusal)
// follow the Linux contract on
// both OSes, with the Linux
// escaping.
#include "lsm/vm_export_delete_answers.hpp"

#include <cassert>
#include <iostream>
#include <string>
#include <vector>

namespace {
using lsm::runtime::vm_delete_deleted_json;
using lsm::runtime::vm_delete_info_json;
using lsm::runtime::vm_delete_needs_stop_json;
using lsm::runtime::vm_export_delete_json_escape;
using lsm::runtime::vm_export_info_json;
using lsm::runtime::vm_export_progress_json;
using lsm::runtime::vm_export_started_json;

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
    expect(vm_export_delete_json_escape(
               "a\"b\\c\nd\re\tf\x01g"),
           "a\\\"b\\\\c\\nd\\re\tf\x01g",
           "escape");

    expect(vm_export_info_json(
               "Tahoe\r\n", "C:\\vms\\Tahoe\t1",
               "D:\\out\x01", 100, 200, true,
               false, {"warn\r\n", "tab\there"}),
           "{\"ok\":true,\"name\":\"Tahoe\\r\\n\","
           "\"source_dir\":\"C:\\\\vms\\\\Tahoe\t1\","
           "\"dest_dir\":\"D:\\\\out\x01\","
           "\"required_bytes\":100,"
           "\"free_bytes\":200,"
           "\"include_runtime\":true,"
           "\"running\":false,"
           "\"warnings\":[\"warn\\r\\n\","
           "\"tab\there\"]}",
           "export-info");

    expect(vm_export_info_json("a", "b", "c", 0, 0,
                               false, true, {}),
           "{\"ok\":true,\"name\":\"a\","
           "\"source_dir\":\"b\","
           "\"dest_dir\":\"c\","
           "\"required_bytes\":0,"
           "\"free_bytes\":0,"
           "\"include_runtime\":false,"
           "\"running\":true,\"warnings\":[]}",
           "export-info empty");

    expect(vm_export_started_json("D:\\o\r\n", 5, 6),
           "{\"ok\":true,"
           "\"dest_dir\":\"D:\\\\o\\r\\n\","
           "\"required_bytes\":5,"
           "\"free_bytes\":6}",
           "export started");

    expect(vm_export_progress_json(
               true, false, true, false, "Tahoe",
               "D:\\out", "Export complete",
               "done\r\n\t\x01", "", 42),
           "{\"ok\":true,\"active\":true,"
           "\"running\":false,\"ready\":true,"
           "\"failed\":false,"
           "\"vm_name\":\"Tahoe\","
           "\"dest_dir\":\"D:\\\\out\","
           "\"title\":\"Export complete\","
           "\"detail\":\"done\\r\\n\t\x01\","
           "\"error\":\"\",\"elapsed_sec\":42}",
           "export progress");

    expect(vm_delete_info_json(
               "Tahoe", "C:\\vms\\Tahoe\r", 123,
               true, false, {"keep\tthis"}),
           "{\"ok\":true,\"name\":\"Tahoe\","
           "\"path\":\"C:\\\\vms\\\\Tahoe\\r\","
           "\"bytes\":123,\"running\":true,"
           "\"current\":false,"
           "\"warnings\":[\"keep\tthis\"]}",
           "delete-info");

    // Item 120: the delete answer
    // itself, Linux form (no
    // restart_required) and the
    // Windows form keeping that
    // field after current.
    expect(vm_delete_deleted_json(
               "Tahoe\r", 456, true, "Next\t1",
               nullptr, {"Next\t1", "Old\x01"},
               {"keep\r\n"}),
           "{\"ok\":true,\"deleted\":\"Tahoe\\r\","
           "\"bytes\":456,\"was_current\":true,"
           "\"current\":\"Next\t1\","
           "\"remaining\":[\"Next\t1\",\"Old\x01\"],"
           "\"warnings\":[\"keep\\r\\n\"]}",
           "deleted linux");
    const bool restart = true;
    expect(vm_delete_deleted_json(
               "Tahoe", 456, true, "Next", &restart,
               {"Next"}, {}),
           "{\"ok\":true,\"deleted\":\"Tahoe\","
           "\"bytes\":456,\"was_current\":true,"
           "\"current\":\"Next\","
           "\"restart_required\":true,"
           "\"remaining\":[\"Next\"],"
           "\"warnings\":[]}",
           "deleted windows");
    const bool no_restart = false;
    expect(vm_delete_deleted_json(
               "Old", 0, false, "", &no_restart,
               {}, {}),
           "{\"ok\":true,\"deleted\":\"Old\","
           "\"bytes\":0,\"was_current\":false,"
           "\"current\":\"\","
           "\"restart_required\":false,"
           "\"remaining\":[],\"warnings\":[]}",
           "deleted windows empty");

    expect(vm_delete_needs_stop_json("Tahoe\r\t"),
           "{\"ok\":false,\"needs_stop\":true,"
           "\"error\":\"VM 'Tahoe\\r\t' is running. "
           "Stop it before deleting, or confirm "
           "stopping it as part of deletion.\"}",
           "needs_stop");

    std::cout << "vm export/delete answers ok\n";
    return 0;
}
