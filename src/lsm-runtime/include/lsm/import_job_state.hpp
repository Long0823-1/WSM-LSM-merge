#pragma once
// Persisted setup import/install job state: the on-disk
// `runtime/config/install-job.state` record the Linux daemon has
// always written (lsmd_linux.cpp persist_import_job /
// load_persisted_import_job), extracted verbatim as a portable,
// header-only layer so the Windows daemon persists its import job
// in exactly the same file and key=value format. A job that was
// running when the daemon stopped is restored as failed +
// interrupted (never left "installing"); a ready/failed job is kept
// until the next job starts. The Linux daemon is unchanged; the
// tests assert the serialized bytes and the restored strings match
// the Linux record byte for byte.
#include <map>
#include <string>

namespace lsm::runtime {

struct ImportJobState {
    bool active = false;
    bool running = false;
    bool ready = false;
    bool failed = false;
    bool resumable = false;
    std::string state = "idle";
    std::string stage = "preflight";
    std::string title, detail, error, resume_hint;
    std::string vm_name, os_kind, source_kind, dest_dir;
    int stage_index = 1;
    long long started = 0, stage_started = 0;
    unsigned long long bytes_done = 0, bytes_total = 0;
};

// Serialize in the Linux key order/format. Free-text fields have
// CR/LF flattened to spaces exactly like the Linux writer, so one
// record is always one key per line.
inline std::string serialize_import_job_state(const ImportJobState& job) {
    auto one = [](std::string v) {
        for (char& c : v)
            if (c == '\n' || c == '\r') c = ' ';
        return v;
    };
    std::string out;
    out += "state=" + job.state;
    out += "\nstage=" + job.stage;
    out += "\nstage_index=" + std::to_string(job.stage_index);
    out += "\nvm_name=" + job.vm_name;
    out += "\nos_kind=" + job.os_kind;
    out += "\nsource_kind=" + job.source_kind;
    out += "\nstarted_at=" + std::to_string(job.started);
    out += "\nstage_started_at=" + std::to_string(job.stage_started);
    out += "\nbytes_done=" + std::to_string(job.bytes_done);
    out += "\nbytes_total=" + std::to_string(job.bytes_total);
    out += "\ntitle=" + one(job.title);
    out += "\ndetail=" + one(job.detail);
    out += "\nerror=" + one(job.error);
    out += "\nresume_hint=" + one(job.resume_hint);
    out += "\ndest_dir=" + job.dest_dir + "\n";
    return out;
}

// Wording for a job found still running at daemon start. The
// defaults are the Linux daemon's strings verbatim; a caller whose
// job is an import (Windows) passes import wording instead.
struct ImportJobInterruptedText {
    std::string title = "Install interrupted";
    std::string error =
        "lsmd stopped while the install was running; "
        "the partial VM folder was kept.";
    // Used only when the record carries no resume hint. Linux fills
    // this from install_resume_hint(os_kind, stage); empty keeps the
    // record's (empty) hint.
    std::string resume_hint;
};

// Parse + restore one persisted record. Returns false (leaving
// `job` untouched) when there is no usable record: empty text, or
// a record without vm_name/state, mirroring the Linux loader.
inline bool parse_import_job_state(
    const std::string& text, ImportJobState& job,
    const ImportJobInterruptedText& interrupted = {}) {
    std::map<std::string, std::string> kv;
    size_t pos = 0;
    while (pos <= text.size()) {
        const size_t nl = text.find('\n', pos);
        std::string line = text.substr(
            pos, nl == std::string::npos ? std::string::npos : nl - pos);
        if (!line.empty() && line.back() == '\r') line.pop_back();
        const size_t eq = line.find('=');
        if (eq != std::string::npos)
            kv[line.substr(0, eq)] = line.substr(eq + 1);
        if (nl == std::string::npos) break;
        pos = nl + 1;
    }
    if (kv["vm_name"].empty() || kv["state"].empty()) return false;
    ImportJobState restored;
    restored.active = true;
    restored.running = false;
    restored.vm_name = kv["vm_name"];
    restored.os_kind = kv["os_kind"];
    restored.source_kind = kv["source_kind"];
    restored.stage = kv["stage"].empty() ? "preflight" : kv["stage"];
    try { restored.stage_index = std::stoi(kv["stage_index"]); } catch (...) {}
    try { restored.started = std::stoll(kv["started_at"]); } catch (...) {}
    try {
        restored.stage_started = std::stoll(kv["stage_started_at"]);
    } catch (...) {}
    try { restored.bytes_done = std::stoull(kv["bytes_done"]); } catch (...) {}
    try {
        restored.bytes_total = std::stoull(kv["bytes_total"]);
    } catch (...) {}
    restored.title = kv["title"];
    restored.detail = kv["detail"];
    restored.error = kv["error"];
    restored.resume_hint = kv["resume_hint"];
    restored.dest_dir = kv["dest_dir"];
    if (kv["state"] == "ready") {
        restored.state = "ready";
        restored.ready = true;
        restored.failed = false;
        restored.stage = "done";
        restored.stage_index = 10;
    } else if (kv["state"] == "failed") {
        restored.state = "failed";
        restored.failed = true;
        restored.ready = false;
        restored.resumable = true;
    } else {
        // Was running when the daemon stopped: interrupted, not
        // installing.
        restored.state = "failed";
        restored.failed = true;
        restored.ready = false;
        restored.resumable = true;
        restored.title = interrupted.title;
        if (restored.error.empty()) restored.error = interrupted.error;
        restored.detail = restored.error;
        if (restored.resume_hint.empty())
            restored.resume_hint = interrupted.resume_hint;
    }
    job = restored;
    return true;
}

// Parity item 274: the per-VM lsm-import-state.conf marker a
// disk-image import writes after conversion. Its existence is
// what lets a later import resume into a VM folder this import
// created (once the converted disk has been renamed to
// disk.qcow2 it is the only such marker), yet both daemons
// wrote it unchecked: a failed or truncated write was silently
// treated as recorded, and a retry was then refused with
// "already exists and was not created by this import". The
// content is the existing source=/converted= record, byte for
// byte; it counts as recorded only when the file read back
// after the write holds exactly that record (a CRLF rendering
// of the same lines, as a Windows text-mode write produced,
// also counts).
inline std::string import_state_content(
    const std::string& source, const std::string& converted) {
    return "source=" + source + "\nconverted=" + converted + "\n";
}

inline bool import_state_persisted(const std::string& expected,
                                   const std::string& read_back,
                                   bool read_ok) {
    if (!read_ok) return false;
    if (read_back == expected) return true;
    std::string crlf;
    for (char c : expected) {
        if (c == '\n') crlf += '\r';
        crlf += c;
    }
    return read_back == crlf;
}

inline std::string import_state_error(const std::string& vm_name,
                                      bool persisted) {
    if (persisted) return "";
    return "could not record the import state of VM '" + vm_name +
           "' (lsm-import-state.conf); the converted disk was "
           "kept, fix the cause and retry the import";
}

}  // namespace lsm::runtime
