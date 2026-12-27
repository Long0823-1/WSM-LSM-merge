#pragma once
// Parity item 96: the setup progress answer is
// the Linux contract -- GET /api/setup/progress
// (and its /api/provision/status alias) reports
// the fresh-install job with stage_percent /
// indeterminate, vm_exists (any VM with a disk)
// beside job_vm_exists, and the tail fields
// platform / reims_ctl / vm_dir / origin / phase
// / mode:"fresh" / vm_name / csr_pending_restore;
// an import job reports the same head with
// mode:"import" / vm_name / job_vm_name /
// runtime_vm_name / csr_pending_restore. The
// Manager reads csr_pending_restore to show the
// "Temporary SIP relaxation is active" notice
// and indeterminate for the progress ring. The
// Windows answers omitted csr_pending_restore
// (fresh and import), origin/phase/reims_ctl/
// vm_dir (fresh) and stage_percent/indeterminate
// /job_vm_exists/runtime_vm_name (import), and
// reported vm_exists as the job VM only, so the
// SIP-relaxation notice never showed on Windows
// and an import into a second VM looked like no
// VM existed. The JSON lives here so both OSes
// pin it; the escaping, field order and strings
// are the Linux answers verbatim, so Linux
// behaviour/bytes are unchanged. Windows keeps
// its import ready/failed/source_kind fields
// after the Linux fields.
#include <algorithm>
#include <cstdint>
#include <filesystem>
#include <sstream>
#include <string>
#include <system_error>
#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#else
#include <sys/stat.h>
#endif

namespace lsm::runtime {

// The Linux escaping, verbatim. The Linux
// provisioner's esc() leaves '\r' raw while the
// Linux daemon's esc() (import answer) writes
// "\r"; escape_cr keeps both byte-identical.
inline std::string setup_progress_json_escape(
    const std::string& s, bool escape_cr) {
    std::string o;
    for (char c : s) {
        if (c == '"' || c == '\\') o += '\\';
        if (c == '\n') o += "\\n";
        else if (escape_cr && c == '\r') o += "\\r";
        else o += c;
    }
    return o;
}

struct SetupProgressAnswer {
    std::string state;
    double percent = 0;
    std::string stage;
    int stage_index = 0;
    int stage_count = 10;
    int stage_total = 10;
    double stage_percent = -1;
    uint64_t bytes_done = 0;
    uint64_t bytes_total = 0;
    std::string detail;
    std::string resume_hint;
    bool input_locked = false;
    bool qemu_visible = false;
    std::string os_kind;
    int64_t elapsed_sec = 0;
    int64_t stage_elapsed_sec = 0;
    int64_t started_epoch = 0;
    int64_t stage_started_at = 0;
    bool resumable = false;
    std::string title;
    std::string error;
    bool busy = false;
    bool vm_exists = false;
    bool job_vm_exists = false;
    std::string platform;
    // Fresh-install tail (import_mode == false).
    std::string reims_ctl;
    std::string vm_dir;
    std::string origin;
    std::string phase;
    // Both tails name the job VM; the import tail
    // also names the served (runtime) VM.
    std::string vm_name;
    std::string runtime_vm_name;
    bool csr_pending_restore = false;
    bool import_mode = false;
    bool escape_cr = false;
    // Windows-only diagnostics, appended after
    // the Linux fields (import ready/failed/
    // source_kind); empty on Linux.
    std::string extra;
};

// GET /api/setup/progress, Linux field order
// verbatim (state/stage/stage_name raw, as Linux
// streams them).
inline std::string setup_progress_json(
    const SetupProgressAnswer& a) {
    auto esc = [&](const std::string& s) {
        return setup_progress_json_escape(s,
                                          a.escape_cr);
    };
    auto boolean = [](bool v) {
        return v ? "true" : "false";
    };
    std::ostringstream o;
    o << "{\"state\":\"" << a.state
      << "\",\"percent\":" << a.percent
      << ",\"stage\":\"" << a.stage
      << "\",\"stage_index\":" << a.stage_index
      << ",\"stage_count\":" << a.stage_count
      << ",\"stage_total\":" << a.stage_total
      << ",\"stage_name\":\"" << a.stage
      << "\",\"stage_percent\":" << a.stage_percent
      << ",\"indeterminate\":"
      << boolean(a.stage_percent < 0)
      << ",\"bytes_done\":" << a.bytes_done
      << ",\"bytes_total\":" << a.bytes_total
      << ",\"current_activity\":\"" << esc(a.detail)
      << "\",\"resume_hint\":\"" << esc(a.resume_hint)
      << "\",\"input_locked\":"
      << boolean(a.input_locked)
      << ",\"qemu_visible\":"
      << boolean(a.qemu_visible)
      << ",\"os_kind\":\"" << esc(a.os_kind)
      << "\",\"elapsed_sec\":" << a.elapsed_sec
      << ",\"stage_elapsed_sec\":"
      << a.stage_elapsed_sec
      << ",\"started_epoch\":" << a.started_epoch
      << ",\"started_at\":" << a.started_epoch
      << ",\"stage_started_at\":"
      << a.stage_started_at
      << ",\"resumable\":" << boolean(a.resumable)
      << ",\"title\":\"" << esc(a.title)
      << "\",\"detail\":\"" << esc(a.detail)
      << "\",\"error\":\"" << esc(a.error)
      << "\",\"busy\":" << boolean(a.busy)
      << ",\"running\":" << boolean(a.busy)
      << ",\"vm_exists\":" << boolean(a.vm_exists)
      << ",\"job_vm_exists\":"
      << boolean(a.job_vm_exists)
      << ",\"platform\":\"" << a.platform << "\"";
    if (a.import_mode) {
        o << ",\"mode\":\"import\",\"vm_name\":\""
          << esc(a.vm_name)
          << "\",\"job_vm_name\":\"" << esc(a.vm_name)
          << "\",\"runtime_vm_name\":\""
          << esc(a.runtime_vm_name) << "\"";
    } else {
        o << ",\"reims_ctl\":\"" << esc(a.reims_ctl)
          << "\",\"vm_dir\":\"" << esc(a.vm_dir)
          << "\",\"origin\":\"" << esc(a.origin)
          << "\",\"phase\":\"" << esc(a.phase)
          << "\",\"mode\":\"fresh\",\"vm_name\":\""
          << esc(a.vm_name) << "\"";
    }
    o << ",\"csr_pending_restore\":"
      << boolean(a.csr_pending_restore) << a.extra
      << "}";
    return o.str();
}

// Parity item 182: an import job's
// bytes_done is the Linux measurement --
// when no progress line has recorded
// bytes (the VM-folder and disk-image
// imports never record any), the answer
// is the allocated size of the regular
// files under the job's dest_dir,
// measured at read time, so the Manager
// shows the copy/conversion growing
// instead of a constant 0. The Windows
// daemon persisted dest_dir but never
// read it for progress, so its import
// bytes_done stayed 0 until the job
// ended. The dest_dir itself follows
// Linux too: the VM folder for a
// VM-folder import, its imported/
// subfolder for a disk-image import
// (the Golden Gate job's dest_dir is
// the disk's folder on both). The
// allocated size is st_blocks * 512 on
// POSIX (the Linux reading verbatim,
// sparse-aware, unreadable files
// skipped) and GetCompressedFileSizeW
// on Windows (the same sparse/compressed
// allocation, as in disk_import).
inline std::string setup_progress_import_dest_dir(
    const std::string& source_kind,
    const std::string& vm_dir) {
    if (source_kind == "disk")
        return (std::filesystem::path(vm_dir) /
                "imported").string();
    return vm_dir;
}

inline uint64_t setup_progress_import_bytes_done(
    uint64_t recorded, const std::string& dest_dir) {
    if (recorded != 0 || dest_dir.empty())
        return recorded;
    uint64_t bytes = 0;
    std::error_code ec;
    for (auto& e :
         std::filesystem::recursive_directory_iterator(
             dest_dir, ec)) {
        if (!e.is_regular_file(ec)) continue;
#ifdef _WIN32
        DWORD high = 0;
        const DWORD low = GetCompressedFileSizeW(
            e.path().wstring().c_str(), &high);
        if (low != INVALID_FILE_SIZE ||
            GetLastError() == NO_ERROR)
            bytes += (static_cast<uint64_t>(high) << 32) |
                     low;
#else
        struct stat st {};
        if (::stat(e.path().c_str(), &st) == 0)
            bytes += static_cast<uint64_t>(st.st_blocks) *
                     512;
#endif
    }
    return bytes;
}

// Parity item 188: the fresh-install
// progress values themselves are the
// Linux contract too. The state spelling
// is Linux's ("preparing-disk" /
// "first-boot", unknown reads "idle");
// the Windows provisioner answered
// "disk" / "first_boot" / "unknown".
// No fabricated percentages: a state
// change reports -1 (indeterminate)
// unless Ready's measured 100, a
// failure reports -1/-1, and the answer
// percent is the measured stage percent
// when one exists; Windows stored the
// caller's guessed percent (42/46/50/
// 58... plus time/disk-growth ramps) and
// kept it after a failure. The bytes
// are measured at read time, never
// recorded: the allocated size of the
// largest in-progress installer (.part
// under runtime/reims-ctl/installers),
// else from stage 4 the allocated
// disk.qcow2; the only honest total is
// the Tahoe offline installer size
// while a .part grows in stage 2.
// Windows scanned no .part, reported the
// disk's logical size, and had no stage
// 2 total, so a download showed
// bytes_done 0 with a guessed percent.
// The allocated size is st_blocks * 512
// on POSIX (the Linux reading verbatim)
// and GetCompressedFileSizeW on
// Windows (item 182's reading).
inline const char* setup_progress_state_name(
    int state) {
    // ProvState order (provisioner.hpp).
    switch (state) {
        case 0: return "idle";
        case 1: return "preparing";
        case 2: return "downloading";
        case 3: return "creating";
        case 4: return "booting";
        case 5: return "preparing-disk";
        case 6: return "copying";
        case 7: return "installing";
        case 8: return "first-boot";
        case 9: return "finishing";
        case 10: return "ready";
        case 11: return "failed";
    }
    return "idle";
}

inline double setup_progress_state_percent(
    bool ready) {
    return ready ? 100 : -1;
}

inline double setup_progress_answer_percent(
    double percent, double stage_percent) {
    if (percent < 0 && stage_percent >= 0)
        return stage_percent;
    return percent;
}

inline uint64_t setup_progress_allocated_bytes(
    const std::filesystem::path& p) {
#ifdef _WIN32
    DWORD high = 0;
    const DWORD low = GetCompressedFileSizeW(
        p.wstring().c_str(), &high);
    if (low == INVALID_FILE_SIZE &&
        GetLastError() != NO_ERROR)
        return 0;
    return (static_cast<uint64_t>(high) << 32) | low;
#else
    struct stat st {};
    if (::stat(p.c_str(), &st) != 0) return 0;
    return static_cast<uint64_t>(st.st_blocks) * 512;
#endif
}

inline uint64_t setup_progress_measured_bytes(
    const std::string& installers_dir,
    const std::string& vm_dir, int stage_index) {
    uint64_t bytes = 0;
    std::error_code ec;
    for (auto& e : std::filesystem::directory_iterator(
             installers_dir, ec)) {
        const std::string name =
            e.path().filename().string();
        if (name.size() > 5 &&
            name.compare(name.size() - 5, 5,
                         ".part") == 0)
            bytes = std::max(
                bytes,
                setup_progress_allocated_bytes(e.path()));
    }
    if (bytes == 0 && stage_index >= 4)
        bytes = setup_progress_allocated_bytes(
            std::filesystem::path(vm_dir) /
            "disk.qcow2");
    return bytes;
}

inline uint64_t setup_progress_bytes_total(
    uint64_t recorded_total, int stage_index,
    uint64_t bytes_done) {
    if (recorded_total == 0 && stage_index == 2 &&
        bytes_done > 0)
        return 19700000000ull;
    return recorded_total;
}

}  // namespace lsm::runtime
