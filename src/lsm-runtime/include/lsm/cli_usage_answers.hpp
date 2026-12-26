#pragma once
// Parity item 103: the top-level CLI
// usage exit code. On Linux an unknown
// command -- and a known command
// missing its required argument, which
// falls through to the same usage
// print -- exits 2, the usage-error
// code every subcommand handler
// already returns for bad arguments,
// while `help`/`--help`/`-h` (and no
// command at all) exit 0. The Windows
// CLI printed the same usage but
// exited 1, the runtime-failure code,
// so a script could not tell a typo'd
// command from a command that ran and
// failed. Both CLIs now decide through
// here (Linux behaviour unchanged;
// Windows keeps its extra
// `--version`/`version` command,
// answered before this point).
#include <string>

namespace lsm::runtime {

// The usage-error exit code: 2, as
// every subcommand handler on both
// OSes already returns for bad
// arguments.
inline constexpr int kCliUsageExitCode = 2;

// Exit code for the top-level usage
// print: 0 when the user asked for
// help, kCliUsageExitCode for an
// unknown command or a command that
// fell through for want of its
// required argument. This is the
// Linux CLI's final decision,
// verbatim.
inline int cli_usage_exit_code(
    const std::string& cmd) {
    return (cmd == "--help" || cmd == "-h" ||
            cmd == "help")
               ? 0
               : kCliUsageExitCode;
}

}  // namespace lsm::runtime
