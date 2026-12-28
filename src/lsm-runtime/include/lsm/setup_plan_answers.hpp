#pragma once
// Parity item 113: the daemon's
// GET /api/setup/plan answer. On
// Linux the plan carries both
// readiness spellings --
// whpx_ready and kvm_ready, the
// same value -- then the macOS
// name, sizes, drive, storage
// path, estimate, VM name,
// resources, display mode and the
// storage object, with the Linux
// escaping (quote, backslash,
// newline and carriage return;
// a tab or another control
// character stays raw). The
// Windows daemon answered the
// same fields without kvm_ready
// and escaped its strings its own
// way (a carriage return or a
// control character dropped, a
// tab escaped), so the two
// daemons' plan JSON did not have
// the same shape. Both daemons
// now build the answer here (the
// Linux bytes verbatim); Windows
// keeps its real drive_kind /
// fast_drive values, where Linux
// answers the empty kind and no
// fast drive. Parity item 230
// adds vulkan_ready / vulkan_api
// / gpu_name after kvm_ready:
// Windows probes the Vulkan 1.3
// floor so the review screen can
// stop before the download;
// Linux does not gate on a probed
// API version and answers the
// ready default with empty
// strings.
#include <cstdint>
#include <sstream>
#include <string>

namespace lsm::runtime {

// The Linux daemon's esc(),
// verbatim.
inline std::string
setup_plan_json_escape(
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

struct SetupPlanAnswer {
    bool reuse_installer = false;
    // Reported as both whpx_ready
    // and kvm_ready, as on Linux.
    bool hypervisor_ready = false;
    // Parity item 230. The ready
    // default is the Linux answer
    // (unprobed, not gated).
    bool vulkan_ready = true;
    std::string vulkan_api;
    std::string gpu_name;
    std::string macos_name;
    uint64_t download_bytes = 0;
    uint64_t disk_needed_bytes = 0;
    uint64_t free_bytes = 0;
    std::string drive;
    // Empty on Linux; the real
    // kinds on Windows.
    std::string drive_kind;
    std::string fast_drive;
    std::string fast_drive_kind;
    uint64_t fast_drive_free = 0;
    std::string storage_path;
    int minutes = 0;
    std::string vm_name;
    long long cpus = 0;
    long long memory_mib = 0;
    // Interpolated unescaped, as
    // on both daemons before.
    std::string display_mode;
    // The storage_info_json object,
    // already built by the caller.
    std::string storage_json;
};

// The Linux answer, byte for
// byte for the same inputs.
inline std::string setup_plan_json(
    const SetupPlanAnswer& p) {
    std::ostringstream o;
    o << "{\"reuse_installer\":"
      << (p.reuse_installer ? "true"
                            : "false")
      << ",\"whpx_ready\":"
      << (p.hypervisor_ready ? "true"
                             : "false")
      << ",\"kvm_ready\":"
      << (p.hypervisor_ready ? "true"
                             : "false")
      << ",\"vulkan_ready\":"
      << (p.vulkan_ready ? "true"
                         : "false")
      << ",\"vulkan_api\":\""
      << setup_plan_json_escape(
             p.vulkan_api)
      << "\",\"gpu_name\":\""
      << setup_plan_json_escape(
             p.gpu_name)
      << "\",\"macos_name\":\""
      << setup_plan_json_escape(
             p.macos_name)
      << "\",\"download_bytes\":"
      << p.download_bytes
      << ",\"disk_needed_bytes\":"
      << p.disk_needed_bytes
      << ",\"free_bytes\":"
      << p.free_bytes
      << ",\"drive\":\""
      << setup_plan_json_escape(p.drive)
      << "\",\"drive_kind\":\""
      << setup_plan_json_escape(
             p.drive_kind)
      << "\",\"fast_drive\":\""
      << setup_plan_json_escape(
             p.fast_drive)
      << "\",\"fast_drive_kind\":\""
      << setup_plan_json_escape(
             p.fast_drive_kind)
      << "\",\"fast_drive_free\":"
      << p.fast_drive_free
      << ",\"storage_path\":\""
      << setup_plan_json_escape(
             p.storage_path)
      << "\",\"minutes\":" << p.minutes
      << ",\"vm_name\":\""
      << setup_plan_json_escape(
             p.vm_name)
      << "\",\"cpus\":" << p.cpus
      << ",\"memory_mib\":"
      << p.memory_mib
      << ",\"display_mode\":\""
      << p.display_mode
      << "\",\"storage\":"
      << p.storage_json << "}";
    return o.str();
}

}  // namespace lsm::runtime
