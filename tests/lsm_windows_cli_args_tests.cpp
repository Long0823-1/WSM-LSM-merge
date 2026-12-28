// Parity item 210: the five Windows-only CLI commands
// (snap-manager, qmp-reset-hold, relink-shortcuts,
// hide-runtime-windows, qmp-dump) refuse an argument
// past their documented form with the strict-parse line
// every other subcommand uses, before any side effect,
// instead of ignoring it and running anyway --
// `relink-shortcuts --dry-run` deleted and recreated
// every shortcut. Linux has no counterpart commands;
// behaviour/strings unchanged.
#include "lsm/windows_cli_args.hpp"

#include <cassert>
#include <iostream>
#include <string>
#include <vector>

int main() {
    using namespace lsm::runtime;

    // The documented forms pass: snap-manager <file>,
    // qmp-reset-hold <combo> <seconds>, relink-shortcuts,
    // hide-runtime-windows, qmp-dump <file>. A positional
    // spelled like a flag stays positional.
    assert(windows_cli_unknown_argument(
               "snap-manager", 1, {"capture.bmp"})
               .empty());
    assert(windows_cli_unknown_argument(
               "snap-manager", 1, {"--dry-run"})
               .empty());
    assert(windows_cli_unknown_argument(
               "qmp-reset-hold", 2, {"meta_l+r", "5"})
               .empty());
    assert(windows_cli_unknown_argument(
               "relink-shortcuts", 0, {})
               .empty());
    assert(windows_cli_unknown_argument(
               "hide-runtime-windows", 0, {})
               .empty());
    assert(windows_cli_unknown_argument(
               "qmp-dump", 1, {"frame.bmp"})
               .empty());

    // Fewer arguments than the form takes is not decided
    // here: the caller's guard still falls through to the
    // generic usage print, unchanged.
    assert(windows_cli_unknown_argument("snap-manager", 1, {})
               .empty());
    assert(windows_cli_unknown_argument(
               "qmp-reset-hold", 2, {"meta_l+r"})
               .empty());
    assert(windows_cli_unknown_argument("qmp-dump", 1, {})
               .empty());

    // The first argument past the form is the unknown
    // argument, named in the strict-parse line; the
    // caller answers exit 2 before any side effect.
    assert(windows_cli_unknown_argument(
               "snap-manager", 1, {"capture.bmp", "--dry-run"}) ==
           "Error: unknown snap-manager argument: --dry-run\n");
    assert(windows_cli_unknown_argument(
               "qmp-reset-hold", 2,
               {"meta_l+r", "5", "--dry-run"}) ==
           "Error: unknown qmp-reset-hold argument: --dry-run\n");
    assert(windows_cli_unknown_argument(
               "relink-shortcuts", 0, {"--dry-run"}) ==
           "Error: unknown relink-shortcuts argument: --dry-run\n");
    assert(windows_cli_unknown_argument(
               "hide-runtime-windows", 0, {"--list"}) ==
           "Error: unknown hide-runtime-windows argument: "
           "--list\n");
    assert(windows_cli_unknown_argument(
               "qmp-dump", 1, {"frame.bmp", "extra"}) ==
           "Error: unknown qmp-dump argument: extra\n");

    // With several extra arguments the first one is
    // named, and an empty extra argument is still an
    // argument, not a silent pass.
    assert(windows_cli_unknown_argument(
               "relink-shortcuts", 0, {"first", "second"}) ==
           "Error: unknown relink-shortcuts argument: first\n");
    assert(windows_cli_unknown_argument(
               "qmp-dump", 1, {"frame.bmp", ""}) ==
           "Error: unknown qmp-dump argument: \n");

    std::cout << "lsm_windows_cli_args_tests ok\n";
    return 0;
}
