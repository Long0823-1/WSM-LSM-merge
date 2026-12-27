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

}  // namespace lsm::runtime
