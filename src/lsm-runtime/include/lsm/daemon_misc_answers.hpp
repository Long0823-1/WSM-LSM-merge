#pragma once
// Parity item 128: the last
// daemon answers still built
// with the Windows escaping.
// On Linux the virtual-HDD
// settings answer
// (POST /api/vm/settings with
// hdd_gib) and the storage
// answer (GET /api/system/storage)
// carry the Linux escaping
// (quote, backslash, newline
// and carriage return; a tab
// or another control character
// stays raw). The Windows
// daemon answered the same
// fields in the same order
// but escaped its strings its
// own way (a carriage return
// or a control character
// dropped, a tab escaped), in
// those two answers and in
// its Windows-only extras:
// the import progress
// ready/failed/source_kind
// fields, the VM status
// legacy_state/headless/
// reims_vgpu/compositor_gpu/
// audio_device fields, the
// setup frame error, and the
// stream input-test action
// echo (its storage bus was
// not escaped at all). Both
// daemons now build the
// answers here (the Linux
// bytes verbatim); each keeps
// its own values, mechanics
// and status codes, and the
// Windows json_escape_str is
// gone.
#include <string>

namespace lsm::runtime {

// The Linux daemon's esc(),
// verbatim.
inline std::string
daemon_misc_json_escape(
    const std::string& s) {
    std::string o;
    for (char c : s) {
        if (c == '"' || c == '\\')
            o += '\\';
        if (c == '\n') o += "\\n";
        else if (c == '\r') o += "\\r";
        else o += c;
    }
    return o;
}

// POST /api/vm/settings with
// hdd_gib, in the Linux field
// order.
inline std::string
vm_settings_hdd_note_json(
    const std::string& note) {
    return "{\"ok\":true,\"note\":\"" +
           daemon_misc_json_escape(note) +
           "\",\"applies\":\"stopped-only\"}";
}

// GET /api/system/storage, in
// the Linux field order.
// Linux answers its root as
// the drive with bus unknown
// and spinning/slow false;
// Windows answers the served
// disk's drive letter and
// its real bus/spinning.
inline std::string system_storage_json(
    const std::string& drive,
    const std::string& bus, bool spinning,
    bool slow) {
    return "{\"drive\":\"" +
           daemon_misc_json_escape(drive) +
           "\",\"bus\":\"" +
           daemon_misc_json_escape(bus) +
           "\",\"spinning\":" +
           (spinning ? "true" : "false") +
           ",\"slow\":" +
           (slow ? "true" : "false") + "}";
}

// Windows-only import progress
// extra fields, appended to
// the setup progress answer
// (Linux appends nothing).
inline std::string
setup_progress_import_extra_json(
    bool ready, bool failed,
    const std::string& source_kind) {
    return std::string(",\"ready\":") +
           (ready ? "true" : "false") +
           ",\"failed\":" +
           (failed ? "true" : "false") +
           ",\"source_kind\":\"" +
           daemon_misc_json_escape(
               source_kind) +
           "\"";
}

// Windows-only VM status extra
// fields for the served VM,
// appended after the Linux
// fields.
inline std::string
vm_status_windows_extra_json(
    const std::string& legacy_state,
    bool headless, bool reims_vgpu,
    const std::string& compositor_gpu,
    const std::string& audio_device) {
    return ",\"legacy_state\":\"" +
           daemon_misc_json_escape(
               legacy_state) +
           "\",\"headless\":" +
           (headless ? "true" : "false") +
           ",\"reims_vgpu\":" +
           (reims_vgpu ? "true" : "false") +
           ",\"compositor_gpu\":\"" +
           daemon_misc_json_escape(
               compositor_gpu) +
           "\",\"audio_device\":\"" +
           daemon_misc_json_escape(
               audio_device) +
           "\"";
}

// Windows-only GET
// /api/setup/frame failure:
// the bare error field, as
// before.
inline std::string setup_frame_error_json(
    const std::string& error) {
    return "{\"error\":\"" +
           daemon_misc_json_escape(error) +
           "\"}";
}

// Windows-only POST
// /api/stream/input-test
// success echo of the action.
inline std::string stream_input_test_json(
    const std::string& action) {
    return "{\"ok\":true,\"action\":\"" +
           daemon_misc_json_escape(action) +
           "\"}";
}

}  // namespace lsm::runtime
