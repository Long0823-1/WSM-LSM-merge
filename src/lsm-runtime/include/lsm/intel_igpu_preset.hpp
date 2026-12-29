#pragma once
// Intel integrated-GPU comfort preset ("preset=intel-igpu" on
// POST /api/vm/settings, auto-applied to a fresh install when the
// probed GPU is an Intel iGPU), portable and header-only so both
// daemons and the tests share one judgement.
//
// Why a preset: on an Intel iGPU (UHD/Iris/HD Graphics) the GPU
// shares system RAM and host CPU with Windows, QEMU's vCPUs and the
// reims-vgpu host threads. The generic defaults fight that: an
// auto/HiDPI framebuffer multiplies the pixels WindowServer and
// metal2vulkan composite every frame, stock transparency/motion
// keeps the compositor busy, a 90-240 Hz guest refresh presents
// frames a 60 Hz panel discards, and on a small host CPU pinning
// confines every non-vCPU QEMU thread (reims, IO, emulator) to the
// 1-core reserve tail (cpu_pinning_plan: reserve = host/5), which
// starves the very threads feeding the iGPU.
//
// The preset therefore trades pixels and effects for headroom:
//   cpus/memory   half the host threads at most (6/4/2), RAM ~1/3
//                 of host clamped to [4, 8] GiB -- the iGPU's
//                 framebuffers come out of the same RAM, so the
//                 generic 12 GiB cap is lowered to 8 GiB.
//   resolution    fixed 1600x900 (31% fewer pixels than
//                 1920x1080); 1280x720 on <8 GiB hosts, and
//                 1920x1080 only when the host is roomy
//                 (>=12 threads and >=24 GiB).
//   refresh       90 Hz: above the 60 Hz panel enough that rootless
//                 capture does not quantize to ~30 fps (measured,
//                 lsmd_linux.cpp guest_refresh_rate), without the
//                 discarded frames 120-240 Hz would composite.
//   guest visual  "performance" (transparency/motion reduced,
//   effects       animations off -- guest_performance.hpp).
//   cpu pinning   off below 12 host threads (the reserve tail is
//                 1-2 cores there), on at/above 12 where the tail
//                 is wide enough for the reims threads.
//   rootless      100% (no >1x pixel multiplication on the iGPU).
//   scale
// Explicit keys in the same POST win over the preset, so a user
// can apply the preset and keep e.g. their own resolution.
#include <cstdint>
#include <string>

namespace lsm::runtime {

inline bool intel_igpu_preset_value_valid(const std::string& value) {
    return value == "intel-igpu";
}

// Is this GPU an Intel integrated GPU? Vendor 0x8086 plus an
// integrated family name (UHD / Iris / HD Graphics, or the newer
// plain "Intel(R) Graphics"); Intel Arc is discrete and excluded,
// as is any adapter the probe already classified discrete.
inline bool intel_igpu_detected(const std::string& gpu_name,
                                uint32_t vendor_id, bool is_discrete) {
    if (is_discrete) return false;
    std::string n;
    n.reserve(gpu_name.size());
    for (char c : gpu_name)
        n += (c >= 'A' && c <= 'Z') ? static_cast<char>(c - 'A' + 'a') : c;
    const bool intel = vendor_id == 0x8086 ||
                       n.find("intel") != std::string::npos;
    if (!intel) return false;
    if (n.find("arc") != std::string::npos) return false;
    return n.find("uhd") != std::string::npos ||
           n.find("iris") != std::string::npos ||
           n.find("hd graphics") != std::string::npos ||
           n.find("intel(r) graphics") != std::string::npos ||
           n.find("intel graphics") != std::string::npos;
}

struct IntelIgpuPreset {
    long long cpus = 4;
    long long memory_mib = 5120;
    std::string guest_resolution = "1600x900";
    std::string guest_refresh_rate = "90";
    std::string guest_performance = "performance";
    bool cpu_pinning = false;
    std::string rootless_scale = "1";
};

inline IntelIgpuPreset intel_igpu_preset(long host_threads,
                                         long long host_ram_mib) {
    IntelIgpuPreset p;
    if (host_threads < 1) host_threads = 4;
    if (host_ram_mib < 4096) host_ram_mib = 8192;
    p.cpus = host_threads >= 12 ? 6 : host_threads >= 8 ? 4 : 2;
    long long ram = (host_ram_mib / 3 / 1024) * 1024;
    if (ram < 4096) ram = 4096;
    if (ram > 8192) ram = 8192;
    p.memory_mib = ram;
    if (host_ram_mib < 8192)
        p.guest_resolution = "1280x720";
    else if (host_threads >= 12 && host_ram_mib >= 24576)
        p.guest_resolution = "1920x1080";
    else
        p.guest_resolution = "1600x900";
    p.cpu_pinning = host_threads >= 12;
    return p;
}

}  // namespace lsm::runtime
