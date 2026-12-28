#pragma once
#include "lsm/paths.hpp"
#include <cstdint>
#include <string>

namespace lsm::core {

struct WhpxCapabilities {
    bool dll_present = false;
    bool hypervisor_present = false;
    bool partition_create_verified = false;
    uint64_t features_mask = 0;
    uint64_t extended_vm_exits_mask = 0;
    uint32_t processor_vendor = 0;
    std::string error_detail;
};

struct KvmCapabilities {
    bool device_present = false;
    bool accessible = false;
    int api_version = 0;
    std::string error_detail;
};

struct GpuAdapterInfo {
    std::string name;
    uint32_t vendor_id = 0;
    uint32_t device_id = 0;
    uint64_t dedicated_vram_bytes = 0;
    bool vulkan_supported = false;
    uint32_t vulkan_api_major = 0;
    uint32_t vulkan_api_minor = 0;
    uint32_t vulkan_api_patch = 0;
    bool ext_external_memory_win32 = false;
    bool ext_external_semaphore_win32 = false;
    bool is_discrete = false;
};

// Parity item 230: reims-vgpu (metal2vulkan) refuses a host GPU
// below Vulkan 1.3 (rt-refused-no-device), but the Windows probe
// reported vulkan_supported for any enumerated device, so doctor
// exited 0 and setup preflight passed on a Vulkan 1.1 driver and
// only failed at installer boot, after the macOS download. The
// requirement and its wording live here so doctor, the setup
// plan and preflight all answer the same way.
inline constexpr uint32_t kRequiredVulkanMajor = 1;
inline constexpr uint32_t kRequiredVulkanMinor = 3;

inline bool vulkan_api_meets_requirement(uint32_t major, uint32_t minor) {
    return major > kRequiredVulkanMajor ||
           (major == kRequiredVulkanMajor && minor >= kRequiredVulkanMinor);
}

// A GPU WSM can actually start macOS on: a Vulkan device was
// found, it meets the 1.3 floor, and it exposes the Win32 external
// memory/semaphore extensions reims-vgpu shares guest frames
// through (parity item 235, audit A8: the extensions were probed
// and reported but never gated on, so preflight passed a GPU whose
// QEMU then refused the device). On Linux vulkan_supported is ICD
// presence with no probed API version, so this stays false there;
// Linux doctor/preflight do not gate on it.
inline bool gpu_vulkan_extensions_ready(const GpuAdapterInfo& gpu) {
    return gpu.ext_external_memory_win32 &&
           gpu.ext_external_semaphore_win32;
}
inline bool gpu_vulkan_ready(const GpuAdapterInfo& gpu) {
    return gpu.vulkan_supported &&
           vulkan_api_meets_requirement(gpu.vulkan_api_major,
                                        gpu.vulkan_api_minor) &&
           gpu_vulkan_extensions_ready(gpu);
}

inline std::string vulkan_api_string(const GpuAdapterInfo& gpu) {
    return std::to_string(gpu.vulkan_api_major) + "." +
           std::to_string(gpu.vulkan_api_minor) + "." +
           std::to_string(gpu.vulkan_api_patch);
}

// Empty when the GPU is ready; otherwise the refusal shown by
// doctor and setup preflight, naming what was found.
inline std::string vulkan_requirement_message(const GpuAdapterInfo& gpu) {
    if (gpu_vulkan_ready(gpu)) return {};
    const std::string required =
        std::to_string(kRequiredVulkanMajor) + "." +
        std::to_string(kRequiredVulkanMinor);
    if (gpu.vulkan_api_major == 0 && gpu.vulkan_api_minor == 0) {
        return "No Vulkan " + required +
               " GPU was found on this PC. WSM needs a GPU and graphics "
               "driver with Vulkan " +
               required +
               " or newer to display macOS. Update the graphics driver, "
               "then try again.";
    }
    if (vulkan_api_meets_requirement(gpu.vulkan_api_major,
                                     gpu.vulkan_api_minor) &&
        !gpu_vulkan_extensions_ready(gpu)) {
        std::string missing;
        if (!gpu.ext_external_memory_win32)
            missing += "VK_KHR_external_memory_win32";
        if (!gpu.ext_external_semaphore_win32) {
            if (!missing.empty()) missing += " and ";
            missing += "VK_KHR_external_semaphore_win32";
        }
        return "The GPU" +
               (gpu.name.empty() ? std::string()
                                 : " \"" + gpu.name + "\"") +
               " provides Vulkan " + vulkan_api_string(gpu) +
               " but not " + missing +
               ", which WSM needs to display macOS. Update the "
               "graphics driver, then try again.";
    }
    return "The GPU" +
           (gpu.name.empty() ? std::string() : " \"" + gpu.name + "\"") +
           " provides Vulkan " + vulkan_api_string(gpu) +
           ", but WSM needs Vulkan " + required +
           " or newer to display macOS. Update the graphics driver, "
           "then try again.";
}

struct HostSystemReport {
    std::string os_version;
    std::string cpu_name;
    uint32_t logical_cpus = 0;
    uint64_t total_ram_bytes = 0;
    uint64_t avail_ram_bytes = 0;
    WhpxCapabilities whpx;
    KvmCapabilities kvm;
    GpuAdapterInfo primary_gpu;
    std::string lsm_root;
    uint64_t storage_free_bytes = 0;
};

// Windows 11 keeps "Windows 10 ..." in the registry ProductName value;
// the build number is the reliable discriminator (22000+ is Windows 11).
inline std::string normalize_windows_product_name(std::string product,
                                                  const std::string& build) {
    long build_number = 0;
    for (char c : build) {
        if (c < '0' || c > '9') break;
        build_number = build_number * 10 + (c - '0');
    }
    const std::string prefix = "Windows 10";
    if (build_number >= 22000 && product.rfind(prefix, 0) == 0) {
        product.replace(0, prefix.size(), "Windows 11");
    }
    return product;
}

WhpxCapabilities probe_whpx(bool verify_partition_lifecycle = true);
KvmCapabilities probe_kvm();
GpuAdapterInfo probe_primary_gpu();
HostSystemReport probe_host_system(const std::string& lsm_root = lsm::core::resolve_lsm_root() + "");
std::string host_report_to_json(const HostSystemReport& r);

} // namespace lsm::core
