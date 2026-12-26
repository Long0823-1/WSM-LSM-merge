#pragma once
// Parity items 118/120: the
// daemon VM export/delete
// answers (GET
// /api/vm/export-info, POST
// /api/vm/export, GET
// /api/vm/export/progress,
// GET /api/vm/delete-info and
// POST /api/vm/delete with its
// needs_stop refusal).
// On Linux they answer the
// export inspection (name,
// source/dest dirs, required/
// free bytes, include_runtime,
// running, warnings), the
// export start (dest_dir,
// required/free bytes), the
// export progress (active/
// running/ready/failed,
// vm_name, dest_dir, title,
// detail, error, elapsed_sec)
// and the delete inspection
// (name, path, bytes, running,
// current, warnings), all with
// the Linux escaping (quote,
// backslash, newline and
// carriage return; a tab or
// another control character
// stays raw). The Windows
// daemon answered the same
// fields in the same order
// but escaped its strings its
// own way (a carriage return
// or a control character
// dropped, a tab escaped), so
// a path or warning carrying
// one did not read back the
// same on Windows; the delete
// answer itself (deleted,
// bytes, was_current, current,
// remaining, warnings --
// Windows keeps its
// restart_required field
// after current, as the
// served VM only changes at
// the next daemon start) and
// the needs_stop refusal had
// the same split. Both
// daemons now build the
// answers here (the Linux
// bytes verbatim); each keeps
// its own inspection and
// running decision, passed in
// by the caller.
#include <cstdint>
#include <sstream>
#include <string>
#include <vector>

namespace lsm::runtime {

// The Linux daemon's esc(),
// verbatim.
inline std::string
vm_export_delete_json_escape(
    const std::string& s) {
    std::string o;
    for (char c : s) {
        if (c == '"' || c == '\\')
            o += '\\';
        if (c == '\n') o += "\\n";
        else if (c == '\r') o += "\\r";
        else o += c;
    }
    return o;
}

inline void vm_export_delete_warnings_json(
    std::ostringstream& o,
    const std::vector<std::string>& warnings) {
    o << ",\"warnings\":[";
    for (size_t i = 0; i < warnings.size(); ++i) {
        if (i) o << ",";
        o << "\""
          << vm_export_delete_json_escape(warnings[i])
          << "\"";
    }
    o << "]";
}

// GET /api/vm/export-info, in
// the Linux field order.
inline std::string vm_export_info_json(
    const std::string& name,
    const std::string& source_dir,
    const std::string& dest_dir,
    uint64_t required_bytes,
    uint64_t free_bytes,
    bool include_runtime,
    bool running,
    const std::vector<std::string>& warnings) {
    std::ostringstream o;
    o << "{\"ok\":true,\"name\":\""
      << vm_export_delete_json_escape(name)
      << "\",\"source_dir\":\""
      << vm_export_delete_json_escape(source_dir)
      << "\",\"dest_dir\":\""
      << vm_export_delete_json_escape(dest_dir)
      << "\",\"required_bytes\":" << required_bytes
      << ",\"free_bytes\":" << free_bytes
      << ",\"include_runtime\":"
      << (include_runtime ? "true" : "false")
      << ",\"running\":"
      << (running ? "true" : "false");
    vm_export_delete_warnings_json(o, warnings);
    o << "}";
    return o.str();
}

// POST /api/vm/export success,
// in the Linux field order.
inline std::string vm_export_started_json(
    const std::string& dest_dir,
    uint64_t required_bytes,
    uint64_t free_bytes) {
    return std::string("{\"ok\":true,\"dest_dir\":\"") +
           vm_export_delete_json_escape(dest_dir) +
           "\",\"required_bytes\":" +
           std::to_string(required_bytes) +
           ",\"free_bytes\":" +
           std::to_string(free_bytes) + "}";
}

// GET /api/vm/export/progress,
// in the Linux field order.
inline std::string vm_export_progress_json(
    bool active,
    bool running,
    bool ready,
    bool failed,
    const std::string& vm_name,
    const std::string& dest_dir,
    const std::string& title,
    const std::string& detail,
    const std::string& error,
    int64_t elapsed_sec) {
    std::ostringstream o;
    o << "{\"ok\":true,\"active\":"
      << (active ? "true" : "false")
      << ",\"running\":"
      << (running ? "true" : "false")
      << ",\"ready\":"
      << (ready ? "true" : "false")
      << ",\"failed\":"
      << (failed ? "true" : "false")
      << ",\"vm_name\":\""
      << vm_export_delete_json_escape(vm_name)
      << "\",\"dest_dir\":\""
      << vm_export_delete_json_escape(dest_dir)
      << "\",\"title\":\""
      << vm_export_delete_json_escape(title)
      << "\",\"detail\":\""
      << vm_export_delete_json_escape(detail)
      << "\",\"error\":\""
      << vm_export_delete_json_escape(error)
      << "\",\"elapsed_sec\":" << elapsed_sec
      << "}";
    return o.str();
}

// GET /api/vm/delete-info, in
// the Linux field order.
inline std::string vm_delete_info_json(
    const std::string& name,
    const std::string& path,
    uint64_t bytes,
    bool running,
    bool current,
    const std::vector<std::string>& warnings) {
    std::ostringstream o;
    o << "{\"ok\":true,\"name\":\""
      << vm_export_delete_json_escape(name)
      << "\",\"path\":\""
      << vm_export_delete_json_escape(path)
      << "\",\"bytes\":" << bytes
      << ",\"running\":"
      << (running ? "true" : "false")
      << ",\"current\":"
      << (current ? "true" : "false");
    vm_export_delete_warnings_json(o, warnings);
    o << "}";
    return o.str();
}

// POST /api/vm/delete success,
// in the Linux field order.
// restart_required is the
// Windows-only field (nullptr
// on Linux, which switches
// the served VM live); when
// given it keeps its Windows
// place after current.
inline std::string vm_delete_deleted_json(
    const std::string& name,
    uint64_t bytes,
    bool was_current,
    const std::string& current,
    const bool* restart_required,
    const std::vector<std::string>& remaining,
    const std::vector<std::string>& warnings) {
    std::ostringstream o;
    o << "{\"ok\":true,\"deleted\":\""
      << vm_export_delete_json_escape(name)
      << "\",\"bytes\":" << bytes
      << ",\"was_current\":"
      << (was_current ? "true" : "false")
      << ",\"current\":\""
      << vm_export_delete_json_escape(current)
      << "\"";
    if (restart_required)
        o << ",\"restart_required\":"
          << (*restart_required ? "true" : "false");
    o << ",\"remaining\":[";
    for (size_t i = 0; i < remaining.size(); ++i) {
        if (i) o << ",";
        o << "\""
          << vm_export_delete_json_escape(remaining[i])
          << "\"";
    }
    o << "]";
    vm_export_delete_warnings_json(o, warnings);
    o << "}";
    return o.str();
}

// POST /api/vm/delete on a
// running VM without
// stop_if_running: the 409
// needs_stop refusal, in the
// Linux bytes.
inline std::string vm_delete_needs_stop_json(
    const std::string& name) {
    return "{\"ok\":false,\"needs_stop\":true,"
           "\"error\":\"VM '"
           + vm_export_delete_json_escape(name) +
           "' is running. Stop it before deleting, "
           "or confirm stopping it as part of "
           "deletion.\"}";
}

}  // namespace lsm::runtime
