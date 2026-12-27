#pragma once
// The Manager-facing VM import/export/delete HTTP contract, shared
// header-only so both daemons answer with the same status codes,
// JSON fields and error text. The strings below are the Linux
// daemon's (lsmd_linux.cpp delete_vm / start_vm_import /
// start_import); the Windows daemon adopts them verbatim instead of
// inventing its own wording. Linux behaviour is unchanged.
#include <string>

namespace lsm::runtime {

// POST /api/setup/import and /api/vm/import, invalid vm_name.
inline const char* vm_import_invalid_name_error() {
  return "VM name may use letters, digits, '.', '-' and '_' (max 63).";
}

// POST /api/setup/import and /api/vm/import with no path and no
// explicit VM-folder source (the disk-image dispatch).
inline const char* vm_import_no_path_error() {
  return "Choose a disk image to import.";
}

// POST /api/vm/delete, confirm_name mismatch.
inline std::string vm_delete_confirm_error(const std::string& name) {
  return "Deletion was not confirmed: type the VM name exactly ('" +
         name + "') to delete it.";
}

// POST /api/vm/delete while that same VM is being imported.
inline std::string vm_delete_importing_error(const std::string& name) {
  return "VM '" + name +
         "' is being imported; wait for the import to finish before "
         "deleting it.";
}

// POST /api/vm/delete while macOS setup is running.
inline const char* vm_delete_setup_busy_error() {
  return "Setup is in progress; wait for it to finish before deleting "
         "a VM.";
}

// POST /api/vm/delete for a running VM without stop_if_running. The
// response also carries "needs_stop":true so the Manager can offer
// stop-and-delete instead of parsing the text.
inline std::string vm_delete_running_error(const std::string& name) {
  return "VM '" + name +
         "' is running. Stop it before deleting, or confirm stopping "
         "it as part of deletion.";
}

struct VmDeleteGate {
  bool proceed = false;    // caller may stop (if needed) and delete
  int code = 200;          // HTTP status when !proceed
  std::string error;       // error text when !proceed
  bool needs_stop = false; // running VM, stop not confirmed
};

// The Linux delete_vm decision order: name, confirmation, this VM
// importing, setup busy, existence (inspect), running. Inspect runs
// before the running check so a missing VM answers 404, never a
// running/stop complaint about a VM that does not exist.
inline VmDeleteGate vm_delete_gate(const std::string& name,
                                   bool valid_name,
                                   bool confirm_matches,
                                   bool importing_this_vm,
                                   bool setup_busy,
                                   bool inspect_ok,
                                   const std::string& inspect_error,
                                   bool running,
                                   bool stop_if_running) {
  VmDeleteGate gate;
  if (!valid_name) {
    gate.code = 400;
    gate.error = "invalid VM name";
  } else if (!confirm_matches) {
    gate.code = 400;
    gate.error = vm_delete_confirm_error(name);
  } else if (importing_this_vm) {
    gate.code = 409;
    gate.error = vm_delete_importing_error(name);
  } else if (setup_busy) {
    gate.code = 409;
    gate.error = vm_delete_setup_busy_error();
  } else if (!inspect_ok) {
    gate.code =
        inspect_error.rfind("VM not found", 0) == 0 ? 404 : 409;
    gate.error = inspect_error;
  } else if (running && !stop_if_running) {
    gate.code = 409;
    gate.error = vm_delete_running_error(name);
    gate.needs_stop = true;
  } else {
    gate.proceed = true;
  }
  return gate;
}

// VM-folder import defaults, the Linux start_vm_import resolution:
// an explicit request value wins, then the source VM's recorded
// value, then the daemon's current setting. Empty display_mode in
// the request means "not specified", as does an absent agent_iso
// field (the caller passes agent_iso_specified separately because
// false is a real choice).
inline std::string vm_import_display_mode(const std::string& requested,
                                          const std::string& candidate,
                                          const std::string& setting) {
  if (!requested.empty()) return requested;
  if (!candidate.empty()) return candidate;
  return setting;
}

inline bool vm_import_agent_iso(bool specified, bool requested,
                                bool candidate_mounted) {
  return specified ? requested : candidate_mounted;
}

// Parity item 158: the gate in front of POST /api/setup/import (and
// its /api/vm/import alias), shared by the disk-image and VM-folder
// routes. On Linux the request is validated first -- VM name, then
// CPU/memory range, then display mode -- and only then refused for a
// setup or an import already running, in that order and wording (the
// route-specific checks keep their Linux places around it: the disk
// route parses the csr options and the path first, the VM-folder
// route inspects the source and parses the csr options first). The
// Windows daemon refused a busy setup/import before any of that and
// checked display mode before the CPU/memory range, so the same
// import request was refused for a different reason, in different
// words, on Windows. Both daemons now decide the gate here (the
// Linux order and wording verbatim; each caller still evaluates the
// busy inputs only once validation passes, as Linux did, and keeps
// its own import mechanics and status codes).
struct VmImportGate {
  bool proceed = true;
  std::string error;
};

inline VmImportGate vm_import_gate(bool valid_name,
                                   bool resources_in_range,
                                   bool display_valid,
                                   bool setup_busy,
                                   bool import_running) {
  if (!valid_name)
    return {false, vm_import_invalid_name_error()};
  if (!resources_in_range)
    return {false, "CPU or memory value is out of range."};
  if (!display_valid)
    return {false, "Display mode must be window or desktop."};
  if (setup_busy)
    return {false, "macOS setup is already running."};
  if (import_running)
    return {false, "An import is already running."};
  return {};
}

}  // namespace lsm::runtime
