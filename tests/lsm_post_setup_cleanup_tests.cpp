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

    std::cout << "lsm_post_setup_cleanup_tests OK\n";
    return 0;
}
