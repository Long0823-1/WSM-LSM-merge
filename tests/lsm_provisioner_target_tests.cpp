// Parity item 48: the Windows provisioner follows the served VM.
// These pin the shared target arithmetic both OSes compile; the
// contract test pins the daemon/provisioner wiring.
#include "lsm/provisioner_target.hpp"

#include <cassert>
#include <iostream>
#include <string>

int main() {
    using namespace lsm::runtime;

    // A selected non-default VM keeps its name, folder and the
    // vm.toml SSH forward the caller resolved for it.
    const ProvisionerTarget t =
        provisioner_target("C:\\WSM", "Tahoe2", 52222, '\\');
    assert(t.vm == "Tahoe2");
    assert(t.vm_dir == "C:\\WSM\\runtime\\reims-ctl\\vms\\Tahoe2");
    assert(t.ssh_port == 52222);

    // Historical defaults: empty name -> lsm-default, bad port -> 2222.
    const ProvisionerTarget d = provisioner_target("/root", "", 0, '/');
    assert(d.vm == "lsm-default");
    assert(d.vm_dir == "/root/runtime/reims-ctl/vms/lsm-default");
    assert(d.ssh_port == 2222);
    assert(provisioner_target("/root", "vm", 65536, '/').ssh_port == 2222);
    assert(provisioner_target("/root", "vm", -1, '/').ssh_port == 2222);
    assert(provisioner_target("/root", "vm", 2222, '/').ssh_port == 2222);

    // Re-pointing: refused while a job runs (it keeps its target),
    // no-op for empty/unchanged, allowed otherwise.
    assert(provisioner_repoint_allowed(false, "lsm-default", "Tahoe2"));
    assert(!provisioner_repoint_allowed(true, "lsm-default", "Tahoe2"));
    assert(!provisioner_repoint_allowed(false, "Tahoe2", "Tahoe2"));
    assert(!provisioner_repoint_allowed(false, "Tahoe2", ""));

    std::cout << "provisioner target tests passed\n";
    return 0;
}
