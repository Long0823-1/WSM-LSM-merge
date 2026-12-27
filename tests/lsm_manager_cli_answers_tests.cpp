// Parity item 175: `lsm manager` launches the Manager detached
// and exits at once -- 0 when the launch succeeds, 1 when it
// cannot start -- instead of waiting for the window to close
// and reporting the Manager's own exit code.
#include "lsm/manager_cli_answers.hpp"

#include <cassert>
#include <iostream>

int main() {
    using namespace lsm::runtime;

    // The Linux reading: only a first `--setup` asks for the
    // setup wizard; anything else (or nothing) is a plain open.
    assert(manager_cli_setup_requested("--setup"));
    assert(!manager_cli_setup_requested(nullptr));
    assert(!manager_cli_setup_requested(""));
    assert(!manager_cli_setup_requested("--setup-account"));
    assert(!manager_cli_setup_requested("setup"));

    // Launched detached: exit 0 immediately. Could not start
    // (missing app / fork or CreateProcess failure): exit 1.
    assert(manager_cli_exit_code(true) == 0);
    assert(manager_cli_exit_code(false) == 1);

    std::cout << "lsm_manager_cli_answers_tests ok\n";
    return 0;
}
