#pragma once
// Windows host-side construction of the shared guest script search
// (lsm/guest_script_lookup.hpp), so the provisioner, the daemon,
// the WindowMode streamer and the app installer all resolve guest
// scripts from the same candidates in the same order. Each caller
// used to build its own path; the streamer/installer/daemon ones
// named only the source-checkout layout
// (<root>\src\lsm-guest\agent), which an installed payload does
// not have (parity item 55).
#include <windows.h>

#include "lsm/guest_script_lookup.hpp"

#include <cstdlib>
#include <filesystem>
#include <string>

namespace lsm::runtime {

inline GuestScriptSearch guest_script_search_windows(const std::string& root) {
    auto env_or_empty = [](const char* name) {
        const char* v = std::getenv(name);
        return v && *v ? std::string(v) : std::string();
    };
    GuestScriptSearch search;
    search.asset_dir = guest_script_asset_dir(
        env_or_empty("LSM_FRESH_INSTALL_ASSET_DIR"),
        env_or_empty("WSM_FRESH_INSTALL_ASSET_DIR"));
    wchar_t buf[4096]{};
    const DWORD n = GetModuleFileNameW(nullptr, buf, 4096);
    search.exe_dir = n == 0 ? std::filesystem::current_path()
                            : std::filesystem::path(std::wstring(buf, n)).parent_path();
    search.root = root;
    search.home = env_or_empty("USERPROFILE");
    std::error_code ec;
    search.current_path = std::filesystem::current_path(ec);
    return search;
}

// Provisioning script (src/lsm-guest/provision in a checkout);
// empty when no candidate exists.
inline std::filesystem::path find_guest_script_windows(
        const std::string& root, const char* script_name) {
    return find_guest_script(guest_script_search_windows(root), script_name);
}

// Guest agent script (src/lsm-guest/agent in a checkout); empty
// when no candidate exists.
inline std::string find_guest_agent_script_windows(
        const std::string& root, const char* script_name) {
    return find_guest_agent_script(guest_script_search_windows(root),
                                   script_name)
        .string();
}

} // namespace lsm::runtime
