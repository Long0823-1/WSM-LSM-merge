#pragma once
// Parity item 203: the Windows-only CLI commands
// `lsm relink-shortcuts`, `lsm qmp-dump <file>` and
// `lsm snap-manager <file>` claimed success (exit 0) for
// work that did not happen, where every other Windows CLI
// command -- app-shortcut, register-shell, desktop-shortcut,
// qmp-status, qmp-type, bench, compositor-verify,
// audio-verify, and qmp-reset-hold since parity item 200 --
// exits 1 on failure, the contract the Linux CLI follows
// throughout. relink-shortcuts printed "FAILED  <app>" for
// each shortcut it could not recreate and still returned 0,
// so an upgrade script could not tell a relink that linked
// nothing from one that linked everything. qmp-dump and
// snap-manager wrote their output file through an unchecked
// std::ofstream and printed their success line with exit 0
// even when the path was unwritable and no file was created;
// snap-manager also discarded every GDI result (device
// contexts, bitmap, BitBlt, GetDIBits) and sized its pixel
// buffer from unchecked window geometry. The exit/write
// arithmetic lives here so both OSes pin it. Linux
// behaviour/strings unchanged (no Linux counterpart).
#include <cstddef>
#include <fstream>
#include <initializer_list>
#include <string>
#include <utility>

namespace lsm::runtime {

// relink-shortcuts recreates every registered app's
// shortcut; the per-app linked/FAILED lines are unchanged,
// but any FAILED makes the run a failure (exit 1). An empty
// registry linked nothing and failed nothing: exit 0.
inline int relink_shortcuts_exit_code(int failed) {
    return failed == 0 ? 0 : 1;
}

// Checked binary write of one or more chunks: the file must
// open, every chunk must write, and the final flush must
// succeed. An unwritable path (missing folder, a directory,
// a full disk) is false, never a success line over a file
// that was not created.
inline bool cli_write_binary_file(
    const std::string& path,
    std::initializer_list<std::pair<const void*, std::size_t>>
        chunks) {
    std::ofstream f(path, std::ios::binary | std::ios::trunc);
    if (!f) return false;
    for (const auto& chunk : chunks) {
        if (chunk.second == 0) continue;
        f.write(static_cast<const char*>(chunk.first),
                static_cast<std::streamsize>(chunk.second));
        if (!f) return false;
    }
    f.flush();
    return static_cast<bool>(f);
}

// The refusal both file-writing commands answer instead of
// their success line, naming the path that could not be
// written. `what` is the command's existing failure prefix
// ("QMP screendump failed", "WSM window capture failed").
inline std::string cli_output_write_failure_message(
    const std::string& what, const std::string& path) {
    return what + ": could not write " + path + "\n";
}

// snap-manager sizes its pixel buffer from the Manager
// window's geometry; a minimized/degenerate rect must be
// refused before that arithmetic, not wrapped into a huge
// allocation.
inline bool snap_manager_geometry_ok(int width, int height) {
    return width > 0 && height > 0;
}

// The capture itself: BitBlt must have copied and GetDIBits
// must have returned every scan line. Anything less is a
// failed capture (exit 1), not a BMP of uninitialised
// pixels under a "WxH" success line.
inline bool snap_manager_capture_ok(int height, bool bitblt_ok,
                                    int dibits_lines) {
    return bitblt_ok && dibits_lines == height;
}

// Parity item 229: `lsm hide-runtime-windows`, the last
// Windows-only command item 203 missed, counted every QEMU
// window it visited as hidden and exited 0 without checking
// a single Win32 result: a failed process snapshot read as
// "Hidden 0 runtime window(s) across 0 runtime process(es)",
// and a window whose style write or off-screen move failed
// -- still visible on the desktop -- was counted hidden.
// The daemon's own 400 ms parking loop retries, so only the
// one-shot CLI answer was false. A window counts hidden
// only when its class was read (so the IME skip is known,
// not assumed), its extended style was read and written,
// its rect was read, and the move went through; the caller
// resolves the Get/SetWindowLongPtrW zero-return ambiguity
// through GetLastError before passing the bools. A window
// that no longer exists (ERROR_INVALID_WINDOW_HANDLE) is
// neither hidden nor failed: nothing is left visible, and a
// QEMU window closing mid-enumeration must not fail a run
// that parked everything still standing. No runtime process
// at all is the honest "Hidden 0 ... across 0" success.
enum class HideRuntimeWindowOutcome { Hidden, Failed, Gone };

inline HideRuntimeWindowOutcome hide_runtime_window_outcome(
    bool class_read, bool style_read, bool style_written,
    bool rect_read, bool moved, bool window_gone) {
    if (class_read && style_read && style_written &&
        rect_read && moved)
        return HideRuntimeWindowOutcome::Hidden;
    return window_gone ? HideRuntimeWindowOutcome::Gone
                       : HideRuntimeWindowOutcome::Failed;
}

struct HideRuntimeWindowsResult {
    bool processes_enumerated = false;
    bool windows_enumerated = false;
    int hidden = 0;
    int failed = 0;
};

inline void hide_runtime_windows_record(
    HideRuntimeWindowsResult& result,
    HideRuntimeWindowOutcome outcome) {
    if (outcome == HideRuntimeWindowOutcome::Hidden)
        ++result.hidden;
    else if (outcome == HideRuntimeWindowOutcome::Failed)
        ++result.failed;
}

// Exit 0 only when both enumerations completed and every
// runtime window still standing was parked.
inline int hide_runtime_windows_exit_code(
    const HideRuntimeWindowsResult& result) {
    return result.processes_enumerated &&
                   result.windows_enumerated &&
                   result.failed == 0
               ? 0
               : 1;
}

// The refusal printed instead of (process enumeration) or
// after (the rest) the unchanged "Hidden N ..." summary
// line; empty when the run succeeded.
inline std::string hide_runtime_windows_failure_message(
    const HideRuntimeWindowsResult& result) {
    std::string message;
    if (!result.processes_enumerated)
        message +=
            "Error: could not enumerate runtime "
            "processes.\n";
    else if (!result.windows_enumerated)
        message +=
            "Error: could not enumerate runtime "
            "windows.\n";
    if (result.failed > 0)
        message += "Error: " +
                   std::to_string(result.failed) +
                   " runtime window(s) could not be "
                   "hidden.\n";
    return message;
}

}  // namespace lsm::runtime
