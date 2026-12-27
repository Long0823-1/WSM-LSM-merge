#pragma once
// Parity item 117: the daemon
// VM settings answer
// (GET /api/vm/settings). On
// Linux it answers the VM's
// name/current/state/running/
// headless, display mode and
// rootless backend/scale,
// guest performance, cpu
// pinning, guest resolution/
// refresh, host/effective
// scale, guest density,
// monitors, cpus/memory, disk
// path/size/format, smbios,
// sip, agent ISO, guest
// session, import origin/phase/
// files, delete inspection and
// per-setting applies, with
// the Linux escaping (quote,
// backslash, newline and
// carriage return; a tab or
// another control character
// stays raw), and the delete
// block reads running only
// when the inspection itself
// succeeded. The Windows
// daemon escaped its strings
// its own way (a carriage
// return or a control
// character dropped, a tab
// escaped) and fell back to
// the VM's running flag when
// the delete inspection
// failed, so the same VM did
// not read back the same on
// Windows. Both daemons now
// build the answer here (the
// Linux bytes verbatim);
// Windows keeps its own
// backend/applies/install-
// route values, its scale
// formatting and its sorted
// imported-file order, passed
// in by the caller. The enum-
// like fields Linux inserts
// unescaped (display mode,
// backend, scale, guest
// performance, screen
// recording, session status)
// stay unescaped here.
#include "lsm/daemon_query.hpp"

#include <cstdint>
#include <sstream>
#include <string>
#include <vector>

namespace lsm::runtime {

// Parity item 171: which VM the
// settings routes act on. On
// Linux GET/POST /api/vm/settings
// read the target from ?name=
// alone -- an absent or empty
// name is the served VM, and a
// ?vm= naming another VM is not
// read at all (the Manager posts
// ?name=). The Windows daemon
// fell back to ?vm= when name was
// absent or empty, so the same
// request read -- and a POST
// wrote -- another VM's settings
// on Windows and the served VM's
// on Linux. Both daemons now
// decide the target here (the
// Linux reading verbatim); each
// keeps its own settings
// mechanics and answers.
inline std::string vm_settings_query_name(
    const std::string& query,
    const std::string& current_vm) {
    const std::string name =
        daemon_query_get(query, "name");
    return name.empty() ? current_vm : name;
}

// The Linux daemon's esc(),
// verbatim.
inline std::string
vm_settings_json_escape(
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

// One VM settings answer, in
// the Linux field order.
// Scales and the monitors/
// smbios/sip sub-objects are
// caller-formatted JSON
// fragments, as each daemon
// already produced them.
struct VmSettingsAnswer {
    std::string name;
    bool current = false;
    std::string state;
    bool running = false;
    bool headless = false;
    std::string display_mode;
    std::string rootless_backend;
    std::string rootless_backend_active;
    std::string rootless_backend_note;
    std::string rootless_scale;
    std::string guest_performance;
    bool cpu_pinning = false;
    std::string guest_resolution;
    bool guest_resolution_auto = true;
    std::string guest_refresh_rate;
    std::string host_scale;
    std::string effective_scale;
    std::string guest_density;
    std::string monitors_json = "[]";
    long long cpus = 0;
    long long memory_mib = 0;
    std::string disk_path;
    bool disk_ok = false;
    uint64_t disk_virtual_bytes = 0;
    uint64_t disk_file_bytes = 0;
    std::string disk_format;
    std::string smbios_json = "null";
    std::string sip_json = "null";
    std::string agent_iso_path;
    bool agent_iso_built = false;
    bool agent_iso_mounted = false;
    std::vector<std::string> install_routes;
    bool guest_agent_connected = false;
    std::string screen_recording;
    std::string session_status;
    std::string import_origin;
    std::string import_phase;
    std::vector<std::string> import_files;
    bool delete_ok = false;
    uint64_t delete_bytes = 0;
    bool delete_running = false;
    std::vector<std::string> delete_warnings;
    std::string delete_error;
    std::string applies_display_mode;
    std::string applies_rootless_backend;
    std::string applies_rootless_scale;
    std::string applies_guest_performance;
    std::string applies_cpu_pinning;
};

// The Linux answer, byte for
// byte for the same inputs.
inline std::string vm_settings_json(
    const VmSettingsAnswer& a) {
    std::ostringstream o;
    o << "{\"ok\":true,\"name\":\""
      << vm_settings_json_escape(a.name)
      << "\",\"current\":"
      << (a.current ? "true" : "false")
      << ",\"state\":\"" << a.state << "\""
      << ",\"running\":"
      << (a.running ? "true" : "false")
      << ",\"headless\":"
      << (a.headless ? "true" : "false")
      << ",\"display_mode\":\""
      << a.display_mode << "\""
      << ",\"rootless_backend\":\""
      << a.rootless_backend << "\""
      << ",\"rootless_backend_active\":\""
      << a.rootless_backend_active << "\""
      << ",\"rootless_backend_note\":\""
      << vm_settings_json_escape(
             a.rootless_backend_note)
      << "\""
      << ",\"rootless_scale\":\""
      << a.rootless_scale << "\""
      << ",\"guest_performance\":\""
      << a.guest_performance << "\""
      << ",\"cpu_pinning\":"
      << (a.cpu_pinning ? "true" : "false")
      << ",\"guest_resolution\":\""
      << vm_settings_json_escape(
             a.guest_resolution)
      << "\""
      << ",\"guest_resolution_auto\":"
      << (a.guest_resolution_auto
              ? "true" : "false")
      << ",\"guest_refresh_rate\":\""
      << vm_settings_json_escape(
             a.guest_refresh_rate)
      << "\""
      << ",\"host_scale\":" << a.host_scale
      << ",\"effective_scale\":"
      << a.effective_scale
      << ",\"guest_density\":"
      << a.guest_density
      << ",\"monitors\":" << a.monitors_json
      << ",\"cpus\":" << a.cpus
      << ",\"memory_mib\":" << a.memory_mib
      << ",\"disk_path\":\""
      << vm_settings_json_escape(a.disk_path)
      << "\""
      << ",\"disk_virtual_bytes\":"
      << (a.disk_ok ? a.disk_virtual_bytes
                    : uint64_t{0})
      << ",\"disk_file_bytes\":"
      << (a.disk_ok ? a.disk_file_bytes
                    : uint64_t{0})
      << ",\"disk_format\":\""
      << vm_settings_json_escape(
             a.disk_ok ? a.disk_format : "")
      << "\""
      << ",\"smbios\":" << a.smbios_json
      << ",\"sip\":" << a.sip_json
      << ",\"agent_iso\":{\"path\":\""
      << vm_settings_json_escape(
             a.agent_iso_path)
      << "\",\"built\":"
      << (a.agent_iso_built ? "true"
                            : "false")
      << ",\"mounted\":"
      << (a.agent_iso_mounted ? "true"
                              : "false")
      << ",\"applies\":\"next-start\""
      << ",\"auto_run_in_macos\":false"
      << ",\"install_routes\":[";
    bool first = true;
    for (const auto& route :
         a.install_routes) {
        if (!first) o << ',';
        first = false;
        o << '"'
          << vm_settings_json_escape(route)
          << '"';
    }
    o << "]}"
      << ",\"guest\":{\"agent_connected\":"
      << (a.guest_agent_connected ? "true"
                                  : "false")
      << ",\"screen_recording\":\""
      << a.screen_recording << "\""
      << ",\"session_status\":\""
      << a.session_status << "\"}"
      << ",\"import\":{\"origin\":\""
      << vm_settings_json_escape(
             a.import_origin)
      << "\",\"phase\":\""
      << vm_settings_json_escape(
             a.import_phase)
      << "\",\"files\":[";
    first = true;
    for (const auto& file :
         a.import_files) {
        if (!first) o << ',';
        first = false;
        o << '"'
          << vm_settings_json_escape(file)
          << '"';
    }
    o << "]}"
      << ",\"delete\":{\"bytes\":"
      << (a.delete_ok ? a.delete_bytes
                      : uint64_t{0})
      << ",\"running\":"
      << (a.delete_ok && a.delete_running
              ? "true" : "false")
      << ",\"warnings\":[";
    if (a.delete_ok) {
        first = true;
        for (const auto& warning :
             a.delete_warnings) {
            if (!first) o << ',';
            first = false;
            o << '"'
              << vm_settings_json_escape(
                     warning)
              << '"';
        }
    }
    o << "],\"error\":\""
      << vm_settings_json_escape(
             a.delete_ok ? ""
                         : a.delete_error)
      << "\"}"
      << ",\"applies\":{\"display_mode\":\""
      << a.applies_display_mode << "\""
      << ",\"rootless_backend\":\""
      << a.applies_rootless_backend << "\""
      << ",\"rootless_scale\":\""
      << a.applies_rootless_scale << "\""
      << ",\"cpus\":\"next-start\""
      << ",\"memory_mib\":\"next-start\""
      << ",\"hdd\":\"stopped-only\""
      << ",\"smbios\":\"next-start\""
      << ",\"sip\":\"next-start\""
      << ",\"agent_iso\":\"next-start\""
      << ",\"guest_resolution\":"
         "\"next-start\""
      << ",\"guest_refresh_rate\":"
         "\"next-start\""
      << ",\"guest_performance\":\""
      << a.applies_guest_performance
      << "\""
      << ",\"cpu_pinning\":\""
      << a.applies_cpu_pinning << "\"}"
      << "}";
    return o.str();
}

}  // namespace lsm::runtime
