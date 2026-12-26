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
#include "lsm/cli_usage_answers.hpp"

#include <cassert>
#include <iostream>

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

    std::cout << "cli usage answers ok\n";
    return 0;
}
