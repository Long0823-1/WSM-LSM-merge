#pragma once
// Parity item 155: `lsm import` and
// `lsm open` register the app and
// create no shortcut on Linux,
// answering `Imported: ...` plus
// the `No shortcut created` next
// step. Windows created a Start
// Menu shortcut in both commands
// (announced by import, silent in
// open, which also answered
// `Registered & ready to launch`
// and failed as `Open failed`), so
// the same command left a shortcut
// behind on Windows only. The
// success line lives below, shared
// by both CLIs; neither creates a
// shortcut here -- that stays the
// explicit `lsm app-shortcut`
// operation.
// Parity item 152: an offline
// `vm delete` of the current VM
// also answers `Current VM: <next>`
// (or `(none)`) before the deleted
// line on Linux; Windows moved the
// persisted selection silently.
// The was-current decision and that
// line live below, shared by both
// CLIs.
//
// Parity item 151: the result lines
// (and the bench exit code) four CLI
// commands answer with. Linux prints
// the full next-step guidance after
// apps-sync, names the deleted VM's
// size in GiB after an offline
// `vm delete`, answers a failed
// qmp-status with "QMP query failed:"
// and exits 1 from bench when no
// frame was presented. Windows
// dropped the guidance and the size,
// said "QMP AF_UNIX query failed:"
// instead, and exited 0 from bench
// even when nothing was presented,
// so the same command's result line
// (and, for bench, its success claim)
// differed. Both CLIs now answer
// through here; Linux
// behaviour/strings unchanged.
#include <cstdint>
#include <sstream>
#include <string>

namespace lsm::runtime {

// `lsm apps-sync` success line, the
// Linux bytes verbatim.
inline std::string apps_sync_success_message(int synced,
                                             const std::string& vm) {
    return "Synced " + std::to_string(synced) + " macOS apps for " +
           vm +
           ". No shortcuts created; use 'lsm app-shortcut "
           "<bundle-id>' or the Manager context menu for one "
           "app.\n";
}

// `lsm qmp-status` failure line, the
// Linux bytes verbatim.
inline std::string qmp_status_failure_message(
    const std::string& resp) {
    return "QMP query failed: " + resp + "\n";
}

// Offline `lsm vm delete` success
// line, the Linux bytes verbatim:
// the size is the same ostream
// default formatting of
// total_bytes / 1073741824.0 the
// Linux CLI streams.
inline std::string vm_delete_success_message(
    const std::string& name, uint64_t total_bytes) {
    std::ostringstream out;
    out << "Deleted VM '" << name << "' ("
        << (total_bytes / 1073741824.0)
        << " GiB). This cannot be undone.\n";
    return out.str();
}

// `lsm bench` exit code: presenting
// no frame is a failure (1), never a
// success claim. Windows runs a
// full-frame and a dirty-rect pass,
// so either pass presenting nothing
// fails the command.
inline int bench_exit_code(uint64_t frames) {
    return frames ? 0 : 1;
}

// Whether an offline `vm delete`
// removed the current VM, the
// Linux decision verbatim: the
// persisted current/selection names
// the deleted VM, or there is no
// persisted value and the resolved
// current VM (environment or the
// compatibility default) is the
// deleted one. A persisted value
// naming another VM means the
// deleted VM was not current, even
// when the environment resolves to
// it.
inline bool vm_delete_was_current(
    const std::string& persisted_current,
    const std::string& deleted,
    const std::string& resolved_current) {
    return persisted_current == deleted ||
           (persisted_current.empty() &&
            resolved_current == deleted);
}

// The line an offline `vm delete`
// of the current VM prints before
// the deleted line, the Linux
// bytes verbatim: the first
// remaining VM, or `(none)`.
inline std::string vm_delete_current_message(
    const std::string& next) {
    return "Current VM: " +
           (next.empty() ? std::string("(none)") : next) +
           "\n";
}

// `lsm import` / `lsm open` success
// lines, the Linux bytes verbatim:
// no shortcut is created.
inline std::string app_import_success_message(
    const std::string& name, const std::string& id,
    const std::string& arch) {
    return "Imported: " + name + " (" + id + ") [" + arch +
           "]\nNo shortcut created; use 'lsm app-shortcut " +
           id + "' to place one on the desktop.\n";
}

inline int bench_exit_code(uint64_t full_frames,
                           uint64_t dirty_frames) {
    return (full_frames && dirty_frames) ? 0 : 1;
}

}  // namespace lsm::runtime
