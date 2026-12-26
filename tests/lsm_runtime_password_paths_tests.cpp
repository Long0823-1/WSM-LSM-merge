// Parity item 62: the saved guest-account password is per-VM
// (password-<vm> / password-<vm>.pending for the served VM); the
// legacy shared guest\password is claimed once by the first VM
// and never inherited by another, so a password change for one
// VM cannot overwrite another VM's saved password.
#include "lsm/runtime_password_paths.hpp"

#include <cassert>
#include <iostream>
#include <string>

int main() {
    using namespace lsm::runtime;

    assert(runtime_password_dir("C:\\WSM") ==
           "C:\\WSM\\runtime\\config\\guest");
    assert(runtime_password_dir("").empty());
    assert(runtime_password_path("C:\\WSM", "Tahoe") ==
           "C:\\WSM\\runtime\\config\\guest\\password-Tahoe");
    assert(runtime_password_path("C:\\WSM", "GoldenGate") ==
           "C:\\WSM\\runtime\\config\\guest\\password-GoldenGate");
    assert(runtime_password_path("C:\\WSM", "lsm-default") ==
           "C:\\WSM\\runtime\\config\\guest\\password-lsm-default");
    assert(runtime_password_pending_path("C:\\WSM", "Tahoe") ==
           "C:\\WSM\\runtime\\config\\guest\\password-Tahoe.pending");
    // A VM name is data, not a path: nothing may escape the guest
    // directory through read, write or delete.
    assert(runtime_password_path("C:\\WSM", "..\\..\\evil").empty());
    assert(runtime_password_path("C:\\WSM", "a/b").empty());
    assert(runtime_password_path("C:\\WSM", "..").empty());
    assert(runtime_password_path("C:\\WSM", ".hidden").empty());
    assert(runtime_password_path("C:\\WSM", "-flag").empty());
    assert(runtime_password_path("C:\\WSM", "a b").empty());
    assert(runtime_password_path("C:\\WSM", "").empty());
    assert(runtime_password_path("", "Tahoe").empty());
    assert(runtime_password_pending_path("C:\\WSM", "..\\evil").empty());
    assert(runtime_password_pending_path("", "Tahoe").empty());

    assert(legacy_runtime_password_path("C:\\WSM") ==
           "C:\\WSM\\runtime\\config\\guest\\password");
    assert(legacy_runtime_password_path("").empty());
    assert(legacy_runtime_password_pending_path("C:\\WSM") ==
           "C:\\WSM\\runtime\\config\\guest\\password.pending");
    assert(legacy_runtime_password_pending_path("").empty());
    assert(legacy_runtime_password_owner_path("C:\\WSM") ==
           "C:\\WSM\\runtime\\config\\guest\\.password-legacy-owner");
    assert(legacy_runtime_password_owner_path("").empty());

    // First claim after the upgrade: the claiming VM owns the
    // legacy password; a VM served later never does.
    assert(runtime_password_legacy_claimable("", "Tahoe"));
    assert(runtime_password_legacy_claimable("Tahoe", "Tahoe"));
    assert(!runtime_password_legacy_claimable("Tahoe", "GoldenGate"));
    assert(!runtime_password_legacy_claimable("not a vm", "GoldenGate"));
    assert(!runtime_password_legacy_claimable("", "..\\evil"));

    // Copy only into a VM with no per-VM file yet, only while the
    // legacy file exists and is claimable by this VM.
    assert(runtime_password_should_migrate(false, true, "", "Tahoe"));
    assert(runtime_password_should_migrate(false, true, "Tahoe", "Tahoe"));
    assert(!runtime_password_should_migrate(true, true, "", "Tahoe"));
    assert(!runtime_password_should_migrate(false, false, "", "Tahoe"));
    assert(!runtime_password_should_migrate(false, true, "Tahoe",
                                            "GoldenGate"));
    assert(!runtime_password_should_migrate(false, true, "",
                                            "..\\evil"));

    // VM deletion: the legacy files go only with their owner --
    // the recorded claim, or (unclaimed) the legacy app-library
    // owner, like legacy hidden-apps.txt.
    assert(runtime_password_legacy_removable("Tahoe", "GoldenGate",
                                             "Tahoe"));
    assert(!runtime_password_legacy_removable("Tahoe", "GoldenGate",
                                              "GoldenGate"));
    assert(runtime_password_legacy_removable("", "Tahoe", "Tahoe"));
    assert(!runtime_password_legacy_removable("", "Tahoe", "GoldenGate"));
    assert(!runtime_password_legacy_removable("", "", "Tahoe"));
    assert(!runtime_password_legacy_removable("Tahoe", "Tahoe",
                                              "..\\evil"));

    std::cout << "lsm_runtime_password_paths_tests ok\n";
    return 0;
}
