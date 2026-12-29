// Parity item 253: internal saves no
// handler answers for (selected-vm,
// import display_mode, display-mode
// rollback, imported-origin marker,
// import-job state) discarded their
// results on both daemons; a failed one
// is now logged naming the VM through
// the shared lines pinned here. Empty
// when the save persisted.
#include "lsm/internal_save_answers.hpp"

#include <cassert>
#include <iostream>

int main() {
    using namespace lsm::runtime;

    assert(selected_vm_persist_log(
               "lsm-default", true)
               .empty());
    assert(selected_vm_persist_log(
               "TahoeFresh", false) ==
           "could not persist selected VM "
           "TahoeFresh; the previously saved "
           "selection returns at the next "
           "daemon start");
    assert(selected_vm_clear_log(
               "TahoeFresh", true)
               .empty());
    assert(selected_vm_clear_log(
               "TahoeFresh", false) ==
           "could not clear the saved "
           "selection of deleted VM "
           "TahoeFresh; recreating that name "
           "could resurrect the old selection");

    assert(imported_display_mode_persist_log(
               "TahoeFresh", "desktop", true)
               .empty());
    assert(imported_display_mode_persist_log(
               "TahoeFresh", "window", false) ==
           "could not persist display mode "
           "window for imported VM TahoeFresh; "
           "the saved mode decides at its "
           "first start");

    assert(display_mode_rollback_log(
               "lsm-default", "window", true)
               .empty());
    assert(display_mode_rollback_log(
               "lsm-default", "desktop", false) ==
           "could not roll the per-VM display "
           "mode of lsm-default back to "
           "desktop; per-VM and global display "
           "mode disagree until the next "
           "successful change");

    assert(imported_origin_mark_log(
               "TahoeFresh", true, "ignored")
               .empty());
    assert(imported_origin_mark_log(
               "TahoeFresh", false, "") ==
           "could not record the imported "
           "origin of TahoeFresh");
    assert(imported_origin_mark_log(
               "TahoeFresh", false,
               "permission denied") ==
           "could not record the imported "
           "origin of TahoeFresh: permission "
           "denied");

    assert(import_job_persist_log(true).empty());
    assert(import_job_persist_log(false) ==
           "could not persist the import job "
           "state; a daemon restart cannot "
           "restore its progress or resume "
           "point");

    // Parity item 254: the env-file and
    // storage-marker secondary records.
    assert(env_file_persist_log("LSM_VM_NAME", true)
               .empty());
    assert(env_file_persist_log("LSM_VM_NAME", false) ==
           "could not persist LSM_VM_NAME in "
           "the env file; the previous value "
           "returns at the next launch through "
           "the wrapper");
    assert(env_file_persist_log("LSM_ROOT", false) ==
           "could not persist LSM_ROOT in the "
           "env file; the previous value "
           "returns at the next launch through "
           "the wrapper");
    assert(storage_marker_persist_log(true).empty());
    assert(storage_marker_persist_log(false) ==
           "could not record the new storage "
           "location in the previous root's "
           "storage-location.txt");

    // Parity item 255: the legacy owner
    // claims/copies, the share tokens and
    // the offline CLI vm delete fixup.
    assert(internal_save_readback_matches(
        "TahoeFresh", "TahoeFresh"));
    assert(!internal_save_readback_matches(
        "TahoeFresh", ""));
    assert(!internal_save_readback_matches(
        "TahoeFresh", "lsm-default"));
    assert(legacy_owner_claim_log(
               "hidden-apps list", "TahoeFresh",
               true)
               .empty());
    assert(legacy_owner_claim_log(
               "hidden-apps list", "TahoeFresh",
               false) ==
           "could not record TahoeFresh as "
           "the owner of the legacy "
           "hidden-apps list; a VM served "
           "later could claim it too");
    assert(legacy_owner_claim_log(
               "saved password", "lsm-default",
               false) ==
           "could not record lsm-default as "
           "the owner of the legacy saved "
           "password; a VM served later "
           "could claim it too");
    assert(legacy_record_copy_log(
               "recent-apps list", "TahoeFresh",
               true)
               .empty());
    assert(legacy_record_copy_log(
               "recent-apps list", "TahoeFresh",
               false) ==
           "could not copy the legacy "
           "recent-apps list to TahoeFresh; "
           "the copy is retried at the next "
           "start of that VM");
    assert(share_token_persist_log(
               "Windows drives", true)
               .empty());
    assert(share_token_persist_log(
               "shared folders of TahoeFresh",
               false) ==
           "could not persist the shared "
           "folders of TahoeFresh share "
           "token; a new token is generated "
           "at the next daemon start and the "
           "guest mount must be re-applied");
    assert(vm_delete_current_fixup_log(
               "TahoeFresh", true)
               .empty());
    assert(vm_delete_current_fixup_log(
               "TahoeFresh", false) ==
           "could not update the saved "
           "current VM after deleting "
           "TahoeFresh; it still names the "
           "deleted VM at the next launch");

    // Parity item 256: shortcut/registry
    // saves and the runtime-ready marker.
    assert(runtime_ready_persist_log(
               "TahoeFresh", true)
               .empty());
    assert(runtime_ready_persist_log(
               "TahoeFresh", false) ==
           "could not record TahoeFresh as "
           "the ready runtime; the "
           "runtime-ready marker and saved "
           "selection are retried at the "
           "next setup finish");
    assert(shell_association_persist_log(
               true, "ignored")
               .empty());
    assert(shell_association_persist_log(
               false, "") ==
           "could not register the shell "
           "associations");
    assert(shell_association_persist_log(
               false,
               "Failed to write HKCU shell "
               "association for .dmg") ==
           "could not register the shell "
           "associations: Failed to write "
           "HKCU shell association for "
           ".dmg");
    assert(manager_shortcut_persist_log(
               "importing TahoeFresh",
               "no free shortcut name on the "
               "desktop") ==
           "could not place the Manager "
           "desktop shortcut after "
           "importing TahoeFresh: no free "
           "shortcut name on the desktop");
    assert(manager_shortcut_persist_log(
               "repairing lsm-default", "") ==
           "could not place the Manager "
           "desktop shortcut after "
           "repairing lsm-default");
    assert(auto_start_registry_persist_log(
               true, true)
               .empty());
    assert(auto_start_registry_persist_log(
               false, true)
               .empty());
    assert(auto_start_registry_persist_log(
               true, false) ==
           "could not register the "
           "auto-start Run value; "
           "automatic startup does not "
           "match the saved setting until "
           "the next daemon start");
    assert(auto_start_registry_persist_log(
               false, false) ==
           "could not remove the "
           "auto-start Run value; "
           "automatic startup does not "
           "match the saved setting until "
           "the next daemon start");

    // Parity item 257: VM-delete cleanup
    // leftovers (records still present
    // after their removal).
    assert(vm_delete_cleanup_leftover_log(
               "TahoeFresh", {})
               .empty());
    assert(vm_delete_cleanup_leftover_log(
               "TahoeFresh", {"", ""})
               .empty());
    assert(vm_delete_cleanup_leftover_log(
               "TahoeFresh",
               {"saved password"}) ==
           "could not remove the saved "
           "password of deleted VM "
           "TahoeFresh; recreating that "
           "name could inherit it");
    // Duplicates collapse, order kept;
    // a label that is a substring of an
    // earlier one is not a duplicate.
    assert(vm_delete_cleanup_leftover_log(
               "lsm-default",
               {"app registry folder",
                "app registry",
                "app registry folder",
                "WebDAV token"}) ==
           "could not remove the app "
           "registry folder, app registry, "
           "WebDAV token of deleted VM "
           "lsm-default; recreating that "
           "name could inherit it");

    // Parity item 258: one-shot marker
    // lifecycle (setup lock, post-setup
    // markers, compact request, hidden
    // apps, icon cache, install
    // checkpoint, password records).
    assert(setup_lock_persist_log("Tahoe", true)
               .empty());
    assert(setup_lock_persist_log("Tahoe", false) ==
           "could not record the setup lock for "
           "Tahoe; other actors are not kept off "
           "the runtime while setup drives it");
    assert(setup_lock_clear_log(true).empty());
    assert(setup_lock_clear_log(false) ==
           "could not clear the setup lock; "
           "starts stay refused as still setting "
           "up until the daemon restarts");
    assert(post_setup_marker_persist_log(
               "setup-cleaned", "Tahoe", true)
               .empty());
    assert(post_setup_marker_persist_log(
               "setup-cleaned", "Tahoe", false) ==
           "could not record the setup-cleaned "
           "marker for Tahoe; post-setup cleanup "
           "repeats at the next start");
    assert(post_setup_marker_persist_log(
               "compact-pending", "Tahoe", false) ==
           "could not record the compact-pending "
           "marker for Tahoe; the freed disk "
           "space is not given back at the next "
           "idle stretch");
    assert(compact_pending_clear_log("Tahoe", true)
               .empty());
    assert(compact_pending_clear_log("Tahoe", false) ==
           "could not clear the compact request "
           "for Tahoe; macOS is shut down and "
           "compacted again at the next idle "
           "stretch");
    assert(compact_last_persist_log(true).empty());
    assert(compact_last_persist_log(false) ==
           "could not record the last compact "
           "result; Settings keeps showing the "
           "previous one");
    assert(hidden_apps_record_log("Tahoe", true)
               .empty());
    assert(hidden_apps_record_log("Tahoe", false) ==
           "could not record the removed app in "
           "the hidden-apps list of Tahoe; the "
           "app scan can bring it back");
    assert(app_icon_cache_clear_log(true).empty());
    assert(app_icon_cache_clear_log(false) ==
           "could not remove the cached icon of "
           "the removed app; the stale icon can "
           "outlive it in the library");
    assert(install_checkpoint_persist_log(
               "Tahoe", true)
               .empty());
    assert(install_checkpoint_persist_log(
               "Tahoe", false) ==
           "could not record the install "
           "checkpoint for Tahoe; a daemon "
           "restart may not resume the launched "
           "installation");
    assert(install_checkpoint_clear_log("Tahoe", true)
               .empty());
    assert(install_checkpoint_clear_log(
               "Tahoe", false) ==
           "could not clear the install "
           "checkpoint for Tahoe; a later setup "
           "can keep resuming a finished "
           "installation");
    assert(password_pending_clear_error(true).empty());
    assert(password_pending_clear_error(false) ==
           "LSM couldn't clear the pending "
           "password record. Check that the LSM "
           "folder is writable, then try again.");
    assert(stale_saved_password_clear_log(
               "Tahoe", {})
               .empty());
    assert(stale_saved_password_clear_log(
               "Tahoe",
               {"saved password",
                "legacy saved-password owner"}) ==
           "could not remove the stale saved "
           "password, legacy saved-password "
           "owner of Tahoe; the Manager can "
           "keep showing a password macOS does "
           "not accept");

    std::cout << "internal save answers ok\n";
    return 0;
}
