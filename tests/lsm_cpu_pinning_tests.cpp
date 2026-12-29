// cpu_pinning plan: the Windows daemon must pin QEMU threads
// exactly like the Linux daemon's apply_cpu_pinning
// (lsmd_linux.cpp): global setting, default on, hosts with fewer
// than 4 CPUs untouched, reserve = min(8, max(1, host/5)) tail
// cores for non-vCPU threads, vCPU n on core n % (host - reserve),
// off restores every thread to all cores.
#include "lsm/cpu_pinning.hpp"
#include <iostream>
#include <string>
#include <vector>
static int failures = 0;
#define CHECK(x) do { if (!(x)) { std::cerr << "FAIL " << __LINE__ << ": " #x "\n"; ++failures; } } while (0)

static std::vector<int> range(int first, int last) {
  std::vector<int> v;
  for (int c = first; c <= last; ++c) v.push_back(c);
  return v;
}

int main() {
  using namespace lsm::runtime;

  // Setting value: Linux default on, only on/off are valid, and a
  // persisted value round-trips byte for byte ("on\n" / "off\n",
  // the value half of Linux's cpu_pinning=on settings line).
  CHECK(cpu_pinning_default());
  CHECK(cpu_pinning_value_valid("on"));
  CHECK(cpu_pinning_value_valid("off"));
  CHECK(!cpu_pinning_value_valid(""));
  CHECK(!cpu_pinning_value_valid("yes"));
  CHECK(!cpu_pinning_value_valid("ON"));
  CHECK(cpu_pinning_serialize(true) == "on\n");
  CHECK(cpu_pinning_serialize(false) == "off\n");
  CHECK(cpu_pinning_parse("on\n"));
  CHECK(!cpu_pinning_parse("off\n"));
  CHECK(cpu_pinning_parse(""));        // missing file: default
  CHECK(cpu_pinning_parse("bogus\n")); // unknown text: default
  CHECK(!cpu_pinning_parse("  off \r\n"));

  // Parity item 267: the save verdict needs a good stream after
  // close and the exact serialized bytes read back; a lost "off"
  // (missing/empty/stale-on file) is not persisted even though
  // the parse defaults to on.
  CHECK(cpu_pinning_persisted(true, true, "on\n", true));
  CHECK(cpu_pinning_persisted(false, true, "off\n", true));
  CHECK(!cpu_pinning_persisted(false, true, "on\n", true));
  CHECK(!cpu_pinning_persisted(true, true, "off\n", true));
  CHECK(!cpu_pinning_persisted(false, true, "", true));
  CHECK(!cpu_pinning_persisted(true, true, "", false));
  CHECK(!cpu_pinning_persisted(true, false, "on\n", true));
  CHECK(!cpu_pinning_persisted(false, true, "off\r\n", true));

  // Thread-name parse mirrors Linux: "CPU <n>/<accel>" only.
  CHECK(cpu_pinning_vcpu_index("CPU 0/KVM") == 0);
  CHECK(cpu_pinning_vcpu_index("CPU 3/WHPX") == 3);
  CHECK(cpu_pinning_vcpu_index("CPU 31/KVM") == 31);
  CHECK(cpu_pinning_vcpu_index("CPU 3") == -1);       // no slash
  CHECK(cpu_pinning_vcpu_index("CPU /KVM") == -1);    // no index
  CHECK(cpu_pinning_vcpu_index("CPU 3x/KVM") == -1);  // junk index
  CHECK(cpu_pinning_vcpu_index("CPU -1/KVM") == -1);
  CHECK(cpu_pinning_vcpu_index("qemu-system-x86") == -1);
  CHECK(cpu_pinning_vcpu_index("") == -1);
  CHECK(cpu_pinning_vcpu_index("reims-vgpu") == -1);

  // Reserve arithmetic, byte-identical to Linux:
  // reserve = min(8, max(1, host/5)), vcpu_cores = host - reserve.
  CHECK(!cpu_pinning_plan(0).active);
  CHECK(!cpu_pinning_plan(3).active);
  CHECK(cpu_pinning_plan(4).active);
  CHECK(cpu_pinning_plan(4).reserve == 1 && cpu_pinning_plan(4).vcpu_cores == 3);
  CHECK(cpu_pinning_plan(8).reserve == 1 && cpu_pinning_plan(8).vcpu_cores == 7);
  CHECK(cpu_pinning_plan(10).reserve == 2 && cpu_pinning_plan(10).vcpu_cores == 8);
  // The measured Arch host: 40 cores, 32 vCPUs.
  CHECK(cpu_pinning_plan(40).reserve == 8 && cpu_pinning_plan(40).vcpu_cores == 32);
  CHECK(cpu_pinning_plan(128).reserve == 8 && cpu_pinning_plan(128).vcpu_cores == 120);

  // Host too small: no thread is touched, on or off.
  CHECK(cpu_pinning_cpus(true, 2, "CPU 0/WHPX").empty());
  CHECK(cpu_pinning_cpus(false, 2, "CPU 0/WHPX").empty());
  CHECK(cpu_pinning_cpus(true, 3, "main").empty());

  // On, 40-core host: each vCPU its own core, wrapping modulo the
  // vCPU core count; every other thread confined to the tail.
  CHECK(cpu_pinning_cpus(true, 40, "CPU 0/WHPX") == std::vector<int>{0});
  CHECK(cpu_pinning_cpus(true, 40, "CPU 31/WHPX") == std::vector<int>{31});
  CHECK(cpu_pinning_cpus(true, 40, "CPU 32/WHPX") == std::vector<int>{0});
  CHECK(cpu_pinning_cpus(true, 40, "CPU 63/KVM") == std::vector<int>{31});
  CHECK(cpu_pinning_cpus(true, 40, "main") == range(32, 39));
  CHECK(cpu_pinning_cpus(true, 40, "") == range(32, 39));
  CHECK(cpu_pinning_cpus(true, 40, "reims-vgpu") == range(32, 39));

  // On, small host: 8 cores -> 7 vCPU cores + 1 tail core.
  CHECK(cpu_pinning_cpus(true, 8, "CPU 6/WHPX") == std::vector<int>{6});
  CHECK(cpu_pinning_cpus(true, 8, "CPU 7/WHPX") == std::vector<int>{0});
  CHECK(cpu_pinning_cpus(true, 8, "io") == std::vector<int>{7});

  // Off: every thread back to all host cores, vCPU or not.
  CHECK(cpu_pinning_cpus(false, 40, "CPU 0/WHPX") == range(0, 39));
  CHECK(cpu_pinning_cpus(false, 40, "main") == range(0, 39));
  CHECK(cpu_pinning_cpus(false, 4, "CPU 3/WHPX") == range(0, 3));

  if (failures) {
    std::cerr << failures << " cpu_pinning checks failed\n";
    return 1;
  }
  std::cout << "cpu_pinning tests passed\n";
  return 0;
}
