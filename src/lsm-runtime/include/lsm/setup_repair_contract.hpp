#pragma once
#include <cctype>
#include <cstdlib>
#include <sstream>
#include <string>

namespace lsm::runtime {
// Parity item 45: the Windows repair/deploy SSH target follows the
// served VM. POST /api/setup/repair defaulted its SSH port to a
// hardcoded 2222 even though the served VM's vm.toml [network]
// ssh_port is the source of truth on Windows (ssh_port.hpp: the
// forward moves to a free port when 2222 is taken, and everything
// else reads it back from vm.toml) -- so repairing a VM whose
// forward had moved dialled whatever else listened on 2222, or
// nothing. Linux defaults the same endpoint to its configured
// ssh_forward_port. The legacy POST /api/provision/deploy-agent
// was worse: no Manager caller, Linux has no such endpoint, it
// interpolated the raw request body into a PowerShell command
// line, defaulted the guest user to "user", fixed port 2222, and
// pointed at <root>\scripts\provision-guest.ps1 whose DeployAgent
// payload path (src\lsm-guest-agent) exists only in a source
// checkout, not the installed layout. It is retired with 410
// like provision/start and provision/delete (item 44), pointing
// at the item 30 `lsm guest-agent install` route. Rules are
// shared header-only helpers so both OS test suites pin them;
// Linux behaviour/strings are unchanged.

inline constexpr int kDefaultRepairSshPort = 2222;

// `ssh_port = N` from a vm.toml text; 2222 when the file text or
// key is missing/invalid. Same acceptance as the Windows
// runtime_ssh_port reader it backs (line-initial key, optional
// spaces around '=').
inline int parse_ssh_port_toml(const std::string& text) {
    size_t at = 0;
    while ((at = text.find("ssh_port", at)) != std::string::npos) {
        const bool line_start = at == 0 || text[at - 1] == '\n' ||
                                text[at - 1] == ' ' || text[at - 1] == '\t';
        size_t p = at + 8;
        at = p;
        if (!line_start) continue;
        while (p < text.size() && (text[p] == ' ' || text[p] == '\t')) ++p;
        if (p >= text.size() || text[p] != '=') continue;
        ++p;
        while (p < text.size() && (text[p] == ' ' || text[p] == '\t')) ++p;
        const int v = std::atoi(text.c_str() + p);
        if (v > 0 && v < 65536) return v;
    }
    return kDefaultRepairSshPort;
}

struct SetupRepairRequest {
    std::string vm;
    int port = 0;            // explicit body port, 0 = use vm.toml
    bool valid = false;      // VM name passes the Windows check
};

// Body: "<vm> <ssh port>", both optional (empty body = the served
// VM). An out-of-range port token is ignored, as before, so the
// vm.toml port applies instead of a bogus explicit one.
inline SetupRepairRequest parse_setup_repair_body(const std::string& body,
                                                  const std::string& current_vm) {
    SetupRepairRequest r;
    r.vm = current_vm;
    std::istringstream in(body);
    std::string v;
    int p = 0;
    if (in >> v) r.vm = v;
    if (in >> p && p > 0 && p < 65536) r.port = p;
    r.valid = !r.vm.empty() && r.vm.size() < 40;
    for (char c : r.vm)
        if (!(std::isalnum(static_cast<unsigned char>(c)) || c == '-' ||
              c == '_'))
            r.valid = false;
    return r;
}

// Explicit body port wins; otherwise the named VM's vm.toml port.
inline int resolve_setup_repair_port(const SetupRepairRequest& req,
                                     const std::string& vm_toml_text) {
    return req.port > 0 ? req.port : parse_ssh_port_toml(vm_toml_text);
}

// Parity item 46: the remaining Windows guest-SSH routes follow
// the served VM too. `lsm guest-agent install`, `lsm guest-session
// ...` and the daemon guest-session status/verify resolved their
// SSH port from WSM_SSH_PORT/LSM_SSH_PORT with a hardcoded 2222
// fallback, ignoring the served VM's vm.toml ssh_port -- the same
// moved-forward defect item 45 fixed for setup/repair, so those
// routes dialled whatever else listened on 2222. An explicit valid
// env port still wins (WSM_* first, LSM_* alias, 1024-65535 as
// before); unset or invalid env now falls back to the VM's
// vm.toml port instead of 2222. Linux resolves its forward from
// its configured ssh_forward_port and is unchanged.
inline int resolve_guest_ssh_port(const char* wsm_env, const char* lsm_env,
                                  const std::string& vm_toml_text) {
    for (const char* v : {wsm_env, lsm_env}) {
        if (!v || !*v) continue;
        char* end = nullptr;
        const long port = std::strtol(v, &end, 10);
        if (end && !*end && port >= 1024 && port <= 65535)
            return static_cast<int>(port);
        break;  // first non-empty env wins, even when invalid
    }
    return parse_ssh_port_toml(vm_toml_text);
}

inline constexpr const char* kDeployAgentRetiredError =
    "Use 'lsm guest-agent install'.";

}  // namespace lsm::runtime
