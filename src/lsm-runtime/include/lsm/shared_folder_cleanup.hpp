#pragma once
#include "lsm/served_vm.hpp"

#include <string>
#include <vector>

namespace lsm::runtime {

// Parity item 65: deleting a VM on Windows left that VM's
// shared-folder state behind. The per-VM config
// (runtime\config\shared-folders-<vm>.conf, item 22) and its
// WebDAV token (runtime\config\webdav-token-<vm>.txt) survived
// both the daemon's /api/vm/delete and `lsm vm delete`, unlike
// the Linux daemon, which removes both and clears the served
// shares. A VM later created under the same name therefore
// silently inherited the deleted VM's host folders and token,
// and when the deleted VM was the one this daemon serves, the
// daemon tick kept re-serving those folders (plus the home
// share) under the old token until restart. The cleanup set and
// the stop-serving decision are pure arithmetic here so both
// OSes' tests pin them; the Windows daemon/CLI apply them,
// Linux behaviour/strings are unchanged.

inline std::string shared_folder_config_dir(const std::string& root) {
    if (root.empty()) return {};
    return root + "\\runtime\\config";
}

// Empty when the VM name could escape the config directory:
// callers must not read, write or delete through an empty result.
inline std::string webdav_token_path(const std::string& root,
                                     const std::string& vm_name) {
    if (root.empty() || !served_vm_name_valid(vm_name)) return {};
    return shared_folder_config_dir(root) + "\\webdav-token-" + vm_name +
           ".txt";
}

// The files that must go with a deleted VM: its shared-folder
// config (same file shared_folders_config_path names) and its
// WebDAV token. Empty for an invalid VM name, so a delete can
// never be aimed outside the config directory.
inline std::vector<std::string> shared_folder_cleanup_paths(
    const std::string& root, const std::string& vm_name) {
    if (root.empty() || !served_vm_name_valid(vm_name)) return {};
    const std::string dir = shared_folder_config_dir(root);
    return {dir + "\\shared-folders-" + vm_name + ".conf",
            dir + "\\webdav-token-" + vm_name + ".txt"};
}

// Serving stops only when the deleted VM is the pinned served
// VM (item 52): another VM's folders are saved-only, so deleting
// it must not disturb the served VM's shares.
inline bool shared_folder_serving_stops(const std::string& deleted_vm,
                                        const std::string& served_vm) {
    return served_vm_name_valid(deleted_vm) && deleted_vm == served_vm;
}

}  // namespace lsm::runtime
