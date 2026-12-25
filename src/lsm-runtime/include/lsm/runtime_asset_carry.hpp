#pragma once
#include <filesystem>
#include <vector>

namespace lsm::runtime {

// Runtime-asset carry between WSM roots (parity item 36). Linux
// carries each asset into the destination root as a symlink to the
// canonical source (carry_reims_runtime_assets), so importing a VM
// into a fresh root never duplicates the multi-GB QEMU tree.
// Windows used to copy the whole tree because directory symlinks
// need a privilege there; a directory junction needs none and is
// the Windows counterpart of the Linux symlink, so an absent (or
// empty) destination directory is junctioned to the source instead
// of copied. A destination that already holds files keeps them and
// merges by copying (existing destination entries win, as before),
// and a junction that cannot be created falls back to copying, so
// the carry never does worse than the old copy-only behavior. A
// dangling link at the destination is a broken earlier carry, not
// user data: it is replaced, like Linux replaces a dangling
// symlink.

// What the destination entry currently is.
enum class CarryDestState {
    Absent,        // nothing there
    EmptyDir,      // plain empty directory (junction can replace it)
    NonEmptyDir,   // plain directory with entries (merge, keep wins)
    File,          // regular file (keep when non-empty)
    DanglingLink,  // link whose target is gone (replace)
    Other,         // anything else (leave alone)
};

enum class CarryAction {
    Skip,      // destination entry wins / nothing to do
    LinkDir,   // junction (Windows) / symlink (Linux) the directory
    CopyTree,  // merge-copy the directory tree
    CopyOneFile,  // copy the file
};

inline CarryAction runtime_asset_carry_action(bool src_is_dir,
                                              CarryDestState dst) {
    if (dst == CarryDestState::Other) return CarryAction::Skip;
    if (src_is_dir) {
        switch (dst) {
            case CarryDestState::Absent:
            case CarryDestState::EmptyDir:
            case CarryDestState::DanglingLink:
                return CarryAction::LinkDir;
            case CarryDestState::NonEmptyDir:
                return CarryAction::CopyTree;
            case CarryDestState::File:
            case CarryDestState::Other:
                return CarryAction::Skip;
        }
    }
    // Files are copied (they are small; the trees are the bulk).
    // An existing destination file wins, matching the merge rule.
    if (dst == CarryDestState::File) return CarryAction::Skip;
    if (dst == CarryDestState::NonEmptyDir ||
        dst == CarryDestState::EmptyDir)
        return CarryAction::Skip;
    return CarryAction::CopyOneFile;
}

// Asset paths carried from a complete source root, relative to the
// root. The Windows list mirrors the Linux carry list
// (setup_options_linux.cpp) with .exe names; it also covers every
// location missing_reims_runtime_assets accepts on Windows
// (cache/cargo/bin, runtime/reims-ctl/bin, bin), so a source root
// that passes the completeness check can actually repair a
// destination. Linux keeps its own list in place, unchanged.
inline std::vector<std::filesystem::path> windows_runtime_asset_paths() {
    namespace fs = std::filesystem;
    return {
        fs::path("runtime/reims-ctl/qemu"),
        fs::path("runtime/reims-ctl/prebuilt"),
        fs::path("runtime/reims-ctl/installers"),
        fs::path("runtime/reims-ctl/ambrosia"),
        fs::path("runtime/reims-ctl/install.toml"),
        fs::path("runtime/reims-ctl/bin/reims-ctl.exe"),
        fs::path("runtime/reims-ctl/bin/reims-ctl"),
        fs::path("cache/cargo/bin/reims-ctl"),
        fs::path("cache/cargo/bin/reims-ctl.exe"),
        fs::path("cache/cargo/bin/reims-util"),
        fs::path("cache/cargo/bin/reims-util.exe"),
        fs::path("cache/cargo/bin/reims-restore"),
        fs::path("cache/cargo/bin/reims-restore.exe"),
        fs::path("bin/reims-ctl.exe"),
        fs::path("bin/reims-ctl"),
    };
}

}  // namespace lsm::runtime
