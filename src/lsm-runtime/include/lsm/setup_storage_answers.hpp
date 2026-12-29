#pragma once
// Parity item 124: the daemon
// setup storage answers
// (POST /api/setup/storage/validate,
// POST /api/setup/storage and
// POST /api/setup/import/inspect,
// also /api/vm/import/inspect).
// On Linux validate answers
// ok/storage (the failure also
// carries error first), a storage
// change answers
// ok/storage_path/storage, and
// import inspect answers
// ok/kind/candidates or
// ok/kind/info/required_bytes,
// both followed by
// storage/storage_path; the
// empty-path and inspect/change
// refusals answer ok/error. All
// with the Linux escaping
// (quote, backslash, newline and
// carriage return; a tab or
// another control character
// stays raw). The Windows
// daemon answered the same
// fields in the same order but
// escaped its strings its own
// way (a carriage return or a
// control character dropped, a
// tab escaped), so a storage
// path or error carrying one
// did not read back the same on
// Windows. Both daemons now
// build the answers here (the
// Linux bytes verbatim); each
// keeps its own storage
// inspection, picker, busy
// guard and switch mechanics,
// and the storage/candidates/
// info objects keep coming from
// their shared builders.
#include <cstdint>
#include <string>

namespace lsm::runtime {

// The Linux daemon's esc(),
// verbatim.
inline std::string
setup_storage_json_escape(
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

// The empty-path, inspect and
// storage-change refusals, in
// the Linux bytes.
inline std::string
setup_storage_error_json(
    const std::string& error) {
    return "{\"ok\":false,\"error\":\"" +
           setup_storage_json_escape(
               error) +
           "\"}";
}

// POST /api/setup/storage/validate
// with no path, in the Linux
// bytes.
inline std::string
setup_storage_validate_empty_json() {
    return setup_storage_error_json(
        "Enter a folder path or "
        "choose one.");
}

// POST /api/setup/storage/validate
// when the path cannot be used:
// error first, then the storage
// object, in the Linux order.
inline std::string
setup_storage_validate_failed_json(
    const std::string& error,
    const std::string& storage_json) {
    return "{\"ok\":false,\"error\":\"" +
           setup_storage_json_escape(
               error) +
           "\",\"storage\":" +
           storage_json + "}";
}

// POST /api/setup/storage/validate,
// in the Linux field order.
inline std::string
setup_storage_validate_ok_json(
    const std::string& storage_json) {
    return "{\"ok\":true,\"storage\":" +
           storage_json + "}";
}

// POST /api/setup/storage, in
// the Linux field order.
inline std::string
setup_storage_changed_json(
    const std::string& storage_path,
    const std::string& storage_json) {
    return "{\"ok\":true,"
           "\"storage_path\":\"" +
           setup_storage_json_escape(
               storage_path) +
           "\",\"storage\":" +
           storage_json + "}";
}

// POST /api/setup/import/inspect
// (and /api/vm/import/inspect)
// with no path, in the Linux
// bytes.
inline std::string
setup_import_inspect_empty_json() {
    return setup_storage_error_json(
        "Choose a disk image or an "
        "LSM VM folder first.");
}

// Import inspect of a VM folder,
// in the Linux field order.
inline std::string
setup_import_inspect_vm_folder_json(
    const std::string& candidates_json,
    const std::string& storage_json,
    const std::string& storage_path) {
    return "{\"ok\":true,"
           "\"kind\":\"vm-folder\","
           "\"candidates\":" +
           candidates_json +
           ",\"storage\":" + storage_json +
           ",\"storage_path\":\"" +
           setup_storage_json_escape(
               storage_path) +
           "\"}";
}

// Import inspect of a disk
// image, in the Linux field
// order.
inline std::string
setup_import_inspect_disk_image_json(
    const std::string& info_json,
    uint64_t required_bytes,
    const std::string& storage_json,
    const std::string& storage_path) {
    return "{\"ok\":true,"
           "\"kind\":\"disk-image\","
           "\"info\":" +
           info_json +
           ",\"required_bytes\":" +
           std::to_string(required_bytes) +
           ",\"storage\":" + storage_json +
           ",\"storage_path\":\"" +
           setup_storage_json_escape(
               storage_path) +
           "\"}";
}

// Parity item 177: the storage
// object in a successful
// POST /api/setup/storage
// answer describes the new
// storage location -- the
// very path answered as
// storage_path. On Linux
// prepare_storage_root
// inspects the new root and
// that info rides beside
// storage_path=new_root, so
// storage.path and
// storage.free_bytes name
// the new drive. The Windows
// daemon answered
// storage_path=dest but
// inspected its old root, so
// storage.path and
// free_bytes still named the
// old drive. Both daemons
// now take the inspect
// target from here: the
// answered storage_path
// itself, never the root
// being left. Each keeps its
// own switch mechanics.
inline std::string
setup_storage_changed_inspect_path(
    const std::string& storage_path) {
    return storage_path;
}

// Parity item 153: the storage
// change gate, in the Linux
// order and wording. The Linux
// daemon reads the path first
// (the picker opens when no
// path is given, and a cancel
// answers cancelled) and only
// then refuses the change:
// setup running, then an
// import running, then macOS
// running, each naming what
// to stop. The Windows daemon
// checked one combined busy
// condition before the picker
// and answered every refusal
// with the setup wording, so
// an import or a running macOS
// read as setup, and a
// path-less request never
// reached the picker. Both
// daemons now decide here;
// Windows keeps its extra
// setup-lock input folded
// into the setup input, and
// each keeps its own picker
// and switch mechanics.
struct SetupStorageGate {
    bool proceed = true;
    std::string error;
};

inline SetupStorageGate
setup_storage_gate(bool setup_busy,
                   bool import_running,
                   bool macos_running) {
    if (setup_busy)
        return {false,
                "Stop setup before "
                "changing its storage "
                "location."};
    if (import_running)
        return {false,
                "Stop the import before "
                "changing its storage "
                "location."};
    if (macos_running)
        return {false,
                "Stop macOS before "
                "changing its storage "
                "location."};
    return {};
}

// Parity item 254: the Linux storage
// switch discarded save_lsm_root's result
// after already switching the session root
// and answered the changed storage
// regardless, so a root.txt that never
// landed silently returned the daemon to
// the previous root at the next start.
// The root record is now saved (and read
// back) before the session switches; a
// failure refuses the change with this
// error through the existing 409
// setup_storage_error_json, leaving the
// session and the saved root on the
// previous location, as the Windows
// switch already refuses when its
// storage-path record cannot be written.
inline constexpr const char*
    kSetupStorageRootPersistError =
        "Could not save the new storage "
        "location.";

}  // namespace lsm::runtime
