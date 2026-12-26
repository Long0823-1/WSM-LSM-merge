#pragma once
#include "lsm/served_vm.hpp"

#include <string>

namespace lsm::runtime {

// Parity item 59: the Windows WindowMode streamer's recent-apps
// list (written when an app launches in the served VM, read back
// to prewarm that VM's recent apps in the guest) was one file
// shared by every VM, <root>\runtime\config\recent-apps.txt, so
// serving another VM prewarmed the previous VM's recent apps in
// its guest. The app library and hidden-apps list are already
// per-VM (item 19); recent apps now are too:
// recent-apps-<vm>.txt for the streamer's pinned served VM
// (item 52). The legacy shared file is copied once to the VM
// served at first start after the upgrade -- the same copy
// hidden-apps used -- and that VM is recorded in
// .recent-apps-legacy-owner, so a VM served later (whose own
// recent-apps-<vm>.txt does not exist yet) never inherits the
// legacy list, and deleting the recorded owner removes the
// legacy file with it. Pure path/decision arithmetic so both
// OSes' tests pin it; Linux behaviour/strings unchanged.
inline std::string recent_apps_config_dir(const std::string& root) {
    if (root.empty()) return {};
    return root + "\\runtime\\config";
}

// Empty when the VM name could escape the config directory:
// callers must not read, write or delete through an empty result.
inline std::string recent_apps_path(const std::string& root,
                                    const std::string& vm_name) {
    if (root.empty() || !served_vm_name_valid(vm_name)) return {};
    return recent_apps_config_dir(root) + "\\recent-apps-" + vm_name +
           ".txt";
}

inline std::string legacy_recent_apps_path(const std::string& root) {
    if (root.empty()) return {};
    return recent_apps_config_dir(root) + "\\recent-apps.txt";
}

inline std::string legacy_recent_apps_owner_path(
    const std::string& root) {
    if (root.empty()) return {};
    return recent_apps_config_dir(root) +
           "\\.recent-apps-legacy-owner";
}

// The legacy list may be claimed by the served VM only while no
// other VM is recorded as its owner. A recorded name that is not
// this VM -- valid or not -- means the list was already assigned
// (or the marker is not ours to reinterpret): never inherit it.
inline bool recent_apps_legacy_claimable(
    const std::string& recorded_owner, const std::string& vm_name) {
    if (!served_vm_name_valid(vm_name)) return false;
    return recorded_owner.empty() || recorded_owner == vm_name;
}

// Copy the legacy list only into a VM that has no per-VM list of
// its own yet; an existing recent-apps-<vm>.txt is newer truth
// and is never overwritten by the shared file.
inline bool recent_apps_should_migrate(bool per_vm_exists,
                                       bool legacy_exists,
                                       const std::string& recorded_owner,
                                       const std::string& vm_name) {
    return !per_vm_exists && legacy_exists &&
           recent_apps_legacy_claimable(recorded_owner, vm_name);
}

// Deleting a VM removes the legacy shared file only when that VM
// owns it: the recorded recent-apps owner, or -- for a legacy
// file no daemon has claimed yet -- the legacy app-library owner,
// the same condition that already removes legacy hidden-apps.txt
// (item 19). Deleting any other VM leaves the legacy list for
// its owner.
inline bool recent_apps_legacy_removable(
    const std::string& recorded_owner,
    const std::string& legacy_library_owner,
    const std::string& deleted_vm) {
    if (!served_vm_name_valid(deleted_vm)) return false;
    if (!recorded_owner.empty()) return recorded_owner == deleted_vm;
    return legacy_library_owner == deleted_vm;
}

}  // namespace lsm::runtime
