#pragma once
// Parity item 122: the daemon
// VM select answers
// (POST /api/vm/select). On
// Linux selecting a VM answers
// ok and current with the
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
// dropped, a tab escaped), so
// a VM name carrying one did
// not read back the same on
// Windows. Both daemons now
// build the answers here (the
// Linux bytes verbatim);
// Windows keeps its 409
// restart_required answer for
// selecting another VM (the
// daemon still serves one VM
// at a time; live switching
// stays excluded), with its
// own error wording passed
// in.
//
// Parity item 180: a select
// rejection (invalid name or
// no such VM) is the Linux
// 400 on both OSes. The
// Windows daemon answered a
// missing VM 404, so the same
// POST /api/vm/select read
// back a different status on
// Windows. Both daemons now
// decide the rejection here
// (the Linux code and error
// text verbatim); Windows
// keeps its 409
// restart_required and its
// save-failure 500, which
// have no Linux counterpart.
#include <string>

namespace lsm::runtime {

// The Linux daemon's esc(),
// verbatim.
inline std::string vm_select_json_escape(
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

// POST /api/vm/select, in the
// Linux field order.
inline std::string vm_select_current_json(
    const std::string& current) {
    return "{\"ok\":true,\"current\":\"" +
           vm_select_json_escape(current) +
           "\"}";
}

// Windows only: selecting
// another VM persists it for
// the next daemon start and
// answers 409
// restart_required. The error
// wording is the caller's
// own.
inline std::string
vm_select_restart_required_json(
    const std::string& error,
    const std::string& current,
    const std::string& selected) {
    return "{\"ok\":false,\"error\":\"" +
           vm_select_json_escape(error) +
           "\",\"current\":\"" +
           vm_select_json_escape(current) +
           "\",\"selected\":\"" +
           vm_select_json_escape(selected) +
           "\",\"restart_required\":true}";
}

// POST /api/vm/select
// rejection, in the Linux
// order: the name first, then
// the VM folder. code 0 means
// the selection may proceed.
struct VmSelectRejection {
    int code = 0;
    std::string error;
};

inline VmSelectRejection
vm_select_rejection(bool valid_name,
                    bool vm_exists,
                    const std::string& name) {
    if (!valid_name)
        return {400, "invalid VM name"};
    if (!vm_exists)
        return {400, "VM not found: " + name};
    return {};
}

}  // namespace lsm::runtime
