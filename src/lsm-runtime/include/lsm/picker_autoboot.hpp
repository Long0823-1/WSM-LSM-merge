#pragma once
#include "lsm/served_vm.hpp"

#include <sstream>
#include <string>
#include <vector>

namespace lsm::runtime {

// Parity item 67: the normal-start OpenCore picker auto-boot
// guard existed only on Linux. Offline repair there temporarily
// sets ShowPicker=true with Timeout=0 (the picker waits
// forever) and records the original value in
// runtime/config/picker/<vm>.conf; before any plain start the
// Linux provisioner and CLI run opencore_ensure_autoboot so a
// VM left at that temporary value -- repair interrupted, or a
// VM folder imported from a Linux root -- restores its saved
// picker value (or the auto-boot default) instead of sitting
// at the OpenCore picker forever (Tahoe, 2026-12-08). No
// Windows start path ran the guard: neither RuntimeHost (the
// served VM's ensure_running, both its normal and its
// paused-restart start) nor Provisioner::reims (the daemon's
// other-VM start/restart and non-setup repair resumes), so
// such a VM never booted macOS on Windows and nothing logged
// why.
//
// The start-target decision is pure arithmetic here so both
// OSes' tests pin it; the Windows provisioner/RuntimeHost
// apply it with the shared opencore_ensure_autoboot. Setup
// and repair flows show the picker on purpose and restore it
// themselves, so a start issued while setup is running is
// never guarded -- the Linux provisioner's rule. Linux
// behaviour/strings are unchanged.

// The VM a reims-ctl argument string starts, or "" when it is
// not a start of a validly named VM. Flags may precede or
// follow the name ("start --headless <vm>" is the Linux
// headless form); the last non-flag token wins, as in the
// Linux guard. A name is data, not a path: an invalid name
// yields "" so the guard can never be aimed outside the VMs
// directory.
inline std::string picker_autoboot_start_target(
    const std::string& args) {
    std::istringstream is(args);
    std::string tok, vm;
    if (!(is >> tok) || tok != "start") return {};
    while (is >> tok)
        if (!tok.empty() && tok[0] != '-') vm = tok;
    return served_vm_name_valid(vm) ? vm : std::string();
}

// Whether the guard runs before this start: only for a plain
// start, never while setup/repair is driving the VM.
inline bool picker_autoboot_should_run(const std::string& args,
                                       bool setup_running) {
    return !setup_running &&
           !picker_autoboot_start_target(args).empty();
}

// Parity item 84: item 67 guarded the Windows daemon start
// paths, but a plain `lsm runtime start <vm>` passthrough --
// a normal start too -- still ran no guard on Windows, while
// the Linux CLI runs opencore_ensure_autoboot before handing
// `start` to reims-ctl. The CLI form takes argv tokens
// instead of an argument string; the target rule is the
// same (last non-flag token, valid names only) and the
// failure line is the Linux CLI's verbatim, so the start
// proceeds either way and only the picker may need a manual
// Return.
inline std::string picker_autoboot_cli_start_target(
    const std::vector<std::string>& args) {
    if (args.empty() || args[0] != "start") return {};
    std::string vm;
    for (size_t i = 1; i < args.size(); ++i)
        if (!args[i].empty() && args[i][0] != '-') vm = args[i];
    return served_vm_name_valid(vm) ? vm : std::string();
}

inline std::string picker_autoboot_cli_failure_message(
    const std::string& vm, const std::string& error) {
    return "OpenCore picker auto-boot check failed for " + vm +
           ": " + error + " (starting anyway)";
}

}  // namespace lsm::runtime
