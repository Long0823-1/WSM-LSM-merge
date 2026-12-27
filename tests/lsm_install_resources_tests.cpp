// Parity item 197: the Golden Gate assembly sizing subtracts
// the other running VMs on both OSes, like Linux. The target
// VM itself and stopped VMs never count, and a vm.toml value
// that does not parse as a number contributes nothing, each
// field on its own; Windows previously passed a fixed 0/0, so
// a Tahoe running beside the assembly was never subtracted.
#include "lsm/install_progress.hpp"

#include <cassert>
#include <iostream>
#include <string>
#include <vector>

int main() {
    using namespace lsm::runtime;

    // No other VMs: nothing subtracted (the old Windows 0/0
    // is only right in this case).
    auto none = other_vm_install_resources("GoldenGate", {});
    assert(none.cpus == 0 && none.memory_mib == 0);

    // A running Tahoe beside the assembly counts in full; the
    // target itself and a stopped VM never do, whatever their
    // vm.toml says.
    auto beside = other_vm_install_resources(
        "GoldenGate",
        {{"GoldenGate", true, "8", "16384"},
         {"Tahoe", true, "6", "12288"},
         {"Stopped", false, "4", "8192"}});
    assert(beside.cpus == 6 && beside.memory_mib == 12288);

    // Several running VMs sum.
    auto several = other_vm_install_resources(
        "GoldenGate",
        {{"Tahoe", true, "6", "12288"},
         {"Sonoma", true, "4", "8192"}});
    assert(several.cpus == 10 && several.memory_mib == 20480);

    // Unparseable values contribute nothing, each field on its
    // own: a missing cpus does not drop a readable memory and
    // the reverse.
    auto partial = other_vm_install_resources(
        "GoldenGate",
        {{"Tahoe", true, "", "12288"},
         {"Sonoma", true, "4", "lots"}});
    assert(partial.cpus == 4 && partial.memory_mib == 12288);

    // The subtraction reaches the sizing: on a small host the
    // same assembly is sized down when another VM is running.
    auto alone = choose_install_resources(8, 16384, 0, 0);
    auto shared = choose_install_resources(
        8, 16384, beside.cpus, beside.memory_mib);
    assert(shared.cpus < alone.cpus);
    assert(shared.memory_mib < alone.memory_mib);

    std::cout << "lsm_install_resources_tests: ok\n";
    return 0;
}
