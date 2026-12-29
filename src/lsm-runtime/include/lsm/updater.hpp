#pragma once
// Updates for the app itself.
//
// Once a day (and when Settings asks) the newest GitHub release is read:
// on Windows that is Long0823-1/WSM-LSM-merge (lsm/updater_release.hpp
// pins the repo path and the WSM-Setup-<version>-x64.exe asset name);
// on Linux the Linux repo, where self-update install is not available.
// Installing an update on Windows downloads the release's
// WSM-Setup-<version>-x64.exe, checks its size and (when GitHub
// publishes one) SHA-256 digest, and runs it silently as an upgrade of
// this installation (/VERYSILENT /UPGRADE=1). There is no winget
// package for WSM-LSM-merge, so `winget` in the state JSON stays false
// (kept for Manager compatibility). The installer replaces program
// files only; the macOS runtime, apps and settings stay. The runtime
// has to be stopped first (the installer refuses otherwise), and the
// Manager is opened again afterwards.
#include <atomic>
#include <cstdint>
#include <mutex>
#include <string>
#include <thread>

namespace lsm::runtime {

// -1, 0 or 1 like strcmp, for dotted versions such as "0.2.4" or "v0.10.1" (non-digits ignored).
int compare_versions(const std::string& a, const std::string& b);

struct UpdateState {
    std::string current;
    std::string latest;          // newest release version, without a leading "v"
    std::string installer_url;   // its WSM-Setup-<version>-x64.exe
    uint64_t installer_size = 0;
    std::string installer_sha256;  // lowercase hex, empty when GitHub has none
    bool available = false;
    bool checking = false;
    bool installing = false;
    bool automatic = false;      // install by itself when an update is found and macOS is stopped
    bool winget = false;         // always false (no winget package); kept for Manager JSON compatibility
    std::string error;
    int64_t checked_at = 0;      // seconds since 1970, 0 = never
};

class Updater {
public:
    explicit Updater(std::string lsm_root);
    ~Updater();

    UpdateState state() const;
    std::string state_json() const;
    void check_async();                       // no-op while a check runs
    // Parity item 277: returns whether the
    // toggle persisted (read back as the
    // next start reads it); the in-memory
    // state follows the persisted state,
    // never an unpersisted request.
    bool set_automatic(bool on);
    // Starts the update in a process of its own (it outlives lsmd, which the installer closes).
    // The runtime must already be stopped.
    bool install(std::string& error);
    // Called periodically by lsmd: checks once a day; with automatic updates on, installs when
    // `runtime_stopped`.
    void tick(bool runtime_stopped);

private:
    void check_now();
    bool detect_winget() const;

    std::string root_;
    mutable std::mutex mu_;
    UpdateState st_;
    std::thread worker_;
    std::atomic<bool> busy_{false};
};

} // namespace lsm::runtime
