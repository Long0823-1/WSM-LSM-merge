#pragma once
#include "lsm/served_vm.hpp"

#include <string>
#include <vector>

namespace lsm::runtime {

// Parity item 66: deleting a VM on Windows removed its app
// library, hidden/recent apps, cleanup/compact markers, saved
// password and shared-folder state (items 58-62, 65), but left
// the deleted VM's identity state behind in both the daemon's
// /api/vm/delete and `lsm vm delete`:
//   runtime\config\guest-ssh-<vm>.conf
//     the recorded guest account/SSH target (the Linux daemon
//     and CLI both remove it via remove_guest_ssh_config);
//   runtime\config\fresh-install-<vm>.state
//     the account/locale chosen at install and the setup phase;
//   runtime\config\sip\<vm>.conf
//     the temporary-CSR state, including a queued pending apply.
// A VM later created or imported under the same name therefore
// silently inherited the deleted VM's guest account (SSH and
// the runtime-password session resolved to it), a stale
// not-ready install phase could refuse the legacy setup path
// demanding the deleted VM's account be re-entered, and a
// queued CSR relaxation could be applied to -- or the recorded
// originals restored over -- the new VM's OpenCore image.
// The shared runtime-ready marker likewise kept naming the
// deleted VM, so a root with no VM left still counted as
// configured (global runtime_ready) and the marker remained
// that name's per-VM proof (item 61).
//
// The cleanup set and the marker decision are pure arithmetic
// here so both OSes' tests pin them; the Windows daemon/CLI
// apply them (plus the existing legacy-aware
// remove_guest_ssh_config / clear_temporary_csr_state, which
// only drop the unscoped files when their vm= field names the
// deleted VM). Linux behaviour/strings are unchanged.

// The per-VM identity files that must go with a deleted VM.
// Empty for an invalid VM name, so a delete can never be aimed
// outside the config directory. A valid VM name needs no
// sanitising for the fresh-install file name (same charset
// fresh_install_state_path maps to itself).
inline std::vector<std::string> vm_delete_identity_cleanup_paths(
    const std::string& root, const std::string& vm_name) {
    if (root.empty() || !served_vm_name_valid(vm_name)) return {};
    const std::string dir = root + "\\runtime\\config";
    return {dir + "\\guest-ssh-" + vm_name + ".conf",
            dir + "\\fresh-install-" + vm_name + ".state",
            dir + "\\sip\\" + vm_name + ".conf"};
}

// Whether the shared runtime-ready marker goes with the deleted
// VM: only when it names that VM, or when it carries no vm
// field and the deleted VM is lsm-default (a legacy marker was
// only ever written for that VM, item 61). A marker naming a
// remaining VM stays; remaining complete VMs are recognised
// from disk either way, and a still-installing remaining VM
// must not inherit the deleted VM's proof.
inline bool runtime_ready_marker_removable_on_delete(
    const std::string& recorded_vm, const std::string& deleted_vm) {
    if (!served_vm_name_valid(deleted_vm)) return false;
    if (!recorded_vm.empty()) return recorded_vm == deleted_vm;
    return deleted_vm == "lsm-default";
}

}  // namespace lsm::runtime
