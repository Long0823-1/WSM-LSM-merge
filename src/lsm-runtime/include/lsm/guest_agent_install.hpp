#pragma once
// OS-free pieces of `lsm guest-agent install` (parity item 30): the
// SSH route that copies the guest-agent payload into a booted macOS
// and runs its in-guest installer. Linux has had this route; Windows
// only staged the agent ISO, so an imported disk with Remote Login
// enabled still needed the in-guest double-click. The file list, the
// alternate payload locations, and the ssh/scp argv shapes live here
// so both-OS tests pin them and the two CLIs cannot drift apart; the
// process spawning stays in each CLI (ssh/scp on Linux, the Windows
// OpenSSH client ssh.exe/scp.exe on Windows).
//
// Compatibility names kept on purpose: the payload directory
// share/lsm/guest-agent, the in-guest ~/.local/share/lsm/guest-agent,
// the LSM_AGENT volume, and the guest-side script names are shared
// with Linux installs and the guest agent itself.
#include <array>
#include <string>
#include <string_view>
#include <filesystem>
#include <vector>

namespace lsm::runtime {

// Payload files copied into ~/.local/share/lsm/guest-agent in the
// guest, in copy order. Missing files are skipped by the caller
// (hao-embed-toolchain.tar.gz, for example, is not in every payload).
inline const std::array<std::string_view, 16>& guest_agent_install_files() {
    static const std::array<std::string_view, 16> files = {
        "lsm_guest_agent.m", "com.lsm.guestagent.plist",
        "install-in-guest-linux.sh", "lsm-session-policy.sh",
        "lsm-tcc-grant.sh", "lsm-guest-agent", "lsm-guest-agent-legacy",
        "Info.plist", "lsm.png", "lsm-arm64-fixer.sh",
        "lsm-arm64-launcher", "lsm-arm64-preparer.py",
        "lsm-arm64-watcher.py", "lsm_arm64_common.py",
        "install-arm64-preparer.sh", "hao-embed-toolchain.tar.gz"};
    return files;
}

// Files that may live outside the guest-agent payload directory in a
// source checkout (installed layout: share/lsm/guest/; repo layout:
// src/lsm-guest/agent/, src/lsm-guest/arm64/, .../arm64/prebuilt/).
// The caller probes those alternate locations, in that order, when
// the file is absent from the payload directory.
inline bool guest_agent_install_has_alt_locations(std::string_view file) {
    // Every payload file has an alternate home in some layout
    // (parity item 235, audit B-D3): the compiled agent/launcher
    // live in prebuilt/ in a checkout, the scripts in
    // src/lsm-guest/{agent,arm64}, the bundle files in
    // src/lsm-guest-agent itself. The old list covered only the
    // script subset, so a checkout payload dir shipped without
    // lsm-guest-agent (it was in prebuilt/, never probed).
    (void)file;
    return true;
}

// Alternate locations for one payload file relative to the payload
// directory the caller found, in probe order: the directory's own
// prebuilt/, the installed guest/ tree beside it, then the
// checkout trees (src/lsm-guest/agent, src/lsm-guest/arm64 and its
// prebuilt/, src/lsm-guest-agent and its prebuilt/).
inline std::vector<std::filesystem::path>
guest_agent_install_alt_candidates(const std::filesystem::path& dir,
                                   std::string_view file) {
    namespace fs = std::filesystem;
    const std::string f(file);
    return {
        dir / "prebuilt" / f,
        dir / ".." / "guest" / f,
        dir / ".." / "guest-agent" / "prebuilt" / f,
        dir / ".." / "lsm-guest" / "agent" / f,
        dir / ".." / "lsm-guest" / "arm64" / f,
        dir / ".." / "lsm-guest" / "arm64" / "prebuilt" / f,
        dir / ".." / "lsm-guest-agent" / f,
        dir / ".." / "lsm-guest-agent" / "prebuilt" / f,
    };
}

// First non-empty of two environment values, in the caller's
// preference order (WSM_* first on Windows, LSM_* first on Linux;
// both names are accepted on both).
inline std::string guest_agent_env_first(const char* preferred,
                                         const char* fallback) {
    if (preferred && *preferred) return preferred;
    if (fallback && *fallback) return fallback;
    return {};
}

inline std::vector<std::string> guest_agent_mkdir_argv(
    const std::string& ssh_exe, int ssh_port, const std::string& key,
    const std::string& target) {
    std::vector<std::string> argv = {ssh_exe, "-o", "BatchMode=yes", "-o",
                                     "ConnectTimeout=5", "-p",
                                     std::to_string(ssh_port)};
    if (!key.empty()) { argv.push_back("-i"); argv.push_back(key); }
    argv.push_back(target);
    argv.push_back("mkdir -p ~/.local/share/lsm/guest-agent");
    return argv;
}

inline std::vector<std::string> guest_agent_scp_argv(
    const std::string& scp_exe, int ssh_port, const std::string& key,
    const std::string& target, const std::string& local_path) {
    std::vector<std::string> argv = {scp_exe, "-r", "-o", "BatchMode=yes",
                                     "-o", "ConnectTimeout=5", "-P",
                                     std::to_string(ssh_port)};
    if (!key.empty()) { argv.push_back("-i"); argv.push_back(key); }
    argv.push_back(local_path);
    argv.push_back(target + ":.local/share/lsm/guest-agent/");
    return argv;
}

// Interactive: the in-guest installer prompts for the macOS admin
// password over this terminal; it is never accepted on the host.
inline std::vector<std::string> guest_agent_run_argv(
    const std::string& ssh_exe, int ssh_port, const std::string& key,
    const std::string& target) {
    std::vector<std::string> argv = {ssh_exe, "-tt", "-o",
                                     "ConnectTimeout=5", "-p",
                                     std::to_string(ssh_port)};
    if (!key.empty()) { argv.push_back("-i"); argv.push_back(key); }
    argv.push_back(target);
    argv.push_back("sh ~/.local/share/lsm/guest-agent/install-in-guest-linux.sh");
    return argv;
}

}  // namespace lsm::runtime
