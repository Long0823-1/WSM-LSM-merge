#include <cassert>
#include <iostream>
#include <string>

#include "lsm/cli_result_lines.hpp"

using namespace lsm::runtime;

int main() {
    // Parity item 151: the CLI result
    // lines, byte for byte as Linux
    // prints them. Windows dropped the
    // apps-sync next-step guidance and
    // the deleted VM's GiB size, said
    // "QMP AF_UNIX query failed:"
    // instead of "QMP query failed:",
    // and exited 0 from bench even
    // when no frame was presented.
    assert(apps_sync_success_message(67, "Tahoe") ==
           "Synced 67 macOS apps for Tahoe. No shortcuts "
           "created; use 'lsm app-shortcut <bundle-id>' or "
           "the Manager context menu for one app.\n");
    assert(apps_sync_success_message(0, "GoldenGate") ==
           "Synced 0 macOS apps for GoldenGate. No shortcuts "
           "created; use 'lsm app-shortcut <bundle-id>' or "
           "the Manager context menu for one app.\n");
    assert(qmp_status_failure_message("connect failed") ==
           "QMP query failed: connect failed\n");
    assert(qmp_status_failure_message("") ==
           "QMP query failed: \n");
    // The GiB figure keeps the Linux
    // ostream default formatting.
    assert(vm_delete_success_message("Tahoe", 1073741824ULL) ==
           "Deleted VM 'Tahoe' (1 GiB). This cannot be "
           "undone.\n");
    assert(vm_delete_success_message("Tahoe", 0) ==
           "Deleted VM 'Tahoe' (0 GiB). This cannot be "
           "undone.\n");
    assert(vm_delete_success_message(
               "GoldenGate", 1073741824ULL * 3 / 2) ==
           "Deleted VM 'GoldenGate' (1.5 GiB). This cannot "
           "be undone.\n");
    // Parity item 152: deleting the
    // current VM offline answers
    // `Current VM: <next>` first.
    // Current is the persisted
    // value, or -- with none
    // persisted -- the resolved VM;
    // a persisted other VM wins over
    // a resolved deleted VM.
    assert(vm_delete_was_current("Tahoe", "Tahoe", "Other"));
    assert(vm_delete_was_current("", "lsm-default",
                                 "lsm-default"));
    assert(vm_delete_was_current("", "Tahoe", "Tahoe"));
    assert(!vm_delete_was_current("Other", "Tahoe", "Tahoe"));
    assert(!vm_delete_was_current("", "Tahoe", "lsm-default"));
    assert(!vm_delete_was_current("Other", "Tahoe", "Other"));
    assert(vm_delete_current_message("GoldenGate") ==
           "Current VM: GoldenGate\n");
    assert(vm_delete_current_message("") ==
           "Current VM: (none)\n");
    assert(bench_exit_code(0) == 1);
    assert(bench_exit_code(60) == 0);
    assert(bench_exit_code(120, 120) == 0);
    assert(bench_exit_code(0, 120) == 1);
    assert(bench_exit_code(120, 0) == 1);
    assert(bench_exit_code(0, 0) == 1);

    // Parity item 155: `lsm import`
    // and `lsm open` answer the same
    // lines and create no shortcut.
    assert(app_import_success_message(
               "Example", "com.example.App", "arm64") ==
           "Imported: Example (com.example.App) [arm64]\n"
           "No shortcut created; use 'lsm app-shortcut "
           "com.example.App' to place one on the "
           "desktop.\n");
    assert(app_import_success_message("", "", "") ==
           "Imported:  () []\nNo shortcut created; use "
           "'lsm app-shortcut ' to place one on the "
           "desktop.\n");

    std::cout << "lsm_cli_result_lines_tests ok\n";
    return 0;
}
