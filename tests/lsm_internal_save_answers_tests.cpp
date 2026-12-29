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

    std::cout << "internal save answers ok\n";
    return 0;
}
