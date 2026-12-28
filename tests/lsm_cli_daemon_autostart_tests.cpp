// Parity item 216: the CLI daemon
// auto-start. Linux auto-starts
// lsmd for setup, vm install,
// launch, guest-agent
// offline-repair, usb
// list|attach|detach, display-mode,
// display-backend and display-scale;
// the Windows CLI instead failed
// every one with "start WSM Manager
// first" exit 1 when no daemon was
// running.
#include "lsm/cli_daemon_autostart.hpp"

#include <cassert>
#include <iostream>
#include <string>

int main() {
    using namespace lsm::runtime;

    // The eight Linux ensure_daemon
    // CLI call sites (lsmlaunch is the
    // ninth and already ensures the
    // daemon on both OSes).
    assert(kCliDaemonAutostartRouteCount == 8);
    const CliDaemonAutostartRoute routes[] = {
        CliDaemonAutostartRoute::Setup,
        CliDaemonAutostartRoute::VmInstall,
        CliDaemonAutostartRoute::Launch,
        CliDaemonAutostartRoute::
            GuestAgentOfflineRepair,
        CliDaemonAutostartRoute::Usb,
        CliDaemonAutostartRoute::DisplayMode,
        CliDaemonAutostartRoute::DisplayBackend,
        CliDaemonAutostartRoute::DisplayScale,
    };
    assert(sizeof(routes) / sizeof(routes[0]) ==
           static_cast<std::size_t>(
               kCliDaemonAutostartRouteCount));

    // The failure answer is the Linux
    // one, byte for byte, exit 1.
    assert(std::string(
               kCliDaemonAutostartFailureMessage) ==
           "lsmd could not be started\n");
    assert(kCliDaemonAutostartFailureExitCode ==
           1);

    // The spawn wait is the
    // lsmlaunch.exe budget.
    assert(kCliDaemonAutostartWaitAttempts == 100);
    assert(kCliDaemonAutostartWaitIntervalMs ==
           100);

    // The health predicate is the
    // Linux daemon_up() reading: the
    // body names "ok" or lsmd. An
    // empty body (nothing listening),
    // another service's answer, and a
    // bare ok without the quotes do
    // not count.
    assert(cli_daemon_health_answers(
        "{\"ok\":true,\"service\":\"lsmd\"}"));
    assert(cli_daemon_health_answers(
        "{\"ok\":false}"));
    assert(cli_daemon_health_answers(
        "lsmd is starting"));
    assert(!cli_daemon_health_answers(""));
    assert(!cli_daemon_health_answers(
        "{\"error\":\"not_found\"}"));
    assert(!cli_daemon_health_answers("ok"));

    // Only the three daemon usb
    // subcommands auto-start;
    // grant-permission (the Linux udev
    // step, refused on Windows) and
    // unknown subcommands start
    // nothing.
    assert(cli_daemon_autostart_usb_subcommand(
        "list"));
    assert(cli_daemon_autostart_usb_subcommand(
        "attach"));
    assert(cli_daemon_autostart_usb_subcommand(
        "detach"));
    assert(!cli_daemon_autostart_usb_subcommand(
        "grant-permission"));
    assert(!cli_daemon_autostart_usb_subcommand(
        ""));
    assert(!cli_daemon_autostart_usb_subcommand(
        "listx"));

    std::cout << "cli daemon autostart "
                 "tests passed\n";
    return 0;
}
