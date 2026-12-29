// Parity item 247: missing installer image repair.
#include "lsm/installer_repair.hpp"

#include <cassert>
#include <iostream>
#include <string>

int main() {
    using namespace lsm::runtime;

    // vm.toml parsing: the G83 shape (single-quoted Windows path
    // under [q35]), double quotes, and no installer at all.
    const std::string g83 =
        "name = \"lsm-default\"\n"
        "[q35]\n"
        "installer = 'C:\\work\\WSM-fresh-root\\runtime\\reims-ctl\\"
        "installers\\macOS-Tahoe-26.7.5-25G450-offline-installer.img'\n"
        "cpu_model = \"Skylake-Client-noTSX-IBRS\"\n";
    assert(vm_toml_installer_path(g83) ==
           "C:\\work\\WSM-fresh-root\\runtime\\reims-ctl\\installers\\"
           "macOS-Tahoe-26.7.5-25G450-offline-installer.img");
    assert(vm_toml_installer_path(
               "installer = \"/home/u/LSM/runtime/reims-ctl/installers/"
               "macOS-Tahoe-26.7.5-offline-installer.img\"\n") ==
           "/home/u/LSM/runtime/reims-ctl/installers/"
           "macOS-Tahoe-26.7.5-offline-installer.img");
    assert(vm_toml_installer_path("name = \"x\"\n").empty());
    // A longer key that merely starts with "installer" is not it.
    assert(vm_toml_installer_path("installer_path = '/tmp/x.img'\n")
               .empty());
    assert(vm_toml_installer_path("  installer='/tmp/x.img'\n") ==
           "/tmp/x.img");

    // The G83 case: 1.5 MiB disk, configured installer gone.
    assert(installer_repair_needed(1572864, true, false, false, false));
    // Never-installed disk with no installer configured at all.
    assert(installer_repair_needed(1572864, false, false, false, false));
    // Installer present: normal fresh install, no repair.
    assert(!installer_repair_needed(1572864, true, true, false, false));
    // Installed disk with the installer ejected: the normal
    // finished state, never repaired.
    assert(!installer_repair_needed(40ull * 1000 * 1000 * 1000, true,
                                    false, false, false));
    // Ready VM / mid-install checkpoint: never repaired, even
    // if the disk still looks small.
    assert(!installer_repair_needed(1572864, true, false, true, false));
    assert(!installer_repair_needed(1572864, true, false, false, true));
    // Boundary: exactly the threshold counts as installed.
    assert(!installer_repair_needed(kNeverInstalledDiskBytes, true,
                                    false, false, false));
    assert(installer_repair_needed(kNeverInstalledDiskBytes - 1, true,
                                   false, false, false));

    std::cout << "lsm_installer_repair_tests: all checks passed\n";
    return 0;
}
