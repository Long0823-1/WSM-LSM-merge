// Intel iGPU comfort preset: detection (UHD/Iris/HD integrated,
// Arc discrete excluded) and the CPU/GPU tuning values for the
// measured hosts (G83 i5-10210U 8 threads/16 GiB/UHD Graphics,
// DESKTOP-AQUBLRL i5-8250U 8 threads/12 GiB/UHD 620).
#include "lsm/intel_igpu_preset.hpp"
#include <iostream>
static int failures = 0;
#define CHECK(x) do { if (!(x)) { std::cerr << "FAIL " << __LINE__ << ": " #x "\n"; ++failures; } } while (0)

int main() {
  using namespace lsm::runtime;

  CHECK(intel_igpu_preset_value_valid("intel-igpu"));
  CHECK(!intel_igpu_preset_value_valid(""));
  CHECK(!intel_igpu_preset_value_valid("balanced"));

  // Detection: integrated families, by name and/or vendor id.
  CHECK(intel_igpu_detected("Intel(R) UHD Graphics", 0x8086, false));
  CHECK(intel_igpu_detected("Intel(R) UHD Graphics 620", 0, false));
  CHECK(intel_igpu_detected("Intel(R) Iris(R) Xe Graphics", 0x8086, false));
  CHECK(intel_igpu_detected("Intel(R) HD Graphics 630", 0x8086, false));
  CHECK(intel_igpu_detected("Intel(R) Graphics", 0x8086, false));
  // Discrete / other vendors never match.
  CHECK(!intel_igpu_detected("Intel(R) Arc(TM) A770 Graphics", 0x8086, true));
  CHECK(!intel_igpu_detected("Intel(R) Arc(TM) A770 Graphics", 0x8086, false));
  CHECK(!intel_igpu_detected("NVIDIA GeForce RTX 4060", 0x10de, true));
  CHECK(!intel_igpu_detected("AMD Radeon RX 570 Series", 0x1002, true));
  CHECK(!intel_igpu_detected("Intel(R) UHD Graphics", 0x8086, true));
  CHECK(!intel_igpu_detected("", 0, false));

  // G83: 8 threads / 16 GiB -> 4 vCPU, 5 GiB, 1600x900, pinning off
  // (the pinning reserve tail would be a single core).
  const auto g83 = intel_igpu_preset(8, 16384);
  CHECK(g83.cpus == 4);
  CHECK(g83.memory_mib == 5120);
  CHECK(g83.guest_resolution == "1600x900");
  CHECK(g83.guest_refresh_rate == "90");
  CHECK(g83.guest_performance == "performance");
  CHECK(!g83.cpu_pinning);
  CHECK(g83.rootless_scale == "1");

  // AQUBLRL: 8 threads / 12 GiB -> 4 vCPU, 4 GiB.
  const auto aq = intel_igpu_preset(8, 12288);
  CHECK(aq.cpus == 4 && aq.memory_mib == 4096);
  CHECK(aq.guest_resolution == "1600x900" && !aq.cpu_pinning);

  // Small host: 4 threads / 8 GiB -> 2 vCPU, 4 GiB floor.
  const auto small = intel_igpu_preset(4, 8192);
  CHECK(small.cpus == 2 && small.memory_mib == 4096);
  CHECK(small.guest_resolution == "1600x900");

  // Tiny RAM drops the framebuffer a step.
  CHECK(intel_igpu_preset(4, 6144).guest_resolution == "1280x720");

  // Roomy host: 16 threads / 32 GiB -> 6 vCPU, memory capped at
  // 8 GiB (iGPU shares RAM), full HD, pinning on.
  const auto big = intel_igpu_preset(16, 32768);
  CHECK(big.cpus == 6 && big.memory_mib == 8192);
  CHECK(big.guest_resolution == "1920x1080");
  CHECK(big.cpu_pinning);

  // Unknown host values fall back to the G83-class preset, never
  // to zero CPUs/memory.
  const auto unknown = intel_igpu_preset(0, 0);
  CHECK(unknown.cpus == 2 && unknown.memory_mib == 4096);

  if (failures) { std::cerr << failures << " failures\n"; return 1; }
  std::cout << "all checks passed\n";
  return 0;
}
