#include "lsm/guest_session_policy.hpp"
#include <cstdlib>
#include <filesystem>
#ifdef _WIN32
#include <windows.h>
#include <vector>
#else
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>
#endif

namespace fs = std::filesystem;
namespace lsm::runtime {
namespace {
fs::path exe_dir() {
#ifdef _WIN32
    std::vector<char> buf(32768);
    DWORD n = GetModuleFileNameA(nullptr, buf.data(),
                                 static_cast<DWORD>(buf.size()));
    if (n == 0 || n >= buf.size()) return fs::current_path();
    return fs::path(std::string(buf.data(), n)).parent_path();
#else
    char buf[4096]{};
    ssize_t n = ::readlink("/proc/self/exe", buf, sizeof(buf) - 1);
    if (n <= 0) return fs::current_path();
    return fs::path(std::string(buf, static_cast<size_t>(n))).parent_path();
#endif
}
std::string esc(const std::string& s) {
    std::string o;
    for (char c : s) {
        if (c == '"' || c == '\\') o += '\\';
        if (c == '\n') o += "\\n";
        else if (c == '\r') o += "\\r";
        else if (c == '\t') o += "\\t";
        else o += c;
    }
    return o;
}
std::string env_or_empty(const char* name) {
    const char* v = std::getenv(name);
    return v && *v ? v : "";
}
// Windows naming: WSM_* is accepted first, the LSM_* name the Linux
// build uses stays as a compatibility alias. Linux reads LSM_* only,
// exactly as before.
std::string env_alias_or_empty(const char* wsm_name, const char* lsm_name) {
#ifdef _WIN32
    if (auto v = env_or_empty(wsm_name); !v.empty()) return v;
#else
    (void)wsm_name;
#endif
    return env_or_empty(lsm_name);
}
} // namespace

bool valid_guest_session_user(const std::string& user) {
    if (user.empty() || user == "root" || user == "loginwindow" || user == "_mbsetupuser")
        return false;
    for (unsigned char c : user) {
        bool ok = (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') ||
                  (c >= '0' && c <= '9') || c == '.' || c == '_' || c == '-';
        if (!ok) return false;
    }
    return true;
}

std::string find_guest_session_script(const std::string& root) {
    std::vector<fs::path> candidates;
    if (auto p = env_alias_or_empty("WSM_GUEST_SESSION_SCRIPT", "LSM_GUEST_SESSION_SCRIPT"); !p.empty()) candidates.emplace_back(p);
#ifdef _WIN32
    candidates.push_back(exe_dir() / "guest" / "lsm-session-policy.sh");
    candidates.push_back(exe_dir() / "share" / "lsm" / "guest" / "lsm-session-policy.sh");
    candidates.push_back(exe_dir() / "lsm-session-policy.sh");
#endif
    candidates.push_back(exe_dir() / ".." / "share" / "lsm" / "guest" / "lsm-session-policy.sh");
    candidates.push_back(fs::path(root) / "share" / "lsm" / "guest" / "lsm-session-policy.sh");
    candidates.push_back(exe_dir() / ".." / "share" / "wsm" / "guest" / "lsm-session-policy.sh");  // compat
    candidates.push_back(fs::path(root) / "share" / "wsm" / "guest" / "lsm-session-policy.sh");  // compat
    candidates.push_back(fs::path(root) / "guest" / "lsm-session-policy.sh");
    candidates.push_back(fs::path(root) / "src" / "lsm-guest" / "agent" / "lsm-session-policy.sh");
    candidates.push_back(exe_dir() / ".." / ".." / "src" / "lsm-guest" / "agent" / "lsm-session-policy.sh");
    candidates.push_back(fs::current_path() / "src" / "lsm-guest" / "agent" / "lsm-session-policy.sh");
#ifdef _WIN32
    if (auto profile = env_or_empty("USERPROFILE"); !profile.empty()) {
        candidates.push_back(fs::path(profile) / ".local" / "share" / "lsm" / "guest" / "lsm-session-policy.sh");
    }
#endif
    if (auto home = env_or_empty("HOME"); !home.empty()) {
        candidates.push_back(fs::path(home) / ".local" / "share" / "lsm" / "guest" / "lsm-session-policy.sh");
        candidates.push_back(fs::path(home) / ".local" / "share" / "wsm" / "guest" / "lsm-session-policy.sh");  // compat
    }
    for (auto& p : candidates) {
        std::error_code ec;
        auto n = fs::weakly_canonical(p, ec);
        if (fs::is_regular_file(n, ec)) return n.string();
    }
    return {};
}

GuestSessionHostStatus guest_session_host_status(const std::string& root, int ssh_port) {
    GuestSessionHostStatus s;
    s.script_path = find_guest_session_script(root);
    s.script_present = !s.script_path.empty();
    s.ssh_target = env_alias_or_empty("WSM_GUEST_SSH_TARGET", "LSM_GUEST_SSH_TARGET");
    s.ssh_target_configured = !s.ssh_target.empty();
    s.ssh_port = ssh_port > 0 ? ssh_port : 2222;
    s.manual_enable_command = "lsm guest-session enable";
    s.manual_disable_command = "lsm guest-session disable";
    return s;
}

std::string guest_session_status_json(const GuestSessionHostStatus& s,
                                      bool guest_bridge_connected,
                                      long long vm_pid,
                                      const std::string& vm_state) {
    return std::string("{\"ok\":true") +
        ",\"script_present\":" + (s.script_present ? "true" : "false") +
        ",\"script_path\":\"" + esc(s.script_path) + "\"" +
        ",\"remote_script_path\":\"" + esc(s.remote_script_path) + "\"" +
        ",\"ssh_target_configured\":" + (s.ssh_target_configured ? "true" : "false") +
        ",\"ssh_target\":\"" + esc(s.ssh_target) + "\"" +
        ",\"ssh_port\":" + std::to_string(s.ssh_port) +
        ",\"guest_bridge_connected\":" + (guest_bridge_connected ? "true" : "false") +
        ",\"vm_pid\":" + std::to_string(vm_pid) +
        ",\"vm_state\":\"" + esc(vm_state) + "\"" +
        ",\"guest_contacted\":false" +
        ",\"password_via_api\":false" +
        ",\"manual_enable_command\":\"" + esc(s.manual_enable_command) + "\"" +
        ",\"manual_disable_command\":\"" + esc(s.manual_disable_command) + "\"" +
        ",\"note\":\"Enable/disable run interactively inside macOS; the account password is never accepted by this API.\"}";
}

std::string guest_session_api_refusal(bool enable) {
#ifdef _WIN32
    // Fresh-install automation is not ported to Windows yet, so do not
    // claim it configures auto-login there.
    return enable
        ? "Run 'lsm guest-session enable' in a Windows terminal; it "
          "prompts inside macOS and passwords are not accepted by this API."
        : "Run 'lsm guest-session disable' in a Windows terminal. It "
          "restores the settings captured before enable; passwords are "
          "not accepted by this API.";
#else
    return enable
        ? "Fresh installs configure auto-login automatically. For an "
          "imported disk, run 'lsm guest-session enable' in a Linux "
          "terminal; it prompts inside macOS and passwords are not "
          "accepted by this API."
        : "Run 'lsm guest-session disable' in a Linux terminal. It "
          "restores the settings captured before enable; passwords are "
          "not accepted by this API.";
#endif
}

namespace {
std::vector<std::string> ssh_base(const GuestSessionHostStatus& s, bool interactive) {
    std::vector<std::string> a = {"ssh"};
    if (interactive) a.push_back("-tt");
    else {
        a.push_back("-o"); a.push_back("BatchMode=yes");
    }
    a.push_back("-o"); a.push_back("ConnectTimeout=5");
    a.push_back("-p"); a.push_back(std::to_string(s.ssh_port));
    if (auto key = env_alias_or_empty("WSM_GUEST_SSH_KEY", "LSM_GUEST_SSH_KEY"); !key.empty()) {
        a.push_back("-i"); a.push_back(key);
    }
    a.push_back(s.ssh_target);
    return a;
}
} // namespace

std::vector<std::string> guest_session_ssh_argv(const GuestSessionHostStatus& s,
                                                const std::string& command,
                                                const std::string& user,
                                                bool replace_existing,
                                                bool interactive) {
    auto a = ssh_base(s, interactive);
    std::string remote = "sh ~/.local/share/lsm/lsm-session-policy.sh " + command;
    if (!user.empty()) remote += " --user " + user; // validated by caller
    if (replace_existing) remote += " --replace-existing";
    a.push_back(remote);
    return a;
}
std::vector<std::string> guest_session_mkdir_argv(const GuestSessionHostStatus& s) {
    auto a = ssh_base(s, false);
    a.push_back("mkdir -p ~/.local/share/lsm");
    return a;
}
std::vector<std::string> guest_session_scp_argv(const GuestSessionHostStatus& s) {
    std::vector<std::string> a = {"scp", "-o", "BatchMode=yes", "-o", "ConnectTimeout=5",
                                  "-P", std::to_string(s.ssh_port)};
    if (auto key = env_alias_or_empty("WSM_GUEST_SSH_KEY", "LSM_GUEST_SSH_KEY"); !key.empty()) {
        a.push_back("-i"); a.push_back(key);
    }
    a.push_back(s.script_path);
    a.push_back(s.ssh_target + ":.local/share/lsm/lsm-session-policy.sh");
    return a;
}

int guest_session_run_capture(const std::vector<std::string>& argv,
                              std::string& out) {
    out.clear();
    if (argv.empty()) return 127;
#ifdef _WIN32
    // CreateProcess with stdout+stderr merged into one pipe, mirroring
    // the POSIX capture below (same pattern as guest_app_sync). A spawn
    // failure names the program instead of failing silently: ssh.exe is
    // the Windows OpenSSH client optional feature.
    auto quote = [](const std::string& a) {
        if (!a.empty() && a.find_first_of(" \t\"") == std::string::npos)
            return a;
        std::string q = "\"";
        size_t backslashes = 0;
        for (char c : a) {
            if (c == '\\') { ++backslashes; continue; }
            if (c == '"') q.append(backslashes * 2 + 1, '\\');
            else q.append(backslashes, '\\');
            backslashes = 0;
            q += c;
        }
        q.append(backslashes * 2, '\\');
        return q + "\"";
    };
    std::string cmdline;
    for (size_t i = 0; i < argv.size(); ++i) {
        if (i) cmdline += ' ';
        cmdline += quote(argv[i]);
    }
    SECURITY_ATTRIBUTES sa{sizeof(sa), nullptr, TRUE};
    HANDLE read_pipe = nullptr, write_pipe = nullptr;
    if (!CreatePipe(&read_pipe, &write_pipe, &sa, 0)) return 127;
    SetHandleInformation(read_pipe, HANDLE_FLAG_INHERIT, 0);
    HANDLE nul = CreateFileA("NUL", GENERIC_READ,
                             FILE_SHARE_READ | FILE_SHARE_WRITE, &sa,
                             OPEN_EXISTING, 0, nullptr);
    STARTUPINFOA si{};
    si.cb = sizeof(si);
    si.dwFlags = STARTF_USESTDHANDLES;
    si.hStdInput = nul;
    si.hStdOutput = write_pipe;
    si.hStdError = write_pipe;
    PROCESS_INFORMATION pi{};
    std::vector<char> mutable_cmd(cmdline.begin(), cmdline.end());
    mutable_cmd.push_back('\0');
    BOOL ok = CreateProcessA(nullptr, mutable_cmd.data(), nullptr, nullptr,
                             TRUE, CREATE_NO_WINDOW, nullptr, nullptr, &si,
                             &pi);
    CloseHandle(write_pipe);
    if (nul != INVALID_HANDLE_VALUE) CloseHandle(nul);
    if (!ok) {
        CloseHandle(read_pipe);
        out = "could not run '" + argv[0] +
              "' (on Windows, ssh needs the OpenSSH client optional "
              "feature)";
        return 127;
    }
    char buf[8192];
    DWORD n = 0;
    while (ReadFile(read_pipe, buf, sizeof(buf), &n, nullptr) && n > 0)
        out.append(buf, n);
    CloseHandle(read_pipe);
    WaitForSingleObject(pi.hProcess, INFINITE);
    DWORD code = 1;
    GetExitCodeProcess(pi.hProcess, &code);
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    return static_cast<int>(code);
#else
    int pipefd[2];
    if (::pipe(pipefd) != 0) return 127;
    pid_t pid = ::fork();
    if (pid < 0) return 127;
    if (pid == 0) {
        ::dup2(pipefd[1], STDOUT_FILENO);
        ::dup2(pipefd[1], STDERR_FILENO);
        ::close(pipefd[0]);
        ::close(pipefd[1]);
        std::vector<char*> a;
        for (auto& v : argv) a.push_back(const_cast<char*>(v.c_str()));
        a.push_back(nullptr);
        ::execvp(a[0], a.data());
        ::_exit(127);
    }
    ::close(pipefd[1]);
    char buf[4096];
    ssize_t n;
    while ((n = ::read(pipefd[0], buf, sizeof(buf))) > 0)
        out.append(buf, static_cast<size_t>(n));
    ::close(pipefd[0]);
    int st = 0;
    ::waitpid(pid, &st, 0);
    return WIFEXITED(st) ? WEXITSTATUS(st) : 1;
#endif
}

std::string guest_session_user_from_env() {
#ifdef _WIN32
    // Windows naming: WSM_* first, LSM_* stays as the alias.
    if (auto v = env_or_empty("WSM_GUEST_USER"); !v.empty()) return v;
    return env_or_empty("LSM_GUEST_USER");
#else
    // Linux behaviour is unchanged, including an empty LSM_GUEST_USER
    // shadowing WSM_GUEST_USER.
    const char* u = std::getenv("LSM_GUEST_USER")
                        ? std::getenv("LSM_GUEST_USER")
                        : std::getenv("WSM_GUEST_USER");
    return u ? u : "";
#endif
}

bool guest_session_verify(
    bool guest_bridge_connected, const GuestSessionHostStatus& status,
    const std::string& user,
    const std::function<int(const std::vector<std::string>&, std::string&)>&
        run_capture,
    std::string& err) {
    // A connected guest agent runs inside the logged-in Aqua session.
    if (guest_bridge_connected) return true;
    if (!status.ssh_target_configured) {
#ifdef _WIN32
        err = "macOS guest agent is not connected and "
              "WSM_GUEST_SSH_TARGET is not set; cannot verify a "
              "logged-in session before launch.";
#else
        err = "macOS guest agent is not connected and "
              "LSM_GUEST_SSH_TARGET is not set; cannot verify a "
              "logged-in session before launch.";
#endif
        return false;
    }
    if (!user.empty() && !valid_guest_session_user(user)) {
#ifdef _WIN32
        err = "WSM_GUEST_USER is not a valid macOS user name.";
#else
        err = "LSM_GUEST_USER is not a valid macOS user name.";
#endif
        return false;
    }
    std::string out;
    int rc = run_capture(
        guest_session_ssh_argv(status, "verify-session", user, false, false),
        out);
    if (rc == 0) return true;
#ifdef _WIN32
    // Fresh-install automation is not ported to Windows yet, so do not
    // claim it configures auto-login there.
    err = "macOS is not in a logged-in Finder session, so the app was "
          "not launched. For an imported disk, finish login and run "
          "'lsm guest-session enable' once. Guest check: " +
          out;
#else
    err = "macOS is not in a logged-in Finder session, so the app was "
          "not launched. Fresh installs configure this automatically; "
          "for an imported disk, finish login and run 'lsm "
          "guest-session enable' once. Guest check: " +
          out;
#endif
    return false;
}

} // namespace lsm::runtime
