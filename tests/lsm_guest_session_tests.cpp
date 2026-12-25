// Portable `lsm guest-session` host integration
// (lsm/guest_session_policy.hpp): the same status JSON and ssh/scp
// argv must come out of the Linux and Windows CLIs. No guest is
// contacted and no password path exists.
#include "lsm/guest_session_policy.hpp"
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

static int failures = 0;
#define CHECK(cond)                                                     \
    do {                                                                \
        if (!(cond)) {                                                  \
            std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
            ++failures;                                                 \
        }                                                               \
    } while (0)

namespace fs = std::filesystem;

static void set_env(const char* name, const char* value) {
#ifdef _WIN32
    _putenv_s(name, value);
#else
    if (*value) setenv(name, value, 1);
    else unsetenv(name);
#endif
}

static std::string joined(const std::vector<std::string>& argv) {
    std::string out;
    for (auto& a : argv) out += a + " ";
    return out;
}

int main() {
    using namespace lsm::runtime;

    // User names: plain macOS account names only.
    CHECK(valid_guest_session_user("alice"));
    CHECK(valid_guest_session_user("a.b-c_d9"));
    CHECK(!valid_guest_session_user(""));
    CHECK(!valid_guest_session_user("root"));
    CHECK(!valid_guest_session_user("loginwindow"));
    CHECK(!valid_guest_session_user("_mbsetupuser"));
    CHECK(!valid_guest_session_user("alice;rm"));
    CHECK(!valid_guest_session_user("alice bob"));
    CHECK(!valid_guest_session_user("alice@host"));

    fs::path root = fs::temp_directory_path() / "lsm-guest-session-tests";
    std::error_code ec;
    fs::remove_all(root, ec);
    fs::create_directories(root / "share" / "lsm" / "guest", ec);
    fs::path script = root / "lsm-session-policy.sh";
    { std::ofstream(script) << "#!/bin/sh\n"; }
    fs::path installed =
        root / "share" / "lsm" / "guest" / "lsm-session-policy.sh";
    { std::ofstream(installed) << "#!/bin/sh\n"; }

    for (const char* name : {"WSM_GUEST_SESSION_SCRIPT",
                             "LSM_GUEST_SESSION_SCRIPT",
                             "WSM_GUEST_SSH_TARGET", "LSM_GUEST_SSH_TARGET",
                             "WSM_GUEST_SSH_KEY", "LSM_GUEST_SSH_KEY"})
        set_env(name, "");

    // Script discovery falls back to <root>/share/lsm/guest/.
    CHECK(find_guest_session_script(root.string()) ==
          fs::weakly_canonical(installed).string());

    set_env("LSM_GUEST_SESSION_SCRIPT", script.string().c_str());
    set_env("LSM_GUEST_SSH_TARGET", "alice@127.0.0.1");
    set_env("LSM_GUEST_SSH_KEY", "/keys/id_ed25519");

    auto hs = guest_session_host_status(root.string(), 2222);
    CHECK(hs.script_present);
    CHECK(hs.script_path == fs::weakly_canonical(script).string());
    CHECK(hs.ssh_target_configured);
    CHECK(hs.ssh_target == "alice@127.0.0.1");
    CHECK(hs.ssh_port == 2222);
    CHECK(hs.remote_script_path == "~/.local/share/lsm/lsm-session-policy.sh");
    // Non-positive ports fall back to the default forward.
    CHECK(guest_session_host_status(root.string(), 0).ssh_port == 2222);
    CHECK(guest_session_host_status(root.string(), -1).ssh_port == 2222);
    CHECK(guest_session_host_status(root.string(), 2200).ssh_port == 2200);

    std::string js = guest_session_status_json(hs, false, 0, "host-only");
    CHECK(js.find("\"ok\":true") != std::string::npos);
    CHECK(js.find("\"script_present\":true") != std::string::npos);
    CHECK(js.find("\"ssh_target\":\"alice@127.0.0.1\"") != std::string::npos);
    CHECK(js.find("\"ssh_port\":2222") != std::string::npos);
    CHECK(js.find("\"guest_contacted\":false") != std::string::npos);
    CHECK(js.find("\"password_via_api\":false") != std::string::npos);
    CHECK(js.find("\"manual_enable_command\":\"lsm guest-session enable\"") !=
          std::string::npos);

    // Daemon enable/disable refusal: exact text per platform (the
    // Linux strings are byte-identical to what lsmd_linux returned
    // before the helper was shared), and no password path is offered.
#ifdef _WIN32
    CHECK(guest_session_api_refusal(true) ==
          "Run 'lsm guest-session enable' in a Windows terminal; it "
          "prompts inside macOS and passwords are not accepted by this API.");
    CHECK(guest_session_api_refusal(false) ==
          "Run 'lsm guest-session disable' in a Windows terminal. It "
          "restores the settings captured before enable; passwords are "
          "not accepted by this API.");
#else
    CHECK(guest_session_api_refusal(true) ==
          "Fresh installs configure auto-login automatically. For an "
          "imported disk, run 'lsm guest-session enable' in a Linux "
          "terminal; it prompts inside macOS and passwords are not "
          "accepted by this API.");
    CHECK(guest_session_api_refusal(false) ==
          "Run 'lsm guest-session disable' in a Linux terminal. It "
          "restores the settings captured before enable; passwords are "
          "not accepted by this API.");
#endif

    // Interactive enable: terminal allocated so the password prompt
    // stays inside macOS; the key and port ride along.
    auto enable = guest_session_ssh_argv(hs, "enable", "alice", true, true);
    std::string enable_joined = joined(enable);
    CHECK(enable_joined.find("ssh -tt ") == 0);
    CHECK(enable_joined.find("-p 2222 ") != std::string::npos);
    CHECK(enable_joined.find("-i /keys/id_ed25519 ") != std::string::npos);
    CHECK(enable_joined.find("alice@127.0.0.1 sh "
                             "~/.local/share/lsm/lsm-session-policy.sh "
                             "enable --user alice --replace-existing") !=
          std::string::npos);
    CHECK(enable_joined.find("password") == std::string::npos);
    CHECK(enable_joined.find("BatchMode") == std::string::npos);

    // Non-interactive verify: BatchMode, no terminal.
    auto verify =
        guest_session_ssh_argv(hs, "verify-session", "", false, false);
    std::string verify_joined = joined(verify);
    CHECK(verify_joined.find("ssh -o BatchMode=yes ") == 0);
    CHECK(verify_joined.find("-tt") == std::string::npos);
    CHECK(verify_joined.find("lsm-session-policy.sh verify-session") !=
          std::string::npos);
    CHECK(verify_joined.find("--user") == std::string::npos);

    auto mkdir_argv = guest_session_mkdir_argv(hs);
    CHECK(joined(mkdir_argv).find("mkdir -p ~/.local/share/lsm") !=
          std::string::npos);

    auto scp = guest_session_scp_argv(hs);
    CHECK(scp.size() >= 3 && scp[0] == "scp");
    CHECK(joined(scp).find("-P 2222 ") != std::string::npos);
    CHECK(joined(scp).find("-i /keys/id_ed25519 ") != std::string::npos);
    CHECK(scp.back() ==
          "alice@127.0.0.1:.local/share/lsm/lsm-session-policy.sh");

    // Daemon verify (POST /api/guest-session/verify), shared by both
    // daemons with an injected runner: exact error text per platform
    // (the Linux strings are byte-identical to what lsmd_linux
    // returned before the helper was shared).
    {
        std::string err;
        int calls = 0;
        std::vector<std::string> seen_argv;
        auto runner_ok = [&](const std::vector<std::string>& argv,
                             std::string& out) {
            ++calls;
            seen_argv = argv;
            out = "session ready\n";
            return 0;
        };
        auto runner_fail = [&](const std::vector<std::string>&,
                               std::string& out) {
            ++calls;
            out = "no Finder session\n";
            return 1;
        };

        // A connected guest agent verifies by itself; SSH is not run,
        // even without a configured target.
        GuestSessionHostStatus no_target;
        CHECK(guest_session_verify(true, no_target, "", runner_ok, err));
        CHECK(calls == 0);

        // No bridge and no SSH target: explicit error, SSH not run.
        CHECK(!guest_session_verify(false, no_target, "", runner_ok, err));
        CHECK(calls == 0);
#ifdef _WIN32
        CHECK(err == "macOS guest agent is not connected and "
                     "WSM_GUEST_SSH_TARGET is not set; cannot verify a "
                     "logged-in session before launch.");
#else
        CHECK(err == "macOS guest agent is not connected and "
                     "LSM_GUEST_SSH_TARGET is not set; cannot verify a "
                     "logged-in session before launch.");
#endif

        // Invalid account name is refused before SSH runs.
        CHECK(!guest_session_verify(false, hs, "alice;rm", runner_ok, err));
        CHECK(calls == 0);
#ifdef _WIN32
        CHECK(err == "WSM_GUEST_USER is not a valid macOS user name.");
#else
        CHECK(err == "LSM_GUEST_USER is not a valid macOS user name.");
#endif

        // SSH verify-session success, with the user passed through and
        // no password/terminal options in the argv.
        CHECK(guest_session_verify(false, hs, "alice", runner_ok, err));
        CHECK(calls == 1);
        std::string seen = joined(seen_argv);
        CHECK(seen.find("ssh -o BatchMode=yes ") == 0);
        CHECK(seen.find("lsm-session-policy.sh verify-session "
                        "--user alice") != std::string::npos);
        CHECK(seen.find("password") == std::string::npos);
        CHECK(seen.find("-tt") == std::string::npos);

        // Guest check failure carries the guest output verbatim.
        CHECK(!guest_session_verify(false, hs, "", runner_fail, err));
#ifdef _WIN32
        CHECK(err == "macOS is not in a logged-in Finder session, so "
                     "the app was not launched. For an imported disk, "
                     "finish login and run 'lsm guest-session enable' "
                     "once. Guest check: no Finder session\n");
#else
        CHECK(err == "macOS is not in a logged-in Finder session, so "
                     "the app was not launched. Fresh installs "
                     "configure this automatically; for an imported "
                     "disk, finish login and run 'lsm guest-session "
                     "enable' once. Guest check: no Finder session\n");
#endif

        // The real capture helper refuses an empty argv on both OSes.
        std::string captured = "stale";
        CHECK(guest_session_run_capture({}, captured) == 127);
        CHECK(captured.empty());

        // Verify user from the environment: platform naming order.
        set_env("LSM_GUEST_USER", "lsmuser");
        set_env("WSM_GUEST_USER", "wsmuser");
#ifdef _WIN32
        CHECK(guest_session_user_from_env() == "wsmuser");
        set_env("WSM_GUEST_USER", "");
        CHECK(guest_session_user_from_env() == "lsmuser");
#else
        CHECK(guest_session_user_from_env() == "lsmuser");
        // Linux quirk preserved: an empty (but set) LSM_GUEST_USER
        // shadows WSM_GUEST_USER; unset falls through to it.
        setenv("LSM_GUEST_USER", "", 1);
        CHECK(guest_session_user_from_env().empty());
        unsetenv("LSM_GUEST_USER");
        CHECK(guest_session_user_from_env() == "wsmuser");
#endif
        set_env("LSM_GUEST_USER", "");
        set_env("WSM_GUEST_USER", "");
    }

#ifdef _WIN32
    // Windows naming: WSM_* wins over the LSM_* compatibility alias.
    set_env("WSM_GUEST_SSH_TARGET", "bob@127.0.0.1");
    set_env("WSM_GUEST_SESSION_SCRIPT", installed.string().c_str());
    auto win = guest_session_host_status(root.string(), 2222);
    CHECK(win.ssh_target == "bob@127.0.0.1");
    CHECK(win.script_path == fs::weakly_canonical(installed).string());
    set_env("WSM_GUEST_SSH_TARGET", "");
    set_env("WSM_GUEST_SESSION_SCRIPT", "");
#endif

    for (const char* name : {"LSM_GUEST_SESSION_SCRIPT",
                             "LSM_GUEST_SSH_TARGET", "LSM_GUEST_SSH_KEY"})
        set_env(name, "");
    fs::remove_all(root, ec);

    if (failures) {
        std::printf("%d failure(s)\n", failures);
        return 1;
    }
    std::printf("all guest-session tests passed\n");
    return 0;
}
