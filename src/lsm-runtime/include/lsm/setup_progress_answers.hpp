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
#include <cstdint>
#include <sstream>
#include <string>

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

}  // namespace lsm::runtime
