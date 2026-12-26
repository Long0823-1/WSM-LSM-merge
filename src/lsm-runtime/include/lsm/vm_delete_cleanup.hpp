#pragma once
#include "lsm/served_vm.hpp"

#include <optional>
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

// Parity item 78: the Windows `lsm vm delete` CLI had drifted
// from the Linux CLI (lsm_cli_linux.cpp) in ways that silently
// did the wrong thing:
//   * `--stop` was not parsed at all -- cli_opt scanned for
//     --confirm only, so `lsm vm delete NAME --confirm NAME
//     --stop` silently ignored the flag (and every other
//     unknown argument) and then refused a running VM with
//     "stop it first", where Linux stops it and deletes;
//   * it never delegated to a running daemon, so deleting the
//     served (or selected) VM from the CLI bypassed the
//     daemon's stop mechanics, its full per-VM state cleanup
//     (items 58-69) and its selected-vm fixup, while the
//     daemon kept serving the deleted VM's shares/apps;
//   * offline it removed only the shared-folder and identity
//     state (items 65/66), leaving the app library, shortcuts,
//     icons, hidden/recent apps, cleanup/compact markers and
//     the saved password for a same-name VM to inherit;
//   * a missing --confirm was refused outright instead of
//     Linux's type-the-name prompt on a terminal.
// The argument parse, the confirmation decision, the daemon
// request body and the selected-vm fixup are pure arithmetic
// here so both OSes' tests pin the Linux strings/exit codes;
// the Windows CLI/daemon apply them. Linux behaviour/strings
// are unchanged.

struct VmDeleteCliArgs {
    bool ok = false;
    std::string confirm;
    bool stop = false;
    std::string error;  // full "Error: ...\n" line when !ok
};

// Arguments after the VM name, exactly as Linux parses them:
// --confirm takes the next argument (a trailing --confirm with
// no value is an unknown argument, as on Linux), --stop is a
// flag, anything else is refused instead of silently ignored.
inline VmDeleteCliArgs vm_delete_cli_parse_args(
    const std::vector<std::string>& args) {
    VmDeleteCliArgs out;
    for (size_t i = 0; i < args.size(); ++i) {
        const std::string& a = args[i];
        if (a == "--confirm" && i + 1 < args.size())
            out.confirm = args[++i];
        else if (a == "--stop")
            out.stop = true;
        else {
            out.error = "Error: unknown vm delete argument: " + a + "\n";
            return out;
        }
    }
    out.ok = true;
    return out;
}

struct VmDeleteConfirmDecision {
    bool prompt = false;   // ask on the terminal, then re-decide
    bool proceed = false;  // confirmation satisfied
    int exit_code = 0;     // when neither prompt nor proceed
    std::string error;     // full "Error: ...\n" line on refusal
};

// Linux order: no --confirm on a terminal prompts for the name
// to be typed; no --confirm off a terminal, or a confirmation
// that is not the name exactly, refuses and deletes nothing.
inline VmDeleteConfirmDecision vm_delete_cli_confirm_decision(
    const std::string& name, const std::string& confirm,
    bool stdin_is_tty, bool already_prompted = false) {
    VmDeleteConfirmDecision out;
    if (confirm.empty() && stdin_is_tty && !already_prompted) {
        out.prompt = true;
        return out;
    }
    if (confirm.empty() && !already_prompted) {
        out.exit_code = 2;
        out.error = "Error: deletion requires --confirm " + name + "\n";
        return out;
    }
    if (confirm != name) {
        out.exit_code = 2;
        out.error =
            "Error: deletion was not confirmed; nothing was deleted.\n";
        return out;
    }
    out.proceed = true;
    return out;
}

// The body Linux sends the daemon, which owns the stop and the
// full cleanup when it is running.
inline std::string vm_delete_cli_daemon_body(const std::string& name,
                                             bool stop) {
    return "confirm_name=" + name +
           "\nstop_if_running=" + (stop ? "true" : "false") + "\n";
}

// Offline (no daemon) running-VM decision, Linux wording: a
// running VM is refused unless --stop was given, in which case
// the caller stops it first and only then deletes.
inline VmDeleteConfirmDecision vm_delete_cli_offline_decision(
    const std::string& name, bool running, bool stop) {
    VmDeleteConfirmDecision out;
    if (running && !stop) {
        out.exit_code = 1;
        out.error = "Error: VM '" + name +
                    "' is running; stop it first or pass --stop.\n";
        return out;
    }
    out.proceed = true;
    return out;
}

// Selected-vm fixup after a delete: when the persisted
// selection named the deleted VM it must move to the first
// remaining VM (sorted, as the daemon reports them), or be
// removed when none remain -- otherwise recreating a VM under
// the deleted name silently resurrects the old selection.
// Returns the new selection ("" = remove the file), or
// nullopt when the selection did not name the deleted VM and
// must be left alone.
inline std::optional<std::string> vm_delete_selected_fixup(
    const std::string& selected, const std::string& deleted,
    const std::vector<std::string>& remaining_sorted) {
    if (selected.empty() || selected != deleted) return std::nullopt;
    if (remaining_sorted.empty()) return std::string();
    return remaining_sorted.front();
}

}  // namespace lsm::runtime
