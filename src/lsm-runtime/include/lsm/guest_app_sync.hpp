#pragma once
#include "lsm/app_registry.hpp"
#include <functional>
#include <string>
#include <vector>

namespace lsm::runtime {

// Discover macOS apps in the guest over SSH into the app registry.
// Sync itself creates no shortcuts on either OS; a shortcut is placed
// only when the user asks for that one app. Compiled on Linux and
// Windows (guest_app_sync_linux.cpp carries the platform branches:
// fork/exec vs CreateProcess capture, /dev/null vs NUL known-hosts
// sink, WSM_*-first environment names on Windows).
std::string guest_app_list_remote_command();
std::vector<AppBundleInfo> parse_guest_app_list(const std::string& text);
// Builds a guest-side PNG icon archive (NSWorkspace, so Assets.car and
// CFBundleIconName work as well as .icns) and prints its guest path.
std::string guest_app_icon_archive_remote_command(const std::vector<AppBundleInfo>& apps);
// Safely installs <bundle-id>.png entries from a guest archive into the
// host icon cache and updates icon_path/icon_source on matching apps.
int install_guest_app_icons(const std::string& archive_path,
                            const std::string& cache_dir,
                            std::vector<AppBundleInfo>& apps);
bool sync_guest_apps(AppRegistry& registry, int ssh_port, int& synced,
                     std::string& error);
// Explicit target/key form used by fresh-install provisioning (no env needed).
bool sync_guest_apps(AppRegistry& registry, int ssh_port, const std::string& target,
                     const std::string& key_path, int& synced, std::string& error);

// ---- Daemon app-library endpoints (shared JSON / routing) ----
// POST /api/apps/sync-guest and GET /api/apps/status serve the same
// JSON on both daemons, over the per-VM app libraries
// (config/apps/<vm>.json; the legacy single apps.json is migrated
// to the daemon's current VM, never copied into other VMs). The
// Windows daemon resolves the SSH route exactly like the Windows
// `lsm apps-sync` CLI. No request body is read by either endpoint,
// so no password can be accepted through them.

// Same rule the Linux daemon applies to ?vm= names.
bool apps_sync_valid_vm_name(const std::string& name);
// ?vm= wins over ?name=, as on Linux; fallback when neither is given.
std::string apps_sync_vm_from_query(const std::string& query,
                                    const std::string& fallback);
// GET /api/apps/status body for an already-loaded registry. Byte-
// identical to what the Linux daemon returned before this was shared.
std::string apps_library_status_json(const AppRegistry& registry,
                                     const std::string& vm_name,
                                     bool current, bool guest_connected);
std::string apps_sync_error_json(const std::string& error);
std::string apps_sync_success_json(const std::string& vm_name, int synced,
                                   const std::string& status_json);
// 409 text when no SSH route is configured. Only the guidance differs
// per platform (Repair guest integration / fresh install on Linux,
// WSM_GUEST_SSH_TARGET naming on Windows); the Linux text is byte-
// identical to before.
std::string apps_sync_not_connected_error(const std::string& vm_name);

struct GuestAppsSyncRoute {
    int ssh_port = 2222;
    std::string target;
    std::string key;
};
// SSH route for one VM without the Linux fresh-install backfill: the
// per-VM guest-ssh-<vm>.conf first, then the environment target/key
// (WSM_* first on Windows, LSM_* first on Linux, the other name as
// alias). Port: WSM_SSH_PORT/LSM_SSH_PORT (platform order, default
// 2222), overridden by ssh_port in the VM's vm.toml when valid.
GuestAppsSyncRoute resolve_guest_apps_sync_route(const std::string& root,
                                                 const std::string& vm_name);

using GuestAppsSyncFn = std::function<bool(
    AppRegistry&, int ssh_port, const std::string& target,
    const std::string& key, int& synced, std::string& error)>;
// Per-VM daemon endpoints (the Windows daemon): `registry` is the
// daemon's in-memory library for current_vm; a ?vm= naming another
// VM loads (status) or syncs into (sync-guest) that VM's own
// config/apps/<vm>.json library instead of the current VM's, like
// Linux. The current registry is reloaded from disk so a CLI sync
// shows up, and sync_fn is injectable for tests. Returns the JSON
// body and sets http_code (200/400/409, as on Linux).
std::string apps_library_status_response(AppRegistry& registry,
                                         const std::string& root,
                                         const std::string& query,
                                         const std::string& current_vm,
                                         bool guest_connected,
                                         int& http_code);
std::string apps_sync_guest_response(AppRegistry& registry,
                                     const std::string& root,
                                     const std::string& query,
                                     const std::string& current_vm,
                                     bool guest_connected,
                                     const GuestAppsSyncFn& sync_fn,
                                     int& http_code);

} // namespace lsm::runtime
