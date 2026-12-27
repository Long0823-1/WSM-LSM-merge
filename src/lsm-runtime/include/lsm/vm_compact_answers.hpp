#pragma once
// Parity item 206: the compact gate.
// On Linux `POST /api/vm/compact`
// compacts at once and refuses first:
// a running macOS is a 409 "Stop macOS
// before compacting its disk.", and a
// missing qemu-img or macOS disk is a
// 409 "qemu-img or macOS disk is
// missing.". Windows keeps its
// reservation instead (Settings > Free
// up space schedules the compact for
// the next idle stretch, shutting the
// served VM down then), so a running
// macOS is not a refusal there -- but
// the Windows daemon answered the
// reservation 200 unconditionally: with
// no disk or no qemu-img the idle
// consumer could never compact, during
// setup/import/app-install the marker
// outlived the job and shut the VM
// down at some later idle stretch, and
// a marker that could not be written
// (e.g. no runtime\config yet) was
// still reported scheduled. Both
// daemons now decide the refusal here;
// the Linux strings and codes are
// verbatim, the reservation itself is
// unchanged.
#include <filesystem>
#include <fstream>
#include <string>

namespace lsm::runtime {

inline constexpr int
    kVmCompactRefusalHttpCode = 409;
inline constexpr int
    kVmCompactWriteFailureHttpCode = 500;

// The Linux refusals, verbatim.
inline constexpr const char*
    kVmCompactRunningError =
        "Stop macOS before compacting "
        "its disk.";
inline constexpr const char*
    kVmCompactMissingError =
        "qemu-img or macOS disk is "
        "missing.";
// The Windows busy refusal (the
// reservation would otherwise outlive
// the job and fire at a later idle
// stretch) and the marker write
// failure, in the daemons' existing
// wording style.
inline constexpr const char*
    kVmCompactBusyError =
        "Wait until setup, import or the "
        "app installation has finished.";
inline constexpr const char*
    kVmCompactWriteError =
        "could not write compact request";

struct VmCompactGate {
    bool proceed = false;
    int code = 0;
    std::string error;
};

// The Linux gate, in its order: running
// first, then missing tool/disk.
inline VmCompactGate vm_compact_gate(
    bool running, bool tool_present,
    bool disk_present) {
    if (running)
        return {false,
                kVmCompactRefusalHttpCode,
                kVmCompactRunningError};
    if (!tool_present || !disk_present)
        return {false,
                kVmCompactRefusalHttpCode,
                kVmCompactMissingError};
    return {true, 0, {}};
}

// The Windows reservation gate: a
// running macOS may schedule (the idle
// consumer stops it then), but a busy
// setup/import/app-install, or a
// missing qemu-img/disk the consumer
// could never compact, refuses with
// the same 409 shape.
inline VmCompactGate
vm_compact_schedule_gate(bool busy,
                         bool tool_present,
                         bool disk_present) {
    if (busy)
        return {false,
                kVmCompactRefusalHttpCode,
                kVmCompactBusyError};
    if (!tool_present || !disk_present)
        return {false,
                kVmCompactRefusalHttpCode,
                kVmCompactMissingError};
    return {true, 0, {}};
}

// Write the reservation marker and
// report whether it landed. The parent
// directory is created first, so a
// fresh runtime\config does not lose
// the request; the content is the
// "asked\n" the idle consumer reads.
inline bool vm_compact_write_marker(
    const std::string& path) {
    namespace fs = std::filesystem;
    std::error_code ec;
    const fs::path marker(path);
    if (marker.has_parent_path())
        fs::create_directories(
            marker.parent_path(), ec);
    std::ofstream out(marker,
                      std::ios::trunc);
    out << "asked\n";
    out.flush();
    return static_cast<bool>(out);
}

}  // namespace lsm::runtime
