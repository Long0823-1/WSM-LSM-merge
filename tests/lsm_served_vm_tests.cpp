// Parity item 52: a running Windows daemon's served VM is pinned at
// start; selecting another VM records selected-vm for the next
// start (restart_required) and must not retarget the streamer or
// the provisioner's restore point mid-run. These pin the shared
// arithmetic both OSes compile; the contract test pins the wiring.
#include "lsm/served_vm.hpp"

#include <cassert>
#include <iostream>

int main() {
    using namespace lsm::runtime;

    assert(served_vm_or_default("Tahoe2") == "Tahoe2");
    assert(served_vm_or_default("") == "lsm-default");

    // A recorded served VM wins over the job's current target (an
    // additional-VM install leaves the provisioner on that VM).
    assert(served_vm_restore("Tahoe", "GoldenGate") == "Tahoe");
    // No pin recorded: keep the current target, never re-resolve.
    assert(served_vm_restore("", "Tahoe") == "Tahoe");

    std::cout << "served vm tests passed\n";
    return 0;
}
