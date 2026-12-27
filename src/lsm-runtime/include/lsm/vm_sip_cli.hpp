#pragma once
// Portable helpers for `lsm vm sip …` (shared by the Linux and
// Windows CLIs): the offline `show` text, VM-name validation and
// the daemon delegation (parity item 168). The
// csr/boot-args values themselves are read from opencore.qcow2 by
// smbios.cpp (compiled on both platforms; needs qemu-img, ESP FAT
// access is native). No OS headers: unit-testable on both
// platforms.
#include <cstdint>
#include <cstdio>
#include <string>

namespace lsm::runtime {

// A VM name is a single folder name under runtime/reims-ctl/vms.
// Reject anything that could escape that folder on either OS.
inline bool vm_sip_cli_valid_name(const std::string& name) {
    if (name.empty() || name == "." || name == "..") return false;
    return name.find_first_of("/\\") == std::string::npos &&
           name.find("..") == std::string::npos;
}

// Offline `lsm vm sip show <name>` output. Byte-identical to the
// historical Linux CLI output; the Linux CLI appends its temporary
// CSR state block after this when one exists.
inline std::string vm_sip_show_text(const std::string& name, uint32_t csr,
                                    const std::string& boot_args) {
    char hex[16];
    std::snprintf(hex, sizeof hex, "0x%X", csr);
    return "VM: " + name + "\ncsr-active-config: " + hex +
           "\nboot-args: " + (boot_args.empty() ? "(empty)" : boot_args) +
           "\n";
}

// Parity item 168: with the daemon up, `lsm vm sip` delegates
// to it, as on Linux: `show` prints the daemon JSON, and
// `apply`/`restore` post apply_when=next_start, so a running
// VM queues the change for the next start even without
// --queue. The Windows CLI always ran the offline path, so
// with the daemon up `show` printed the offline text instead
// of the JSON and a running VM without --queue was refused
// instead of queued. Only with no daemon does either CLI
// take the offline path. These are the Linux path, body and
// exit-code rules verbatim; both CLIs build through them.
inline bool vm_sip_cli_daemon_up(const std::string& health_body) {
    return health_body.find("\"ok\"") != std::string::npos;
}
inline std::string vm_sip_cli_daemon_path(const std::string& action,
                                          const std::string& name) {
    return "/api/vm/sip" +
           std::string(action == "restore" ? "/restore" : "") +
           "?name=" + name;
}
inline std::string vm_sip_cli_json_esc(const std::string& s) {
    std::string o;
    for (unsigned char c : s) {
        if (c == '"' || c == '\\') { o += '\\'; o += c; }
        else if (c == '\n') o += "\\n";
        else if (c == '\r') o += "\\r";
        else if (c == '\t') o += "\\t";
        else if (c < 0x20) {
            char b[8];
            std::snprintf(b, sizeof(b), "\\u%04x", c);
            o += b;
        } else o += c;
    }
    return o;
}
inline std::string vm_sip_cli_daemon_body(
    const std::string& action, const std::string& profile,
    const std::string& custom, bool temporary,
    const std::string& boot_args, bool boot_args_set,
    bool boot_args_confirmed) {
    if (action != "apply")
        return "{\"apply_when\":\"next_start\"}";
    return "{\"csr_profile\":\"" + vm_sip_cli_json_esc(profile) +
           "\",\"csr_custom\":\"" + vm_sip_cli_json_esc(custom) +
           "\",\"csr_temporary\":" + (temporary ? "true" : "false") +
           ",\"boot_args\":\"" + vm_sip_cli_json_esc(boot_args) +
           "\",\"boot_args_set\":" + (boot_args_set ? "true" : "false") +
           ",\"boot_args_confirmed\":" +
           (boot_args_confirmed ? "true" : "false") +
           ",\"apply_when\":\"next_start\"}";
}
inline int vm_sip_cli_daemon_exit_code(const std::string& resp) {
    return resp.find("\"ok\":true") != std::string::npos ? 0 : 1;
}

}  // namespace lsm::runtime
