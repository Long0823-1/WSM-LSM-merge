#pragma once
#include "lsm/served_vm.hpp"

#include <set>
#include <string>

namespace lsm::runtime {

// Parity item 69: the hidden-apps list (apps the user took off a
// VM's library, which the app scan/sync must not bring back) has
// been per-VM since item 19 (hidden-apps-<vm>.txt), but the legacy
// shared hidden-apps.txt was copied into whichever VM was served
// without recording an owner -- unlike the legacy app library
// (apps/.legacy-owner) and, since items 59/60/62, the legacy
// recent-apps / cleanup markers / saved password. The legacy file
// stayed in place, so every VM served later that had no per-VM
// list yet copied it too: apps removed from one VM stayed hidden
// in every other VM. The legacy list is now claimed once, by the
// VM served at first start after the upgrade, and recorded in
// .hidden-apps-legacy-owner; when the legacy app library already
// names its owner VM, only that VM may claim the hidden list.
// Pure path/decision arithmetic so both OSes' tests pin it; Linux
// behaviour/strings unchanged.
inline std::string hidden_apps_config_dir(const std::string& root) {
    if (root.empty()) return {};
    return root + "\\runtime\\config";
}

// Empty when the VM name could escape the config directory:
// callers must not read, write or delete through an empty result.
inline std::string hidden_apps_path(const std::string& root,
                                    const std::string& vm_name) {
    if (root.empty() || !served_vm_name_valid(vm_name)) return {};
    return hidden_apps_config_dir(root) + "\\hidden-apps-" + vm_name +
           ".txt";
}

inline std::string legacy_hidden_apps_path(const std::string& root) {
    if (root.empty()) return {};
    return hidden_apps_config_dir(root) + "\\hidden-apps.txt";
}

inline std::string legacy_hidden_apps_owner_path(
    const std::string& root) {
    if (root.empty()) return {};
    return hidden_apps_config_dir(root) +
           "\\.hidden-apps-legacy-owner";
}

// The legacy list may be claimed by the served VM only while no
// other VM is recorded as its owner. Before any claim is recorded,
// a recorded legacy app-library owner is the attribution: the
// hidden list belonged to the same pre-per-VM install, so only
// that VM may claim it. A recorded name that is not this VM --
// valid or not -- means the list was already assigned (or the
// marker is not ours to reinterpret): never inherit it.
inline bool hidden_apps_legacy_claimable(
    const std::string& recorded_owner,
    const std::string& legacy_library_owner,
    const std::string& vm_name) {
    if (!served_vm_name_valid(vm_name)) return false;
    if (!recorded_owner.empty()) return recorded_owner == vm_name;
    if (!legacy_library_owner.empty())
        return legacy_library_owner == vm_name;
    return true;
}

// Copy the legacy list only into a VM that has no per-VM list of
// its own yet; an existing hidden-apps-<vm>.txt is newer truth
// and is never overwritten by the shared file.
inline bool hidden_apps_should_migrate(
    bool per_vm_exists, bool legacy_exists,
    const std::string& recorded_owner,
    const std::string& legacy_library_owner,
    const std::string& vm_name) {
    return !per_vm_exists && legacy_exists &&
           hidden_apps_legacy_claimable(recorded_owner,
                                        legacy_library_owner, vm_name);
}

// Deleting a VM removes the legacy shared file only when that VM
// owns it: the recorded hidden-apps claim, or -- for a legacy
// file no daemon has claimed yet -- the legacy app-library owner
// (the pre-item-69 condition). Deleting any other VM leaves the
// legacy list for its owner.
inline bool hidden_apps_legacy_removable(
    const std::string& recorded_owner,
    const std::string& legacy_library_owner,
    const std::string& deleted_vm) {
    if (!served_vm_name_valid(deleted_vm)) return false;
    if (!recorded_owner.empty()) return recorded_owner == deleted_vm;
    return legacy_library_owner == deleted_vm;
}

// Parity item 273: the app scan prunes hidden entries whose app
// is no longer in macOS, so a later App Store download of the
// same app shows up again (Apple's stay hidden). The prune
// trusted the scan output blindly: the scan command ends in
// "; true", so a guest hiccup that produced no APP lines still
// answered success, present came back empty, and every non-Apple
// hidden entry was dropped -- apps the user took off the library
// returned on the next successful scan. An empty present set is
// no evidence about any app, so it prunes nothing; the next
// round that sees apps prunes then.
inline std::set<std::string> hidden_apps_pruned(
    const std::set<std::string>& hidden,
    const std::set<std::string>& present) {
    if (present.empty()) return hidden;
    std::set<std::string> keep;
    for (const std::string& h : hidden)
        if (h.rfind("com.apple.", 0) == 0 || present.count(h))
            keep.insert(h);
    return keep;
}

// The pruned list counts as saved only when the file read back
// after the write holds exactly the kept entries (items
// 248/252/258): the scan rewrote the file unchecked and swapped
// its in-memory list regardless, so a failed or truncated write
// silently lost hidden entries the file no longer held, or
// diverged from a file that still held them.
inline bool hidden_apps_prune_persisted(
    const std::set<std::string>& keep,
    const std::set<std::string>& read_back, bool read_ok) {
    return read_ok && read_back == keep;
}

inline std::string hidden_apps_prune_log(
    const std::string& vm_name, bool persisted) {
    if (persisted) return "";
    return "could not save the pruned hidden-apps list of " +
           vm_name +
           "; removed apps stay hidden and the prune "
           "retries next scan";
}

}  // namespace lsm::runtime
