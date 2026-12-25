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

}  // namespace lsm::runtime
