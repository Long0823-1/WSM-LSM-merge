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
#include "lsm/install_progress.hpp"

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
    uint64_t recorded, const std::string& dest_dir,
    uint64_t bytes_total = 0) {
    uint64_t bytes = recorded;
    if (recorded == 0 && !dest_dir.empty()) {
        bytes = 0;
        auto measure = [&bytes](const std::filesystem::path& dir) {
            std::error_code ec;
            for (auto& e :
                 std::filesystem::recursive_directory_iterator(
                     dir, ec)) {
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
        };
        measure(dest_dir);
        // Parity item 239 (audit C): a VM-folder import copies
        // into a sibling ".<name>.importing.<pid>" folder and
        // renames it into place at the end, so measuring only
        // dest_dir read 0 for the whole copy. Count those tmp
        // siblings too (the disk route's temporaries already
        // live inside dest_dir).
        const std::filesystem::path dest(dest_dir);
        const std::string prefix =
            "." + dest.filename().string() + ".importing.";
        std::error_code ec;
        for (auto& e : std::filesystem::directory_iterator(
                 dest.parent_path(), ec)) {
            if (!e.is_directory(ec)) continue;
            if (e.path().filename().string().rfind(prefix, 0) == 0)
                measure(e.path());
        }
    }
    // Temporaries beside the output (a decompressed raw next
    // to the qcow2 being written) can sum past the import's
    // total; measured bytes never claim more than the total.
    if (bytes_total != 0 && bytes > bytes_total)
        bytes = bytes_total;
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

// Parity item 191: the failure snapshot
// and the snapshot a daemon restart
// restores are the Linux contract too.
// A failure answers title "macOS setup
// failed" with the error as its detail
// and a resume_hint derived from the
// OS kind and the stage that failed
// (an already-set hint is kept); the
// Windows provisioner set neither
// title, detail nor resume_hint, so
// its failed progress showed the last
// running title with an empty hint,
// and its persisted fresh-install
// state carried no hint either. On
// restart (and on re-pointing at
// another VM) Linux recomputes the
// initial snapshot from disk: a VM
// with disk.qcow2 and opencore.qcow2
// whose fresh-install state is not
// phase "ready" restores as failed
// and resumable -- "macOS setup needs
// your settings again", the recorded
// error (or the re-enter-settings
// detail), stage, resume_hint (the
// recorded one, else derived from
// the recorded phase) and the
// recorded start epochs, so the
// restored record also takes its
// place in the daemon's newer-of
// import/provisioner choice -- else
// a present disk is ready, else idle
// "macOS setup required". Windows
// only ever restored ready/idle from
// its runtime-ready proof, so a
// failed fresh install came back as
// idle with no error, stage or hint
// and the Manager reopened the
// wizard at the start. The decision
// is Linux's verbatim; ready_proof
// is the caller's disk proof (the
// disk pair on Linux; on Windows
// the disk pair without its
// lsm-installing marker, or its
// runtime-ready proof, so an
// interrupted legacy install is not
// suddenly ready and a marker-proven
// VM stays ready), and idle_detail
// is the caller's idle wording (the
// Linux missing-runtime detail stays
// Linux-only). The current os_kind
// and resume_hint ride through the
// ready/idle branches exactly as the
// Linux refresh leaves them.
struct SetupInitialSnapshot {
    int state = 0;  // ProvState order
    double percent = -1;
    std::string title;
    std::string detail;
    std::string error;
    std::string stage = "preflight";
    int stage_index = 1;
    double stage_percent = -1;
    std::string os_kind;
    std::string resume_hint;
    bool resumable = false;
    bool clear_locks = false;
    int64_t started_epoch = 0;
    int64_t stage_started_epoch = 0;
};

inline SetupInitialSnapshot setup_initial_snapshot(
    bool disk_pair, bool ready_proof, bool have_state,
    const std::string& origin,
    const std::string& phase,
    const std::string& last_error,
    const std::string& state_os_kind,
    int state_stage_index,
    const std::string& state_stage_name,
    const std::string& state_resume_hint,
    int64_t state_started_at,
    int64_t state_stage_started_at,
    const std::string& current_os_kind,
    const std::string& current_resume_hint,
    const std::string& idle_detail) {
    SetupInitialSnapshot s;
    s.os_kind = current_os_kind;
    s.resume_hint = current_resume_hint;
    if (disk_pair && have_state &&
        origin == "fresh" && phase != "ready") {
        s.state = 11;  // Failed
        s.title =
            "macOS setup needs your settings again";
        s.detail =
            "Re-enter the account settings in LSM "
            "Manager to resume; the password is "
            "not stored.";
        s.error = last_error.empty() ? s.detail
                                     : last_error;
        s.resumable = true;
        s.clear_locks = true;
        if (!state_os_kind.empty())
            s.os_kind = state_os_kind;
        if (state_stage_index >= 1 &&
            state_stage_index <= 10) {
            s.stage_index = state_stage_index;
            if (!state_stage_name.empty())
                s.stage = state_stage_name;
        }
        s.resume_hint =
            !state_resume_hint.empty()
                ? state_resume_hint
                : install_resume_hint(s.os_kind,
                                      phase);
        s.started_epoch = state_started_at;
        s.stage_started_epoch =
            state_stage_started_at;
    } else if (ready_proof) {
        s.state = 10;  // Ready
        s.percent = 100;
        s.title = "macOS is ready";
        s.stage = "done";
        s.stage_index = 10;
        s.stage_percent = 100;
    } else {
        s.state = 0;  // Idle
        s.clear_locks = true;
        s.title = "macOS setup required";
        s.detail = idle_detail;
    }
    return s;
}

struct SetupFailureSnapshot {
    std::string title;
    std::string detail;
    std::string error;
    std::string resume_hint;
};

inline SetupFailureSnapshot setup_progress_failure(
    const std::string& why,
    const std::string& os_kind,
    const std::string& stage,
    const std::string& current_resume_hint) {
    SetupFailureSnapshot f;
    f.title = "macOS setup failed";
    f.detail = why;
    f.error = why;
    f.resume_hint = current_resume_hint.empty()
        ? install_resume_hint(os_kind, stage)
        : current_resume_hint;
    return f;
}

}  // namespace lsm::runtime
