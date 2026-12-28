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
           "powershell.exe -NoProfile "
           "-Command \"Copy-Item "
           "'C:\\o''brien\\vms\\vm1\\"
           "disk.qcow2' "
           "'C:\\o''brien\\runtime\\"
           "templates\\macos-base.qcow2' "
           "-Force; Copy-Item "
           "'C:\\o''brien\\vms\\vm1\\"
           "OVMF_VARS.fd' "
           "'C:\\o''brien\\runtime\\"
           "templates\\OVMF_VARS.fd' "
           "-Force; Write-Host 'Reusable "
           "runtime template saved to "
           "C:\\o'brien\\runtime\\"
           "templates'\"");

    std::cout << "template save answers "
                 "tests passed\n";
    return 0;
}
