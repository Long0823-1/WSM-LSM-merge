// Parity item 230: doctor and
// setup preflight gate on the
// Vulkan 1.3 floor reims-vgpu
// requires. The Windows probe
// reported vulkan_supported for
// any enumerated device, so a
// Vulkan 1.1 driver passed
// doctor and preflight, the
// ~18 GB macOS download ran,
// and setup only failed when
// the installer QEMU refused
// the device.
#include "lsm/host_probe.hpp"

#include <cassert>
#include <iostream>
#include <string>

namespace {
using lsm::core::GpuAdapterInfo;
using lsm::core::gpu_vulkan_ready;
using lsm::core::vulkan_api_meets_requirement;
using lsm::core::vulkan_api_string;
using lsm::core::vulkan_requirement_message;

GpuAdapterInfo gpu(bool supported, uint32_t major, uint32_t minor,
                   uint32_t patch, const std::string& name = "") {
    GpuAdapterInfo g;
    g.name = name;
    g.vulkan_supported = supported;
    g.vulkan_api_major = major;
    g.vulkan_api_minor = minor;
    g.vulkan_api_patch = patch;
    // A ready GPU also exposes the Win32 external extensions
    // (parity item 235); the missing-extension cases clear these.
    g.ext_external_memory_win32 = true;
    g.ext_external_semaphore_win32 = true;
    return g;
}
}  // namespace

int main() {
    // The floor itself: 1.3 and
    // anything newer pass, 1.2 and
    // below do not, whatever the
    // patch level.
    assert(!vulkan_api_meets_requirement(0, 0));
    assert(!vulkan_api_meets_requirement(1, 0));
    assert(!vulkan_api_meets_requirement(1, 1));
    assert(!vulkan_api_meets_requirement(1, 2));
    assert(vulkan_api_meets_requirement(1, 3));
    assert(vulkan_api_meets_requirement(1, 4));
    assert(vulkan_api_meets_requirement(2, 0));

    // Ready needs a found device
    // at or above the floor: the
    // measured Vulkan 1.1.95
    // driver is not ready even
    // though it enumerates, and
    // the updated 1.3.215 one is.
    assert(!gpu_vulkan_ready(gpu(false, 0, 0, 0)));
    assert(!gpu_vulkan_ready(gpu(true, 1, 1, 95)));
    assert(!gpu_vulkan_ready(gpu(true, 1, 2, 999)));
    assert(gpu_vulkan_ready(gpu(true, 1, 3, 215)));
    assert(gpu_vulkan_ready(gpu(true, 1, 4, 0)));
    // An API version without a
    // supported device (or the
    // Linux ICD-presence answer
    // with no probed version)
    // never reads as ready.
    assert(!gpu_vulkan_ready(gpu(false, 1, 3, 0)));
    assert(!gpu_vulkan_ready(gpu(true, 0, 0, 0)));

    assert(vulkan_api_string(gpu(true, 1, 1, 95)) == "1.1.95");

    // The refusal names the GPU
    // and the version found, and
    // the driver update that
    // fixes it; a ready GPU has
    // no refusal.
    const std::string old = vulkan_requirement_message(
        gpu(true, 1, 1, 95, "Intel UHD Graphics 620"));
    assert(old.find("Intel UHD Graphics 620") != std::string::npos);
    assert(old.find("Vulkan 1.1.95") != std::string::npos);
    assert(old.find("Vulkan 1.3 or newer") != std::string::npos);
    assert(old.find("Update the graphics driver") !=
           std::string::npos);
    const std::string none =
        vulkan_requirement_message(gpu(false, 0, 0, 0));
    assert(none.find("No Vulkan 1.3 GPU was found") !=
           std::string::npos);
    assert(vulkan_requirement_message(gpu(true, 1, 3, 215)).empty());

    // Audit A8: Vulkan 1.3 without the Win32 external
    // memory/semaphore extensions is not ready, and the refusal
    // names the missing extension instead of the version floor.
    {
        auto g = gpu(true, 1, 3, 215, "Test GPU");
        g.ext_external_memory_win32 = false;
        assert(!gpu_vulkan_ready(g));
        const std::string msg = vulkan_requirement_message(g);
        assert(msg.find("VK_KHR_external_memory_win32") !=
               std::string::npos);
        assert(msg.find("Test GPU") != std::string::npos);
        g.ext_external_memory_win32 = true;
        g.ext_external_semaphore_win32 = false;
        assert(!gpu_vulkan_ready(g));
        assert(vulkan_requirement_message(g).find(
                   "VK_KHR_external_semaphore_win32") !=
               std::string::npos);
    }

    std::cout << "host probe ok\n";
    return 0;
}
