// Parity item 52: a running Windows daemon's served VM is pinned at
// start; selecting another VM records selected-vm for the next
// start (restart_required) and must not retarget the streamer or
// the provisioner's restore point mid-run. These pin the shared
// arithmetic both OSes compile; the contract test pins the wiring.
#include "lsm/served_vm.hpp"

#include <cassert>
#include <iostream>

int main() {
    using namespace lsm::runtime;

    assert(served_vm_or_default("Tahoe2") == "Tahoe2");
    assert(served_vm_or_default("") == "lsm-default");

    // A recorded served VM wins over the job's current target (an
    // additional-VM install leaves the provisioner on that VM).
    assert(served_vm_restore("Tahoe", "GoldenGate") == "Tahoe");
    // No pin recorded: keep the current target, never re-resolve.
    assert(served_vm_restore("", "Tahoe") == "Tahoe");

    // Parity item 56: the Manager runtime-password target is the
    // daemon's served VM from /api/vms, not a fresh selection.
    assert(served_vm_from_vms_json(
               "{\"ok\":true,\"current\":\"Tahoe\",\"vms\":[]}") ==
           "Tahoe");
    assert(served_vm_from_vms_json(
               "{\"ok\":true,\"current\":\"lsm-default\"}") ==
           "lsm-default");
    assert(served_vm_from_vms_json("").empty());
    assert(served_vm_from_vms_json("{\"ok\":true}").empty());
    assert(served_vm_from_vms_json(
               "{\"current\":\"../escape\"}").empty());
    assert(served_vm_from_vms_json(
               "{\"current\":\"-bad\"}").empty());
    assert(password_target_vm("Tahoe", "GoldenGate") == "Tahoe");
    assert(password_target_vm("", "GoldenGate") == "GoldenGate");
    assert(password_target_vm("", "") == "lsm-default");

    // Parity item 72: `lsm share add|remove` names the daemon's
    // served VM, not a fresh selection, so its mount note is not
    // backwards after selecting another VM.
    assert(shared_folder_daemon_vm("Tahoe", "GoldenGate") == "Tahoe");
    assert(shared_folder_daemon_vm("", "GoldenGate") == "GoldenGate");
    assert(shared_folder_daemon_vm("", "") == "lsm-default");
    assert(shared_folder_cli_note("Tahoe", "Tahoe").find(
               "picks this up within a few seconds") !=
           std::string::npos);
    const std::string saved = shared_folder_cli_note("GoldenGate", "Tahoe");
    assert(saved.find("saved for GoldenGate") != std::string::npos);
    assert(saved.find("shared folders for Tahoe only") !=
           std::string::npos);

    // Parity item 73: the guest-session / guest-agent SSH route
    // targets the daemon's served VM, not a fresh selection; an
    // explicit WSM_VM_NAME / LSM_VM_NAME still names the target
    // directly, and no daemon answer falls back to the
    // resolution.
    assert(guest_ssh_target_vm("Tahoe", "GoldenGate", "") == "Tahoe");
    assert(guest_ssh_target_vm("", "GoldenGate", "") == "GoldenGate");
    assert(guest_ssh_target_vm("", "", "") == "lsm-default");
    assert(guest_ssh_target_vm("Tahoe", "GoldenGate", "GoldenGate") ==
           "GoldenGate");
    assert(guest_ssh_target_vm("", "GoldenGate", "Tahoe") == "Tahoe");
    // An invalid explicit name is ignored, never a path escape.
    assert(guest_ssh_target_vm("Tahoe", "GoldenGate", "../escape") ==
           "Tahoe");
    assert(guest_ssh_target_vm("", "GoldenGate", "-bad") ==
           "GoldenGate");

    // Parity item 74: `lsm apps-sync` targets the daemon's
    // served VM for both its SSH route and the per-VM library
    // it writes, not a fresh selection; explicit env wins, no
    // daemon answer falls back to the resolution.
    assert(apps_sync_target_vm("Tahoe", "GoldenGate", "") == "Tahoe");
    assert(apps_sync_target_vm("", "GoldenGate", "") == "GoldenGate");
    assert(apps_sync_target_vm("", "", "") == "lsm-default");
    assert(apps_sync_target_vm("Tahoe", "GoldenGate", "GoldenGate") ==
           "GoldenGate");
    assert(apps_sync_target_vm("Tahoe", "GoldenGate", "../escape") ==
           "Tahoe");

    // Parity item 75: the CLI app-library commands target the
    // library apps-sync writes and the daemon serves (the
    // pinned served VM), not a fresh selection; explicit env
    // wins, no daemon answer falls back to the resolution.
    assert(app_library_target_vm("Tahoe", "GoldenGate", "") == "Tahoe");
    assert(app_library_target_vm("", "GoldenGate", "") == "GoldenGate");
    assert(app_library_target_vm("", "", "") == "lsm-default");
    assert(app_library_target_vm("Tahoe", "GoldenGate", "GoldenGate") ==
           "GoldenGate");
    assert(app_library_target_vm("Tahoe", "GoldenGate", "../escape") ==
           "Tahoe");

    // Parity item 76: `lsm agent-iso` (and guest-agent
    // install's ISO staging) targets the daemon's served VM,
    // like /api/vm/agent-iso's default, not a fresh
    // selection; explicit env wins, no daemon answer falls
    // back to the resolution.
    assert(agent_iso_target_vm("Tahoe", "GoldenGate", "") == "Tahoe");
    assert(agent_iso_target_vm("", "GoldenGate", "") == "GoldenGate");
    assert(agent_iso_target_vm("", "", "") == "lsm-default");
    assert(agent_iso_target_vm("Tahoe", "GoldenGate", "GoldenGate") ==
           "GoldenGate");
    assert(agent_iso_target_vm("Tahoe", "GoldenGate", "../escape") ==
           "Tahoe");

    // Parity item 83: `lsm launch` targets the same VM the
    // app-library commands list; explicit env wins (and then
    // gets the daemon's 409 when it is not served, instead of
    // launching the served VM's copy), no daemon answer falls
    // back to the resolution. The target always rides in the
    // path like Linux.
    assert(launch_target_vm("Tahoe", "GoldenGate", "") == "Tahoe");
    assert(launch_target_vm("", "GoldenGate", "") == "GoldenGate");
    assert(launch_target_vm("", "", "") == "lsm-default");
    assert(launch_target_vm("Tahoe", "GoldenGate", "GoldenGate") ==
           "GoldenGate");
    assert(launch_target_vm("Tahoe", "GoldenGate", "../escape") ==
           "Tahoe");
    assert(launch_cli_path("GoldenGate") ==
           "/api/apps/launch?vm=GoldenGate");
    assert(launch_cli_path("") == "/api/apps/launch?vm=lsm-default");

    // Parity item 176: the legacy apps.json migration owner
    // is the persisted current VM, never the VM a command
    // targets; only with none persisted does the resolution
    // answer (the Linux settings reader's own fallback).
    assert(legacy_app_registry_owner_vm("Tahoe", "GoldenGate") ==
           "Tahoe");
    assert(legacy_app_registry_owner_vm("", "GoldenGate") ==
           "GoldenGate");
    assert(legacy_app_registry_owner_vm("", "lsm-default") ==
           "lsm-default");

    std::cout << "served vm tests passed\n";
    return 0;
}
