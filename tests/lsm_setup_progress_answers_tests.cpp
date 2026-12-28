// Parity item 96: the setup progress answer
// follows the Linux contract on both OSes --
// fresh and import jobs report stage_percent /
// indeterminate, vm_exists (any VM with a disk)
// beside job_vm_exists, and csr_pending_restore
// (the Manager's temporary SIP relaxation
// notice). Linux JSON bytes are pinned verbatim.
#include "lsm/setup_progress_answers.hpp"

#include <cassert>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>

int main() {
    using namespace lsm::runtime;

    // Fresh install: Linux bytes verbatim,
    // including the tail fields and the raw
    // '\r' the Linux provisioner escaping keeps.
    SetupProgressAnswer a;
    a.state = "installing";
    a.percent = 42.5;
    a.stage = "macos-install";
    a.stage_index = 5;
    a.stage_count = 10;
    a.stage_total = 10;
    a.stage_percent = -1;
    a.bytes_done = 123;
    a.bytes_total = 456;
    a.detail = "Copying \"disk\"\r\n";
    a.resume_hint = "wait";
    a.input_locked = true;
    a.qemu_visible = true;
    a.os_kind = "tahoe";
    a.elapsed_sec = 60;
    a.stage_elapsed_sec = 30;
    a.started_epoch = 1000;
    a.stage_started_at = 1030;
    a.resumable = true;
    a.title = "Installing macOS";
    a.error = "";
    a.busy = true;
    a.vm_exists = true;
    a.job_vm_exists = false;
    a.platform = "linux";
    a.reims_ctl = "/root/reims-ctl";
    a.vm_dir = "/root/vms/tahoe";
    a.origin = "fresh";
    a.phase = "installing";
    a.vm_name = "tahoe";
    a.csr_pending_restore = true;
    assert(setup_progress_json(a) ==
           "{\"state\":\"installing\",\"percent\":42.5,"
           "\"stage\":\"macos-install\","
           "\"stage_index\":5,\"stage_count\":10,"
           "\"stage_total\":10,"
           "\"stage_name\":\"macos-install\","
           "\"stage_percent\":-1,"
           "\"indeterminate\":true,"
           "\"bytes_done\":123,\"bytes_total\":456,"
           "\"current_activity\":"
           "\"Copying \\\"disk\\\"\r\\n\","
           "\"resume_hint\":\"wait\","
           "\"input_locked\":true,"
           "\"qemu_visible\":true,"
           "\"os_kind\":\"tahoe\",\"elapsed_sec\":60,"
           "\"stage_elapsed_sec\":30,"
           "\"started_epoch\":1000,"
           "\"started_at\":1000,"
           "\"stage_started_at\":1030,"
           "\"resumable\":true,"
           "\"title\":\"Installing macOS\","
           "\"detail\":\"Copying \\\"disk\\\"\r\\n\","
           "\"error\":\"\",\"busy\":true,"
           "\"running\":true,\"vm_exists\":true,"
           "\"job_vm_exists\":false,"
           "\"platform\":\"linux\","
           "\"reims_ctl\":\"/root/reims-ctl\","
           "\"vm_dir\":\"/root/vms/tahoe\","
           "\"origin\":\"fresh\","
           "\"phase\":\"installing\","
           "\"mode\":\"fresh\",\"vm_name\":\"tahoe\","
           "\"csr_pending_restore\":true}");

    // Import: Linux bytes verbatim (the daemon
    // escaping writes "\r"), determinate percent.
    SetupProgressAnswer b;
    b.state = "ready";
    b.percent = 100;
    b.stage = "done";
    b.stage_index = 10;
    b.stage_percent = 100;
    b.detail = "done\r";
    b.os_kind = "import";
    b.title = "Import complete";
    b.vm_exists = true;
    b.job_vm_exists = true;
    b.platform = "windows";
    b.vm_name = "imported";
    b.runtime_vm_name = "tahoe";
    b.import_mode = true;
    b.escape_cr = true;
    b.extra = ",\"ready\":true,\"failed\":false,"
              "\"source_kind\":\"vm-folder\"";
    assert(setup_progress_json(b) ==
           "{\"state\":\"ready\",\"percent\":100,"
           "\"stage\":\"done\",\"stage_index\":10,"
           "\"stage_count\":10,\"stage_total\":10,"
           "\"stage_name\":\"done\","
           "\"stage_percent\":100,"
           "\"indeterminate\":false,"
           "\"bytes_done\":0,\"bytes_total\":0,"
           "\"current_activity\":\"done\\r\","
           "\"resume_hint\":\"\","
           "\"input_locked\":false,"
           "\"qemu_visible\":false,"
           "\"os_kind\":\"import\",\"elapsed_sec\":0,"
           "\"stage_elapsed_sec\":0,"
           "\"started_epoch\":0,\"started_at\":0,"
           "\"stage_started_at\":0,"
           "\"resumable\":false,"
           "\"title\":\"Import complete\","
           "\"detail\":\"done\\r\",\"error\":\"\","
           "\"busy\":false,\"running\":false,"
           "\"vm_exists\":true,"
           "\"job_vm_exists\":true,"
           "\"platform\":\"windows\","
           "\"mode\":\"import\","
           "\"vm_name\":\"imported\","
           "\"job_vm_name\":\"imported\","
           "\"runtime_vm_name\":\"tahoe\","
           "\"csr_pending_restore\":false,"
           "\"ready\":true,\"failed\":false,"
           "\"source_kind\":\"vm-folder\"}");

    // Parity item 182: import bytes_done is
    // the Linux dest_dir measurement when no
    // progress line recorded bytes, and the
    // dest_dir is the VM folder (VM-folder
    // import) or its imported/ subfolder
    // (disk-image import).
    namespace fs = std::filesystem;
    const fs::path vm_dir =
        fs::temp_directory_path() /
        "lsm-setup-progress-item182";
    std::error_code ec;
    fs::remove_all(vm_dir, ec);
    fs::create_directories(vm_dir / "imported" / "sub");
    {
        std::ofstream f(vm_dir / "imported" / "disk.bin",
                        std::ios::binary);
        f << std::string(100000, 'x');
        std::ofstream g(vm_dir / "imported" / "sub" /
                            "more.bin",
                        std::ios::binary);
        g << std::string(50000, 'y');
        std::ofstream h(vm_dir / "vm.toml",
                        std::ios::binary);
        h << std::string(70000, 'z');
    }
    const std::string disk_dest =
        setup_progress_import_dest_dir(
            "disk", vm_dir.string());
    assert(disk_dest ==
           (vm_dir / "imported").string());
    assert(setup_progress_import_dest_dir(
               "vm", vm_dir.string()) ==
           vm_dir.string());
    assert(setup_progress_import_dest_dir(
               "goldengate", vm_dir.string()) ==
           vm_dir.string());
    // Recorded bytes win, dest_dir unread.
    assert(setup_progress_import_bytes_done(
               4242, disk_dest) == 4242);
    assert(setup_progress_import_bytes_done(
               4242, "") == 4242);
    // No recorded bytes: the allocated size
    // under dest_dir (nested files included,
    // the VM folder's own vm.toml outside
    // the disk route's dest_dir excluded).
    const uint64_t measured =
        setup_progress_import_bytes_done(0, disk_dest);
    assert(measured >= 150000);
    assert(measured < 220000);
    assert(setup_progress_import_bytes_done(
               0, vm_dir.string()) >= 220000);
    // Empty/missing dest_dir stays 0.
    assert(setup_progress_import_bytes_done(0, "") == 0);
    assert(setup_progress_import_bytes_done(
               0, (vm_dir / "missing").string()) == 0);
    // Parity item 239: a VM-folder import copies into the
    // sibling ".<name>.importing.<pid>" tmp folder, so its
    // bytes count before the rename into dest_dir; and
    // measured bytes never claim more than the total
    // (temporaries beside the output double-count).
    const fs::path tmp_dir =
        vm_dir.parent_path() /
        ("." + vm_dir.filename().string() + ".importing.1234");
    fs::remove_all(tmp_dir, ec);
    fs::create_directories(tmp_dir);
    {
        std::ofstream f(tmp_dir / "disk.qcow2", std::ios::binary);
        f << std::string(80000, 'q');
    }
    const fs::path empty_dest = vm_dir / "empty-vm";
    fs::create_directories(empty_dest);
    const fs::path named_dest =
        vm_dir.parent_path() / "lsm-setup-progress-item239-vm";
    fs::remove_all(named_dest, ec);
    fs::create_directories(named_dest);
    const fs::path named_tmp =
        vm_dir.parent_path() /
        ".lsm-setup-progress-item239-vm.importing.99";
    fs::remove_all(named_tmp, ec);
    fs::create_directories(named_tmp);
    {
        std::ofstream f(named_tmp / "disk.qcow2", std::ios::binary);
        f << std::string(80000, 'q');
    }
    assert(setup_progress_import_bytes_done(
               0, named_dest.string()) >= 80000);
    assert(setup_progress_import_bytes_done(
               0, disk_dest, 100000) == 100000);
    assert(setup_progress_import_bytes_done(
               500000, disk_dest, 100000) == 100000);
    fs::remove_all(tmp_dir, ec);
    fs::remove_all(named_dest, ec);
    fs::remove_all(named_tmp, ec);
    fs::remove_all(vm_dir, ec);

    // Parity item 188: the fresh-install
    // progress values are the Linux
    // contract -- state spellings, no
    // fabricated percent, bytes measured
    // at read time (.part first, else the
    // allocated disk from stage 4), and
    // the stage-2 installer total.
    assert(std::string(
               setup_progress_state_name(0)) ==
           "idle");
    assert(std::string(
               setup_progress_state_name(5)) ==
           "preparing-disk");
    assert(std::string(
               setup_progress_state_name(8)) ==
           "first-boot");
    assert(std::string(
               setup_progress_state_name(11)) ==
           "failed");
    assert(std::string(
               setup_progress_state_name(99)) ==
           "idle");
    assert(setup_progress_state_percent(true) ==
           100);
    assert(setup_progress_state_percent(false) ==
           -1);
    assert(setup_progress_answer_percent(-1, 41) ==
           41);
    assert(setup_progress_answer_percent(-1, -1) ==
           -1);
    assert(setup_progress_answer_percent(100, 41) ==
           100);
    const fs::path root188 =
        fs::temp_directory_path() /
        "lsm-setup-progress-item188";
    fs::remove_all(root188, ec);
    fs::create_directories(root188 / "installers");
    fs::create_directories(root188 / "vm");
    {
        std::ofstream f(root188 / "installers" /
                            "macos.img.part",
                        std::ios::binary);
        f << std::string(200000, 'x');
        std::ofstream g(root188 / "installers" /
                            "small.part",
                        std::ios::binary);
        g << std::string(1000, 'y');
        std::ofstream h(root188 / "installers" /
                            "done.img",
                        std::ios::binary);
        h << std::string(300000, 'z');
        std::ofstream d(root188 / "vm" /
                            "disk.qcow2",
                        std::ios::binary);
        d << std::string(150000, 'd');
    }
    const std::string inst188 =
        (root188 / "installers").string();
    const std::string vm188 =
        (root188 / "vm").string();
    // The largest .part wins at any stage;
    // a finished image is not progress.
    const uint64_t part_bytes =
        setup_progress_measured_bytes(
            inst188, vm188, 2);
    assert(part_bytes >= 200000);
    assert(part_bytes < 300000);
    assert(setup_progress_measured_bytes(
               inst188, vm188, 5) == part_bytes);
    // No .part: the allocated disk from
    // stage 4, nothing before it.
    fs::remove(root188 / "installers" /
               "macos.img.part", ec);
    fs::remove(root188 / "installers" /
               "small.part", ec);
    assert(setup_progress_measured_bytes(
               inst188, vm188, 3) == 0);
    const uint64_t disk_bytes =
        setup_progress_measured_bytes(
            inst188, vm188, 4);
    assert(disk_bytes >= 150000);
    assert(disk_bytes < 220000);
    assert(setup_progress_measured_bytes(
               (root188 / "missing").string(),
               (root188 / "missing").string(),
               5) == 0);
    // The stage-2 total only while a
    // download is growing; a recorded
    // total always wins.
    assert(setup_progress_bytes_total(
               0, 2, part_bytes) ==
           19700000000ull);
    assert(setup_progress_bytes_total(0, 2, 0) ==
           0);
    assert(setup_progress_bytes_total(
               0, 5, disk_bytes) == 0);
    assert(setup_progress_bytes_total(
               123, 2, part_bytes) == 123);
    fs::remove_all(root188, ec);

    // Parity item 191: the failure
    // snapshot and the restart-restored
    // initial snapshot follow Linux.
    const auto failure = setup_progress_failure(
        "boom", "tahoe", "macos-install", "");
    assert(failure.title == "macOS setup failed");
    assert(failure.detail == "boom");
    assert(failure.error == "boom");
    assert(failure.resume_hint ==
           "Re-enter the account settings to resume "
           "setup; the disk is preserved and the "
           "password is never stored.");
    // An already-set hint is kept.
    assert(setup_progress_failure("boom", "tahoe",
                                  "download", "kept")
               .resume_hint == "kept");
    assert(setup_progress_failure("boom", "tahoe",
                                  "download", "")
               .resume_hint ==
           "Re-enter the account settings to retry; "
           "the password is never stored.");

    // Failed fresh install with a disk:
    // restored failed/resumable with the
    // recorded error, stage, hint and
    // epochs (the daemon's newer-of
    // choice reads started_epoch).
    const auto restored = setup_initial_snapshot(
        true, false, true, "fresh", "failed",
        "install exploded", "tahoe", 5,
        "macos-install", "recorded hint", 1000, 1030,
        "tahoe", "", "idle detail");
    assert(restored.state == 11);
    assert(restored.percent == -1);
    assert(restored.stage_percent == -1);
    assert(restored.title ==
           "macOS setup needs your settings again");
    assert(restored.detail ==
           "Re-enter the account settings in LSM "
           "Manager to resume; the password is not "
           "stored.");
    assert(restored.error == "install exploded");
    assert(restored.stage == "macos-install");
    assert(restored.stage_index == 5);
    assert(restored.resume_hint == "recorded hint");
    assert(restored.resumable);
    assert(restored.clear_locks);
    assert(restored.started_epoch == 1000);
    assert(restored.stage_started_epoch == 1030);
    // No recorded hint/error/stage: the
    // hint derives from the recorded
    // phase, the error is the detail,
    // the stage stays preflight.
    const auto derived = setup_initial_snapshot(
        true, true, true, "fresh", "needs-password",
        "", "", 0, "", "", 0, 0, "goldengate",
        "stale", "idle detail");
    assert(derived.state == 11);
    assert(derived.error == derived.detail);
    assert(derived.stage == "preflight");
    assert(derived.stage_index == 1);
    assert(derived.os_kind == "goldengate");
    assert(derived.resume_hint ==
           "The partial VM folder and work disk are "
           "kept for diagnosis. Fix the cause, then "
           "retry; existing VMs are not modified.");
    // Out-of-range recorded stage is
    // ignored, recorded os_kind wins.
    const auto bad_stage = setup_initial_snapshot(
        true, false, true, "fresh", "offline", "x",
        "goldengate", 99, "bogus", "", 7, 8, "tahoe",
        "", "idle detail");
    assert(bad_stage.stage_index == 1);
    assert(bad_stage.stage == "preflight");
    assert(bad_stage.os_kind == "goldengate");
    assert(bad_stage.resume_hint ==
           "Assembly is kept. Re-enter the account "
           "settings for the same VM name to resume "
           "at account creation; the assembly is "
           "not repeated.");
    // Ready: phase ready, imported, or
    // no state at all, given a ready
    // proof; the current os_kind/hint
    // ride through as Linux leaves them.
    for (const char* origin :
         {"fresh", "imported", ""}) {
        const auto ready = setup_initial_snapshot(
            true, true, true, origin, "ready", "",
            "", 0, "", "", 0, 0, "tahoe", "stale",
            "idle detail");
        assert(ready.state == 10);
        assert(ready.percent == 100);
        assert(ready.title == "macOS is ready");
        assert(ready.stage == "done");
        assert(ready.stage_index == 10);
        assert(ready.stage_percent == 100);
        assert(!ready.resumable);
        assert(ready.started_epoch == 0);
    }
    // No disk pair: a recorded failure
    // alone does not restore (Linux
    // reads the state only with a disk),
    // and no ready proof is idle with
    // the caller's detail.
    const auto idle = setup_initial_snapshot(
        false, false, true, "fresh", "failed",
        "boom", "tahoe", 5, "macos-install", "hint",
        1000, 1030, "tahoe", "", "idle detail");
    assert(idle.state == 0);
    assert(idle.percent == -1);
    assert(idle.title == "macOS setup required");
    assert(idle.detail == "idle detail");
    assert(idle.error.empty());
    assert(idle.clear_locks);
    assert(idle.started_epoch == 0);
    // A ready proof without a disk pair
    // (the Windows marker proof) is
    // ready, never failed.
    const auto marker_ready = setup_initial_snapshot(
        false, true, true, "fresh", "failed",
        "boom", "tahoe", 5, "macos-install", "hint",
        1000, 1030, "tahoe", "", "idle detail");
    assert(marker_ready.state == 10);

    std::cout
        << "lsm_setup_progress_answers_tests ok\n";
    return 0;
}
