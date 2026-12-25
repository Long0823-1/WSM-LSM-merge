#pragma once
// Parity item 48: which VM the provisioner drives. On Linux the
// daemon re-points the provisioner at the configured VM
// (set_vm_name(current) in build_cfg, a no-op while setup runs), so
// setup/resume/repair act on the selected VM and the provisioner
// follows the selection again after an additional-VM install. The
// Windows provisioner never got set_vm_name: it was constructed for
// a hardcoded lsm-default, the daemon never re-pointed it, and the
// repair/additional threads reset it to lsm-default/2222 when they
// finished. With another VM selected (env or persisted selected-vm)
// the main setup path therefore created/resumed lsm-default instead
// of the served VM. The pure target arithmetic lives here so both
// OSes pin it; the Windows provisioner applies it, Linux behaviour
// and strings are unchanged.
#include <string>

namespace lsm::runtime {

struct ProvisionerTarget {
    std::string vm;
    std::string vm_dir;
    int ssh_port = 2222;
};

// <root><sep>runtime<sep>reims-ctl<sep>vms<sep><vm>; the separator is
// the caller's (Windows provisioner paths are backslash-joined).
inline std::string provisioner_vm_dir(const std::string& root,
                                      const std::string& vm, char sep) {
    return root + sep + "runtime" + sep + "reims-ctl" + sep + "vms" + sep + vm;
}

// A complete target: an empty VM name keeps the compatibility
// default and an out-of-range SSH port falls back to 2222, matching
// the provisioner's historical defaults.
inline ProvisionerTarget provisioner_target(const std::string& root,
                                            const std::string& vm,
                                            int ssh_port, char sep) {
    ProvisionerTarget t;
    t.vm = vm.empty() ? "lsm-default" : vm;
    t.vm_dir = provisioner_vm_dir(root, t.vm, sep);
    t.ssh_port = (ssh_port > 0 && ssh_port < 65536) ? ssh_port : 2222;
    return t;
}

// Re-pointing is refused while a setup job runs (the job keeps its
// target, as on Linux) and is a no-op for an empty or unchanged name.
inline bool provisioner_repoint_allowed(bool running,
                                        const std::string& current,
                                        const std::string& requested) {
    return !running && !requested.empty() && requested != current;
}

}  // namespace lsm::runtime
