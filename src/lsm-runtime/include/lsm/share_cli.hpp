#pragma once
// Parity item 199: which VM `lsm share list|add|remove --vm`
// may touch. The Linux contract is the daemon endpoint
// (/api/vm/shared-folders*, shared helper in
// shared_folders_linux.cpp): the named VM must pass the
// standard VM-name rule (400 "invalid VM name") and its VM
// folder must exist (404 "VM not found: <name>"), in that
// order, before any config is read or written. The Windows
// CLI read and wrote runtime\config\shared-folders-<vm>.conf
// for whatever --vm said, so a traversal name
// (--vm ..\..\foo) wrote outside the config folder and a
// nonexistent VM silently accumulated an orphan config no
// guest would ever mount. The gate below is the Linux
// decision verbatim; the daemon helper and the Windows CLI
// both decide through it. The CLI applies it only to an
// explicit --vm: without one the resolved VM name is
// already validated by resolve_vm_name, and listing the
// not-yet-installed default VM stays the empty answer it
// was. No OS headers: unit-testable on both platforms.
#include <string>

#include "lsm/served_vm.hpp"

namespace lsm::runtime {

enum class SharedFolderVmGate { Ok, InvalidName, NotFound };

// The Linux order: name rule first, existence second. The
// caller reports whether the VM folder exists; for an
// invalid name the answer is discarded either way.
inline SharedFolderVmGate shared_folder_vm_gate(
    const std::string& name, bool vm_exists) {
    if (!served_vm_name_valid(name))
        return SharedFolderVmGate::InvalidName;
    if (!vm_exists) return SharedFolderVmGate::NotFound;
    return SharedFolderVmGate::Ok;
}

// Daemon answer, Linux bytes verbatim.
inline int shared_folder_vm_gate_http_code(SharedFolderVmGate gate) {
    return gate == SharedFolderVmGate::InvalidName ? 400 : 404;
}
inline std::string shared_folder_vm_gate_error(
    SharedFolderVmGate gate, const std::string& name) {
    return gate == SharedFolderVmGate::InvalidName
               ? "invalid VM name"
               : "VM not found: " + name;
}

// Windows CLI answer: the invalid-name line and exit code
// match `lsm vm sip` (the other CLI VM-name check); a
// missing VM is the operational failure the daemon's 404
// text names.
inline int share_cli_vm_exit_code(SharedFolderVmGate gate) {
    return gate == SharedFolderVmGate::InvalidName ? 2 : 1;
}
inline std::string share_cli_vm_error(SharedFolderVmGate gate,
                                      const std::string& name) {
    return gate == SharedFolderVmGate::InvalidName
               ? "Error: invalid VM name: " + name + "\n"
               : "Error: VM not found: " + name + "\n";
}

}  // namespace lsm::runtime
