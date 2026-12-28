#pragma once
#include <filesystem>
#include <set>
#include <string>
#include <utility>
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
// (G83, 2026-12-25), and a dev build running from
// build/windows/bin/Release inside a checkout (data root
// elsewhere, no share tree) missed the checkout scripts the
// same way at Stage 4/10 (DESKTOP-AQUBLRL, 2026-12-28); the
// exe_dir ancestors are therefore also searched, after every
// explicit installed-payload candidate (parity item 232).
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

namespace guest_script_detail {
inline std::vector<std::filesystem::path> candidates(
        const GuestScriptSearch& s, const std::string& script_name,
        const char* source_subdir) {
    namespace fs = std::filesystem;
    std::vector<fs::path> cand;
    std::set<std::string> seen;
    auto add = [&](fs::path c) {
        // Dedupe on the lexically normalised form so the ancestor
        // walk below does not repeat the explicit candidates.
        std::string key = c.lexically_normal().generic_string();
        if (seen.insert(key).second) cand.push_back(std::move(c));
    };
    if (!s.asset_dir.empty())
        add(fs::path(s.asset_dir) / "guest" / script_name);
    // A payload unpacked beside the exe (share/ next to lsmd.exe,
    // not one level up) is searched before the installed layout.
    add(s.exe_dir / "share" / "lsm" / "guest" / script_name);
    add(s.exe_dir / "share" / "wsm" / "guest" / script_name);
    add(s.exe_dir / ".." / "share" / "lsm" / "guest" / script_name);
    add(s.exe_dir / ".." / "share" / "wsm" / "guest" / script_name);
    add(s.root / "share" / "lsm" / "guest" / script_name);
    add(s.root / "share" / "wsm" / "guest" / script_name);
    if (!s.home.empty()) {
        add(s.home / ".local" / "share" / "lsm" / "guest" / script_name);
        add(s.home / ".local" / "share" / "wsm" / "guest" / script_name);
    }
    add(s.root / "src" / "lsm-guest" / source_subdir / script_name);
    add(s.exe_dir / ".." / ".." / "src" / "lsm-guest" / source_subdir / script_name);
    // Dev-build layout: lsmd runs from deep inside a source
    // checkout (build/windows/bin/Release/lsmd.exe on Windows,
    // build/.../bin on Linux) while the data root is elsewhere
    // (AppData/Local/LSM) and carries no share tree, so none of
    // the candidates above reach the checkout's scripts and a
    // fresh install died at Stage 4/10 with "The installer
    // preparation script is missing" (DESKTOP-AQUBLRL,
    // 2026-12-28). Walk the exe_dir ancestors (bounded, never
    // the filesystem root itself) for an installed share tree or
    // the checkout src tree; installed payloads still win because
    // every explicit candidate above is searched first.
    {
        fs::path anc = s.exe_dir.parent_path();
        for (int depth = 0; depth < 6 && !anc.empty() &&
                            anc != anc.root_path();
             ++depth, anc = anc.parent_path()) {
            add(anc / "share" / "lsm" / "guest" / script_name);
            add(anc / "share" / "wsm" / "guest" / script_name);
            add(anc / "src" / "lsm-guest" / source_subdir / script_name);
        }
    }
    add(s.current_path / "src" / "lsm-guest" / source_subdir / script_name);
    return cand;
}
inline std::filesystem::path first_existing(
        const std::vector<std::filesystem::path>& cand) {
    namespace fs = std::filesystem;
    for (const auto& c : cand) {
        std::error_code ec;
        auto n = fs::weakly_canonical(c, ec);
        if (fs::is_regular_file(n, ec)) return n;
    }
    return {};
}
} // namespace guest_script_detail

inline std::vector<std::filesystem::path> guest_script_candidates(
        const GuestScriptSearch& s, const std::string& script_name) {
    return guest_script_detail::candidates(s, script_name, "provision");
}

// Guest agent scripts (lsm-install.sh, lsm-trim.sh, lsm-shrink.sh;
// parity item 55): the installed payload carries them in the same
// share/lsm/guest tree as the provisioning scripts, but a source
// checkout keeps them under src/lsm-guest/agent, not provision.
// The Windows daemon/streamer/app installer used to read only
// <root>/src/lsm-guest/agent, which an installed payload (data
// root separate from the install folder, no src tree) does not
// have, so app installs failed to copy lsm-install.sh into the
// guest and the trim/shrink cleanup silently never ran.
inline std::vector<std::filesystem::path> guest_agent_script_candidates(
        const GuestScriptSearch& s, const std::string& script_name) {
    return guest_script_detail::candidates(s, script_name, "agent");
}

// First existing regular file among the candidates, weakly
// canonicalised; empty when none exists.
inline std::filesystem::path find_guest_script(const GuestScriptSearch& s,
                                               const std::string& script_name) {
    return guest_script_detail::first_existing(
        guest_script_candidates(s, script_name));
}
inline std::filesystem::path find_guest_agent_script(
        const GuestScriptSearch& s, const std::string& script_name) {
    return guest_script_detail::first_existing(
        guest_agent_script_candidates(s, script_name));
}

// Generic guest asset by relative path (parity item 235, audit
// A2/B-D1): the fresh-install payload's find_asset used its own
// base list with no exe-ancestor walk, so a dev build deep inside a
// checkout (build/windows/bin/Release) found the provisioning
// scripts (item 232) but not the guest-agent payload beside them,
// and the payload silently shipped without an agent. The bases are
// the guest-script ones: the asset dir, the installed share trees
// (beside the exe, one level up, under the root, under the home),
// the checkout src trees, then every exe ancestor's share/src tree
// (bounded, never the filesystem root), then the current path.
// `rel` is appended to each base as-is: share bases take
// "guest/..." / "guest-agent/...", src bases take
// "lsm-guest/..." / "lsm-guest-agent/..."; a rel that does not
// apply to a base simply does not exist there.
inline std::vector<std::filesystem::path> guest_asset_candidates(
        const GuestScriptSearch& s, const std::string& rel) {
    namespace fs = std::filesystem;
    std::vector<fs::path> cand;
    std::set<std::string> seen;
    auto add = [&](fs::path c) {
        std::string key = c.lexically_normal().generic_string();
        if (seen.insert(key).second) cand.push_back(std::move(c));
    };
    if (!s.asset_dir.empty()) add(fs::path(s.asset_dir) / rel);
    add(s.exe_dir / "share" / "lsm" / rel);
    add(s.exe_dir / "share" / "wsm" / rel);
    add(s.exe_dir / ".." / "share" / "lsm" / rel);
    add(s.exe_dir / ".." / "share" / "wsm" / rel);
    add(s.root / "share" / "lsm" / rel);
    add(s.root / "share" / "wsm" / rel);
    if (!s.home.empty()) {
        add(s.home / ".local" / "share" / "lsm" / rel);
        add(s.home / ".local" / "share" / "wsm" / rel);
    }
    add(s.root / "src" / rel);
    add(s.exe_dir / ".." / ".." / "src" / rel);
    {
        fs::path anc = s.exe_dir.parent_path();
        for (int depth = 0; depth < 6 && !anc.empty() &&
                            anc != anc.root_path();
             ++depth, anc = anc.parent_path()) {
            add(anc / "share" / "lsm" / rel);
            add(anc / "share" / "wsm" / rel);
            add(anc / "src" / rel);
        }
    }
    add(s.current_path / "src" / rel);
    return cand;
}
inline std::filesystem::path find_guest_asset(
        const GuestScriptSearch& s, const std::string& rel) {
    return guest_script_detail::first_existing(
        guest_asset_candidates(s, rel));
}

// agent-iso.ps1 candidates (parity item 235, audit B-D2): the CLI
// and the daemon each carried a short fixed list with no ancestor
// walk and no checkout mapping beyond ../scripts, so a dev build
// inside a checkout (build/windows/bin/Release/lsm.exe) reported
// "agent-iso.ps1 is not installed" although scripts/agent-iso.ps1
// was three levels up. Installed layouts win first, then the
// checkout scripts/ folder at every exe ancestor.
inline std::vector<std::filesystem::path> agent_iso_ps1_candidates(
        const GuestScriptSearch& s) {
    namespace fs = std::filesystem;
    std::vector<fs::path> cand;
    std::set<std::string> seen;
    auto add = [&](fs::path c) {
        std::string key = c.lexically_normal().generic_string();
        if (seen.insert(key).second) cand.push_back(std::move(c));
    };
    add(s.exe_dir / "agent-iso.ps1");
    add(s.exe_dir / "share" / "lsm" / "agent-iso.ps1");
    add(s.exe_dir / ".." / "share" / "lsm" / "agent-iso.ps1");
    add(s.exe_dir / ".." / "scripts" / "agent-iso.ps1");
    add(s.root / "share" / "lsm" / "agent-iso.ps1");
    add(s.root / "scripts" / "agent-iso.ps1");
    {
        fs::path anc = s.exe_dir.parent_path();
        for (int depth = 0; depth < 6 && !anc.empty() &&
                            anc != anc.root_path();
             ++depth, anc = anc.parent_path()) {
            add(anc / "share" / "lsm" / "agent-iso.ps1");
            add(anc / "scripts" / "agent-iso.ps1");
        }
    }
    add(s.current_path / "scripts" / "agent-iso.ps1");
    return cand;
}
inline std::filesystem::path find_agent_iso_ps1(
        const GuestScriptSearch& s) {
    return guest_script_detail::first_existing(
        agent_iso_ps1_candidates(s));
}

// Guest-agent payload directories (parity item 235, audit B-D3):
// `lsm guest-agent install` probed a fixed list for a directory
// holding install-in-guest-linux.sh, with no ancestor walk, so the
// same dev-build layout missed the checkout's src/lsm-guest-agent.
// A directory qualifies when it holds the in-guest installer; the
// compiled binaries may sit in its prebuilt/ subfolder (see
// guest_agent_install.hpp's alternate locations).
inline std::vector<std::filesystem::path>
guest_agent_payload_dir_candidates(const GuestScriptSearch& s) {
    namespace fs = std::filesystem;
    std::vector<fs::path> cand;
    std::set<std::string> seen;
    auto add = [&](fs::path c) {
        std::string key = c.lexically_normal().generic_string();
        if (seen.insert(key).second) cand.push_back(std::move(c));
    };
    add(s.exe_dir / "share" / "lsm" / "guest-agent");
    add(s.exe_dir / ".." / "share" / "lsm" / "guest-agent");
    add(s.root / "share" / "lsm" / "guest-agent");
    add(s.root / "src" / "lsm-guest-agent");
    add(s.exe_dir / ".." / ".." / "src" / "lsm-guest-agent");
    {
        fs::path anc = s.exe_dir.parent_path();
        for (int depth = 0; depth < 6 && !anc.empty() &&
                            anc != anc.root_path();
             ++depth, anc = anc.parent_path()) {
            add(anc / "share" / "lsm" / "guest-agent");
            add(anc / "src" / "lsm-guest-agent");
        }
    }
    add(s.current_path / "src" / "lsm-guest-agent");
    if (!s.home.empty())
        add(s.home / ".local" / "share" / "lsm" / "guest-agent");
    return cand;
}
inline std::filesystem::path find_guest_agent_payload_dir(
        const GuestScriptSearch& s) {
    namespace fs = std::filesystem;
    for (const auto& c : guest_agent_payload_dir_candidates(s)) {
        std::error_code ec;
        auto n = fs::weakly_canonical(c, ec);
        if (fs::is_regular_file(n / "install-in-guest-linux.sh", ec))
            return n;
    }
    return {};
}

} // namespace lsm::runtime
