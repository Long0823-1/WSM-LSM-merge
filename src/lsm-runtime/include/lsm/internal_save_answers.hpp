#pragma once
// Parity item 253: the internal saves no
// handler answers for -- the ones a flow
// performs on its way to some other answer
// -- discarded their results on both
// daemons, unlike the settings handlers
// (items 244/246/248/249/250) and the
// desktop press (item 252). A save that
// never landed then silently reverted at
// the next daemon start with no trace:
//
// - Windows selected-vm: finish_import,
//   the GoldenGate/Tahoe install starts
//   and the vm/delete selection fixups
//   discarded save_selected_vm, and the
//   save itself returned the stream state
//   before close, so a failed flush read
//   as success even where vm/select
//   checked it. The next start served
//   the previously selected (or deleted)
//   VM. Linux keeps the selection in
//   linux-settings.txt, whose save logs
//   internally since item 250.
// - Import display_mode: Windows
//   finish_import and the Linux disk
//   import discarded the per-VM save, so
//   the imported VM could come up in the
//   other mode at first start.
// - Windows display-mode rollback: when
//   the global file failed to persist
//   (item 248), the per-VM rollback save
//   was discarded at both sites, leaving
//   per-VM and global disagreeing behind
//   the 500 already answered.
// - Imported-origin marker:
//   mark_imported_install was discarded
//   in Windows finish_import and both
//   Linux import routes, so the origin
//   record silently stayed unmarked.
// - Import-job state: persist_import_job
//   returned silently on open/rename
//   failure on both daemons, losing the
//   resumable state a daemon restart
//   restores from.
//
// None of these change an answer: the
// flows keep their success bytes and the
// already-answered 500s. A failed
// internal save is logged naming the VM
// (or the job state) through the shared
// lines below; empty when it persisted,
// so callers log only failures.
#include <string>
#include <vector>

namespace lsm::runtime {

inline std::string selected_vm_persist_log(
    const std::string& vm_name, bool persisted) {
    if (persisted) return "";
    return "could not persist selected VM " +
           vm_name +
           "; the previously saved selection "
           "returns at the next daemon start";
}

inline std::string selected_vm_clear_log(
    const std::string& vm_name, bool cleared) {
    if (cleared) return "";
    return "could not clear the saved "
           "selection of deleted VM " +
           vm_name +
           "; recreating that name could "
           "resurrect the old selection";
}

inline std::string
imported_display_mode_persist_log(
    const std::string& vm_name,
    const std::string& mode, bool persisted) {
    if (persisted) return "";
    return "could not persist display mode " +
           mode + " for imported VM " + vm_name +
           "; the saved mode decides at its "
           "first start";
}

inline std::string display_mode_rollback_log(
    const std::string& vm_name,
    const std::string& mode, bool persisted) {
    if (persisted) return "";
    return "could not roll the per-VM "
           "display mode of " +
           vm_name + " back to " + mode +
           "; per-VM and global display mode "
           "disagree until the next successful "
           "change";
}

inline std::string imported_origin_mark_log(
    const std::string& vm_name, bool marked,
    const std::string& error) {
    if (marked) return "";
    return "could not record the imported "
           "origin of " +
           vm_name +
           (error.empty() ? std::string()
                          : ": " + error);
}

inline std::string import_job_persist_log(
    bool persisted) {
    if (persisted) return "";
    return "could not persist the import "
           "job state; a daemon restart "
           "cannot restore its progress or "
           "resume point";
}

// Parity item 254: the rest of the internal
// saves. The Linux env file (LSM_ENV_FILE,
// the isolated-instance wrapper's record of
// LSM_ROOT/LSM_VM_NAME) was rewritten by
// update_env_file with the stream result
// discarded, so a VM select/delete/import
// or storage switch could leave the wrapper
// sourcing the previous VM/root at the next
// launch with no trace; and the storage
// switch's storage-location.txt marker in
// the previous root was written unchecked.
// Both are secondary records (the primary
// selection/root saves are answered or
// logged since items 250/253 and this item),
// so a failure is logged naming the record
// and the answers are unchanged.
inline std::string env_file_persist_log(
    const std::string& key, bool persisted) {
    if (persisted) return "";
    return "could not persist " + key +
           " in the env file; the previous "
           "value returns at the next launch "
           "through the wrapper";
}

inline std::string storage_marker_persist_log(
    bool persisted) {
    if (persisted) return "";
    return "could not record the new "
           "storage location in the previous "
           "root's storage-location.txt";
}

// Parity item 255: the last internal
// saves. The legacy owner claims (the
// hidden-apps / recent-apps lists, the
// setup-cleaned / compact-pending
// markers, the app library's
// .legacy-owner and the saved-password
// owner) were written unchecked, so a
// claim that never landed let a VM
// served later claim the record too
// and inherit another VM's list,
// marker or password -- the exact
// cross-VM leak items 59/60/62/69
// closed -- with no trace; the legacy
// copies beside them were likewise
// discarded. The share tokens (the
// Windows-drives token and the per-VM
// shared-folder token on Windows, the
// WebDAV tokens on Linux) were written
// unchecked, so a token that never
// landed was regenerated at the next
// daemon start and the guest mount
// silently pointed at a dead token.
// And the offline CLI vm delete
// current-VM fixups (the Linux
// settings/env rewrite, the Windows
// selected-vm write/remove) discarded
// their results behind the deleted
// success line, so the saved current
// VM could keep naming the deleted VM
// at the next launch. None of these
// change an answer or a success line:
// a save that did not persist logs
// (daemon) or warns (CLI) naming the
// record and VM through the shared
// lines below. The token value itself
// is never logged.
inline bool internal_save_readback_matches(
    const std::string& expected,
    const std::string& read_back) {
    return read_back == expected;
}

inline std::string legacy_owner_claim_log(
    const std::string& record,
    const std::string& vm_name, bool persisted) {
    if (persisted) return "";
    return "could not record " + vm_name +
           " as the owner of the legacy " +
           record +
           "; a VM served later could claim "
           "it too";
}

inline std::string legacy_record_copy_log(
    const std::string& record,
    const std::string& vm_name, bool copied) {
    if (copied) return "";
    return "could not copy the legacy " +
           record + " to " + vm_name +
           "; the copy is retried at the "
           "next start of that VM";
}

inline std::string share_token_persist_log(
    const std::string& label, bool persisted) {
    if (persisted) return "";
    return "could not persist the " + label +
           " share token; a new token is "
           "generated at the next daemon "
           "start and the guest mount must "
           "be re-applied";
}

inline std::string vm_delete_current_fixup_log(
    const std::string& deleted_vm,
    bool persisted) {
    if (persisted) return "";
    return "could not update the saved "
           "current VM after deleting " +
           deleted_vm +
           "; it still names the deleted VM "
           "at the next launch";
}

// Parity item 256: the remaining
// unchecked writes the item 255 audit
// left -- shortcut/registry saves and
// the runtime-ready marker. The
// provisioner discarded
// mark_runtime_ready, whose marker and
// selected-vm writes returned the
// pre-close stream state, so a finish
// that never landed left no trace (and
// the adopted-VM setup-cleaned marker
// was trusted pre-close before the
// ready marker landed, the ordering
// that keeps post-setup cleanup away
// from an adopted VM's installer
// images). The Windows daemon startup
// discarded the shell-association
// registry writes and the auto-start
// Run value, and the auto-start
// handler trusted the pre-close state
// of its marker file. The Linux
// shortcut writes returned the
// pre-close stream state for a new
// .desktop file, the shell
// registration never checked its
// lsm-open.desktop close and trusted
// the pre-close mimeapps.list state,
// the start-menu shortcut discarded
// its Desktop copy's result (Windows
// requires both copies), and the
// Linux import/repair flows discarded
// the Manager desktop shortcut. The
// writes now close and read back, and
// a failure logs the shared line
// below naming the record; answers,
// success lines and exit codes are
// unchanged.
inline std::string runtime_ready_persist_log(
    const std::string& vm_name, bool persisted) {
    if (persisted) return "";
    return "could not record " + vm_name +
           " as the ready runtime; the "
           "runtime-ready marker and saved "
           "selection are retried at the "
           "next setup finish";
}

inline std::string shell_association_persist_log(
    bool persisted, const std::string& error) {
    if (persisted) return "";
    return "could not register the shell "
           "associations" +
           (error.empty() ? std::string()
                          : ": " + error);
}

inline std::string manager_shortcut_persist_log(
    const std::string& context,
    const std::string& error) {
    return "could not place the Manager "
           "desktop shortcut after " +
           context +
           (error.empty() ? std::string()
                          : ": " + error);
}

inline std::string auto_start_registry_persist_log(
    bool enabled, bool persisted) {
    if (persisted) return "";
    return std::string("could not ") +
           (enabled ? "register" : "remove") +
           " the auto-start Run value; "
           "automatic startup does not "
           "match the saved setting until "
           "the next daemon start";
}

// Parity item 257: the remove side of
// the same audit. Deleting a VM
// discarded every state-cleanup
// removal: the shared Windows cleanup
// (app library/icons, hidden/recent
// apps, shared-folder config and
// token, identity state, guest SSH
// config, temporary-CSR state,
// runtime-ready marker, post-setup
// markers, the saved password and
// the legacy records it owns) and
// the Linux daemon/CLI delete paths
// (app library, guest SSH config,
// shared-folder config, WebDAV
// token, legacy app library,
// fresh-install state) all removed
// with the error_code discarded. A
// removal that never landed -- a
// read-only file, a non-empty
// directory where a file was
// expected, a locked record --
// stayed behind the deleted success
// answer with no trace, and a VM
// recreated under the same name
// inherited it: the old app library,
// shared folders and token, or the
// saved password of a VM the user
// believed deleted. The removals now
// verify the record is gone (an
// unreadable existence check proves
// nothing, like the read-backs
// above) and a leftover logs (daemon)
// or warns (CLI) through the shared
// line below naming the records and
// VM; answers, success lines and
// exit codes are unchanged because
// the VM itself is already deleted.
inline std::string
vm_delete_cleanup_leftover_log(
    const std::string& vm_name,
    const std::vector<std::string>&
        leftovers) {
    std::string records;
    std::vector<std::string> seen;
    for (const std::string& record :
         leftovers) {
        if (record.empty()) continue;
        bool dup = false;
        for (const std::string& s : seen)
            dup = dup || s == record;
        if (dup) continue;
        seen.push_back(record);
        if (!records.empty())
            records += ", ";
        records += record;
    }
    if (records.empty()) return "";
    return "could not remove the " +
           records + " of deleted VM " +
           vm_name +
           "; recreating that name could "
           "inherit it";
}

// Parity item 258: the one-shot marker
// lifecycle the earlier audits left.
// The setup lock write returned nothing
// and its removal was discarded, so
// setup could drive the runtime with no
// marker telling every other actor to
// keep off (or a marker naming this
// daemon could outlive setup and block
// every start until the daemon
// restarted). The post-setup cleanup
// wrote its setup-cleaned and
// compact-pending markers unchecked, so
// the cleanup could repeat at every
// start or the freed disk space was
// never given back. The idle compact
// discarded clearing compact-pending
// (after success, and after giving up)
// and the compact-last note, so a
// leftover request shut macOS down and
// compacted again at the next idle
// stretch -- the give-up path never
// gave up. Apps/remove appended the
// hidden-apps record and removed the
// cached icons unchecked, so the app
// scan could bring a removed app back
// and a stale icon could outlive it.
// The install checkpoint (lsm-installing)
// write and removals were discarded, so
// a restart could redo disk preparation
// or keep resuming a finished install.
// And the saved-password cleanup
// discarded its removals: a pending
// password record that stayed blocked
// every later password change behind
// "another change is in progress", and
// a stale saved password a custom
// account replaced could stay for the
// Manager to show. Writes now close
// and read back, removals verify the
// record is gone, and a failure logs
// (or, for the password reconcile,
// answers) naming the record and VM --
// never a password value. Success
// answers are unchanged.
inline std::string setup_lock_persist_log(
    const std::string& vm_name, bool persisted) {
    if (persisted) return "";
    return "could not record the setup lock for " +
           vm_name +
           "; other actors are not kept off the "
           "runtime while setup drives it";
}

inline std::string setup_lock_clear_log(bool cleared) {
    if (cleared) return "";
    return "could not clear the setup lock; "
           "starts stay refused as still setting "
           "up until the daemon restarts";
}

inline std::string post_setup_marker_persist_log(
    const std::string& record,
    const std::string& vm_name, bool persisted) {
    if (persisted) return "";
    return "could not record the " + record +
           " marker for " + vm_name +
           (record == "compact-pending"
                ? "; the freed disk space is not "
                  "given back at the next idle stretch"
                : "; post-setup cleanup repeats at "
                  "the next start");
}

inline std::string compact_pending_clear_log(
    const std::string& vm_name, bool cleared) {
    if (cleared) return "";
    return "could not clear the compact request "
           "for " +
           vm_name +
           "; macOS is shut down and compacted "
           "again at the next idle stretch";
}

inline std::string compact_last_persist_log(
    bool persisted) {
    if (persisted) return "";
    return "could not record the last compact "
           "result; Settings keeps showing the "
           "previous one";
}

inline std::string hidden_apps_record_log(
    const std::string& vm_name, bool persisted) {
    if (persisted) return "";
    return "could not record the removed app in "
           "the hidden-apps list of " +
           vm_name +
           "; the app scan can bring it back";
}

inline std::string app_icon_cache_clear_log(
    bool cleared) {
    if (cleared) return "";
    return "could not remove the cached icon of "
           "the removed app; the stale icon can "
           "outlive it in the library";
}

inline std::string install_checkpoint_persist_log(
    const std::string& vm_name, bool persisted) {
    if (persisted) return "";
    return "could not record the install "
           "checkpoint for " +
           vm_name +
           "; a daemon restart may not resume "
           "the launched installation";
}

inline std::string install_checkpoint_clear_log(
    const std::string& vm_name, bool cleared) {
    if (cleared) return "";
    return "could not clear the install "
           "checkpoint for " +
           vm_name +
           "; a later setup can keep resuming "
           "a finished installation";
}

inline std::string password_pending_clear_error(
    bool cleared) {
    if (cleared) return "";
    return "LSM couldn't clear the pending "
           "password record. Check that the LSM "
           "folder is writable, then try again.";
}

inline std::string stale_saved_password_clear_log(
    const std::string& vm_name,
    const std::vector<std::string>& leftovers) {
    std::string records;
    for (const std::string& record : leftovers) {
        if (record.empty()) continue;
        if (!records.empty()) records += ", ";
        records += record;
    }
    if (records.empty()) return "";
    return "could not remove the stale " +
           records + " of " + vm_name +
           "; the Manager can keep showing a "
           "password macOS does not accept";
}

}  // namespace lsm::runtime
