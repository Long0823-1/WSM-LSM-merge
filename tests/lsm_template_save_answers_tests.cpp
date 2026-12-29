// Parity item 209: the template-save
// gate. The Windows-only
// POST /api/template/save copied the
// served VM's disk/NVRAM over the
// reusable template with no gate --
// running, busy, missing disk/NVRAM
// and a legacy job already running
// all started the overwrite, and a
// copy that could not start answered
// 200 {"ok":false} with no error.
// Parity item 263: the copy command
// itself printed the saved line and
// exited 0 over a non-terminating
// Copy-Item failure, so the legacy
// job completed successfully over a
// stale or half-copied template.
#include "lsm/template_save_answers.hpp"

#include <cassert>
#include <iostream>
#include <string>

int main() {
    using namespace lsm::runtime;

    // Gate order: running first (even
    // when everything else also
    // refuses), then busy, then missing
    // disk/NVRAM, then the legacy job.
    auto gate = template_save_gate(
        "vm1", true, true, false, false,
        true);
    assert(!gate.proceed && gate.code == 409);
    assert(gate.error ==
           "VM 'vm1' is running; stop it "
           "before saving a template so "
           "the disk copy is consistent.");
    gate = template_save_gate(
        "vm1", false, true, false, false,
        true);
    assert(!gate.proceed && gate.code == 409);
    assert(gate.error ==
           "Wait until setup, import or "
           "the app installation has "
           "finished.");
    gate = template_save_gate(
        "vm1", false, false, false, true,
        true);
    assert(!gate.proceed && gate.code == 409);
    assert(gate.error ==
           "macOS disk or NVRAM is "
           "missing.");
    gate = template_save_gate(
        "vm1", false, false, true, false,
        false);
    assert(!gate.proceed && gate.code == 409);
    assert(gate.error ==
           kTemplateSaveMissingError);
    gate = template_save_gate(
        "vm1", false, false, true, true,
        true);
    assert(!gate.proceed && gate.code == 409);
    assert(gate.error ==
           "A provisioning job is already "
           "running.");
    gate = template_save_gate(
        "vm1", false, false, true, true,
        false);
    assert(gate.proceed && gate.error.empty());
    assert(kTemplateSaveRefusalHttpCode ==
           409);
    assert(std::string(
               kTemplateSaveStartError) ==
           "could not start saving the "
           "template");

    // PowerShell single quoting: a
    // quote in the path is doubled, so
    // a root containing ' no longer
    // breaks the command.
    assert(powershell_single_quoted(
               "C:\\wsm\\disk.qcow2") ==
           "'C:\\wsm\\disk.qcow2'");
    assert(powershell_single_quoted(
               "C:\\o'brien\\disk.qcow2") ==
           "'C:\\o''brien\\disk.qcow2'");
    const std::string cmd =
        template_save_command(
            "C:\\o'brien\\vms\\vm1\\disk.qcow2",
            "C:\\o'brien\\vms\\vm1\\OVMF_VARS.fd",
            "C:\\o'brien\\runtime\\templates");
    assert(cmd ==
           "powershell.exe -NoProfile -Command"
           " \"$ErrorActionPreference='Stop'; try {"
           " Copy-Item -LiteralPath"
           " 'C:\\o''brien\\vms\\vm1\\disk.qcow2'"
           " -Destination"
           " 'C:\\o''brien\\runtime\\templates\\macos-base.qcow2.tmp'"
           " -Force; Copy-Item -LiteralPath"
           " 'C:\\o''brien\\vms\\vm1\\OVMF_VARS.fd'"
           " -Destination"
           " 'C:\\o''brien\\runtime\\templates\\OVMF_VARS.fd.tmp'"
           " -Force; if ((Get-Item -LiteralPath"
           " 'C:\\o''brien\\runtime\\templates\\macos-base.qcow2.tmp').Length"
           " -ne (Get-Item -LiteralPath"
           " 'C:\\o''brien\\vms\\vm1\\disk.qcow2').Length)"
           " { throw 'template disk copy did not"
           " land' }; if ((Get-Item -LiteralPath"
           " 'C:\\o''brien\\runtime\\templates\\OVMF_VARS.fd.tmp').Length"
           " -ne (Get-Item -LiteralPath"
           " 'C:\\o''brien\\vms\\vm1\\OVMF_VARS.fd').Length)"
           " { throw 'template NVRAM copy did not"
           " land' }; Move-Item -LiteralPath"
           " 'C:\\o''brien\\runtime\\templates\\macos-base.qcow2.tmp'"
           " -Destination"
           " 'C:\\o''brien\\runtime\\templates\\macos-base.qcow2'"
           " -Force; Move-Item -LiteralPath"
           " 'C:\\o''brien\\runtime\\templates\\OVMF_VARS.fd.tmp'"
           " -Destination"
           " 'C:\\o''brien\\runtime\\templates\\OVMF_VARS.fd'"
           " -Force; Write-Host 'Reusable runtime"
           " template saved to"
           " C:\\o''brien\\runtime\\templates' }"
           " catch { Remove-Item -LiteralPath"
           " 'C:\\o''brien\\runtime\\templates\\macos-base.qcow2.tmp',"
           " 'C:\\o''brien\\runtime\\templates\\OVMF_VARS.fd.tmp'"
           " -Force -ErrorAction SilentlyContinue;"
           " Write-Host ('Reusable runtime"
           " template save failed: ' +"
           " $_.Exception.Message); exit 1 }\"");

    // Parity item 263: the saved line
    // is reachable only after both
    // verified copies are moved over
    // the template, and every failure
    // path names itself and exits 1 --
    // a non-terminating Copy-Item
    // error can no longer fall through
    // to a saved claim at exit 0.
    assert(cmd.find("$ErrorAction") <
           cmd.find("Copy-Item"));
    assert(cmd.rfind("Move-Item") <
           cmd.find("template saved"));
    assert(cmd.find("template saved") <
           cmd.find("catch"));
    assert(cmd.find("save failed") >
           cmd.find("catch"));
    assert(cmd.find("exit 1") >
           cmd.find("save failed"));

    std::cout << "template save answers "
                 "tests passed\n";
    return 0;
}
