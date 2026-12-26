#pragma once
// Parity item 119: the daemon
// VM SIP answers
// (GET /api/vm/sip,
// POST /api/vm/sip and
// POST /api/vm/sip/restore,
// including the sip status
// object the VM settings
// answer embeds). On Linux
// they answer the SIP status
// (ok, error, csr value/hex,
// csr_present, profile,
// boot_args, running,
// temporary/pending flags,
// pending/original csr hex,
// original_boot_args,
// backup_path, can_restore,
// options, applies), the GET
// name wrapper, the queued /
// applied / restored results
// and the needs_stop refusal,
// all with the Linux escaping
// (quote, backslash, newline
// and carriage return; a tab
// or another control
// character stays raw). The
// Windows daemon answered the
// same fields in the same
// order but escaped its
// strings its own way (a
// carriage return or a
// control character dropped,
// a tab escaped), so a
// boot_args, backup_path or
// error carrying one did not
// read back the same on
// Windows. Both daemons now
// build the answers here (the
// Linux bytes verbatim); each
// keeps its own OpenCore
// inspection and running
// decision, passed in by the
// caller.
#include <cstdint>
#include <sstream>
#include <string>

namespace lsm::runtime {

// The Linux daemon's esc(),
// verbatim.
inline std::string vm_sip_json_escape(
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

struct VmSipStatusAnswer {
    bool ok = false;
    std::string error;
    uint32_t csr_value = 0;
    std::string csr_value_hex;
    bool csr_present = false;
    std::string profile;
    std::string boot_args;
    bool running = false;
    bool temporary_active = false;
    bool pending_apply = false;
    bool pending_restore = false;
    std::string pending_csr_hex;
    std::string original_csr_hex;
    std::string original_boot_args;
    std::string backup_path;
    bool can_restore = false;
    // csr_options_json() output,
    // built by the caller.
    std::string options_json;
};

// The sip status object, in
// the Linux field order.
inline std::string vm_sip_status_json(
    const VmSipStatusAnswer& a) {
    std::ostringstream o;
    o << "{\"ok\":"
      << (a.ok ? "true" : "false")
      << ",\"error\":\""
      << vm_sip_json_escape(a.error)
      << "\",\"csr_value\":" << a.csr_value
      << ",\"csr_value_hex\":\""
      << a.csr_value_hex
      << "\",\"csr_present\":"
      << (a.csr_present ? "true" : "false")
      << ",\"profile\":\"" << a.profile
      << "\",\"boot_args\":\""
      << vm_sip_json_escape(a.boot_args)
      << "\",\"running\":"
      << (a.running ? "true" : "false")
      << ",\"temporary_active\":"
      << (a.temporary_active ? "true"
                              : "false")
      << ",\"pending_apply\":"
      << (a.pending_apply ? "true" : "false")
      << ",\"pending_restore\":"
      << (a.pending_restore ? "true"
                             : "false")
      << ",\"pending_csr_hex\":\""
      << a.pending_csr_hex
      << "\",\"original_csr_hex\":\""
      << a.original_csr_hex
      << "\",\"original_boot_args\":\""
      << vm_sip_json_escape(
             a.original_boot_args)
      << "\",\"backup_path\":\""
      << vm_sip_json_escape(a.backup_path)
      << "\",\"can_restore\":"
      << (a.can_restore ? "true" : "false")
      << ",\"options\":" << a.options_json
      << ",\"applies\":\"next-start\"}";
    return o.str();
}

// GET /api/vm/sip, in the
// Linux field order.
inline std::string vm_sip_get_json(
    const std::string& name,
    const std::string& sip_json) {
    return "{\"ok\":true,\"name\":\"" +
           vm_sip_json_escape(name) +
           "\",\"sip\":" + sip_json + "}";
}

// POST /api/vm/sip and
// /api/vm/sip/restore queued
// result (running VM).
inline std::string vm_sip_queued_json(
    const std::string& sip_json) {
    return "{\"ok\":true,\"queued\":true,"
           "\"applies\":\"next-start\","
           "\"sip\":" +
           sip_json + "}";
}

// POST /api/vm/sip applied
// result (stopped VM).
inline std::string vm_sip_applied_json(
    const std::string& backup_path,
    const std::string& sip_json) {
    return "{\"ok\":true,\"queued\":false,"
           "\"applies\":\"next-start\","
           "\"backup_path\":\"" +
           vm_sip_json_escape(backup_path) +
           "\",\"sip\":" + sip_json + "}";
}

// POST /api/vm/sip/restore
// restored result (stopped
// VM).
inline std::string vm_sip_restored_json(
    bool restored,
    const std::string& sip_json) {
    return std::string(
               "{\"ok\":true,\"queued\":false,"
               "\"restored\":") +
           (restored ? "true" : "false") +
           ",\"applies\":\"next-start\","
           "\"sip\":" +
           sip_json + "}";
}

// The 409 needs_stop refusal
// for apply_when=now on a
// running VM; restore picks
// the Linux restore wording.
inline std::string vm_sip_needs_stop_json(
    const std::string& name, bool restore) {
    return "{\"ok\":false,"
           "\"needs_stop\":true,"
           "\"error\":\"VM '" +
           vm_sip_json_escape(name) +
           (restore
                ? "' is running. Stop it to "
                  "restore SIP settings now, "
                  "or queue the restore for "
                  "the next start.\"}"
                : "' is running. Stop it to "
                  "apply SIP settings now, "
                  "or queue them for the "
                  "next start.\"}");
}

}  // namespace lsm::runtime
