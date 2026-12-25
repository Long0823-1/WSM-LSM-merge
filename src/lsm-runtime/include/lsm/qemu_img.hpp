#pragma once
#include <filesystem>
#include <string>
#include <vector>
#ifdef _WIN32
#include "lsm/paths.hpp"
#endif

namespace lsm::runtime {

// Where qemu-img comes from. On Linux it is a system package on
// PATH, and that stays exactly as it was. On Windows there is no
// system qemu-img: the runtime build places qemu-img.exe under
// <root>\runtime\reims-ctl\qemu\current\bin (the path the Windows
// provisioner and RuntimeHost already use, and the candidate
// scripts/goldengate-install.ps1 already searches), but disk
// import/resize and the SMBIOS ESP paths invoked a bare "qemu-img"
// and so only worked when the user happened to have QEMU on PATH.
// The bundled copy is preferred (it matches the QEMU that runs the
// VM); a PATH qemu-img remains the fallback for roots whose runtime
// has not been built yet.
inline std::vector<std::filesystem::path> qemu_img_candidates(
        const std::filesystem::path& root, bool windows) {
    if (root.empty()) return {};
    return {root / "runtime" / "reims-ctl" / "qemu" / "current" / "bin" /
            (windows ? "qemu-img.exe" : "qemu-img")};
}

// First existing bundled candidate, else the bare name for the
// PATH search the process runner already does.
inline std::string resolve_qemu_img(const std::filesystem::path& root,
                                    bool windows) {
    for (const auto& c : qemu_img_candidates(root, windows)) {
        std::error_code ec;
        if (std::filesystem::is_regular_file(c, ec)) return c.string();
    }
    return "qemu-img";
}

// The qemu-img command for this host. Linux: the bare PATH name,
// byte-identical to before. Windows: the bundled runtime copy
// under the resolved WSM root when present.
inline std::string qemu_img_command() {
#ifdef _WIN32
    return resolve_qemu_img(lsm::core::resolve_lsm_root(), true);
#else
    return "qemu-img";
#endif
}

// Disk-import failure when no qemu-img could be started at all.
// The Linux text is unchanged; Windows names both places that were
// searched so the fix (build/repair the runtime) is obvious.
inline std::string qemu_img_missing_message(bool windows,
                                            const std::string& path) {
    if (windows)
        return "qemu-img was not found in the WSM runtime or on PATH; "
               "it is required to import " + path;
    return "qemu-img is not installed; it is required to import " + path;
}

} // namespace lsm::runtime
