// VM import/export/delete HTTP contract (parity item 32): the error
// text, status codes and decision order the Manager sees must be
// the Linux daemon's on both OSes. These tests pin the shared
// header-only contract; the Windows daemon probe in CI exercises
// the endpoints themselves against fake VM folders.
#include "lsm/vm_import_export_contract.hpp"
#include <iostream>
#include <string>

static int failures = 0;
#define CHECK(x)                                                        \
  do {                                                                  \
    if (!(x)) {                                                         \
      std::cerr << "FAIL " << __LINE__ << ": " #x "\n";                 \
      ++failures;                                                       \
    }                                                                   \
  } while (0)

using namespace lsm::runtime;

int main() {
  // Exact Linux strings.
  CHECK(std::string(vm_import_invalid_name_error()) ==
        "VM name may use letters, digits, '.', '-' and '_' (max 63).");
  CHECK(std::string(vm_import_no_path_error()) ==
        "Choose a disk image to import.");
  CHECK(vm_delete_confirm_error("alpha") ==
        "Deletion was not confirmed: type the VM name exactly "
        "('alpha') to delete it.");
  CHECK(vm_delete_importing_error("alpha") ==
        "VM 'alpha' is being imported; wait for the import to "
        "finish before deleting it.");
  CHECK(std::string(vm_delete_setup_busy_error()) ==
        "Setup is in progress; wait for it to finish before "
        "deleting a VM.");
  CHECK(vm_delete_running_error("alpha") ==
        "VM 'alpha' is running. Stop it before deleting, or "
        "confirm stopping it as part of deletion.");

  // Delete gate, Linux decision order.
  auto gate = [](bool valid, bool confirm, bool importing, bool busy,
                 bool inspect_ok, const std::string& inspect_error,
                 bool running, bool stop) {
    return vm_delete_gate("alpha", valid, confirm, importing, busy,
                          inspect_ok, inspect_error, running, stop);
  };
  auto g = gate(false, false, true, true, false, "VM not found: alpha",
                true, false);
  CHECK(!g.proceed && g.code == 400 && g.error == "invalid VM name");
  g = gate(true, false, true, true, false, "VM not found: alpha",
           true, false);
  CHECK(!g.proceed && g.code == 400 &&
        g.error == vm_delete_confirm_error("alpha"));
  g = gate(true, true, true, true, false, "VM not found: alpha",
           true, false);
  CHECK(!g.proceed && g.code == 409 &&
        g.error == vm_delete_importing_error("alpha"));
  g = gate(true, true, false, true, false, "VM not found: alpha",
           true, false);
  CHECK(!g.proceed && g.code == 409 &&
        g.error == vm_delete_setup_busy_error());
  // Missing VM: 404 even though it also looks "running" to a stale
  // pid/lock probe; existence is judged first.
  g = gate(true, true, false, false, false, "VM not found: alpha",
           true, false);
  CHECK(!g.proceed && g.code == 404 &&
        g.error == "VM not found: alpha" && !g.needs_stop);
  g = gate(true, true, false, false, false, "disk is locked", false,
           false);
  CHECK(!g.proceed && g.code == 409 && g.error == "disk is locked");
  g = gate(true, true, false, false, true, "", true, false);
  CHECK(!g.proceed && g.code == 409 && g.needs_stop &&
        g.error == vm_delete_running_error("alpha"));
  g = gate(true, true, false, false, true, "", true, true);
  CHECK(g.proceed && !g.needs_stop);
  g = gate(true, true, false, false, true, "", false, false);
  CHECK(g.proceed);

  // VM-folder import defaults: request > candidate > setting.
  CHECK(vm_import_display_mode("desktop", "window", "window") ==
        "desktop");
  CHECK(vm_import_display_mode("", "desktop", "window") == "desktop");
  CHECK(vm_import_display_mode("", "", "desktop") == "desktop");
  // agent_iso body reading (parity item 172): the Linux boolean
  // reader against the route fallback (source mounted state on
  // the VM-folder route, true on the disk-image route). An
  // unrecognised value reads as the fallback, never as a
  // specified true.
  CHECK(vm_import_agent_iso_from_body("{}", false) == false);
  CHECK(vm_import_agent_iso_from_body("{}", true) == true);
  CHECK(vm_import_agent_iso_from_body(
            "{\"agent_iso\":true}", false) == true);
  CHECK(vm_import_agent_iso_from_body(
            "{\"agent_iso\":false}", true) == false);
  CHECK(vm_import_agent_iso_from_body(
            "{\"agent_iso\":\"false\"}", true) == false);
  CHECK(vm_import_agent_iso_from_body(
            "{\"agent_iso\":null}", false) == false);
  CHECK(vm_import_agent_iso_from_body(
            "{\"agent_iso\":null}", true) == true);
  CHECK(vm_import_agent_iso_from_body(
            "{\"agent_iso\":1}", false) == false);
  CHECK(vm_import_agent_iso_from_body(
            "{\"agent_iso\":    false}", false) == false);
  CHECK(vm_import_agent_iso_from_body(
            "{\"agent_iso\":   false}", true) == false);

  // Import gate, Linux decision order (parity item 158):
  // validation (name, CPU/memory range, display mode) before
  // a busy setup/import refusal.
  auto igate = [](bool valid, bool range, bool display, bool busy,
                  bool importing) {
    return vm_import_gate(valid, range, display, busy, importing);
  };
  auto ig = igate(false, false, false, true, true);
  CHECK(!ig.proceed && ig.error == vm_import_invalid_name_error());
  ig = igate(true, false, false, true, true);
  CHECK(!ig.proceed &&
        ig.error == "CPU or memory value is out of range.");
  ig = igate(true, true, false, true, true);
  CHECK(!ig.proceed &&
        ig.error == "Display mode must be window or desktop.");
  ig = igate(true, true, true, true, true);
  CHECK(!ig.proceed && ig.error == "macOS setup is already running.");
  ig = igate(true, true, true, false, true);
  CHECK(!ig.proceed && ig.error == "An import is already running.");
  ig = igate(true, true, true, false, false);
  CHECK(ig.proceed && ig.error.empty());

  // Parity item 198: deleting a running other VM stops
  // it the Linux way -- graceful stop, up to 100 s wait
  // only when the stop command succeeded, then a force
  // stop and up to 30 s more; still running after that
  // names the failed stop, or the timeout when the stop
  // merely outlasted the waits.
  CHECK(kVmDeleteStopWaitSeconds == 100);
  CHECK(kVmDeleteForceStopWaitSeconds == 30);
  CHECK(vm_delete_waits_for_graceful_stop(0));
  CHECK(!vm_delete_waits_for_graceful_stop(1));
  CHECK(!vm_delete_waits_for_graceful_stop(-1));
  CHECK(vm_delete_force_stop_needed(false));
  CHECK(!vm_delete_force_stop_needed(true));
  CHECK(vm_delete_stop_failure_error("vm-a", 1, "boom") ==
        "Could not stop VM 'vm-a' before deletion: boom");
  CHECK(vm_delete_stop_failure_error("vm-a", 0, "boom") ==
        "VM 'vm-a' did not stop in time; it was not "
        "deleted.");

  if (failures) {
    std::cerr << failures << " failure(s)\n";
    return 1;
  }
  std::cout << "vm import/export contract tests OK\n";
  return 0;
}
