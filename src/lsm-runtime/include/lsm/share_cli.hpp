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
//
// Parity item 208: the arguments after the positional are
// parsed strictly, like every other CLI subcommand on both
// OSes (`vm export`/`delete`/`sip`, `setup`, `vm install`,
// `guest-session`): an unknown argument is refused with
// "Error: unknown <cmd> argument: X" (exit 2) before any
// side effect. The Windows-only `share` command only
// scanned for --vm/--read-only and ignored the rest, so a
// mistyped --read-onlyy shared the folder read-write, a
// value-less --vm (or the --vm=NAME spelling the scan
// never matched) silently fell back to the resolved VM --
// bypassing the item 199 gate above -- and the success
// line named neither the VM nor the access mode, so
// neither mistake was visible. The parser below is that
// strict reading: --vm takes the next argument literally
// (a missing value is the unknown argument, as a missing
// --confirm value is for `vm delete`), a repeated --vm
// keeps the last value (as a repeated --confirm does),
// --read-only belongs to `add` alone, and anything else
// is refused. The scan still starts after the subcommand
// / folder positional (parity item 145), so a folder or
// id spelled like a flag stays positional.
#include <string>
#include <vector>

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

// The strict argument reading (parity item 208). `args`
// are the arguments after the positional: after `list`,
// or after the folder/id of `add`/`remove`.
struct ShareCliArgs {
    bool ok = true;
    std::string error;  // the full refusal line, when !ok
    bool vm_explicit = false;
    std::string vm;
    bool read_only = false;
};

inline ShareCliArgs parse_share_cli_args(
    const std::string& sub,
    const std::vector<std::string>& args) {
    ShareCliArgs out;
    for (size_t i = 0; i < args.size(); ++i) {
        const std::string& a = args[i];
        if (a == "--vm" && i + 1 < args.size()) {
            out.vm_explicit = true;
            out.vm = args[++i];
        } else if (a == "--read-only" && sub == "add") {
            out.read_only = true;
        } else {
            out.ok = false;
            out.error = "Error: unknown share argument: " + a + "\n";
            return out;
        }
    }
    return out;
}

}  // namespace lsm::runtime
