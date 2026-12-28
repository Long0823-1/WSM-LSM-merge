#pragma once
// AppInstaller — "drop a Mac app on LSM and it's installed".
//
// Takes any .dmg, .pkg/.mpkg, .zip, .tar(.gz) or .app on Windows and:
//   1. wakes the macOS runtime (boot, or resume when paused),
//   2. copies the file into it over SSH,
//   3. installs it *inside* macOS (lsm-install.sh: hdiutil/ditto/installer), which keeps code
//      signatures, symlinks and extended attributes intact,
//   4. fetches each installed app's icon as Finder renders it and converts it to .ico,
//   5. records the app in the library (no shortcut; parity item 156) and opens it.
// One job runs at a time; status() reports its stage for the UI and the Explorer handler.
#include "lsm/app_install_status.hpp"
#include "lsm/app_registry.hpp"
#include "lsm/runtime_host.hpp"
#include "lsm/window_streamer.hpp"

#include <atomic>
#include <cstdint>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace lsm::runtime {

struct InstallStatus {
    uint64_t job = 0;
    bool running = false;
    bool done = false;
    bool ok = false;
    bool opens = true;               // the app is opened afterwards (false: added quietly)
    int percent = 0;
    std::string stage;               // user-facing, e.g. "Installing CotEditor"
    std::string error;               // user-facing on failure
    std::string file;                // what is being installed
    std::vector<std::string> app_ids, app_names;
};

class AppInstaller {
public:
    AppInstaller(std::string lsm_root, std::string vm_name, RuntimeHost& runtime, WindowStreamer& streamer,
                 AppRegistry& registry, std::mutex& registry_mu);
    ~AppInstaller();

    // Starts installing `path`. Returns the job id, or 0 when another install is running.
    uint64_t start(const std::string& path, bool open_after = true);
    // Adds an app that ships with macOS (e.g. "/Applications/Safari.app") to the library:
    // nothing is copied and no shortcut is made (parity item 156); only its icon is fetched.
    // The outcome distinguishes an invalid guest path from a busy installer (parity item 212);
    // the job id is set only when the outcome is Started.
    AppBuiltinStartResult start_builtin(const std::string& guest_app_path, bool open_after = true);
    InstallStatus status() const;
    bool busy() const { return busy_.load(); }
    std::string status_json() const;

private:
    void run(uint64_t job, std::string path, bool open_after, bool builtin);
    void set(int percent, const std::string& stage);
    void fail(const std::string& error);

    std::string root_;
    std::string vm_name_;  // the VM whose library the job records into
    RuntimeHost& runtime_;
    WindowStreamer& streamer_;
    AppRegistry& registry_;
    std::mutex& registry_mu_;

    mutable std::mutex mu_;
    InstallStatus st_;
    std::atomic<bool> busy_{false};
    std::atomic<uint64_t> next_job_{1};
    std::thread worker_;
};

// Writes a Windows .ico holding one 256x256 PNG (the format Explorer uses for large icons).
bool png_to_ico(const std::string& png_path, const std::string& ico_path);

} // namespace lsm::runtime
