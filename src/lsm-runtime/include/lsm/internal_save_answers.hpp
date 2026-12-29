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

}  // namespace lsm::runtime
