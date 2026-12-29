// Parity item 69: the hidden-apps list is per-VM
// (hidden-apps-<vm>.txt); the legacy shared hidden-apps.txt is
// claimed once by the VM served at first start (or by the
// recorded legacy app-library owner), so another VM never
// inherits its removed apps.
#include "lsm/hidden_apps.hpp"

#include <cassert>
#include <iostream>
#include <set>
#include <string>

int main() {
    using namespace lsm::runtime;

    assert(hidden_apps_config_dir("C:\\WSM") ==
           "C:\\WSM\\runtime\\config");
    assert(hidden_apps_config_dir("").empty());
    assert(hidden_apps_path("C:\\WSM", "Tahoe") ==
           "C:\\WSM\\runtime\\config\\hidden-apps-Tahoe.txt");
    assert(hidden_apps_path("C:\\WSM", "lsm-default") ==
           "C:\\WSM\\runtime\\config\\hidden-apps-lsm-default.txt");
    // A VM name is data, not a path: nothing may escape the
    // config directory through read, write or delete.
    assert(hidden_apps_path("C:\\WSM", "..\\..\\evil").empty());
    assert(hidden_apps_path("C:\\WSM", "a/b").empty());
    assert(hidden_apps_path("C:\\WSM", "..").empty());
    assert(hidden_apps_path("C:\\WSM", ".hidden").empty());
    assert(hidden_apps_path("C:\\WSM", "-flag").empty());
    assert(hidden_apps_path("C:\\WSM", "a b").empty());
    assert(hidden_apps_path("C:\\WSM", "").empty());
    assert(hidden_apps_path("", "Tahoe").empty());

    assert(legacy_hidden_apps_path("C:\\WSM") ==
           "C:\\WSM\\runtime\\config\\hidden-apps.txt");
    assert(legacy_hidden_apps_path("").empty());
    assert(legacy_hidden_apps_owner_path("C:\\WSM") ==
           "C:\\WSM\\runtime\\config\\.hidden-apps-legacy-owner");
    assert(legacy_hidden_apps_owner_path("").empty());

    // First start after the upgrade, nothing recorded: the served
    // VM claims the legacy list; a VM served later never does.
    assert(hidden_apps_legacy_claimable("", "", "Tahoe"));
    assert(hidden_apps_legacy_claimable("Tahoe", "", "Tahoe"));
    assert(!hidden_apps_legacy_claimable("Tahoe", "", "GoldenGate"));
    assert(!hidden_apps_legacy_claimable("not a vm", "", "GoldenGate"));
    assert(!hidden_apps_legacy_claimable("", "", "..\\evil"));
    // A recorded legacy app-library owner attributes the list
    // before any hidden-apps claim exists: only that VM claims.
    assert(hidden_apps_legacy_claimable("", "Tahoe", "Tahoe"));
    assert(!hidden_apps_legacy_claimable("", "Tahoe", "GoldenGate"));
    // A recorded hidden-apps claim wins over the library owner.
    assert(hidden_apps_legacy_claimable("GoldenGate", "Tahoe",
                                        "GoldenGate"));
    assert(!hidden_apps_legacy_claimable("GoldenGate", "Tahoe",
                                         "Tahoe"));

    // Copy only into a VM with no per-VM list yet, only while the
    // legacy file exists and is claimable by this VM.
    assert(hidden_apps_should_migrate(false, true, "", "", "Tahoe"));
    assert(hidden_apps_should_migrate(false, true, "Tahoe", "",
                                      "Tahoe"));
    assert(hidden_apps_should_migrate(false, true, "", "Tahoe",
                                      "Tahoe"));
    assert(!hidden_apps_should_migrate(true, true, "", "", "Tahoe"));
    assert(!hidden_apps_should_migrate(false, false, "", "", "Tahoe"));
    assert(!hidden_apps_should_migrate(false, true, "Tahoe", "",
                                       "GoldenGate"));
    assert(!hidden_apps_should_migrate(false, true, "", "Tahoe",
                                       "GoldenGate"));
    assert(!hidden_apps_should_migrate(false, true, "", "",
                                       "..\\evil"));

    // VM deletion: the legacy file goes only with its owner --
    // the recorded claim, or (unclaimed) the legacy app-library
    // owner, the pre-item-69 condition.
    assert(hidden_apps_legacy_removable("Tahoe", "GoldenGate",
                                        "Tahoe"));
    assert(!hidden_apps_legacy_removable("Tahoe", "GoldenGate",
                                         "GoldenGate"));
    assert(hidden_apps_legacy_removable("", "Tahoe", "Tahoe"));
    assert(!hidden_apps_legacy_removable("", "Tahoe", "GoldenGate"));
    assert(!hidden_apps_legacy_removable("", "", "Tahoe"));
    assert(!hidden_apps_legacy_removable("Tahoe", "Tahoe",
                                         "..\\evil"));

    // Parity item 273: the scan prune drops hidden entries
    // whose app left macOS (Apple's stay), but an empty scan
    // is no evidence and prunes nothing, and the pruned list
    // counts as saved only when the read-back matches it.
    const std::set<std::string> hidden = {
        "com.apple.Safari", "com.example.Gone",
        "com.example.Still"};
    assert(hidden_apps_pruned(
               hidden, {"com.example.Still"}) ==
           std::set<std::string>({"com.apple.Safari",
                                  "com.example.Still"}));
    assert(hidden_apps_pruned(hidden, {}) == hidden);
    assert(hidden_apps_pruned({}, {"com.example.Still"})
               .empty());
    assert(hidden_apps_prune_persisted(
        {"com.apple.Safari"}, {"com.apple.Safari"}, true));
    assert(hidden_apps_prune_persisted({}, {}, true));
    assert(!hidden_apps_prune_persisted(
        {"com.apple.Safari"}, {}, true));
    assert(!hidden_apps_prune_persisted(
        {"com.apple.Safari"},
        {"com.apple.Safari", "com.example.Gone"}, true));
    assert(!hidden_apps_prune_persisted(
        {"com.apple.Safari"}, {"com.apple.Safari"}, false));
    assert(hidden_apps_prune_log("Tahoe", true).empty());
    assert(hidden_apps_prune_log("Tahoe", false).find(
               "hidden-apps list of Tahoe") !=
           std::string::npos);

    std::cout << "lsm_hidden_apps_tests ok\n";
    return 0;
}
