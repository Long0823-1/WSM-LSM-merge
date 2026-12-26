// Parity item 59: the Windows WindowMode recent-apps list is
// per-VM (recent-apps-<vm>.txt for the pinned served VM); the
// legacy shared recent-apps.txt is copied once to the VM served
// at first start and recorded as that VM's, so another VM never
// inherits (and prewarms) its recent apps.
#include "lsm/recent_apps.hpp"

#include <cassert>
#include <iostream>
#include <string>

int main() {
    using namespace lsm::runtime;

    assert(recent_apps_config_dir("C:\\WSM") ==
           "C:\\WSM\\runtime\\config");
    assert(recent_apps_config_dir("").empty());
    assert(recent_apps_path("C:\\WSM", "Tahoe") ==
           "C:\\WSM\\runtime\\config\\recent-apps-Tahoe.txt");
    assert(recent_apps_path("C:\\WSM", "GoldenGate") ==
           "C:\\WSM\\runtime\\config\\recent-apps-GoldenGate.txt");
    assert(recent_apps_path("C:\\WSM", "lsm-default") ==
           "C:\\WSM\\runtime\\config\\recent-apps-lsm-default.txt");
    // A VM name is data, not a path: nothing may escape the
    // config directory through read, write or delete.
    assert(recent_apps_path("C:\\WSM", "..\\..\\evil").empty());
    assert(recent_apps_path("C:\\WSM", "a/b").empty());
    assert(recent_apps_path("C:\\WSM", "..").empty());
    assert(recent_apps_path("C:\\WSM", ".hidden").empty());
    assert(recent_apps_path("C:\\WSM", "-flag").empty());
    assert(recent_apps_path("C:\\WSM", "a b").empty());
    assert(recent_apps_path("C:\\WSM", "").empty());
    assert(recent_apps_path("", "Tahoe").empty());

    assert(legacy_recent_apps_path("C:\\WSM") ==
           "C:\\WSM\\runtime\\config\\recent-apps.txt");
    assert(legacy_recent_apps_path("").empty());
    assert(legacy_recent_apps_owner_path("C:\\WSM") ==
           "C:\\WSM\\runtime\\config\\.recent-apps-legacy-owner");
    assert(legacy_recent_apps_owner_path("").empty());

    // First start after the upgrade: the served VM claims the
    // legacy list; a VM served later never does.
    assert(recent_apps_legacy_claimable("", "Tahoe"));
    assert(recent_apps_legacy_claimable("Tahoe", "Tahoe"));
    assert(!recent_apps_legacy_claimable("Tahoe", "GoldenGate"));
    assert(!recent_apps_legacy_claimable("not a vm", "GoldenGate"));
    assert(!recent_apps_legacy_claimable("", "..\\evil"));

    // Copy only into a VM with no per-VM list yet, only while the
    // legacy file exists and is claimable by this VM.
    assert(recent_apps_should_migrate(false, true, "", "Tahoe"));
    assert(recent_apps_should_migrate(false, true, "Tahoe", "Tahoe"));
    assert(!recent_apps_should_migrate(true, true, "", "Tahoe"));
    assert(!recent_apps_should_migrate(false, false, "", "Tahoe"));
    assert(!recent_apps_should_migrate(false, true, "Tahoe",
                                       "GoldenGate"));
    assert(!recent_apps_should_migrate(false, true, "", "..\\evil"));

    // VM deletion: the legacy file goes only with its owner --
    // the recorded claim, or (unclaimed) the legacy app-library
    // owner, like legacy hidden-apps.txt.
    assert(recent_apps_legacy_removable("Tahoe", "GoldenGate", "Tahoe"));
    assert(!recent_apps_legacy_removable("Tahoe", "GoldenGate",
                                         "GoldenGate"));
    assert(recent_apps_legacy_removable("", "Tahoe", "Tahoe"));
    assert(!recent_apps_legacy_removable("", "Tahoe", "GoldenGate"));
    assert(!recent_apps_legacy_removable("", "", "Tahoe"));
    assert(!recent_apps_legacy_removable("Tahoe", "Tahoe", "..\\evil"));

    std::cout << "lsm_recent_apps_tests ok\n";
    return 0;
}
