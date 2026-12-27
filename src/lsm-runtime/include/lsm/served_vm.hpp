#pragma once
// Parity item 52: the VM a running Windows daemon serves is pinned
// at daemon start. Selecting another VM in the Manager only records
// selected-vm for the next start (the select endpoint answers
// restart_required; live switching is not wired), so daemon-owned
// components must not re-resolve the selection per call: the
// WindowMode streamer resolved it for every SSH/scp call (guest
// account + vm.toml ssh_port) and the provisioner re-resolved it
// when a repair/additional job finished, so after a selection the
// streamer/provisioner silently drove the newly selected VM while
// the runtime, app registry and API still served the old one.
// The pure pin arithmetic lives here so both OSes pin it; the
// Windows daemon/streamer/provisioner apply it, Linux behaviour
// and strings are unchanged.
#include <string>

namespace lsm::runtime {

// A pinned served VM: empty keeps the compatibility default, the
// same fallback resolve_vm_name uses.
inline std::string served_vm_or_default(const std::string& vm) {
    return vm.empty() ? "lsm-default" : vm;
}

// Which VM a finished job returns to: the daemon's pinned served
// VM when one was recorded, else the provisioner's current target
// -- never a fresh selected-vm resolution.
inline std::string served_vm_restore(const std::string& served,
                                     const std::string& current) {
    return served.empty() ? current : served;
}

// Parity item 56: the Manager's runtime-password SSH session wakes
// the runtime through the daemon (which serves its pinned VM) but
// then resolved the guest account and vm.toml ssh_port from a fresh
// selected-vm resolution, so after selecting another VM the
// password reconcile/change SSHed with the newly selected VM's
// account/port against the still-served guest. The target is the
// daemon's served VM, read from its /api/vms "current" field; a
// missing/unreadable answer falls back to the caller's resolution
// (daemon not running: the next start serves the selection).
inline bool served_vm_name_valid(const std::string& s) {
    if (s.empty() || s.size() > 63 || s.front() == '-' ||
        s.front() == '.')
        return false;
    if (s.find("..") != std::string::npos) return false;
    for (unsigned char c : s) {
        const bool ok = (c >= 'a' && c <= 'z') ||
                        (c >= 'A' && c <= 'Z') ||
                        (c >= '0' && c <= '9') || c == '-' ||
                        c == '_' || c == '.';
        if (!ok) return false;
    }
    return true;
}

inline std::string served_vm_from_vms_json(const std::string& body) {
    const std::string needle = "\"current\"";
    size_t pos = body.find(needle);
    if (pos == std::string::npos) return {};
    pos = body.find(':', pos + needle.size());
    if (pos == std::string::npos) return {};
    pos = body.find('"', pos + 1);
    if (pos == std::string::npos) return {};
    std::string out;
    for (size_t i = pos + 1; i < body.size(); ++i) {
        if (body[i] == '\\' && i + 1 < body.size()) {
            out.push_back(body[++i]);
            continue;
        }
        if (body[i] == '"') break;
        out.push_back(body[i]);
    }
    return served_vm_name_valid(out) ? out : std::string{};
}

inline std::string password_target_vm(const std::string& daemon_current,
                                      const std::string& resolved) {
    if (served_vm_name_valid(daemon_current)) return daemon_current;
    return served_vm_or_default(resolved);
}

// Parity item 72: `lsm share add|remove` reports whether the
// change mounts in the guest now or is saved-only, but it named
// the daemon's VM from a fresh selected-vm resolution. The
// daemon serves/mounts its pinned VM (item 52), so after
// selecting another VM (restart_required) the note was backwards:
// a folder added for the still-served VM was reported saved-only
// while the daemon tick mounted it, and one added for the
// selected-but-not-served VM was reported as picked up within
// seconds while nothing mounted it. The daemon VM is its served
// VM from /api/vms, like the password target (item 56); no
// answer (daemon not running) falls back to the resolution,
// which the next start serves.
inline std::string shared_folder_daemon_vm(
    const std::string& daemon_current, const std::string& resolved) {
    return password_target_vm(daemon_current, resolved);
}

// Parity item 73: `lsm guest-session` and the SSH route of
// `lsm guest-agent install` talk to the booted guest, but their
// SSH port came from the vm.toml of a fresh selected-vm
// resolution (item 46 named it "for the served VM" without
// asking the daemon), and their best-effort QMP hostfwd used
// the same fresh resolution -- so after selecting another VM
// (restart_required) both SSHed to the selected-but-not-served
// VM's forwarded port while the daemon's guest-session
// status/verify used the pinned served VM's. The target is the
// daemon's served VM from /api/vms, like items 56/72; an
// explicit WSM_VM_NAME / LSM_VM_NAME is the operator naming
// the target VM themselves and still wins, and no daemon
// answer falls back to the resolution the next start serves.
inline std::string guest_ssh_target_vm(const std::string& daemon_current,
                                       const std::string& resolved,
                                       const std::string& explicit_env_vm) {
    if (served_vm_name_valid(explicit_env_vm)) return explicit_env_vm;
    return password_target_vm(daemon_current, resolved);
}

// Parity item 74: `lsm apps-sync` SSHes into the booted guest
// and writes that guest's apps into a per-VM library, but both
// the SSH route (guest-ssh-<vm>.conf / vm.toml ssh_port) and the
// library came from a fresh selected-vm resolution -- so after
// selecting another VM (restart_required) it synced with the
// selected-but-not-served VM's account/port and, when that route
// reached the still-served guest, filed the served guest's apps
// under the selected VM, while the daemon's
// /api/apps/sync-guest defaults to the pinned served VM. Same
// target rule as item 73: explicit WSM_VM_NAME / LSM_VM_NAME
// wins, then the daemon's served VM, then the resolution.
inline std::string apps_sync_target_vm(const std::string& daemon_current,
                                       const std::string& resolved,
                                       const std::string& explicit_env_vm) {
    return guest_ssh_target_vm(daemon_current, resolved, explicit_env_vm);
}

// Parity item 75: the CLI app-library commands (`lsm apps`,
// `app-shortcut`, `import`, `open`, `relink-shortcuts`) opened
// the per-VM library of a fresh selected-vm resolution, while
// `apps-sync` (item 74) and the daemon's /api/apps use the
// pinned served VM's library -- so after selecting another VM
// (restart_required) `lsm apps` listed the selected VM's
// library instead of the one just synced, and `app-shortcut`
// told the user to run `apps-sync` first for an app the sync
// had just filed under the served VM. The whole library
// command set targets one VM by the item 73/74 rule: explicit
// WSM_VM_NAME / LSM_VM_NAME wins, then the daemon's served VM,
// then the resolution the next start serves. Shortcuts embed
// that same VM (lsmlaunch --vm), never a second resolution.
inline std::string app_library_target_vm(const std::string& daemon_current,
                                         const std::string& resolved,
                                         const std::string& explicit_env_vm) {
    return guest_ssh_target_vm(daemon_current, resolved, explicit_env_vm);
}

// Parity item 76: `lsm agent-iso build|mount|unmount|status`
// (and the ISO-staging route of `lsm guest-agent install`,
// which calls it) handed agent-iso.ps1 a fresh selected-vm
// resolution as WSM_VM_NAME, while the daemon's
// /api/vm/agent-iso defaults to the pinned served VM -- so
// after selecting another VM (restart_required) the CLI built,
// mounted, ejected and reported the selected-but-not-served
// VM's ISO, and guest-agent install staged it for a VM that
// is not booted, while its SSH route already targets the
// served VM (item 73). Same target rule as items 73-75:
// explicit WSM_VM_NAME / LSM_VM_NAME wins, then the daemon's
// served VM, then the resolution the next start serves.
inline std::string agent_iso_target_vm(const std::string& daemon_current,
                                       const std::string& resolved,
                                       const std::string& explicit_env_vm) {
    return guest_ssh_target_vm(daemon_current, resolved, explicit_env_vm);
}

// Parity item 83: `lsm launch <bundle-id>` posted to
// /api/apps/launch with no VM at all, so an explicit
// WSM_VM_NAME / LSM_VM_NAME was silently ignored and the
// still-served VM's copy of the app launched instead --
// while `lsm apps` (item 75) had just listed the named
// VM's library and that VM's shortcut (lsmlaunch --vm)
// answers the daemon's explicit 409 restart_required.
// Linux selects its CLI VM and posts ?vm=<that VM>. Same
// target rule as items 73-76: explicit env wins, then the
// daemon's served VM, then the resolution the next start
// serves; the target always rides in the path like Linux,
// so a non-served target gets the daemon's 409 instead of
// launching the wrong VM's app.
inline std::string launch_target_vm(const std::string& daemon_current,
                                    const std::string& resolved,
                                    const std::string& explicit_env_vm) {
    return guest_ssh_target_vm(daemon_current, resolved, explicit_env_vm);
}

inline std::string launch_cli_path(const std::string& vm) {
    return "/api/apps/launch?vm=" + served_vm_or_default(vm);
}

// Parity item 176: the legacy single apps.json belonged to
// the VM that was current before per-VM libraries, so its
// one-time migration owner is the persisted current VM --
// never the library a command happens to target. The Linux
// CLI migrates to settings_current_vm(root) while opening
// cli_vm_name(root)'s registry, so an explicit LSM_VM_NAME
// naming another VM lists that VM's (empty) library and
// leaves the legacy apps with the current VM. The Windows
// CLI migrated to the targeted VM itself, so the same
// explicit-target command (apps / app-shortcut / import /
// open / relink-shortcuts, before the daemon had migrated)
// permanently assigned the legacy library -- .legacy-owner
// included -- to the named VM. The owner is the persisted
// current VM, falling back to the resolution only when
// none is persisted (the Linux settings reader's own
// fallback); the targeted VM is not an input.
inline std::string legacy_app_registry_owner_vm(
    const std::string& persisted_current,
    const std::string& resolved) {
    return persisted_current.empty() ? resolved
                                     : persisted_current;
}

inline std::string shared_folder_cli_note(const std::string& vm,
                                          const std::string& daemon_vm) {
    if (vm == daemon_vm)
        return "Note: the Windows daemon serves shared folders at "
               "~/Linux in macOS; if lsmd is running it picks this "
               "up within a few seconds, otherwise it mounts when "
               "the VM next starts.\n";
    return "Note: saved for " + vm +
           ", but the Windows daemon serves shared folders for " +
           daemon_vm + " only, so macOS cannot see this folder "
           "until " + vm + " is the daemon's VM.\n";
}

}  // namespace lsm::runtime
