#pragma once

#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#endif

namespace lsm::runtime {

// Parity item 63: while setup drives the runtime, the provisioner
// leaves runtime\config\setup-running behind and every other
// actor (RuntimeHost start/set_resources, the WindowMode streamer,
// the daemon's warm boot, idle pause/shutdown, updater and VM
// deletion) refuses to touch the runtime while that file exists.
// The file used to contain only the word "setup": if the daemon
// was killed or crashed mid-setup, the marker survived with no
// owner to check, so every later start failed forever with
// "macOS is still being set up" and the streamer never connected
// again -- deleting the file by hand was the only recovery.
// Linux has no such marker (its daemon gates on the in-process
// provisioner.busy()), so this is Windows-only state.
//
// The marker now records its owner: the daemon pid, that
// process's creation time (so a recycled pid is not mistaken for
// the owner) and the VM being set up. A marker whose owner is
// gone -- or whose pid now belongs to a process created at a
// different time -- is stale: readers treat it as absent and
// remove it. A legacy marker with no owner (written by an older
// build) cannot be judged that way, so the daemon clears it at
// start only when no other daemon answers on the Manager port;
// a live daemon's setup is never cleared from under it.
// Header-only so the daemon, provisioner, runtime host and
// streamer share one implementation; the pure parse/decision
// arithmetic is pinned by both OSes' tests. Linux
// behaviour/strings unchanged.
inline std::string setup_lock_path(const std::string& root) {
    if (root.empty()) return {};
    return root + "\\runtime\\config\\setup-running";
}

struct SetupLockRecord {
    uint32_t pid = 0;       // 0 = legacy marker, no owner recorded
    uint64_t created = 0;   // owner process creation time, 0 = unknown
    std::string vm;
};

inline std::string setup_lock_content(uint32_t pid, uint64_t created,
                                      const std::string& vm) {
    // First line stays the historical "setup" so anything that
    // only checked the marker's presence keeps working.
    std::string out = "setup\n";
    if (pid) out += "pid=" + std::to_string(pid) + "\n";
    if (created) out += "created=" + std::to_string(created) + "\n";
    if (!vm.empty()) out += "vm=" + vm + "\n";
    return out;
}

inline SetupLockRecord parse_setup_lock(const std::string& content) {
    SetupLockRecord rec;
    size_t pos = 0;
    while (pos < content.size()) {
        size_t end = content.find('\n', pos);
        if (end == std::string::npos) end = content.size();
        std::string line = content.substr(pos, end - pos);
        while (!line.empty() &&
               (line.back() == '\r' || line.back() == ' '))
            line.pop_back();
        pos = end + 1;
        const size_t eq = line.find('=');
        if (eq == std::string::npos) continue;
        const std::string key = line.substr(0, eq);
        const std::string value = line.substr(eq + 1);
        if (key == "vm") {
            rec.vm = value;
            continue;
        }
        if (key != "pid" && key != "created") continue;
        if (value.empty()) continue;
        uint64_t n = 0;
        bool ok = true;
        for (char c : value) {
            if (c < '0' || c > '9') { ok = false; break; }
            n = n * 10 + static_cast<uint64_t>(c - '0');
            if (n > (uint64_t{1} << 62)) { ok = false; break; }
        }
        if (!ok) continue;
        if (key == "pid") {
            if (n && n <= 0xffffffffull) rec.pid = static_cast<uint32_t>(n);
        } else {
            rec.created = n;
        }
    }
    return rec;
}

// What the OS says about the recorded owner right now.
enum class SetupLockOwner {
    Alive,       // same process (creation time matches when known)
    Recycled,    // pid exists but is a different, later process
    Dead,        // no such process, or it has exited
    Unknown,     // cannot tell (access denied): assume alive
};

// A marker is stale only when it names an owner that is provably
// gone. A legacy marker (no owner) is never stale on its own --
// it might be a live older daemon's setup -- and an owner we
// cannot inspect is assumed alive.
inline bool setup_lock_stale(const SetupLockRecord& rec,
                             SetupLockOwner owner) {
    if (!rec.pid) return false;
    return owner == SetupLockOwner::Dead ||
           owner == SetupLockOwner::Recycled;
}

// A legacy ownerless marker may be cleared at daemon start only
// when no other daemon is live to own it.
inline bool setup_lock_legacy_clearable(const SetupLockRecord& rec,
                                        bool other_daemon_live) {
    return !rec.pid && !other_daemon_live;
}

inline bool read_setup_lock(const std::string& root,
                            SetupLockRecord& rec) {
    const std::string path = setup_lock_path(root);
    if (path.empty()) return false;
    std::ifstream f(path, std::ios::binary);
    if (!f) return false;
    const std::string content((std::istreambuf_iterator<char>(f)),
                              std::istreambuf_iterator<char>());
    rec = parse_setup_lock(content);
    return true;
}

#ifdef _WIN32
inline uint64_t process_created_ticks(HANDLE process) {
    FILETIME created{}, exited{}, kernel{}, user{};
    if (!GetProcessTimes(process, &created, &exited, &kernel, &user))
        return 0;
    return (static_cast<uint64_t>(created.dwHighDateTime) << 32) |
           created.dwLowDateTime;
}

inline SetupLockOwner setup_lock_owner_state(const SetupLockRecord& rec) {
    if (!rec.pid) return SetupLockOwner::Unknown;
    if (rec.pid == GetCurrentProcessId()) return SetupLockOwner::Alive;
    HANDLE process = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION,
                                 FALSE, rec.pid);
    if (!process) {
        return GetLastError() == ERROR_ACCESS_DENIED
                   ? SetupLockOwner::Unknown
                   : SetupLockOwner::Dead;
    }
    DWORD code = 0;
    SetupLockOwner state = SetupLockOwner::Unknown;
    if (GetExitCodeProcess(process, &code)) {
        if (code != STILL_ACTIVE) {
            state = SetupLockOwner::Dead;
        } else if (rec.created) {
            const uint64_t created = process_created_ticks(process);
            state = !created || created == rec.created
                        ? SetupLockOwner::Alive
                        : SetupLockOwner::Recycled;
        } else {
            state = SetupLockOwner::Alive;
        }
    }
    CloseHandle(process);
    return state;
}
#else
inline SetupLockOwner setup_lock_owner_state(const SetupLockRecord&) {
    return SetupLockOwner::Unknown;
}
#endif

// True while setup really is driving the runtime. A marker left
// by a dead owner is removed here so one crash cannot block
// every later start.
inline bool setup_lock_active(const std::string& root) {
    SetupLockRecord rec;
    if (!read_setup_lock(root, rec)) return false;
    if (setup_lock_stale(rec, setup_lock_owner_state(rec))) {
        std::error_code ec;
        std::filesystem::remove(setup_lock_path(root), ec);
        return false;
    }
    return true;
}

// Daemon-start sweep: remove a stale owner marker, or a legacy
// ownerless marker when no other daemon is live. Returns true
// when a marker was removed.
inline bool clear_stale_setup_lock(const std::string& root,
                                   bool other_daemon_live) {
    SetupLockRecord rec;
    if (!read_setup_lock(root, rec)) return false;
    if (!setup_lock_stale(rec, setup_lock_owner_state(rec)) &&
        !setup_lock_legacy_clearable(rec, other_daemon_live))
        return false;
    std::error_code ec;
    std::filesystem::remove(setup_lock_path(root), ec);
    std::error_code xec;
    return !std::filesystem::exists(setup_lock_path(root),
                                     xec) &&
           !xec;
}

// Parity item 258: the write was unchecked, so
// setup could drive the runtime with no marker
// keeping other actors off it. Close and read
// the exact content back; the caller logs a
// failure naming the VM.
inline bool write_setup_lock(const std::string& root,
                             const std::string& vm) {
    const std::string path = setup_lock_path(root);
    if (path.empty()) return false;
    std::error_code ec;
    std::filesystem::create_directories(
        std::filesystem::path(path).parent_path(), ec);
    uint32_t pid = 0;
    uint64_t created = 0;
#ifdef _WIN32
    pid = GetCurrentProcessId();
    created = process_created_ticks(GetCurrentProcess());
#endif
    const std::string content =
        setup_lock_content(pid, created, vm);
    {
        std::ofstream f(path,
                        std::ios::binary | std::ios::trunc);
        f << content;
        f.close();
        if (!f) return false;
    }
    std::ifstream back(path, std::ios::binary);
    const std::string read_back(
        (std::istreambuf_iterator<char>(back)),
        std::istreambuf_iterator<char>());
    return back && read_back == content;
}

// Remove the marker only if it is still ours: if another setup
// overwrote it meanwhile, its lock must survive our exit.
// True when no marker of ours remains (absent,
// another setup's, or removed and verified
// gone -- parity item 258: a discarded removal
// left a marker naming this daemon, blocking
// every start until it restarted).
inline bool remove_own_setup_lock(const std::string& root) {
    SetupLockRecord rec;
    if (!read_setup_lock(root, rec)) return true;
#ifdef _WIN32
    if (rec.pid && rec.pid != GetCurrentProcessId())
        return true;
#endif
    const std::string path = setup_lock_path(root);
    std::error_code ec;
    std::filesystem::remove(path, ec);
    std::error_code xec;
    return !std::filesystem::exists(path, xec) && !xec;
}

}  // namespace lsm::runtime
