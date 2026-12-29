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
// Parity item 257: every removal below
// discarded its result, so a record that
// stayed (read-only, locked, a non-empty
// directory) was inherited by a VM
// recreated under the same name -- the
// old app library, shared folders and
// token, or the saved password -- behind
// the deleted success answer with no
// trace. The cleanup now returns the
// labels of the records still present
// after their removal (an unreadable
// existence check proves nothing) and
// the caller logs/warns the shared
// vm_delete_cleanup_leftover_log line;
// answers and success lines are
// unchanged because the VM itself is
// already deleted.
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

inline std::vector<std::string> vm_delete_state_cleanup(
    const std::string& root, const std::string& name,
    const std::vector<std::string>& remaining_sorted) {
    std::vector<std::string> leftovers;
    const auto remove_checked =
        [&](const std::string& label,
            const std::filesystem::path& path) {
            std::error_code dec;
            std::filesystem::remove(path, dec);
            std::error_code xec;
            if (std::filesystem::exists(path, xec) || xec)
                leftovers.push_back(label);
        };
    const auto remove_all_checked =
        [&](const std::string& label,
            const std::filesystem::path& path) {
            std::error_code dec;
            std::filesystem::remove_all(path, dec);
            std::error_code xec;
            if (std::filesystem::exists(path, xec) || xec)
                leftovers.push_back(label);
        };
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
            remove_checked("app icon cache",
                           app_icon_cache_path(root, id, ".ico"));
            remove_checked("app icon cache",
                           app_icon_cache_path(root, id, ".png"));
        }
        remove_checked("app registry",
                       app_registry_path(root, name));
        remove_all_checked(
            "app registry folder",
            std::filesystem::path(root) / "runtime" / "config" /
                "apps" / name);
        const std::string hidden_file = hidden_apps_path(root, name);
        if (!hidden_file.empty())
            remove_checked("hidden apps", hidden_file);
    }
    // Parity item 65: the deleted VM's shared-folder config and
    // WebDAV token go with it (like the Linux daemon), so a VM
    // recreated under the same name cannot inherit its host
    // folders or token.
    for (const std::string& p : shared_folder_cleanup_paths(root, name))
        remove_checked("shared-folder config/token", p);
    // Parity item 66: the deleted VM's identity state goes with
    // it -- its recorded guest account/SSH target (as on Linux),
    // fresh-install state and temporary-CSR state -- so a VM
    // recreated under the same name cannot inherit the account,
    // a stale not-ready phase, or a queued CSR relaxation. The
    // runtime-ready marker goes only when it names the deleted
    // VM (or is a legacy marker for lsm-default).
    for (const std::string& p :
         vm_delete_identity_cleanup_paths(root, name))
        remove_checked("identity state", p);
    remove_guest_ssh_config(root, name);
    {
        GuestSshConfig ssh;
        if (load_guest_ssh_config(root, name, ssh))
            leftovers.push_back("guest SSH config");
    }
    clear_temporary_csr_state(root, name);
    {
        TemporaryCsrState csr;
        if (load_temporary_csr_state(root, name, csr))
            leftovers.push_back("temporary-CSR state");
    }
    if (runtime_ready_marker_removable_on_delete(
            lsm::core::runtime_ready_marker_vm(root), name))
        remove_checked("runtime-ready marker",
                       lsm::core::runtime_ready_marker(root));
    // Parity item 59: the deleted VM's own recent-apps list goes
    // with it; the legacy shared list only when this VM owns it
    // (recorded claim, or the legacy app-library owner), never
    // another VM's.
    {
        const std::string recent_file = recent_apps_path(root, name);
        if (!recent_file.empty())
            remove_checked("recent apps", recent_file);
        if (recent_apps_legacy_removable(
                vm_delete_read_owner_file(
                    legacy_recent_apps_owner_path(root)),
                legacy_app_registry_owner(root), name)) {
            remove_checked("legacy recent apps",
                           legacy_recent_apps_path(root));
            remove_checked("legacy recent-apps owner",
                           legacy_recent_apps_owner_path(root));
        }
    }
    // Parity item 60: the deleted VM's own post-setup cleanup /
    // compact markers go with it; each legacy shared marker only
    // when this VM owns it (recorded claim, or the legacy
    // app-library owner), never another VM's.
    {
        const auto remove_marker =
            [&](const std::string& label,
                const std::string& per_vm_file,
                const std::string& legacy_file,
                const std::string& owner_file) {
                if (!per_vm_file.empty())
                    remove_checked(label, per_vm_file);
                if (post_setup_legacy_removable(
                        vm_delete_read_owner_file(owner_file),
                        legacy_app_registry_owner(root), name)) {
                    remove_checked("legacy " + label, legacy_file);
                    remove_checked("legacy " + label + " owner",
                                   owner_file);
                }
            };
        remove_marker("setup-cleaned marker",
                      setup_cleaned_path(root, name),
                      legacy_setup_cleaned_path(root),
                      legacy_setup_cleaned_owner_path(root));
        remove_marker("compact-pending marker",
                      compact_pending_path(root, name),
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
            remove_checked("saved password", saved);
            remove_checked(
                "pending saved password",
                runtime_password_pending_path(root, name));
        }
        if (runtime_password_legacy_removable(
                legacy_runtime_password_owner(root),
                legacy_app_registry_owner(root), name)) {
            remove_checked("legacy saved password",
                           legacy_runtime_password_path(root));
            remove_checked(
                "legacy pending saved password",
                legacy_runtime_password_pending_path(root));
            remove_checked(
                "legacy saved-password owner",
                legacy_runtime_password_owner_path(root));
        }
    }
    // Parity item 69: the legacy hidden-apps list goes only with
    // its owner -- the recorded claim, or (unclaimed) the legacy
    // app-library owner -- never another VM's.
    if (hidden_apps_legacy_removable(
            vm_delete_read_owner_file(legacy_hidden_apps_owner_path(root)),
            legacy_app_registry_owner(root), name)) {
        remove_checked("legacy hidden apps",
                       legacy_hidden_apps_path(root));
        remove_checked("legacy hidden-apps owner",
                       legacy_hidden_apps_owner_path(root));
    }
    if (legacy_app_registry_owner(root) == name) {
        remove_checked(
            "legacy app library",
            root + "\\runtime\\config\\apps.json");
        remove_checked(
            "legacy app-library owner",
            root + "\\runtime\\config\\apps\\.legacy-owner");
    }
    return leftovers;
}

}  // namespace lsm::runtime
