#pragma once
#include <filesystem>
#include <functional>
#include <string>
#include <vector>

namespace lsm::runtime {

// One host folder exposed to one macOS VM over the WSM WebDAV share.
// The guest sees it at ~/Linux/<name> (mount name retained for
// compatibility with existing guest LaunchAgents). Configuration is stored per VM
// (runtime/config/shared-folders-<vm>.conf) so switching VMs never
// mixes another VM's folders into the share.
struct SharedFolder {
  std::string id;        // stable slug, unique within the VM
  std::string name;      // guest-visible folder name under ~/Linux
  std::string host_path; // absolute host path
  bool read_only = false;
  bool exists = false;   // filled in on load/list, not persisted
};

std::string shared_folders_config_path(const std::string& root,
                                       const std::string& vm_name);
std::vector<SharedFolder> load_shared_folders(const std::string& root,
                                              const std::string& vm_name);
bool save_shared_folders(const std::string& root, const std::string& vm_name,
                         const std::vector<SharedFolder>& folders,
                         std::string& error);

// Validates and normalises a user-chosen folder. Rejects relative
// paths, missing/non-directory paths, the filesystem root, and LSM's
// own VM disk folders (sharing a running VM's disk folder back into
// the guest would let macOS corrupt it).
bool validate_shared_folder_path(const std::string& root,
                                 const std::string& path,
                                 std::string& canonical, std::string& error);

// Adds (or updates read_only for) a folder; assigns a unique guest
// name derived from the basename. Returns false with error set.
bool add_shared_folder(std::vector<SharedFolder>& folders,
                       const std::string& root, const std::string& path,
                       bool read_only, SharedFolder& added,
                       std::string& error);
bool remove_shared_folder(std::vector<SharedFolder>& folders,
                          const std::string& id);

// Percent-encoding helpers for the config file (paths may contain
// spaces, tabs, '=' or non-ASCII).
std::string shared_folder_encode(const std::string& value);
std::string shared_folder_decode(const std::string& value);
std::string shared_folders_serialize(const std::vector<SharedFolder>& folders);
std::vector<SharedFolder> shared_folders_parse(const std::string& text);

// Guest-side shell script (run over SSH in the macOS guest) that
// installs/refreshes the login LaunchAgent mounting the WebDAV share
// at ~/Linux and mounts it now. An empty url removes the agent and
// unmounts. The URL carries the per-VM token; it is written only to
// the guest user's own LaunchAgent/script (mode 600).
std::string shared_folder_guest_script(const std::string& guest_url);

// ---- Daemon API (shared by the Linux and Windows daemons) ----
// The JSON below is byte-identical to what the Linux daemon has
// always returned for /api/vm/shared-folders*; the Windows daemon
// serves the same endpoints (config for every VM, serving/mount
// for its single current VM). No password is ever
// read from a request: add/remove/pick carry only a folder path or
// id, exactly as on Linux.
std::string shared_folders_status_json(
    const std::string& vm_name, const std::vector<SharedFolder>& folders,
    bool running, bool mounted);
std::string shared_folders_error_json(const std::string& error);

struct SharedFoldersApiContext {
  std::string root;
  std::string default_vm;
  // Windows daemon: it serves (WebDAV + guest mount) one VM, so a
  // ?name= naming another VM reads/writes that VM's saved config
  // only -- running/mounted stay false and nothing is served into
  // the wrong guest; the folders mount when that VM becomes the
  // daemon's VM. Linux daemon: false (per-VM serving).
  bool single_vm = false;
  std::function<bool(const std::string& vm_name)> vm_exists;
  std::function<bool(const std::string& vm_name)> running;
  std::function<bool(const std::string& vm_name)> mounted;
  // Folder picker for the pick endpoint; empty = user cancelled.
  std::function<std::string()> pick_folder;
  // Called after a successful save: refresh the WebDAV mappings and
  // re-apply the guest mount (async on both daemons).
  std::function<void(const std::string& vm_name, bool running)> on_change;
};

// Handles GET /api/vm/shared-folders and POST .../add|remove|pick.
// Returns the JSON body and sets http_code (200/400/404/405/409/500,
// as on Linux).
std::string shared_folders_api_response(const SharedFoldersApiContext& ctx,
                                        const std::string& method,
                                        const std::string& path,
                                        const std::string& query,
                                        const std::string& body,
                                        int& http_code);

// ---- WebDAV share mapping (Windows server; Linux has its own) ----
// One folder as served under <token>/Linux/<name>. The Windows
// WebDAV server additionally serves the Windows drives under its
// main token; per-VM shared folders get their own token, mirroring
// the Linux server, so one VM's folders never appear in another.
struct SharedFolderMount {
  std::string name;
  std::string host_path;
  bool read_only = false;
};
struct SharedFolderWebDavTarget {
  bool root = false;  // the share list itself (~/Linux)
  bool read_only = false;
  bool litter = false;  // .DS_Store / ._* inside a share
  std::string share_name;
  std::vector<std::string> segs;  // [share_name, sub...]
  std::filesystem::path path;     // host path (empty at the root)
};
// Maps the decoded path after the per-VM token (an optional leading
// "Linux" segment is the mount name and is stripped, as on Linux)
// to a host path inside one of the mounts. Rejects unknown shares,
// "."/".." segments, host-invalid characters, and symlink escapes
// out of the shared folder.
bool shared_folder_webdav_map(const std::vector<SharedFolderMount>& mounts,
                              const std::string& rel,
                              SharedFolderWebDavTarget& target);

} // namespace lsm::runtime
