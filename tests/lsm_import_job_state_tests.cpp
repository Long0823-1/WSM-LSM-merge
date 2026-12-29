// Persisted import/install job state (runtime/config/
// install-job.state): the record the Linux daemon writes in
// lsmd_linux.cpp persist_import_job and restores in
// load_persisted_import_job, now shared with the Windows daemon
// (parity item 17) so an import job survives a daemon restart on
// both OSes. The serialized bytes and the Linux restore strings
// are asserted byte for byte.
#include "lsm/import_job_state.hpp"
#include <iostream>
#include <string>
static int failures = 0;
#define CHECK(x) do { if (!(x)) { std::cerr << "FAIL " << __LINE__ << ": " #x "\n"; ++failures; } } while (0)

int main() {
  using namespace lsm::runtime;

  ImportJobState job;
  job.active = true;
  job.running = true;
  job.state = "installing";
  job.stage = "installer-prep";
  job.stage_index = 4;
  job.vm_name = "importedvm";
  job.os_kind = "import";
  job.source_kind = "vm";
  job.started = 1766700000;
  job.stage_started = 1766700060;
  job.bytes_done = 12345;
  job.bytes_total = 67890;
  job.title = "Copying the VM";
  job.detail = "Copying disk\nand settings";
  job.dest_dir = "C:\\WSM\\runtime\\reims-ctl\\vms\\importedvm";

  // Byte-identical to the Linux writer's record (key order, one
  // key per line, CR/LF flattened in free-text fields).
  const std::string expected =
      "state=installing\n"
      "stage=installer-prep\n"
      "stage_index=4\n"
      "vm_name=importedvm\n"
      "os_kind=import\n"
      "source_kind=vm\n"
      "started_at=1766700000\n"
      "stage_started_at=1766700060\n"
      "bytes_done=12345\n"
      "bytes_total=67890\n"
      "title=Copying the VM\n"
      "detail=Copying disk and settings\n"
      "error=\n"
      "resume_hint=\n"
      "dest_dir=C:\\WSM\\runtime\\reims-ctl\\vms\\importedvm\n";
  CHECK(serialize_import_job_state(job) == expected);

  // A job still running when the daemon stopped restores as
  // failed + interrupted + resumable, never left installing, with
  // the Linux strings verbatim by default.
  ImportJobState restored;
  CHECK(parse_import_job_state(expected, restored));
  CHECK(restored.active && !restored.running);
  CHECK(restored.state == "failed" && restored.failed && !restored.ready);
  CHECK(restored.resumable);
  CHECK(restored.title == "Install interrupted");
  CHECK(restored.error ==
        "lsmd stopped while the install was running; "
        "the partial VM folder was kept.");
  CHECK(restored.detail == restored.error);
  CHECK(restored.vm_name == "importedvm" && restored.source_kind == "vm");
  CHECK(restored.stage == "installer-prep" && restored.stage_index == 4);
  CHECK(restored.started == 1766700000 && restored.stage_started == 1766700060);
  CHECK(restored.bytes_done == 12345 && restored.bytes_total == 67890);
  CHECK(restored.dest_dir == job.dest_dir);

  // Windows passes import wording for the same restore.
  ImportJobInterruptedText import_text;
  import_text.title = "Import interrupted";
  import_text.error =
      "WSM stopped while the import was running; the source was not "
      "modified and any partial VM folder was kept.";
  import_text.resume_hint =
      "Fix the cause and retry the import; the source is never modified.";
  ImportJobState win;
  CHECK(parse_import_job_state(expected, win, import_text));
  CHECK(win.title == "Import interrupted");
  CHECK(win.error == import_text.error && win.detail == import_text.error);
  CHECK(win.resume_hint == import_text.resume_hint);

  // A ready job stays ready (done/10) across the restart.
  job.state = "ready";
  job.stage = "done";
  job.stage_index = 10;
  job.title = "Imported macOS is ready";
  job.detail = "Restart WSM to switch to it.";
  ImportJobState ready;
  CHECK(parse_import_job_state(serialize_import_job_state(job), ready));
  CHECK(ready.state == "ready" && ready.ready && !ready.failed);
  CHECK(!ready.running && !ready.resumable);
  CHECK(ready.stage == "done" && ready.stage_index == 10);
  CHECK(ready.title == "Imported macOS is ready");

  // A failed job keeps its error/hint and stays resumable.
  job.state = "failed";
  job.stage = "installer-prep";
  job.stage_index = 4;
  job.title = "Import failed";
  job.error = "disk full";
  job.detail = "disk full";
  job.resume_hint = "Fix the cause and retry the import.";
  ImportJobState failed;
  CHECK(parse_import_job_state(serialize_import_job_state(job), failed));
  CHECK(failed.state == "failed" && failed.failed && failed.resumable);
  CHECK(failed.error == "disk full" && failed.title == "Import failed");
  CHECK(failed.resume_hint == "Fix the cause and retry the import.");

  // No usable record: empty, missing vm_name, missing state. The
  // output is left untouched.
  ImportJobState untouched;
  untouched.vm_name = "keep";
  CHECK(!parse_import_job_state("", untouched));
  CHECK(!parse_import_job_state("state=ready\n", untouched));
  CHECK(!parse_import_job_state("vm_name=x\n", untouched));
  CHECK(untouched.vm_name == "keep" && !untouched.active);

  // CRLF records (hand-edited on Windows) parse the same, unknown
  // keys are ignored, and a value may contain '='.
  ImportJobState crlf;
  CHECK(parse_import_job_state(
      "state=ready\r\nvm_name=vm1\r\ndetail=a=b\r\nfuture_key=1\r\n",
      crlf));
  CHECK(crlf.state == "ready" && crlf.vm_name == "vm1");
  CHECK(crlf.detail == "a=b");
  CHECK(crlf.stage == "done" && crlf.stage_index == 10);

  // Garbage numbers fall back to defaults instead of throwing.
  ImportJobState garbage;
  CHECK(parse_import_job_state(
      "state=failed\nvm_name=vm1\nstage_index=x\nstarted_at=y\n",
      garbage));
  CHECK(garbage.stage_index == 1 && garbage.started == 0);
  CHECK(garbage.stage == "preflight");

  // Parity item 274: the per-VM import-state marker record is
  // the existing source=/converted= bytes, and it counts as
  // recorded only when the read-back holds exactly that record
  // (or its CRLF rendering); a missing/truncated read-back is
  // a failure the job names by VM.
  const std::string marker =
      import_state_content("D:\\img\\tahoe.qcow2",
                           "C:\\WSM\\vms\\Tahoe\\imported\\Tahoe.qcow2");
  CHECK(marker == "source=D:\\img\\tahoe.qcow2\n"
                  "converted=C:\\WSM\\vms\\Tahoe\\imported\\"
                  "Tahoe.qcow2\n");
  CHECK(import_state_persisted(marker, marker, true));
  CHECK(import_state_persisted(
      marker,
      "source=D:\\img\\tahoe.qcow2\r\n"
      "converted=C:\\WSM\\vms\\Tahoe\\imported\\Tahoe.qcow2\r\n",
      true));
  CHECK(!import_state_persisted(marker, "", true));
  CHECK(!import_state_persisted(marker, "source=D:\\img\\tahoe.qcow2\n",
                                true));
  CHECK(!import_state_persisted(marker, marker, false));
  CHECK(import_state_error("Tahoe", true).empty());
  CHECK(import_state_error("Tahoe", false).find(
            "import state of VM 'Tahoe'") != std::string::npos);

  if (failures) {
    std::cerr << failures << " import job state test(s) failed\n";
    return 1;
  }
  std::cout << "import job state tests OK\n";
  return 0;
}
