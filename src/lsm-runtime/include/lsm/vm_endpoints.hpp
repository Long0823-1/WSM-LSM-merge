#pragma once
// JSON shapes for the VM export/delete, VM action, agent-ISO and disk
// daemon endpoints (parity queue item 8). The Linux daemon
// (lsmd_linux.cpp) is the contract: field order and wording here match
// it byte for byte, except where a brand parameter is explicit (WSM on
// Windows, LSM on Linux). Header-only so both daemons' tests can pin
// the strings without new link units.
#include <cstdint>
#include <sstream>
#include <string>
#include <vector>

#include "lsm/disk_import.hpp"
#include "lsm/vm_import.hpp"

namespace lsm::runtime {

// Same escaping as the Linux daemon's esc(): quote, backslash, CR, LF.
inline std::string vm_endpoint_escape(const std::string& s) {
    std::string o;
    for (char c : s) {
        if (c == '"' || c == '\\') o += '\\';
        if (c == '\n') o += "\\n";
        else if (c == '\r') o += "\\r";
        else o += c;
    }
    return o;
}

inline std::string vm_endpoint_err_json(const std::string& e) {
    return "{\"ok\":false,\"error\":\"" + vm_endpoint_escape(e) + "\"}";
}

inline std::string vm_endpoint_warnings_json(
    const std::vector<std::string>& warnings) {
    std::ostringstream o;
    o << "[";
    for (size_t i = 0; i < warnings.size(); ++i) {
        if (i) o << ",";
        o << "\"" << vm_endpoint_escape(warnings[i]) << "\"";
    }
    o << "]";
    return o.str();
}

// GET /api/vm/export-info
inline std::string vm_export_info_json(const VmExportInfo& info,
                                       bool running) {
    std::ostringstream o;
    o << "{\"ok\":true,\"name\":\"" << vm_endpoint_escape(info.name)
      << "\",\"source_dir\":\"" << vm_endpoint_escape(info.source_dir)
      << "\",\"dest_dir\":\"" << vm_endpoint_escape(info.dest_dir)
      << "\",\"required_bytes\":" << info.required_bytes
      << ",\"free_bytes\":" << info.free_bytes
      << ",\"include_runtime\":" << (info.include_runtime ? "true" : "false")
      << ",\"running\":" << (running ? "true" : "false")
      << ",\"warnings\":" << vm_endpoint_warnings_json(info.warnings)
      << "}";
    return o.str();
}

// POST /api/vm/export (accepted)
inline std::string vm_export_started_json(const VmExportInfo& info) {
    return "{\"ok\":true,\"dest_dir\":\"" +
           vm_endpoint_escape(info.dest_dir) +
           "\",\"required_bytes\":" + std::to_string(info.required_bytes) +
           ",\"free_bytes\":" + std::to_string(info.free_bytes) + "}";
}

struct VmExportJobState {
    bool active = false, running = false, failed = false, ready = false;
    int64_t started = 0;
    std::string title, detail, error, vm_name, dest_dir;
};

// GET /api/vm/export/progress
inline std::string vm_export_progress_json(const VmExportJobState& job,
                                           int64_t now) {
    std::ostringstream o;
    o << "{\"ok\":true,\"active\":" << (job.active ? "true" : "false")
      << ",\"running\":" << (job.running ? "true" : "false")
      << ",\"ready\":" << (job.ready ? "true" : "false")
      << ",\"failed\":" << (job.failed ? "true" : "false")
      << ",\"vm_name\":\"" << vm_endpoint_escape(job.vm_name)
      << "\",\"dest_dir\":\"" << vm_endpoint_escape(job.dest_dir)
      << "\",\"title\":\"" << vm_endpoint_escape(job.title)
      << "\",\"detail\":\"" << vm_endpoint_escape(job.detail)
      << "\",\"error\":\"" << vm_endpoint_escape(job.error)
      << "\",\"elapsed_sec\":"
      << (job.started ? (now > job.started ? now - job.started : 0) : 0)
      << "}";
    return o.str();
}

// GET /api/vm/delete-info
inline std::string vm_delete_info_json(const VmDeleteInfo& info,
                                       bool running, bool current) {
    std::ostringstream o;
    o << "{\"ok\":true,\"name\":\"" << vm_endpoint_escape(info.name)
      << "\",\"path\":\"" << vm_endpoint_escape(info.path)
      << "\",\"bytes\":" << info.total_bytes
      << ",\"running\":" << (running ? "true" : "false")
      << ",\"current\":" << (current ? "true" : "false")
      << ",\"warnings\":" << vm_endpoint_warnings_json(info.warnings)
      << "}";
    return o.str();
}

// POST /api/vm/delete (done)
inline std::string vm_delete_result_json(
    const std::string& name, uint64_t bytes, bool was_current,
    const std::string& current, const std::vector<std::string>& remaining,
    const std::vector<std::string>& warnings) {
    std::ostringstream o;
    o << "{\"ok\":true,\"deleted\":\"" << vm_endpoint_escape(name)
      << "\",\"bytes\":" << bytes
      << ",\"was_current\":" << (was_current ? "true" : "false")
      << ",\"current\":\"" << vm_endpoint_escape(current)
      << "\",\"remaining\":[";
    for (size_t i = 0; i < remaining.size(); ++i) {
        if (i) o << ",";
        o << "\"" << vm_endpoint_escape(remaining[i]) << "\"";
    }
    o << "],\"warnings\":" << vm_endpoint_warnings_json(warnings) << "}";
    return o.str();
}

// POST /api/vm/delete while running without stop_if_running (409).
inline std::string vm_delete_needs_stop_json(const std::string& name) {
    return "{\"ok\":false,\"needs_stop\":true,\"error\":\"VM '" +
           vm_endpoint_escape(name) +
           "' is running. Stop it before deleting, or confirm stopping "
           "it as part of deletion.\"}";
}

// POST /api/vm/agent-iso (done). install_routes differ per host (the
// SSH env var name and the ISO double-click caveat), so the caller
// supplies them; the shape is the Linux one.
inline std::string vm_agent_iso_result_json(
    const std::string& action, const std::string& output,
    const std::vector<std::string>& install_routes) {
    std::ostringstream o;
    o << "{\"ok\":true,\"action\":\"" << vm_endpoint_escape(action)
      << "\",\"output\":\"" << vm_endpoint_escape(output)
      << "\",\"applies\":\"next-start\",\"auto_run_in_macos\":false"
      << ",\"install_routes\":[";
    for (size_t i = 0; i < install_routes.size(); ++i) {
        if (i) o << ",";
        o << "\"" << vm_endpoint_escape(install_routes[i]) << "\"";
    }
    o << "]}";
    return o.str();
}

// POST /api/disk/import (done). next_step is caller-supplied for the
// same reason as install_routes above.
inline std::string disk_import_result_json(const DiskImportResult& res,
                                           bool marked, bool iso_attempted,
                                           bool iso_ok,
                                           const std::string& iso_out,
                                           const std::string& next_step) {
    return "{\"ok\":true,\"mode\":\"" + res.mode_used +
           "\",\"output\":\"" + vm_endpoint_escape(res.output_path) +
           "\",\"wrapped\":\"" + vm_endpoint_escape(res.wrapped_path) +
           "\",\"note\":\"" + vm_endpoint_escape(res.note) +
           "\",\"imported_state_recorded\":" + (marked ? "true" : "false") +
           ",\"agent_iso\":{\"attempted\":" +
           (iso_attempted ? "true" : "false") +
           ",\"ok\":" + (iso_ok ? "true" : "false") + ",\"output\":\"" +
           vm_endpoint_escape(iso_out) +
           "\",\"applies\":\"next-start\",\"auto_run_in_macos\":false}" +
           ",\"next_step\":\"" + vm_endpoint_escape(next_step) +
           "\",\"info\":" + disk_info_json(res.info) + "}";
}

}  // namespace lsm::runtime
