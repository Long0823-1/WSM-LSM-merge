// parity item 81: Windows `lsm disk import` / `lsm vm import`
// mount the guest-agent ISO automatically like Linux instead of
// only printing the mount command. Linux behaviour/strings
// unchanged (the decision/messages are the Linux CLI's,
// extracted; only the SSH-target env name is a parameter).
#include "lsm/import_agent_iso_cli.hpp"

#include <cassert>
#include <iostream>

int main() {
    using namespace lsm::runtime;

    // Disk import: system/wrap-gpt mounts, data and
    // --no-agent-iso skip, data wins over the flag.
    assert(disk_import_agent_iso_should_mount("system", false));
    assert(disk_import_agent_iso_should_mount("wrap-gpt", false));
    assert(!disk_import_agent_iso_should_mount("data", false));
    assert(!disk_import_agent_iso_should_mount("system", true));
    assert(!disk_import_agent_iso_should_mount("data", true));
    assert(disk_import_agent_iso_skipped_message("data", false) ==
           "Guest-agent ISO: skipped (data disk, not the system "
           "disk).\n");
    assert(disk_import_agent_iso_skipped_message("data", true) ==
           "Guest-agent ISO: skipped (data disk, not the system "
           "disk).\n");
    assert(disk_import_agent_iso_skipped_message("system", true) ==
           "Guest-agent ISO: skipped (--no-agent-iso). Run "
           "'lsm agent-iso mount' when ready.\n");
    assert(disk_import_agent_iso_skipped_message("system", false)
               .empty());
    assert(disk_import_agent_iso_before_message() ==
           "Guest-agent ISO: building (if stale) and "
           "mounting...\n");
    assert(disk_import_agent_iso_warning(3) ==
           "Warning: disk import succeeded, but the guest-agent "
           "ISO could not be mounted (rc=3). Retry with: "
           "lsm agent-iso mount\n");
    // The next-steps line is the Linux one; only the env name
    // differs per OS (LSM_* Linux, WSM_* primary Windows).
    assert(disk_import_agent_iso_next_message(
               "LSM_GUEST_SSH_TARGET") ==
           "Next, after booting the imported macOS: run "
           "'lsm guest-agent install' (SSH; enable Remote Login "
           "in macOS and set LSM_GUEST_SSH_TARGET=user@127.0.0.1), "
           "or double-click install.command on the LSM_AGENT "
           "volume. macOS does not auto-run the ISO, so one of "
           "those two actions is required.\n");
    assert(disk_import_agent_iso_next_message(
                   "WSM_GUEST_SSH_TARGET")
               .find("set WSM_GUEST_SSH_TARGET=user@127.0.0.1") !=
           std::string::npos);

    // VM import: mounts unless --no-agent-iso, skipped line has
    // no retry hint (the Linux asymmetry is kept).
    assert(vm_import_agent_iso_should_mount(false));
    assert(!vm_import_agent_iso_should_mount(true));
    assert(vm_import_agent_iso_skipped_message(true) ==
           "Guest-agent ISO: skipped (--no-agent-iso).\n");
    assert(vm_import_agent_iso_skipped_message(false).empty());
    assert(vm_import_agent_iso_warning(1) ==
           "Warning: VM import succeeded, but the guest-agent "
           "ISO could not be mounted (rc=1). Retry with: "
           "lsm agent-iso mount\n");

    // Parity item 179: every valid agent-iso subcommand
    // repairs the runtime assets first (status included);
    // anything else is the usage error and repairs nothing.
    for (const char* sub : {"build", "mount", "unmount", "status"}) {
        assert(agent_iso_cli_valid_subcommand(sub));
        assert(agent_iso_cli_repairs_runtime_assets(sub));
    }
    for (const char* sub : {"", "BUILD", "eject", "status "}) {
        assert(!agent_iso_cli_valid_subcommand(sub));
        assert(!agent_iso_cli_repairs_runtime_assets(sub));
    }
    assert(agent_iso_cli_repair_error_line("missing qemu") ==
           "Error: missing qemu\n");

    // Parity item 183: the daemon route repairs first for
    // every valid action (status included); a repair failure
    // is 409 with the error verbatim.
    for (const char* action :
         {"build", "mount", "unmount", "status"})
        assert(agent_iso_daemon_repairs_runtime_assets(action));
    for (const char* action : {"", "BUILD", "eject", "status "})
        assert(!agent_iso_daemon_repairs_runtime_assets(action));
    assert(kAgentIsoDaemonRepairFailureHttpCode == 409);

    std::cout << "lsm_import_agent_iso_cli_tests ok\n";
    return 0;
}
