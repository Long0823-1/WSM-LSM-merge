#pragma once
// Parity item 121: the daemon
// agent-ISO and disk answers
// (POST /api/vm/agent-iso,
// POST /api/disk/import and
// POST /api/disk/resize). On
// Linux they answer the action
// and script output with the
// install routes (SSH first,
// then the ISO), the import
// result (mode, output,
// wrapped, note,
// imported_state_recorded, the
// agent_iso block, the
// next_step naming both
// routes, and info) and the
// resize note, all with the
// Linux escaping (quote,
// backslash, newline and
// carriage return; a tab or
// another control character
// stays raw). The Windows
// daemon answered the same
// fields in the same order
// but escaped its strings its
// own way (a carriage return
// or a control character
// dropped, a tab escaped),
// listed the ISO route first
// with different SSH wording,
// and its import next_step
// named only the ISO route,
// so CRLF/tabbed script
// output and paths did not
// read back the same and the
// SSH route was missing from
// the import guidance. Both
// daemons now build the
// answers here (the Linux
// bytes verbatim, with each
// OS's own SSH-target
// environment name passed in:
// LSM_GUEST_SSH_TARGET on
// Linux, WSM_GUEST_SSH_TARGET
// on Windows); each keeps its
// own ISO/import/resize
// mechanics.
#include <string>

namespace lsm::runtime {

// The Linux daemon's esc(),
// verbatim.
inline std::string disk_json_escape(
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

// POST /api/vm/agent-iso, in
// the Linux field order.
inline std::string agent_iso_answer_json(
    const std::string& action,
    const std::string& output,
    const std::string& ssh_target_env) {
    return "{\"ok\":true,\"action\":\"" +
           disk_json_escape(action) +
           "\",\"output\":\"" +
           disk_json_escape(output) +
           "\",\"applies\":\"next-start\""
           ",\"auto_run_in_macos\":false"
           ",\"install_routes\":[\"ssh: lsm "
           "guest-agent install (Remote "
           "Login + " +
           ssh_target_env +
           ")\",\"iso: double-click "
           "install.command on the "
           "LSM_AGENT volume\"]}";
}

// POST /api/disk/import, in
// the Linux field order.
// info_json is the caller's
// disk_info_json() output.
inline std::string disk_import_answer_json(
    const std::string& mode,
    const std::string& output_path,
    const std::string& wrapped_path,
    const std::string& note,
    bool imported_state_recorded,
    bool agent_iso_attempted,
    bool agent_iso_ok,
    const std::string& agent_iso_output,
    const std::string& info_json,
    const std::string& ssh_target_env) {
    return "{\"ok\":true,\"mode\":\"" + mode +
           "\",\"output\":\"" +
           disk_json_escape(output_path) +
           "\",\"wrapped\":\"" +
           disk_json_escape(wrapped_path) +
           "\",\"note\":\"" +
           disk_json_escape(note) +
           "\",\"imported_state_recorded\":" +
           (imported_state_recorded ? "true"
                                    : "false") +
           ",\"agent_iso\":{\"attempted\":" +
           (agent_iso_attempted ? "true"
                                : "false") +
           ",\"ok\":" +
           (agent_iso_ok ? "true" : "false") +
           ",\"output\":\"" +
           disk_json_escape(agent_iso_output) +
           "\",\"applies\":\"next-start\""
           ",\"auto_run_in_macos\":false}"
           ",\"next_step\":\"After booting "
           "the imported macOS: run 'lsm "
           "guest-agent install' over SSH "
           "(Remote Login + " +
           ssh_target_env +
           "), or double-click "
           "install.command on the "
           "LSM_AGENT volume. macOS does "
           "not auto-run the ISO.\""
           ",\"info\":" +
           info_json + "}";
}

// POST /api/disk/resize, in
// the Linux field order.
inline std::string disk_resize_answer_json(
    const std::string& note) {
    return "{\"ok\":true,\"note\":\"" +
           disk_json_escape(note) + "\"}";
}

}  // namespace lsm::runtime
