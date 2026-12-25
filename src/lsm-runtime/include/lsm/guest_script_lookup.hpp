#pragma once
#include <filesystem>
#include <string>
#include <vector>

namespace lsm::runtime {

// Where the guest provisioning scripts (lsm-stage-installer.sh,
// lsm-offline-setup.sh) are looked up on the host, shared by both
// provisioners so Windows and Linux search the same candidates in
// the same order. An installed payload carries them under
// share/lsm/guest (CMake install DESTINATION share/lsm/guest); a
// source checkout carries them under src/lsm-guest/provision. The
// Windows provisioner used to read only the source-checkout path,
// so a fresh install from an installed/isolated root (no src tree)
// failed with "The installer preparation script is missing"
// (G83, 2026-12-25).
//
// Compatibility names kept on purpose: the script file names stay
// lsm-*.sh, the share/lsm tree stays first (share/wsm is also
// searched), and LSM_FRESH_INSTALL_ASSET_DIR stays accepted next
// to WSM_FRESH_INSTALL_ASSET_DIR.
struct GuestScriptSearch {
    std::string asset_dir;    // resolved *_FRESH_INSTALL_ASSET_DIR, may be empty
    std::filesystem::path exe_dir;
    std::filesystem::path root;
    std::filesystem::path home;         // may be empty
    std::filesystem::path current_path;
};

// LSM_FRESH_INSTALL_ASSET_DIR wins when set and non-empty, else
// WSM_FRESH_INSTALL_ASSET_DIR (Linux accepted both; the shared
// fresh-install payload lookup only knew the LSM name).
inline std::string guest_script_asset_dir(const std::string& lsm_env,
                                          const std::string& wsm_env) {
    return !lsm_env.empty() ? lsm_env : wsm_env;
}

inline std::vector<std::filesystem::path> guest_script_candidates(
        const GuestScriptSearch& s, const std::string& script_name) {
    namespace fs = std::filesystem;
    std::vector<fs::path> cand;
    if (!s.asset_dir.empty())
        cand.push_back(fs::path(s.asset_dir) / "guest" / script_name);
    cand.push_back(s.exe_dir / ".." / "share" / "lsm" / "guest" / script_name);
    cand.push_back(s.exe_dir / ".." / "share" / "wsm" / "guest" / script_name);
    cand.push_back(s.root / "share" / "lsm" / "guest" / script_name);
    cand.push_back(s.root / "share" / "wsm" / "guest" / script_name);
    if (!s.home.empty()) {
        cand.push_back(s.home / ".local" / "share" / "lsm" / "guest" / script_name);
        cand.push_back(s.home / ".local" / "share" / "wsm" / "guest" / script_name);
    }
    cand.push_back(s.root / "src" / "lsm-guest" / "provision" / script_name);
    cand.push_back(s.exe_dir / ".." / ".." / "src" / "lsm-guest" / "provision" / script_name);
    cand.push_back(s.current_path / "src" / "lsm-guest" / "provision" / script_name);
    return cand;
}

// First existing regular file among the candidates, weakly
// canonicalised; empty when none exists.
inline std::filesystem::path find_guest_script(const GuestScriptSearch& s,
                                               const std::string& script_name) {
    namespace fs = std::filesystem;
    for (const auto& c : guest_script_candidates(s, script_name)) {
        std::error_code ec;
        auto n = fs::weakly_canonical(c, ec);
        if (fs::is_regular_file(n, ec)) return n;
    }
    return {};
}

} // namespace lsm::runtime
