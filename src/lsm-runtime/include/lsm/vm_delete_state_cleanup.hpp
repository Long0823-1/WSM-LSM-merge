#pragma once
#include "lsm/app_icon_cache.hpp"
#include "lsm/app_registry.hpp"
#include "lsm/hidden_apps.hpp"
#include "lsm/post_setup_cleanup.hpp"
#include "lsm/recent_apps.hpp"
#include "lsm/runtime_password_paths.hpp"
#include "lsm/runtime_ready.hpp"
#include "lsm/setup_options.hpp"
#include "lsm/shared_folder_cleanup.hpp"
#include "lsm/shell_integration.hpp"
#include "lsm/vm_delete_cleanup.hpp"

#include <filesystem>
#include <fstream>
#include <set>
#include <string>
#include <vector>

namespace lsm::runtime {

// Parity item 78: the full per-VM state cleanup that must run
// when a VM is deleted, shared by the Windows daemon's
// /api/vm/delete and the offline `lsm vm delete` CLI. Before
// this extraction the cleanup lived inline in the daemon only,
// so the CLI (which also never delegated to a running daemon)
// left most of it behind for a same-name VM to inherit: the
// app library and its shortcuts, the shared icon cache entries
// no remaining VM lists (item 58), hidden apps (item 19/69),
// shared-folder config and WebDAV token (item 65), identity
// state and the runtime-ready marker (item 66), recent apps
// (item 59), post-setup cleanup / compact markers (item 60)
// and the saved guest password (item 62). Legacy shared files
// go only with their recorded owner (or, unclaimed, the legacy
// app-library owner), never another VM's.
//
// `remaining_sorted` is every VM folder left after the delete,
// sorted; it decides which shared icon-cache ids and legacy
// shortcuts are still referenced. Daemon-only effects (stopping
// the served VM's WebDAV shares, reloading the served app
// library) stay with the daemon. Linux behaviour/strings are
// unchanged; the Linux delete paths do not call this.

inline std::string vm_delete_read_owner_file(const std::string& path) {
    std::ifstream f(path);
    std::string recorded;
    std::getline(f, recorded);
    while (!recorded.empty() &&
           (recorded.back() == '\r' || recorded.back() == '\n' ||
            recorded.back() == ' '))
        recorded.pop_back();
    return recorded;
}

inline void vm_delete_state_cleanup(
    const std::string& root, const std::string& name,
    const std::vector<std::string>& remaining_sorted) {
    std::error_code dec;
    {
        AppRegistry gone_reg(app_registry_path(root, name));
        gone_reg.load();
        std::set<std::string> kept_ids;
        for (const auto& other : remaining_sorted) {
            AppRegistry other_reg(app_registry_path(root, other));
            other_reg.load();
            for (const auto& a : other_reg.list()) kept_ids.insert(a.id);
        }
        std::vector<std::string> gone_ids;
        for (const auto& a : gone_reg.list()) {
            gone_ids.push_back(a.id);
            remove_app_shortcuts(a.name, a.id, name, !kept_ids.count(a.id));
        }
        // The icon cache is shared by bundle id across VMs
        // (parity item 58): only the ids no remaining VM lists
        // may go.
        for (const std::string& id :
             app_icon_cache_orphan_ids(gone_ids, kept_ids)) {
            std::filesystem::remove(app_icon_cache_path(root, id, ".ico"),
                                    dec);
            std::filesystem::remove(app_icon_cache_path(root, id, ".png"),
                                    dec);
        }
        std::filesystem::remove(app_registry_path(root, name), dec);
        std::filesystem::remove_all(
            std::filesystem::path(root) / "runtime" / "config" / "apps" /
                name,
            dec);
        const std::string hidden_file = hidden_apps_path(root, name);
        if (!hidden_file.empty()) std::filesystem::remove(hidden_file, dec);
    }
    // Parity item 65: the deleted VM's shared-folder config and
    // WebDAV token go with it (like the Linux daemon), so a VM
    // recreated under the same name cannot inherit its host
    // folders or token.
    for (const std::string& p : shared_folder_cleanup_paths(root, name))
        std::filesystem::remove(p, dec);
    // Parity item 66: the deleted VM's identity state goes with
    // it -- its recorded guest account/SSH target (as on Linux),
    // fresh-install state and temporary-CSR state -- so a VM
    // recreated under the same name cannot inherit the account,
    // a stale not-ready phase, or a queued CSR relaxation. The
    // runtime-ready marker goes only when it names the deleted
    // VM (or is a legacy marker for lsm-default).
    for (const std::string& p :
         vm_delete_identity_cleanup_paths(root, name))
        std::filesystem::remove(p, dec);
    remove_guest_ssh_config(root, name);
    clear_temporary_csr_state(root, name);
    if (runtime_ready_marker_removable_on_delete(
            lsm::core::runtime_ready_marker_vm(root), name))
        std::filesystem::remove(lsm::core::runtime_ready_marker(root), dec);
    // Parity item 59: the deleted VM's own recent-apps list goes
    // with it; the legacy shared list only when this VM owns it
    // (recorded claim, or the legacy app-library owner), never
    // another VM's.
    {
        const std::string recent_file = recent_apps_path(root, name);
        if (!recent_file.empty()) std::filesystem::remove(recent_file, dec);
        if (recent_apps_legacy_removable(
                vm_delete_read_owner_file(
                    legacy_recent_apps_owner_path(root)),
                legacy_app_registry_owner(root), name)) {
            std::filesystem::remove(legacy_recent_apps_path(root), dec);
            std::filesystem::remove(legacy_recent_apps_owner_path(root),
                                    dec);
        }
    }
    // Parity item 60: the deleted VM's own post-setup cleanup /
    // compact markers go with it; each legacy shared marker only
    // when this VM owns it (recorded claim, or the legacy
    // app-library owner), never another VM's.
    {
        const auto remove_marker = [&](const std::string& per_vm_file,
                                       const std::string& legacy_file,
                                       const std::string& owner_file) {
            if (!per_vm_file.empty())
                std::filesystem::remove(per_vm_file, dec);
            if (post_setup_legacy_removable(
                    vm_delete_read_owner_file(owner_file),
                    legacy_app_registry_owner(root), name)) {
                std::filesystem::remove(legacy_file, dec);
                std::filesystem::remove(owner_file, dec);
            }
        };
        remove_marker(setup_cleaned_path(root, name),
                      legacy_setup_cleaned_path(root),
                      legacy_setup_cleaned_owner_path(root));
        remove_marker(compact_pending_path(root, name),
                      legacy_compact_pending_path(root),
                      legacy_compact_pending_owner_path(root));
    }
    // Parity item 62: the deleted VM's own saved password (and
    // an interrupted change's pending file) goes with it; the
    // legacy shared files only when this VM owns them (recorded
    // claim, or the legacy app-library owner), never another
    // VM's.
    {
        const std::string saved = runtime_password_path(root, name);
        if (!saved.empty()) {
            std::filesystem::remove(saved, dec);
            std::filesystem::remove(
                runtime_password_pending_path(root, name), dec);
        }
        if (runtime_password_legacy_removable(
                legacy_runtime_password_owner(root),
                legacy_app_registry_owner(root), name)) {
            std::filesystem::remove(legacy_runtime_password_path(root),
                                    dec);
            std::filesystem::remove(
                legacy_runtime_password_pending_path(root), dec);
            std::filesystem::remove(
                legacy_runtime_password_owner_path(root), dec);
        }
    }
    // Parity item 69: the legacy hidden-apps list goes only with
    // its owner -- the recorded claim, or (unclaimed) the legacy
    // app-library owner -- never another VM's.
    if (hidden_apps_legacy_removable(
            vm_delete_read_owner_file(legacy_hidden_apps_owner_path(root)),
            legacy_app_registry_owner(root), name)) {
        std::filesystem::remove(legacy_hidden_apps_path(root), dec);
        std::filesystem::remove(legacy_hidden_apps_owner_path(root), dec);
    }
    if (legacy_app_registry_owner(root) == name) {
        std::filesystem::remove(root + "\\runtime\\config\\apps.json", dec);
        std::filesystem::remove(
            root + "\\runtime\\config\\apps\\.legacy-owner", dec);
    }
}

}  // namespace lsm::runtime
