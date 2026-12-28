// Golden Gate additional-VM install contract (parity item 35):
// the shared header-only decision/wording/command layer both
// daemons use. Linux strings are pinned byte for byte so the
// refactor cannot drift them; the Windows command construction,
// script-candidate order and capacity rule are pinned here because
// CI cannot run a real assembly.
#include "lsm/goldengate_install.hpp"
#include "lsm/vm_install.hpp"
#include <cstdio>
#include <string>

static int failures = 0;
#define CHECK(cond)                                                     \
    do {                                                                \
        if (!(cond)) {                                                  \
            std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
            ++failures;                                                 \
        }                                                               \
    } while (0)

int main() {
    using namespace lsm::runtime;
    const uint64_t gib = 1024ull * 1024 * 1024;

    // Quoting: POSIX (Linux, verbatim) and PowerShell (Windows).
    CHECK(goldengate_shell_quote("GoldenGate-2") == "'GoldenGate-2'");
    CHECK(goldengate_shell_quote("a'b") == "'a'\\''b'");
    CHECK(goldengate_powershell_quote("C:\\WSM Root\\disk.qcow2") ==
          "'C:\\WSM Root\\disk.qcow2'");
    CHECK(goldengate_powershell_quote("a'b") == "'a''b'");

    // Template substitution, both shells.
    CHECK(goldengate_substitute_template(
              "run --vm {vm} --root {root} --disk {disk}", "GoldenGate-2",
              "/r", "/r/disk.qcow2", "", false) ==
          "run --vm 'GoldenGate-2' --root '/r' --disk '/r/disk.qcow2'");
    CHECK(goldengate_substitute_template(
              "run -Vm {vm} -AccountPayload {account_payload}", "gg1",
              "C:\\root", "C:\\root\\disk.qcow2", "C:\\root\\payload", true) ==
          "run -Vm 'gg1' -AccountPayload 'C:\\root\\payload'");

    // Resume eligibility: assembled disk+work+toml, no opencore yet.
    CHECK(goldengate_resume_eligible(true, true, true, true, false));
    CHECK(!goldengate_resume_eligible(true, true, true, true, true));
    CHECK(!goldengate_resume_eligible(true, true, false, true, false));
    CHECK(!goldengate_resume_eligible(true, false, true, true, false));
    CHECK(!goldengate_resume_eligible(false, true, true, true, false));

    // Not-configured refusal: Linux string byte for byte, Windows
    // spelling names the WSM_ env (LSM_ alias) and the ps1.
    CHECK(goldengate_not_configured_error(
              "LSM_GOLDENGATE_INSTALL_CMD",
              "share/lsm/goldengate-install.sh") ==
          "Golden Gate installer is not configured. Set "
          "LSM_GOLDENGATE_INSTALL_CMD (template with {vm} {root} {disk} "
          "{account_payload}) or install share/lsm/goldengate-install.sh. "
          "No VM was created and existing VMs were not modified.");
    CHECK(goldengate_not_configured_error(
              "WSM_GOLDENGATE_INSTALL_CMD (or LSM_GOLDENGATE_INSTALL_CMD)",
              "share\\lsm\\goldengate-install.ps1")
              .find("WSM_GOLDENGATE_INSTALL_CMD") != std::string::npos);

    // Windows script candidates: root share wins, then installed
    // payload, scripts folder, beside the exe; parity item 235
    // (audit B-D4) appends the exe-ancestor walk (share tree,
    // checkout scripts/, packaging\\linux) after those.
    auto candidates =
        goldengate_windows_script_candidates("C:\\WSM", "C:\\App\\bin");
    CHECK(candidates.size() == 11);
    CHECK(candidates[0] == "C:\\WSM\\share\\lsm\\goldengate-install.ps1");
    CHECK(candidates[1] ==
          "C:\\App\\bin\\share\\lsm\\goldengate-install.ps1");
    CHECK(candidates[2] ==
          "C:\\App\\bin\\..\\share\\lsm\\goldengate-install.ps1");
    CHECK(candidates[3] ==
          "C:\\App\\bin\\..\\scripts\\goldengate-install.ps1");
    CHECK(candidates[4] == "C:\\App\\bin\\goldengate-install.ps1");
    CHECK(candidates[6] == "C:\\App\\scripts\\goldengate-install.ps1");
    CHECK(candidates[7] ==
          "C:\\App\\packaging\\linux\\goldengate-install.ps1");

    // Windows command: env template wins over the bundled script;
    // script form carries -Vm/-Root/-Disk/-AccountPayload and
    // -ResumeAccount only on resume; neither configured is empty
    // (preflight refusal, never a silent success).
    CHECK(goldengate_windows_command("stub {vm} {disk}",
                                     "C:\\s\\goldengate-install.ps1", "gg1",
                                     "C:\\root", "C:\\root\\disk.qcow2",
                                     "C:\\payload", false) ==
          "stub 'gg1' 'C:\\root\\disk.qcow2'");
    CHECK(goldengate_windows_command("", "C:\\s\\goldengate-install.ps1",
                                     "gg1", "C:\\root",
                                     "C:\\root\\disk.qcow2", "C:\\payload",
                                     false) ==
          "& 'C:\\s\\goldengate-install.ps1' -Vm 'gg1' -Root 'C:\\root' "
          "-Disk 'C:\\root\\disk.qcow2' -AccountPayload 'C:\\payload'");
    CHECK(goldengate_windows_command("", "C:\\s\\goldengate-install.ps1",
                                     "gg1", "C:\\root",
                                     "C:\\root\\disk.qcow2", "C:\\payload",
                                     true)
              .find("-ResumeAccount") != std::string::npos);
    CHECK(goldengate_windows_command("", "", "gg1", "C:\\root",
                                     "C:\\root\\disk.qcow2", "", false)
              .empty());

    // Windows capacity rule mirrors goldengate_required_bytes():
    // 160 GiB generic, 60 GiB with prepared installer + offloaded
    // work disk, explicit operator override wins.
    CHECK(goldengate_windows_required_bytes(false, false, 0) == 160 * gib);
    CHECK(goldengate_windows_required_bytes(true, false, 0) == 160 * gib);
    CHECK(goldengate_windows_required_bytes(false, true, 0) == 160 * gib);
    CHECK(goldengate_windows_required_bytes(true, true, 0) == 60 * gib);
    CHECK(goldengate_windows_required_bytes(false, false, 12345) == 12345);
    CHECK(vm_install_required_bytes(VmOsKind::GoldenGate) == 160 * gib);

    // Windows env naming (parity item 49): WSM_* primary, LSM_*
    // alias, empty counts as unset.
    CHECK(goldengate_windows_env_value("wsm", "lsm") == "wsm");
    CHECK(goldengate_windows_env_value("", "lsm") == "lsm");
    CHECK(goldengate_windows_env_value(nullptr, "lsm") == "lsm");
    CHECK(goldengate_windows_env_value("wsm", nullptr) == "wsm");
    CHECK(goldengate_windows_env_value("", "").empty());
    CHECK(goldengate_windows_env_value(nullptr, nullptr).empty());

    // Job wording: Linux strings verbatim.
    CHECK(goldengate_ready_detail("GoldenGate", "alice", "") ==
          "VM 'GoldenGate' installed with account 'alice'; auto-login "
          "desktop and guest agent verified (Screen Recording: unknown). "
          "Select it in VM Settings to use it.");
    CHECK(goldengate_ready_detail("GoldenGate", "alice", "granted")
              .find("Screen Recording: granted") != std::string::npos);
    CHECK(goldengate_first_boot_failed_detail("boom.") ==
          "boom. Existing VMs were not modified; the new VM folder was "
          "kept.");
    CHECK(goldengate_installer_failed_detail(3, "missing inputs") ==
          "Installer exited with code 3: missing inputs Existing VMs "
          "were not modified; the partial VM folder was kept for "
          "diagnosis.");
    CHECK(goldengate_installer_failed_detail(1, "") ==
          "Installer exited with code 1 Existing VMs were not modified; "
          "the partial VM folder was kept for diagnosis.");

    if (failures) {
        std::printf("%d failure(s)\n", failures);
        return 1;
    }
    std::printf("all goldengate install tests passed\n");
    return 0;
}
