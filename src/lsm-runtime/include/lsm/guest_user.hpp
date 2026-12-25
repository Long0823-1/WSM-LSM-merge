#pragma once
// Which macOS account LSM logs in to for a VM.
//
// A fresh install creates the account the user chose (FreshInstallSettings)
// and records it in two places, neither of which holds the password:
//   runtime/config/guest-ssh-<vm>.conf   (written when setup finishes)
//   runtime/config/fresh-install-<vm>.state (written before setup starts)
// Older Windows installs used the fixed "lsm" account and recorded
// neither, so "lsm" remains the fallback for them.
//
// Resolution is strictly per-VM: the legacy unscoped guest-ssh.conf is
// honoured only when its vm= field names this VM, and the legacy
// unscoped fresh-install.state is never used (it can belong to another
// VM; see load_or_backfill_guest_ssh_config). Header-only so the
// provisioner, the window streamer and the Manager's runtime-password
// code (which does not link lsm-appman) share one implementation.
#include <cctype>
#include <filesystem>
#include <fstream>
#include <string>

namespace lsm::runtime {

// Safe to interpolate into an ssh target, a /Users/<name> path and a
// console-user comparison: same charset load_or_backfill_guest_ssh_config
// accepts for a recorded account.
inline bool valid_guest_username(const std::string& user) {
    if (user.empty() || user.size() > 64) return false;
    for (unsigned char c : user)
        if (!(std::isalnum(c) || c == '.' || c == '_' || c == '-')) return false;
    return true;
}

namespace guest_user_detail {

inline std::string kv_value(const std::filesystem::path& file, const char* key) {
    std::ifstream f(file);
    if (!f) return {};
    const std::string prefix = std::string(key) + "=";
    std::string line;
    while (std::getline(f, line)) {
        while (!line.empty() && (line.back() == '\r' || line.back() == '\n'))
            line.pop_back();
        if (line.rfind(prefix, 0) == 0) return line.substr(prefix.size());
    }
    return {};
}

// fresh_install_state_path(root, vm) maps a VM name to a safe file name
// the same way; keep the two in step.
inline std::string safe_vm_file_part(const std::string& vm_name) {
    std::string safe;
    for (char c : vm_name)
        safe += (std::isalnum(static_cast<unsigned char>(c)) || c == '.' ||
                 c == '-' || c == '_')
                    ? c
                    : '_';
    return safe;
}

inline std::string user_from_guest_ssh_file(const std::filesystem::path& file,
                                            const std::string& vm_name,
                                            bool vm_field_required) {
    const std::string vm = kv_value(file, "vm");
    if (vm_field_required ? vm != vm_name : (!vm.empty() && vm != vm_name))
        return {};
    const std::string user = kv_value(file, "user");
    if (valid_guest_username(user)) return user;
    const std::string target = kv_value(file, "target");
    const auto at = target.find('@');
    if (at != std::string::npos) {
        const std::string from_target = target.substr(0, at);
        if (valid_guest_username(from_target)) return from_target;
    }
    return {};
}

}  // namespace guest_user_detail

// The recorded account for this VM, or "" when nothing is recorded.
inline std::string recorded_guest_user(const std::string& root,
                                       const std::string& vm_name) {
    namespace fs = std::filesystem;
    if (root.empty() || vm_name.empty() ||
        vm_name.find('/') != std::string::npos ||
        vm_name.find('\\') != std::string::npos || vm_name == "." ||
        vm_name == "..")
        return {};
    const fs::path config = fs::path(root) / "runtime" / "config";
    if (std::string user = guest_user_detail::user_from_guest_ssh_file(
            config / ("guest-ssh-" + vm_name + ".conf"), vm_name, false);
        !user.empty())
        return user;
    if (std::string user = guest_user_detail::user_from_guest_ssh_file(
            config / "guest-ssh.conf", vm_name, true);
        !user.empty())
        return user;
    const fs::path state =
        config / ("fresh-install-" +
                  guest_user_detail::safe_vm_file_part(vm_name) + ".state");
    if (guest_user_detail::kv_value(state, "origin") == "fresh") {
        const std::string user = guest_user_detail::kv_value(state, "username");
        if (valid_guest_username(user)) return user;
    }
    return {};
}

// The account to log in to: the recorded one, else the historical
// fixed Windows runtime account.
inline std::string resolve_guest_user(const std::string& root,
                                      const std::string& vm_name) {
    const std::string user = recorded_guest_user(root, vm_name);
    return user.empty() ? "lsm" : user;
}

}  // namespace lsm::runtime
