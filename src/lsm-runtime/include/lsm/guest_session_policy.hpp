#pragma once
#include <functional>
#include <string>
#include <vector>

namespace lsm::runtime {

// Host-side integration for src/lsm-guest/agent/lsm-session-policy.sh.
// The guest script owns auto-login/sleep/screen-lock changes. Passwords are
// prompted for only inside macOS (interactive SSH terminal); they are never
// accepted by the daemon API, argv, environment, settings, or logs here.
struct GuestSessionHostStatus {
    bool script_present = false;
    std::string script_path;
    bool ssh_target_configured = false;
    std::string ssh_target;
    int ssh_port = 2222;
    std::string remote_script_path = "~/.local/share/lsm/lsm-session-policy.sh";
    std::string manual_enable_command;
    std::string manual_disable_command;
};

std::string find_guest_session_script(const std::string& root);
GuestSessionHostStatus guest_session_host_status(const std::string& root, int ssh_port);
std::string guest_session_status_json(const GuestSessionHostStatus& status,
                                      bool guest_bridge_connected,
                                      long long vm_pid,
                                      const std::string& vm_state);
bool valid_guest_session_user(const std::string& user);

// Refusal text for POST /api/guest-session/enable|disable on either
// daemon: enable/disable run interactively so sudo/account prompts
// stay inside macOS, and passwords are never accepted by the API.
// Only the host-terminal wording differs per platform.
std::string guest_session_api_refusal(bool enable);

// SSH argv builders. Enable/disable intentionally allocate a terminal so
// sudo/account-password prompts stay in the guest session.
std::vector<std::string> guest_session_ssh_argv(const GuestSessionHostStatus& status,
                                                const std::string& command,
                                                const std::string& user,
                                                bool replace_existing,
                                                bool interactive);
std::vector<std::string> guest_session_mkdir_argv(const GuestSessionHostStatus& status);
std::vector<std::string> guest_session_scp_argv(const GuestSessionHostStatus& status);

// Run argv capturing merged stdout+stderr (POSIX fork/exec on Linux,
// CreateProcess with a pipe on Windows, where ssh.exe/scp.exe are the
// Windows OpenSSH client). Returns the exit code, or 127 when the
// program could not be started.
int guest_session_run_capture(const std::vector<std::string>& argv,
                              std::string& out);

// Optional macOS account name for verify, from the environment:
// LSM_GUEST_USER (WSM_GUEST_USER also honoured on Linux, as before;
// on Windows WSM_GUEST_USER wins and LSM_GUEST_USER is the alias).
std::string guest_session_user_from_env();

// POST /api/guest-session/verify logic shared by both daemons: a
// connected guest agent runs inside the logged-in Aqua session, so it
// verifies by itself; otherwise the guest is asked over non-interactive
// SSH (BatchMode, no password path). run_capture is injectable for
// tests. On failure err carries the exact daemon error text (only the
// environment-variable names and the fresh-install claim differ per
// platform).
bool guest_session_verify(
    bool guest_bridge_connected, const GuestSessionHostStatus& status,
    const std::string& user,
    const std::function<int(const std::vector<std::string>&, std::string&)>&
        run_capture,
    std::string& err);

} // namespace lsm::runtime
