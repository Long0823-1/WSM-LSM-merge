// Parity item 60: the Windows post-setup cleanup one-shot and
// the Settings compact request are per-VM markers
// (setup-cleaned-<vm>, compact-pending-<vm> for the pinned
// served VM); each legacy shared marker is copied once to the
// VM served at first start and recorded as that VM's, so a VM
// provisioned or served later never inherits the claim.
#include "lsm/post_setup_cleanup.hpp"

#include <cassert>
#include <iostream>
#include <string>

int main() {
    using namespace lsm::runtime;

    assert(post_setup_config_dir("C:\\WSM") ==
           "C:\\WSM\\runtime\\config");
    assert(post_setup_config_dir("").empty());
    assert(setup_cleaned_path("C:\\WSM", "Tahoe") ==
           "C:\\WSM\\runtime\\config\\setup-cleaned-Tahoe");
    assert(setup_cleaned_path("C:\\WSM", "GoldenGate") ==
           "C:\\WSM\\runtime\\config\\setup-cleaned-GoldenGate");
    assert(setup_cleaned_path("C:\\WSM", "lsm-default") ==
           "C:\\WSM\\runtime\\config\\setup-cleaned-lsm-default");
    assert(compact_pending_path("C:\\WSM", "Tahoe") ==
           "C:\\WSM\\runtime\\config\\compact-pending-Tahoe");
    assert(compact_pending_path("C:\\WSM", "GoldenGate") ==
           "C:\\WSM\\runtime\\config\\compact-pending-GoldenGate");
    // Two VMs never share a marker.
    assert(setup_cleaned_path("C:\\WSM", "Tahoe") !=
           setup_cleaned_path("C:\\WSM", "GoldenGate"));
    assert(compact_pending_path("C:\\WSM", "Tahoe") !=
           compact_pending_path("C:\\WSM", "GoldenGate"));
    // A VM name is data, not a path: nothing may escape the
    // config directory through read, write or delete.
    const std::string bad_names[] = {"", "..", "../Tahoe", "a/b",
                                     "a\\b", "-x", ".hidden", "a b",
                                     std::string(64, 'a')};
    for (const std::string& bad : bad_names) {
        assert(setup_cleaned_path("C:\\WSM", bad).empty());
        assert(compact_pending_path("C:\\WSM", bad).empty());
    }
    assert(setup_cleaned_path("", "Tahoe").empty());
    assert(compact_pending_path("", "Tahoe").empty());
    assert(legacy_setup_cleaned_path("C:\\WSM") ==
           "C:\\WSM\\runtime\\config\\setup-cleaned");
    assert(legacy_setup_cleaned_owner_path("C:\\WSM") ==
           "C:\\WSM\\runtime\\config\\.setup-cleaned-legacy-owner");
    assert(legacy_compact_pending_path("C:\\WSM") ==
           "C:\\WSM\\runtime\\config\\compact-pending");
    assert(legacy_compact_pending_owner_path("C:\\WSM") ==
           "C:\\WSM\\runtime\\config\\.compact-pending-legacy-owner");
    assert(legacy_setup_cleaned_path("").empty());
    assert(legacy_compact_pending_path("").empty());

    // Legacy claim: unclaimed, or already this VM's.
    assert(post_setup_legacy_claimable("", "Tahoe"));
    assert(post_setup_legacy_claimable("Tahoe", "Tahoe"));
    assert(!post_setup_legacy_claimable("GoldenGate", "Tahoe"));
    assert(!post_setup_legacy_claimable("not a vm", "Tahoe"));
    assert(!post_setup_legacy_claimable("", "../Tahoe"));

    // Migration copies only into a VM with no per-VM marker yet.
    assert(post_setup_should_migrate(false, true, "", "Tahoe"));
    assert(post_setup_should_migrate(false, true, "Tahoe", "Tahoe"));
    assert(!post_setup_should_migrate(true, true, "", "Tahoe"));
    assert(!post_setup_should_migrate(false, false, "", "Tahoe"));
    assert(!post_setup_should_migrate(false, true, "GoldenGate",
                                      "Tahoe"));

    // Deletion: the recorded owner, else the legacy app-library
    // owner for an unclaimed marker; never another VM.
    assert(post_setup_legacy_removable("Tahoe", "GoldenGate", "Tahoe"));
    assert(!post_setup_legacy_removable("Tahoe", "GoldenGate",
                                        "GoldenGate"));
    assert(post_setup_legacy_removable("", "Tahoe", "Tahoe"));
    assert(!post_setup_legacy_removable("", "Tahoe", "GoldenGate"));
    assert(!post_setup_legacy_removable("", "", "Tahoe"));
    assert(!post_setup_legacy_removable("Tahoe", "Tahoe", "../Tahoe"));

    // Parity item 280: guest cleanup failures are named
    // (all combinations; success is silent).
    assert(post_setup_guest_cleanup_log("Tahoe", true, true)
               .empty());
    assert(post_setup_guest_cleanup_log("Tahoe", false, false) ==
           "could not copy the post-setup cleanup script "
           "into Tahoe; its guest leftovers remain and "
           "cleanup retries at the next start");
    assert(post_setup_guest_cleanup_log("Tahoe", false, true) ==
           post_setup_guest_cleanup_log("Tahoe", false, false));
    assert(post_setup_guest_cleanup_log("Tahoe", true, false) ==
           "could not remove the guest leftovers in Tahoe; "
           "cleanup retries at the next start");
    // Installer-image cleanup: the marker needs a complete
    // scan with no failed removal (all combinations).
    assert(post_setup_installer_cleanup_complete(true, 0));
    assert(!post_setup_installer_cleanup_complete(true, 1));
    assert(!post_setup_installer_cleanup_complete(false, 0));
    assert(!post_setup_installer_cleanup_complete(false, 2));
    assert(post_setup_installer_cleanup_log("Tahoe", true, 0)
               .empty());
    assert(post_setup_installer_cleanup_log("Tahoe", false, 0) ==
           "could not scan the downloaded installer images "
           "after setting up Tahoe; cleanup retries at the "
           "next start");
    assert(post_setup_installer_cleanup_log("Tahoe", false, 3) ==
           post_setup_installer_cleanup_log("Tahoe", false, 0));
    assert(post_setup_installer_cleanup_log("Tahoe", true, 2) ==
           "could not remove 2 downloaded installer "
           "image(s) after setting up Tahoe; cleanup "
           "retries at the next start");

    std::cout << "lsm_post_setup_cleanup_tests OK\n";
    return 0;
}
