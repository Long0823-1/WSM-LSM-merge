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
//
// Parity item 184: the `guest-agent`
// usage line. On Linux an unknown or
// missing `guest-agent` subcommand
// answers the terse
// `usage: lsm guest-agent
// install|offline-repair|btm-profile`
// (the per-subcommand usage lines,
// which do spell out `[--user USER]`
// and `[path]`, already match). The
// Windows CLI expanded the top line
// with those argument details, so the
// same typo'd command answered a
// different usage line there. Both
// CLIs now print the Linux line
// through here (Linux behaviour and
// strings unchanged).
//
// Parity item 185: the `vm` usage
// line. On Linux an unknown or
// missing `vm` subcommand answers
// the terse
// `usage: lsm vm
// catalog|install|inspect|import|
// export|delete|sip ...` and exits 2;
// the per-subcommand argument
// details live in the top-level help
// (the Windows help now carries the
// Linux inspect/import/export/delete
// lines, WSM-branded, instead of one
// generic line). The Windows CLI
// expanded the line into six
// per-subcommand lines, so the same
// typo'd command answered different
// usage there. Both CLIs now print
// the Linux line through here
// (Linux behaviour and strings
// unchanged).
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

// The `guest-agent` usage line for an
// unknown or missing subcommand: the
// Linux CLI's line, verbatim (parity
// item 184).
inline const char* guest_agent_usage_line() {
    return "usage: lsm guest-agent "
           "install|offline-repair|btm-profile\n";
}

// The `vm` usage line for an unknown
// or missing subcommand: the Linux
// CLI's line, verbatim (parity item
// 185).
inline const char* vm_usage_line() {
    return "usage: lsm vm "
           "catalog|install|inspect|import|"
           "export|delete|sip ...\n";
}

}  // namespace lsm::runtime
