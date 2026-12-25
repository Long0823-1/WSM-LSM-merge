// Parity queue item 8: the Windows daemon's VM export/delete/action,
// agent-ISO and disk endpoints must answer with the Linux daemon's
// JSON shapes byte for byte (field order and wording), except the
// explicit brand/env-name parameters. These literals are copied from
// lsmd_linux.cpp's handlers; if Linux changes a shape, this test is
// the tripwire that forces the Windows side to follow.
#include <cassert>
#include <iostream>
#include <string>

#include "lsm/vm_endpoints.hpp"

namespace {

void expect_eq(const std::string& got, const std::string& want,
               const char* what) {
    if (got != want) {
        std::cerr << what << " mismatch\n got:  " << got
                  << "\n want: " << want << "\n";
        std::abort();
    }
}

}  // namespace

int main() {
    using namespace lsm::runtime;

    // GET /api/vm/export-info
    VmExportInfo info;
    info.name = "alpha";
    info.source_dir = "/root/runtime/reims-ctl/vms/alpha";
    info.dest_dir = "/dest/alpha.lsm-vm";
    info.required_bytes = 123;
    info.free_bytes = 456;
    info.include_runtime = true;
    info.warnings = {"one", "two \"quoted\""};
    expect_eq(vm_export_info_json(info, false),
              "{\"ok\":true,\"name\":\"alpha\",\"source_dir\":"
              "\"/root/runtime/reims-ctl/vms/alpha\",\"dest_dir\":"
              "\"/dest/alpha.lsm-vm\",\"required_bytes\":123,"
              "\"free_bytes\":456,\"include_runtime\":true,"
              "\"running\":false,\"warnings\":[\"one\","
              "\"two \\\"quoted\\\"\"]}",
              "export-info");
    expect_eq(vm_export_started_json(info),
              "{\"ok\":true,\"dest_dir\":\"/dest/alpha.lsm-vm\","
              "\"required_bytes\":123,\"free_bytes\":456}",
              "export started");

    // GET /api/vm/export/progress (idle and finished)
    VmExportJobState job;
    expect_eq(vm_export_progress_json(job, 1000),
              "{\"ok\":true,\"active\":false,\"running\":false,"
              "\"ready\":false,\"failed\":false,\"vm_name\":\"\","
              "\"dest_dir\":\"\",\"title\":\"\",\"detail\":\"\","
              "\"error\":\"\",\"elapsed_sec\":0}",
              "export progress idle");
    job.active = true; job.ready = true; job.started = 900;
    job.vm_name = "alpha"; job.dest_dir = "/dest/alpha.lsm-vm";
    job.title = "Export complete";
    job.detail = "Exported to /dest/alpha.lsm-vm. Import it later "
                 "with LSM VM folder import.";
    expect_eq(vm_export_progress_json(job, 1000),
              "{\"ok\":true,\"active\":true,\"running\":false,"
              "\"ready\":true,\"failed\":false,\"vm_name\":\"alpha\","
              "\"dest_dir\":\"/dest/alpha.lsm-vm\",\"title\":"
              "\"Export complete\",\"detail\":\"Exported to "
              "/dest/alpha.lsm-vm. Import it later with LSM VM folder "
              "import.\",\"error\":\"\",\"elapsed_sec\":100}",
              "export progress done");

    // GET /api/vm/delete-info + POST /api/vm/delete
    VmDeleteInfo del;
    del.name = "alpha";
    del.path = "/root/runtime/reims-ctl/vms/alpha";
    del.total_bytes = 789;
    del.warnings = {"external disk preserved"};
    expect_eq(vm_delete_info_json(del, true, true),
              "{\"ok\":true,\"name\":\"alpha\",\"path\":"
              "\"/root/runtime/reims-ctl/vms/alpha\",\"bytes\":789,"
              "\"running\":true,\"current\":true,\"warnings\":"
              "[\"external disk preserved\"]}",
              "delete-info");
    expect_eq(vm_delete_result_json("alpha", 789, true, "beta",
                                    {"beta", "gamma"}, del.warnings),
              "{\"ok\":true,\"deleted\":\"alpha\",\"bytes\":789,"
              "\"was_current\":true,\"current\":\"beta\","
              "\"remaining\":[\"beta\",\"gamma\"],\"warnings\":"
              "[\"external disk preserved\"]}",
              "delete result");
    expect_eq(vm_delete_needs_stop_json("alpha"),
              "{\"ok\":false,\"needs_stop\":true,\"error\":\"VM "
              "'alpha' is running. Stop it before deleting, or "
              "confirm stopping it as part of deletion.\"}",
              "delete needs_stop");

    // POST /api/vm/agent-iso (Linux routes verbatim)
    expect_eq(vm_agent_iso_result_json(
                  "mount", "mounted\n",
                  {"ssh: lsm guest-agent install (Remote Login + "
                   "LSM_GUEST_SSH_TARGET)",
                   "iso: double-click install.command on the "
                   "LSM_AGENT volume"}),
              "{\"ok\":true,\"action\":\"mount\",\"output\":"
              "\"mounted\\n\",\"applies\":\"next-start\","
              "\"auto_run_in_macos\":false,\"install_routes\":"
              "[\"ssh: lsm guest-agent install (Remote Login + "
              "LSM_GUEST_SSH_TARGET)\",\"iso: double-click "
              "install.command on the LSM_AGENT volume\"]}",
              "agent-iso result");

    // POST /api/disk/import (Linux next_step verbatim)
    DiskImportResult res;
    res.mode_used = "system";
    res.output_path = "/dest/imported.qcow2";
    res.note = "converted";
    res.info.path = "/src/disk.img";
    res.info.format = "raw";
    res.info.classification = "full-disk";
    const std::string got = disk_import_result_json(
        res, true, true, true, "iso mounted",
        "After booting the imported macOS: run 'lsm guest-agent "
        "install' over SSH (Remote Login + LSM_GUEST_SSH_TARGET), or "
        "double-click install.command on the LSM_AGENT volume. macOS "
        "does not auto-run the ISO.");
    const std::string prefix =
        "{\"ok\":true,\"mode\":\"system\",\"output\":"
        "\"/dest/imported.qcow2\",\"wrapped\":\"\",\"note\":"
        "\"converted\",\"imported_state_recorded\":true,"
        "\"agent_iso\":{\"attempted\":true,\"ok\":true,\"output\":"
        "\"iso mounted\",\"applies\":\"next-start\","
        "\"auto_run_in_macos\":false},\"next_step\":\"After booting "
        "the imported macOS: run 'lsm guest-agent install' over SSH "
        "(Remote Login + LSM_GUEST_SSH_TARGET), or double-click "
        "install.command on the LSM_AGENT volume. macOS does not "
        "auto-run the ISO.\",\"info\":";
    if (got.rfind(prefix, 0) != 0 || got.back() != '}') {
        std::cerr << "disk import result mismatch\n got: " << got
                  << "\n want prefix: " << prefix << "\n";
        return 1;
    }

    // Error shape shared with the Linux daemon.
    expect_eq(vm_endpoint_err_json("invalid VM name"),
              "{\"ok\":false,\"error\":\"invalid VM name\"}", "err");
    std::cout << "vm endpoints tests OK\n";
    return 0;
}
