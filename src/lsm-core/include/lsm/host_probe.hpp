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
