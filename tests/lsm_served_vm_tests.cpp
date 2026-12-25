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

    // Parity item 56: the Manager runtime-password target is the
    // daemon's served VM from /api/vms, not a fresh selection.
    assert(served_vm_from_vms_json(
               "{\"ok\":true,\"current\":\"Tahoe\",\"vms\":[]}") ==
           "Tahoe");
    assert(served_vm_from_vms_json(
               "{\"ok\":true,\"current\":\"lsm-default\"}") ==
           "lsm-default");
    assert(served_vm_from_vms_json("").empty());
    assert(served_vm_from_vms_json("{\"ok\":true}").empty());
    assert(served_vm_from_vms_json(
               "{\"current\":\"../escape\"}").empty());
    assert(served_vm_from_vms_json(
               "{\"current\":\"-bad\"}").empty());
    assert(password_target_vm("Tahoe", "GoldenGate") == "Tahoe");
    assert(password_target_vm("", "GoldenGate") == "GoldenGate");
    assert(password_target_vm("", "") == "lsm-default");

    std::cout << "served vm tests passed\n";
    return 0;
}
