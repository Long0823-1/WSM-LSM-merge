// Parity item 206: the compact gate.
// Linux refuses a running macOS and a
// missing qemu-img/disk before
// compacting at once; the Windows
// reservation keeps scheduling a
// running macOS for the next idle
// stretch but now refuses a busy
// setup/import/app-install and the
// same missing tool/disk, and a marker
// that cannot be written is reported
// instead of answered scheduled.
#include "lsm/vm_compact_answers.hpp"

#include <cassert>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <sstream>
#include <string>

int main() {
    using namespace lsm::runtime;

    // Linux gate, in its order: running
    // first (even when the disk is also
    // missing), then missing tool/disk.
    auto gate = vm_compact_gate(true, true, true);
    assert(!gate.proceed && gate.code == 409);
    assert(gate.error ==
           "Stop macOS before compacting "
           "its disk.");
    gate = vm_compact_gate(true, false, false);
    assert(!gate.proceed && gate.code == 409);
    assert(gate.error == kVmCompactRunningError);
    gate = vm_compact_gate(false, false, true);
    assert(!gate.proceed && gate.code == 409);
    assert(gate.error ==
           "qemu-img or macOS disk is "
           "missing.");
    gate = vm_compact_gate(false, true, false);
    assert(!gate.proceed && gate.code == 409);
    assert(gate.error == kVmCompactMissingError);
    gate = vm_compact_gate(false, true, true);
    assert(gate.proceed && gate.error.empty());

    // Windows reservation gate: busy
    // first, then the same missing
    // tool/disk refusal; an idle, present
    // disk schedules (a running macOS is
    // not an input -- it schedules too).
    gate = vm_compact_schedule_gate(true, true, true);
    assert(!gate.proceed && gate.code == 409);
    assert(gate.error ==
           "Wait until setup, import or the "
           "app installation has finished.");
    gate = vm_compact_schedule_gate(true, false, false);
    assert(!gate.proceed && gate.code == 409);
    assert(gate.error == kVmCompactBusyError);
    gate = vm_compact_schedule_gate(false, false, true);
    assert(!gate.proceed && gate.code == 409);
    assert(gate.error == kVmCompactMissingError);
    gate = vm_compact_schedule_gate(false, true, false);
    assert(!gate.proceed && gate.code == 409);
    assert(gate.error == kVmCompactMissingError);
    gate = vm_compact_schedule_gate(false, true, true);
    assert(gate.proceed && gate.error.empty());
    assert(kVmCompactWriteFailureHttpCode == 500);
    assert(std::string(kVmCompactWriteError) ==
           "could not write compact request");

    // The marker write lands (creating
    // the parent directory) with the
    // content the idle consumer reads,
    // and reports failure instead of
    // claiming a schedule.
    namespace fs = std::filesystem;
    const fs::path dir =
        fs::temp_directory_path() /
        "lsm-vm-compact-answers-tests";
    std::error_code ec;
    fs::remove_all(dir, ec);
    const std::string marker =
        (dir / "config" / "compact-pending-vm")
            .string();
    assert(vm_compact_write_marker(marker));
    std::ifstream in(marker);
    std::stringstream text;
    text << in.rdbuf();
    assert(text.str() == "asked\n");
    // A path whose parent is a file
    // cannot be written.
    const std::string blocked =
        (dir / "config" / "compact-pending-vm" /
         "child")
            .string();
    assert(!vm_compact_write_marker(blocked));
    fs::remove_all(dir, ec);

    std::cout << "vm compact answers tests "
                 "passed\n";
    return 0;
}
