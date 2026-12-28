#pragma once
// Parity item 216: the CLI daemon
// auto-start. On Linux eight CLI
// commands call ensure_daemon()
// before they talk to lsmd --
// `setup`, `vm install`, `launch`,
// `guest-agent offline-repair`,
// `usb list|attach|detach`,
// `display-mode`, `display-backend`
// and `display-scale` (the ninth
// ensure_daemon() call site is the
// lsmlaunch argv0 form, which the
// Windows lsmlaunch.exe already
// covers with ensure_service()) --
// so they work with no daemon
// running: lsmd beside the CLI is
// spawned detached and the command
// proceeds once /api/health
// answers. The Windows CLI spawned
// nothing: every one of those
// commands failed with "Error: lsmd
// is not running on 127.0.0.1:<port>;
// start WSM Manager first." exit 1,
// so a script (or a fresh install
// that has not opened the Manager
// yet) could not use them at all.
// The eight commands now auto-start
// lsmd.exe beside the CLI exactly
// as lsmlaunch.exe does (detached,
// no window, no arguments, the exe
// folder as working directory; lsmd
// resolves its own root), at the
// explicit call sites only -- never
// inside the shared HTTP helper,
// whose quiet probes (the served-VM
// reads, `vm sip`, `vm delete`)
// and `setup-progress` keep the
// Linux no-spawn behaviour. The
// spawn happens only once the
// command is well-formed and, for
// `setup` / `vm install`, after the
// account password prompt and
// validation (the Linux order), so
// a usage error or a refused
// password starts nothing; on a
// failed start the held password is
// wiped and the answer is the Linux
// one, "lsmd could not be started"
// exit 1.
#include <string>

namespace lsm::runtime {

// The eight auto-starting CLI
// commands, the Linux ensure_daemon
// call sites in lsm_cli_linux.cpp
// (lsmlaunch excluded: both OSes'
// launchers already ensure the
// daemon themselves).
enum class CliDaemonAutostartRoute {
    Setup,
    VmInstall,
    Launch,
    GuestAgentOfflineRepair,
    Usb,
    DisplayMode,
    DisplayBackend,
    DisplayScale,
};

inline constexpr int
    kCliDaemonAutostartRouteCount = 8;

// The Linux failure answer, byte
// for byte, and its exit code.
inline constexpr const char*
    kCliDaemonAutostartFailureMessage =
        "lsmd could not be started\n";
inline constexpr int
    kCliDaemonAutostartFailureExitCode = 1;

// How long the Windows CLI waits
// for a spawned lsmd.exe to answer
// /api/health: the lsmlaunch.exe
// ensure_service budget (100 tries
// 100 ms apart), with the Linux
// health predicate below instead of
// a bare connect, so something else
// listening on the port is not
// mistaken for lsmd.
inline constexpr int
    kCliDaemonAutostartWaitAttempts = 100;
inline constexpr int
    kCliDaemonAutostartWaitIntervalMs = 100;

// The Linux daemon_up() predicate
// verbatim: the /api/health body
// names "ok" or lsmd.
inline bool cli_daemon_health_answers(
    const std::string& health_body) {
    return health_body.find("\"ok\"") !=
               std::string::npos ||
           health_body.find("lsmd") !=
               std::string::npos;
}

// Only these usb subcommands
// auto-start (the Linux call site
// sits after the grant-permission
// and unknown-subcommand answers,
// which start nothing).
inline bool cli_daemon_autostart_usb_subcommand(
    const std::string& sub) {
    return sub == "list" || sub == "attach" ||
           sub == "detach";
}

}  // namespace lsm::runtime
