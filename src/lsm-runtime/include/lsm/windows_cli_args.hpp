#pragma once
// Parity item 210: the five Windows-only CLI commands
// `lsm snap-manager <file>`, `lsm qmp-reset-hold <combo>
// <seconds>`, `lsm relink-shortcuts`,
// `lsm hide-runtime-windows` and `lsm qmp-dump <file>`
// ignored every argument past their documented form and
// ran their side effects anyway -- `relink-shortcuts
// --dry-run` still deleted and recreated every shortcut,
// `qmp-reset-hold meta_l+r 5 --dry-run` still reset the
// runtime, `hide-runtime-windows --list` still moved the
// QEMU windows off-screen, and an extra word after the
// output file of snap-manager/qmp-dump was silently
// dropped. Every other CLI subcommand on both OSes
// (`vm export`/`delete`/`sip`, `setup`, `vm install`,
// `guest-session`, and `share` since parity item 208)
// parses strictly: an unknown argument is refused with
// "Error: unknown <cmd> argument: X" (exit 2) before any
// side effect. These five now do the same. The decision
// lives here so both OSes pin it; the Windows CLI asks
// before touching the window, QMP, the shortcut registry
// or the output file, and a correctly spelled command
// answers byte-identically. Linux behaviour/strings
// unchanged (no Linux counterpart commands).
#include <cstddef>
#include <string>
#include <vector>

namespace lsm::runtime {

// The strict reading for a fixed-arity command. `args`
// are the arguments after the command name (argv[2..])
// and `expected` is how many the command takes:
// snap-manager 1, qmp-reset-hold 2, relink-shortcuts 0,
// hide-runtime-windows 0, qmp-dump 1. The first argument
// past that count is the unknown argument, refused with
// the line every other subcommand uses; the caller
// answers exit 2. Fewer arguments than `expected` is not
// decided here -- the caller's existing guard still
// falls through to the generic usage print, unchanged.
inline std::string windows_cli_unknown_argument(
    const std::string& cmd, std::size_t expected,
    const std::vector<std::string>& args) {
    if (args.size() <= expected) return {};
    return "Error: unknown " + cmd + " argument: " +
           args[expected] + "\n";
}

}  // namespace lsm::runtime
