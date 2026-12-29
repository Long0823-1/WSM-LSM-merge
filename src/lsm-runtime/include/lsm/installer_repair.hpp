#pragma once
// Missing installer image repair (Parity item 247). A VM created
// by an older build can outlive the shared offline installer
// image: on G83 (2026-12-29) lsm-default was created 2026-12-25,
// its disk never installed (1.5 MiB qcow2), the installer image
// under runtime/reims-ctl/installers was later removed, and
// vm.toml still pointed at it. Setup reused the existing runtime
// definition, booted it, and reims-ctl refused the start
// ("the installer ... is missing"), so Stage 4/10 failed with
// "The macOS installer didn't start" on every retry -- nothing
// in the flow ever re-downloaded the image. The repair: when
// the VM provably never installed (tiny allocated disk, no
// lsm-installing checkpoint, not ready) and its configured
// installer image is gone, fetch the installer again (a
// throwaway create downloads it into the shared installers
// folder) and `reims-ctl insert` it into the existing VM,
// preserving its disk, OpenCore identity and settings. An
// installed disk (large, or ready, or mid-install) never needs
// this: it boots its own Recovery/OS with the installer
// ejected, which is the normal finished state.
#include <cstdint>
#include <string>

namespace lsm::runtime {

// Allocated qcow2 size below which no macOS install can have
// happened: a fresh empty disk is ~1.5 MiB, disk preparation
// alone writes gigabytes. 256 MiB keeps a wide margin both ways.
inline constexpr uint64_t kNeverInstalledDiskBytes =
    256ull * 1024 * 1024;

// The `installer = '...'` / `installer = "..."` value from a
// vm.toml, or empty when the VM has no installer configured.
inline std::string vm_toml_installer_path(const std::string& toml) {
    size_t pos = 0;
    while (pos < toml.size()) {
        const size_t eol = toml.find('\n', pos);
        const std::string line = toml.substr(
            pos, eol == std::string::npos ? std::string::npos
                                          : eol - pos);
        pos = eol == std::string::npos ? toml.size() : eol + 1;
        const size_t b = line.find_first_not_of(" \t\r");
        if (b == std::string::npos) continue;
        if (line.compare(b, 9, "installer") != 0) continue;
        const size_t eq = line.find('=', b + 9);
        if (eq == std::string::npos) continue;
        // Only whitespace may sit between the key and '='.
        if (line.find_first_not_of(" \t", b + 9) != eq) continue;
        const size_t q = line.find_first_not_of(" \t", eq + 1);
        if (q == std::string::npos) continue;
        const char quote = line[q];
        if (quote != '\'' && quote != '"') continue;
        const size_t end = line.find(quote, q + 1);
        if (end == std::string::npos) continue;
        return line.substr(q + 1, end - q - 1);
    }
    return std::string();
}

inline bool installer_repair_needed(uint64_t disk_bytes,
                                    bool installer_configured,
                                    bool installer_exists,
                                    bool runtime_ready,
                                    bool installing_checkpoint) {
    if (runtime_ready || installing_checkpoint) return false;
    if (disk_bytes >= kNeverInstalledDiskBytes) return false;
    // No installer configured on a never-installed disk is the
    // same dead end (booting it can only reach an empty disk).
    return !installer_configured || !installer_exists;
}

}  // namespace lsm::runtime
