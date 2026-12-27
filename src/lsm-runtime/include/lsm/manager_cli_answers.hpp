#pragma once
#include <string>

namespace lsm::runtime {

// Parity item 175: `lsm manager` launches the Manager detached
// and answers at once. The Linux CLI forks, setsid()s, execs
// LsmManager (with `--setup` only when it is the first argument
// after `manager`, or after the LsmManager argv0), and exits 0
// as soon as the fork succeeds -- 1 when the app is missing or
// the fork fails; it never waits for the window to close and
// never reports the Manager's own exit code. The Windows CLI
// waited on LsmManager.exe and returned its exit code, so the
// same command blocked a script until the Manager closed (and
// a Manager-side failure read as the CLI's). Windows now starts
// the Manager detached and answers through this same decision;
// its extra argument forwarding (e.g. --setup-account, a
// Windows addition) is unchanged.
inline bool manager_cli_setup_requested(const char* first_arg) {
    return first_arg && std::string(first_arg) == "--setup";
}

inline int manager_cli_exit_code(bool launched) {
    return launched ? 0 : 1;
}

} // namespace lsm::runtime
