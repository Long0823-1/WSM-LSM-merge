#pragma once
// Parity item 81: the guest-agent ISO step of the import CLIs.
//
// Linux `lsm disk import` / `lsm vm import` build (if stale) and
// mount the guest-agent ISO automatically after a successful
// import -- for the resolved VM (disk) or the destination VM
// (VM folder) -- unless --no-agent-iso or, for a disk, the
// imported disk is a data disk; a mount failure is a warning
// with the retry command, never an import failure (the import
// itself already succeeded and the exit code stays 0). Windows
// only printed "run 'lsm agent-iso mount'" and mounted nothing,
// a leftover from before agent-iso.ps1 made the mount native
// (item 1); the daemon import routes already mount on both
// OSes. The decision/message arithmetic is the Linux CLI's,
// extracted verbatim; only the SSH-target environment name in
// the disk-import next-steps line is a parameter (LSM_* on
// Linux, WSM_* primary on Windows).
//
// Parity item 179: `lsm agent-iso` itself. Linux repairs the
// reims runtime assets (ensure_reims_runtime_assets: carry
// from a sibling/complete root, fetch/build as a last resort)
// before running agent-iso.sh for every valid subcommand,
// status included, and a repair failure is "Error: <error>"
// exit 1 before the script is even looked up. Windows ran
// agent-iso.ps1 directly, so a root missing runtime
// components (e.g. an isolated/fresh root beside a complete
// one) failed in the script instead of self-repairing. The
// decision/error line below are the Linux CLI's, verbatim;
// each OS keeps its own script and repair mechanics.
//
// Parity item 183: the daemon route, POST /api/vm/agent-iso.
// Linux repairs the reims runtime assets after the name/action
// validation and before the script lookup for every valid
// action, status included, and a repair failure is 409 with
// the repair error verbatim. The Windows daemon ran
// agent-iso.ps1 directly, so a root missing runtime
// components failed inside the script instead of
// self-repairing (the daemon side of item 179; the import
// routes' internal mount repairs on neither OS and is
// untouched). The decision/code below are the Linux daemon's,
// verbatim; each OS keeps its own repair mechanics.
#include <string>

namespace lsm::runtime {

inline bool disk_import_agent_iso_should_mount(
    const std::string& mode_used, bool no_agent_iso) {
    return mode_used != "data" && !no_agent_iso;
}

inline bool vm_import_agent_iso_should_mount(bool no_agent_iso) {
    return !no_agent_iso;
}

// The Linux skipped line, or empty when the ISO is mounted.
// A data disk wins over --no-agent-iso, as on Linux.
inline std::string disk_import_agent_iso_skipped_message(
    const std::string& mode_used, bool no_agent_iso) {
    if (mode_used == "data")
        return "Guest-agent ISO: skipped (data disk, not the "
               "system disk).\n";
    if (no_agent_iso)
        return "Guest-agent ISO: skipped (--no-agent-iso). "
               "Run 'lsm agent-iso mount' when ready.\n";
    return {};
}

inline std::string vm_import_agent_iso_skipped_message(
    bool no_agent_iso) {
    if (no_agent_iso)
        return "Guest-agent ISO: skipped (--no-agent-iso).\n";
    return {};
}

inline std::string disk_import_agent_iso_before_message() {
    return "Guest-agent ISO: building (if stale) and "
           "mounting...\n";
}

inline std::string disk_import_agent_iso_warning(int iso_rc) {
    return "Warning: disk import succeeded, but the "
           "guest-agent ISO could not be mounted (rc=" +
           std::to_string(iso_rc) +
           "). Retry with: lsm agent-iso mount\n";
}

inline std::string vm_import_agent_iso_warning(int iso_rc) {
    return "Warning: VM import succeeded, but the guest-agent "
           "ISO could not be mounted (rc=" +
           std::to_string(iso_rc) +
           "). Retry with: lsm agent-iso mount\n";
}

inline std::string disk_import_agent_iso_next_message(
    const std::string& ssh_target_env) {
    return "Next, after booting the imported macOS: run "
           "'lsm guest-agent install' (SSH; enable Remote Login "
           "in macOS and set " +
           ssh_target_env +
           "=user@127.0.0.1), or double-click install.command "
           "on the LSM_AGENT volume. macOS does not auto-run "
           "the ISO, so one of those two actions is required.\n";
}

inline bool agent_iso_cli_valid_subcommand(
    const std::string& sub) {
    return sub == "build" || sub == "mount" ||
           sub == "unmount" || sub == "status";
}

// Every valid subcommand repairs first, status included.
inline bool agent_iso_cli_repairs_runtime_assets(
    const std::string& sub) {
    return agent_iso_cli_valid_subcommand(sub);
}

inline std::string agent_iso_cli_repair_error_line(
    const std::string& error) {
    return "Error: " + error + "\n";
}

// Every valid daemon action repairs first, status included.
inline bool agent_iso_daemon_repairs_runtime_assets(
    const std::string& action) {
    return agent_iso_cli_valid_subcommand(action);
}

// A daemon repair failure is 409 with the error verbatim.
inline constexpr int kAgentIsoDaemonRepairFailureHttpCode = 409;

}  // namespace lsm::runtime
