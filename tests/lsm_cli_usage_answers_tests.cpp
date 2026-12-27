// Parity item 103: the top-level CLI
// usage exit code. Linux exits 2 (the
// usage-error code every subcommand
// handler already returns) for an
// unknown command and for a known
// command missing its required
// argument, 0 for help; the Windows
// CLI exited 1, the runtime-failure
// code, so a script could not tell a
// typo from a failed run. The shared
// decision is pinned here.
//
// Parity item 184: the `guest-agent`
// usage line. Linux answers an unknown
// or missing subcommand with the terse
// line below; the Windows CLI expanded
// it with `[--user USER]` / `[path]`
// details, so the same typo answered a
// different line there.
//
// Parity item 185: the `vm` usage
// line. Linux answers an unknown or
// missing subcommand with the terse
// line below; the Windows CLI
// expanded it into six
// per-subcommand lines, so the same
// typo answered different usage
// there.
#include "lsm/cli_usage_answers.hpp"

#include <cassert>
#include <iostream>
#include <string>

int main() {
    using namespace lsm::runtime;

    // Asking for help is success, as on
    // Linux.
    assert(cli_usage_exit_code("help") == 0);
    assert(cli_usage_exit_code("--help") == 0);
    assert(cli_usage_exit_code("-h") == 0);

    // An unknown command is a usage
    // error: 2, not the runtime-failure
    // 1 the Windows CLI used to return.
    assert(kCliUsageExitCode == 2);
    assert(cli_usage_exit_code("bogus") == 2);
    assert(cli_usage_exit_code("--bogus") == 2);
    assert(cli_usage_exit_code("") == 2);

    // A known command that fell through
    // for want of its required argument
    // (e.g. `lsm launch` with no bundle
    // id) takes the same usage exit.
    assert(cli_usage_exit_code("launch") == 2);
    assert(cli_usage_exit_code("inspect") == 2);
    assert(cli_usage_exit_code("qmp") == 2);

    // Item 184: the guest-agent usage
    // line is the Linux line verbatim,
    // without the argument details the
    // Windows CLI used to add (those
    // stay on the per-subcommand usage
    // lines, which already matched).
    assert(std::string(guest_agent_usage_line()) ==
           "usage: lsm guest-agent "
           "install|offline-repair|btm-profile\n");

    // Item 185: the vm usage line is
    // the Linux line verbatim, without
    // the six per-subcommand lines the
    // Windows CLI used to print (the
    // argument details move to the
    // Windows top-level help).
    assert(std::string(vm_usage_line()) ==
           "usage: lsm vm "
           "catalog|install|inspect|import|"
           "export|delete|sip ...\n");

    std::cout << "cli usage answers ok\n";
    return 0;
}
