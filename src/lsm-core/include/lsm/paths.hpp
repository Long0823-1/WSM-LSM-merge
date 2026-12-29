#pragma once
#ifdef _WIN32
#include <windows.h>
#include <shlobj.h>
#include <cctype>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>

#include "lsm/root_resolution.hpp"

namespace lsm::core {

// WSM environment override: the WSM_* name wins, the LSM_* name is
// kept only as a compatibility alias for existing installs/scripts.
inline std::string wsm_env(const char* wsm_name, const char* lsm_name) {
    char buf[32768] = {};
    DWORD n = GetEnvironmentVariableA(wsm_name, buf, sizeof(buf));
    if (n > 0 && n < sizeof(buf)) return std::string(buf, n);
    n = GetEnvironmentVariableA(lsm_name, buf, sizeof(buf));
    if (n > 0 && n < sizeof(buf)) return std::string(buf, n);
    return {};
}
// Portable, machine-agnostic WSM path resolver.
// Priority:
//   1. %WSM_ROOT% environment variable (if set; %LSM_ROOT% is a
//      compatibility alias from the Linux build)
//   2. %LOCALAPPDATA%\LSM\root.txt (user-selected storage folder in
//      the WSM Manager; the LSM folder name is kept for compatibility
//      so an existing install's settings keep being found)
//   3. An ancestor of the executable that contains the Manager UI
//      (`src\lsm-manager\index.html` in a source/build tree, or
//      `ui\index.html` in an installed tree)
//   4. %LOCALAPPDATA%\LSM (universal default on any Windows 10/11 PC;
//      legacy folder name, see 2)

// Manager UI directory under a candidate tree root, or "" when the
// tree holds no UI. Require the entry page itself, not just a
// same-named folder, so an unrelated ancestor cannot be mistaken for
// the WSM root.
inline std::string manager_ui_dir_under(const std::filesystem::path& tree_root) {
    namespace fs = std::filesystem;
    std::error_code ec;
    if (fs::is_regular_file(tree_root / "src" / "lsm-manager" / "index.html", ec))
        return (tree_root / "src" / "lsm-manager").string();
    if (fs::is_regular_file(tree_root / "ui" / "index.html", ec))
        return (tree_root / "ui").string();
    return {};
}

// Nearest ancestor of `start` (including `start` itself) that holds
// the Manager UI, or "" when none does. The search must reach the
// tree root from every supported exe location: an installed
// <root>\bin\lsmd.exe is 1 level down, but a build tree puts the exe
// at <root>\build\windows\bin\Release\lsmd.exe (4 levels) or
// <root>\build\ci-windows\bin\Release\lsmd.exe. Stopping one level
// short silently fell back to %LOCALAPPDATA%\LSM, which has no UI,
// so lsmd answered 404 and the Manager window stayed black.
inline std::string find_install_root_from(std::filesystem::path start) {
    for (int up = 0; up < 8; ++up) {
        if (!manager_ui_dir_under(start).empty()) return start.string();
        if (!start.has_parent_path() || start == start.parent_path()) break;
        start = start.parent_path();
    }
    return {};
}

inline std::string resolve_lsm_root() {
    namespace fs = std::filesystem;

    // Resolution order is the shared rule in lsm/root_resolution.hpp
    // (parity item 53); the installed PowerShell entry points mirror
    // it so a direct script run finds the root the daemon serves.
    // 1. Environment variable override
    const std::string env_root = wsm_env("WSM_ROOT", "LSM_ROOT");

    // 2. Persistent user-chosen storage path (%LOCALAPPDATA%\LSM\root.txt)
    char local_app[MAX_PATH] = {};
    std::string recorded_root;
    if (SUCCEEDED(SHGetFolderPathA(nullptr, CSIDL_LOCAL_APPDATA, nullptr, 0, local_app))) {
        fs::path cfg = fs::path(local_app) / "LSM" / "root.txt";
        if (fs::exists(cfg)) {
            std::ifstream f(cfg, std::ios::binary);
            recorded_root = parse_recorded_root(std::string(
                (std::istreambuf_iterator<char>(f)),
                std::istreambuf_iterator<char>()));
        }
    }

    // 3. Portable layout relative to exe (see find_install_root_from).
    std::string install_root;
    char exe_buf[MAX_PATH] = {};
    if (GetModuleFileNameA(nullptr, exe_buf, MAX_PATH) > 0)
        install_root =
            find_install_root_from(fs::path(exe_buf).parent_path());

    // 4. Universal fallback: %LOCALAPPDATA%\LSM
    return resolve_root_from(env_root, recorded_root, install_root,
                             local_app);
}
inline std::string resolve_wsm_root() { return resolve_lsm_root(); }

// Directory holding the WSM Manager web UI (index.html/setup.html).
// The data root and the install/source tree are not always the same
// folder: a user-chosen storage root (root.txt) contains runtime data
// but no UI, while the UI sits beside the executables. Search the root
// first (installed layout: <root>\ui; source layout:
// <root>\src\lsm-manager), then the executable's ancestors, so the
// Manager is served in both cases. Returns the conventional
// <root>\ui when nothing is found, so the caller's 404 names the
// expected location.
inline std::string resolve_manager_ui_dir(const std::string& root) {
    namespace fs = std::filesystem;
    if (std::string ui = manager_ui_dir_under(root); !ui.empty()) return ui;
    char exe_buf[MAX_PATH] = {};
    if (GetModuleFileNameA(nullptr, exe_buf, MAX_PATH) > 0) {
        std::string install_root =
            find_install_root_from(fs::path(exe_buf).parent_path());
        if (!install_root.empty()) return manager_ui_dir_under(install_root);
    }
    return (fs::path(root) / "ui").string();
}

// Windows counterparts of the Linux resolvers in the #else branch below:
// same environment names and validation, so CLI/daemon code and the
// WSL2 agent-iso invocation agree on VM name and Manager port.
inline bool valid_vm_name_windows(const std::string& s) {
    if (s.empty() || s.size() > 63 || s.front() == '-' || s.front() == '.') return false;
    if (s.find("..") != std::string::npos) return false;
    for (unsigned char c : s)
        if (!(std::isalnum(c) || c == '-' || c == '_' || c == '.')) return false;
    return true;
}
inline std::string resolve_vm_name() {
    char buf[128] = {};
    DWORD n = GetEnvironmentVariableA("WSM_VM_NAME", buf, sizeof(buf));
    if (n == 0 || n >= sizeof(buf))
        n = GetEnvironmentVariableA("LSM_VM_NAME", buf, sizeof(buf));
    if (n > 0 && n < sizeof(buf)) {
        std::string s(buf, n);
        return valid_vm_name_windows(s) ? s : std::string("lsm-default");
    }
    // Persisted Manager selection (/api/vm/select). It takes effect on
    // the next daemon/CLI start; a deleted or invalid selection falls
    // back to the compatibility default instead of pointing at nothing.
    namespace fs = std::filesystem;
    const fs::path root = resolve_lsm_root();
    std::ifstream f(root / "runtime" / "config" / "selected-vm");
    std::string s;
    if (std::getline(f, s)) {
        while (!s.empty() && (s.back() == '\r' || s.back() == '\n' || s.back() == ' ' || s.back() == '\t')) s.pop_back();
        size_t first = s.find_first_not_of(" \t");
        if (first != std::string::npos) s = s.substr(first);
        std::error_code ec;
        if (valid_vm_name_windows(s) &&
            fs::is_directory(root / "runtime" / "reims-ctl" / "vms" / s, ec))
            return s;
    }
    return "lsm-default";
}
inline uint16_t resolve_manager_port() {
    char buf[16] = {};
    DWORD n = GetEnvironmentVariableA("WSM_MANAGER_PORT", buf, sizeof(buf));
    if (n == 0 || n >= sizeof(buf))
        n = GetEnvironmentVariableA("LSM_MANAGER_PORT", buf, sizeof(buf));
    if (n == 0 || n >= sizeof(buf)) return 17421;
    char* end = nullptr;
    long v = std::strtol(buf, &end, 10);
    if (!end || *end || v < 1024 || v > 65535) return 17421;
    return static_cast<uint16_t>(v);
}
inline std::string resolve_vm_dir(const std::string& root) {
    return (std::filesystem::path(root) / "runtime" / "reims-ctl" / "vms" /
            resolve_vm_name()).string();
}
inline uint16_t resolve_env_port_windows(const char* wsm_name,
                                         const char* lsm_name,
                                         uint16_t fallback) {
    char buf[16] = {};
    DWORD n = GetEnvironmentVariableA(wsm_name, buf, sizeof(buf));
    if (n == 0 || n >= sizeof(buf))
        n = GetEnvironmentVariableA(lsm_name, buf, sizeof(buf));
    if (n == 0 || n >= sizeof(buf)) return fallback;
    char* end = nullptr;
    long v = std::strtol(buf, &end, 10);
    if (!end || *end || v < 1024 || v > 65535) return fallback;
    return static_cast<uint16_t>(v);
}
inline uint16_t resolve_ssh_port() {
    return resolve_env_port_windows("WSM_SSH_PORT", "LSM_SSH_PORT", 2222);
}
inline uint16_t resolve_agent_port() {
    return resolve_env_port_windows("WSM_AGENT_PORT", "LSM_AGENT_PORT", 4445);
}
inline uint16_t resolve_webdav_port() {
    return resolve_env_port_windows("WSM_WEBDAV_PORT", "LSM_WEBDAV_PORT", 17422);
}

inline bool save_lsm_root(const std::string& new_root) {
    namespace fs = std::filesystem;
    char local_app[MAX_PATH] = {};
    if (FAILED(SHGetFolderPathA(nullptr, CSIDL_LOCAL_APPDATA, nullptr, 0, local_app))) return false;
    fs::path dir = fs::path(local_app) / "LSM";
    std::error_code ec;
    fs::create_directories(dir, ec);
    std::ofstream f(dir / "root.txt", std::ios::trunc);
    if (!f) return false;
    f << new_root << "\n";
    return true;
}

// Auto-tunes guest vCPUs & RAM dynamically for ANY host PC (8 GB / 16 GB / 32 GB / 64 GB+)
inline void compute_recommended_guest_resources(uint32_t& out_vcpus, uint32_t& out_ram_mb) {
    SYSTEM_INFO si{};
    GetSystemInfo(&si);
    uint32_t threads = si.dwNumberOfProcessors;
    out_vcpus = (threads >= 12) ? 6 : (threads >= 8 ? 4 : (threads >= 4 ? 2 : 2));

    MEMORYSTATUSEX ms{};
    ms.dwLength = sizeof(ms);
    uint64_t total_mb = 8192;
    if (GlobalMemoryStatusEx(&ms)) {
        total_mb = ms.ullTotalPhys / (1024ULL * 1024ULL);
    }
    // Use ~33% of host RAM, clamped to [4096 MB, 12288 MB] so Windows never swap-thrashes
    uint64_t target = (total_mb / 3ULL / 1024ULL) * 1024ULL;
    if (target < 4096) target = 4096;
    if (target > 12288) target = 12288;
    out_ram_mb = static_cast<uint32_t>(target);
}

} // namespace lsm::core

#else
#include <cctype>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <string>
#include <thread>
#include <unistd.h>
#include <limits.h>
#include <sys/vfs.h>

namespace lsm::core {
inline std::string linux_home_dir() {
    if (const char* h = std::getenv("HOME"); h && *h) return h;
    return "/tmp";
}
inline std::string linux_xdg_dir(const char* env_name, const char* fallback_suffix) {
    if (const char* v = std::getenv(env_name); v && *v) return v;
    return (std::filesystem::path(linux_home_dir()) / fallback_suffix).string();
}
// LSM_* environment names are primary; WSM_* remain as compatibility
// aliases so existing installs/scripts keep working.
inline const char* env_alias(const char* lsm_name, const char* legacy_name) {
    if (const char* v = std::getenv(lsm_name); v && *v) return v;
    return std::getenv(legacy_name);
}
// Isolation overrides for running a second LSM instance (verification,
// development) beside the default one without touching its VM or ports.
// Invalid values fall back to the defaults rather than reaching reims-ctl.
inline std::string default_vm_name() {
    namespace fs = std::filesystem;
    // Preserve an existing pre-rename VM; new installs use lsm-default.
    for (const char* root_name : {"lsm", "wsm"}) {  // wsm: pre-rename root (compat)
        fs::path vms = fs::path(linux_xdg_dir("XDG_DATA_HOME", ".local/share")) /
                       root_name / "runtime" / "reims-ctl" / "vms";
        std::error_code ec;
        if (fs::exists(vms / "lsm-default" / "disk.qcow2", ec)) return "lsm-default";
        if (fs::exists(vms / "wsm-default" / "disk.qcow2", ec)) return "wsm-default";
    }
    return "lsm-default";
}
inline std::string resolve_vm_name() {
    const char* v = env_alias("LSM_VM_NAME", "WSM_VM_NAME");
    if (!v || !*v) return default_vm_name();
    std::string s = v;
    if (s.size() > 63 || s.front() == '-' || s.front() == '.') return default_vm_name();
    for (unsigned char c : s)
        if (!(std::isalnum(c) || c == '-' || c == '_' || c == '.')) return default_vm_name();
    if (s.find("..") != std::string::npos) return default_vm_name();
    return s;
}
inline uint16_t resolve_env_port(const char* name, uint16_t fallback) {
    // name is the LSM_* primary; the WSM_* spelling is the
    // compatibility alias (this used to rebuild the LSM_* name and
    // pass it as both, so the alias never matched anything).
    std::string legacy_name = std::string("WSM") + (name + 3);
    const char* v = env_alias(name, legacy_name.c_str());
    if (!v || !*v) return fallback;
    char* end = nullptr;
    long p = std::strtol(v, &end, 10);
    if (!end || *end || p < 1024 || p > 65535) return fallback;
    return static_cast<uint16_t>(p);
}
inline uint16_t resolve_ssh_port() { return resolve_env_port("LSM_SSH_PORT", 2222); }
inline uint16_t resolve_agent_port() { return resolve_env_port("LSM_AGENT_PORT", 4445); }
inline uint16_t resolve_manager_port() { return resolve_env_port("LSM_MANAGER_PORT", 17421); }
inline uint16_t resolve_webdav_port() { return resolve_env_port("LSM_WEBDAV_PORT", 17422); }
inline std::string resolve_vm_dir(const std::string& root) {
    return (std::filesystem::path(root) / "runtime" / "reims-ctl" / "vms" /
            resolve_vm_name()).string();
}
inline std::string resolve_lsm_root() {
    namespace fs = std::filesystem;
    if (const char* v = env_alias("LSM_ROOT", "WSM_ROOT"); v && *v) return v;
    for (const char* cfg_name : {"lsm", "wsm"}) {  // wsm: pre-rename config (compat)
        fs::path cfg = fs::path(linux_xdg_dir("XDG_CONFIG_HOME", ".config")) / cfg_name / "root.txt";
        std::ifstream f(cfg); std::string line;
        if (std::getline(f, line)) {
            while (!line.empty() && (line.back()=='\r'||line.back()=='\n'||line.back()==' ')) line.pop_back();
            if (!line.empty()) return line;
        }
    }
    char exe[PATH_MAX]{}; ssize_t n = ::readlink("/proc/self/exe", exe, sizeof(exe)-1);
    if (n > 0) {
        fs::path p = fs::path(std::string(exe, static_cast<size_t>(n))).parent_path();
        for (int up=0; up<5; ++up) {
            if (fs::exists(p/"src"/"lsm-manager") || fs::exists(p/"ui")) return p.string();
            if (!p.has_parent_path() || p==p.parent_path()) break;
            p=p.parent_path();
        }
    }
    fs::path data = fs::path(linux_xdg_dir("XDG_DATA_HOME", ".local/share"));
    // The default root must never land on tmpfs/ramfs (e.g. an
    // XDG_DATA_HOME under /tmp): too small for a VM and wiped on reboot.
    // An explicitly chosen root (env / root.txt above) is honoured and
    // warned about in the Manager instead of silently overridden.
    auto on_tmpfs = [](const fs::path& path) {
        fs::path probe = path; std::error_code ec;
        while (!fs::is_directory(probe, ec)) {
            if (!probe.has_parent_path() || probe.parent_path() == probe) return false;
            probe = probe.parent_path();
        }
        struct statfs sfs {};
        if (::statfs(probe.c_str(), &sfs) != 0) return false;
        unsigned long t = static_cast<unsigned long>(sfs.f_type);
        return t == 0x01021994UL || t == 0x858458f6UL;  // tmpfs / ramfs
    };
    if (on_tmpfs(data)) {
        fs::path home_data = fs::path(linux_home_dir()) / ".local" / "share";
        if (!on_tmpfs(home_data)) data = home_data;
    }
    std::error_code ec;
    if (fs::exists(data / "lsm", ec)) return (data / "lsm").string();
    if (fs::exists(data / "wsm", ec)) return (data / "wsm").string();
    return (data / "lsm").string();
}
inline bool save_lsm_root(const std::string& new_root) {
    namespace fs = std::filesystem; std::error_code ec;
    fs::path dir = fs::path(linux_xdg_dir("XDG_CONFIG_HOME", ".config")) / "lsm";
    fs::create_directories(dir, ec);
    fs::path file = dir / "root.txt";
    std::string old_root;
    { std::ifstream in(file); std::getline(in, old_root); }
    if (!old_root.empty() && old_root != new_root && !fs::exists(dir / "root.txt.bak", ec))
        fs::copy_file(file, dir / "root.txt.bak", ec);
    fs::path tmp = file; tmp += ".tmp-lsm";
    { std::ofstream f(tmp, std::ios::trunc); if (!f) return false;
      f << new_root << "\n"; f.close();
      if (!f) { fs::remove(tmp, ec); return false; } }
    fs::rename(tmp, file, ec);
    if (ec) return false;
    // Parity item 254: prove the record
    // landed -- read it back raw instead of
    // trusting the rename, so a storage
    // switch can refuse before the session
    // moves to a root the next start would
    // not resolve.
    std::ifstream back(file, std::ios::binary);
    if (!back) return false;
    std::string landed((std::istreambuf_iterator<char>(back)),
                       std::istreambuf_iterator<char>());
    return landed == new_root + "\n";
}
inline void compute_recommended_guest_resources(uint32_t& out_vcpus, uint32_t& out_ram_mb) {
    unsigned threads = std::thread::hardware_concurrency(); if (!threads) threads=4;
    out_vcpus = threads>=12?6:(threads>=8?4:2);
    uint64_t total_mb=8192; std::ifstream f("/proc/meminfo"); std::string k; uint64_t kb=0; std::string unit;
    while (f>>k>>kb>>unit) if (k=="MemTotal:") { total_mb=kb/1024; break; }
    uint64_t target=(total_mb/3/1024)*1024; if(target<4096)target=4096; if(target>12288)target=12288;
    out_ram_mb=static_cast<uint32_t>(target);
}
} // namespace lsm::core
#endif
