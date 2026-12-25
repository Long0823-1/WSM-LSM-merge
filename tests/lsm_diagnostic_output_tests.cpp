// Parity item 43: Windows diagnostics/status follow the served VM.
#include "lsm/diagnostic_output.hpp"

#include <cassert>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>

namespace fs = std::filesystem;
static int failures = 0;
#define CHECK(cond)                                                     \
    do {                                                                \
        if (!(cond)) {                                                  \
            std::cerr << "FAIL " << __LINE__ << ": " #cond "\n";        \
            ++failures;                                                 \
        }                                                               \
    } while (0)

int main() {
    using namespace lsm::runtime;
    const fs::path root = fs::path("root");
    const auto p = diagnostic_vm_paths(root, "tahoe-main");
    CHECK(p.vm_dir == root / "runtime" / "reims-ctl" / "vms" / "tahoe-main");
    CHECK(p.vm_toml == p.vm_dir / "vm.toml");
    CHECK(p.runtime_log == p.vm_dir / "qemu.log");
    CHECK(p.daemon_qemu_log == root / "logs" / "tahoe-main-qemu.log");
    CHECK(p.daemon_serial_log == root / "logs" / "tahoe-main-serial.log");
    // The compatibility default keeps its historical log names.
    const auto d = diagnostic_vm_paths(root, "lsm-default");
    CHECK(d.daemon_qemu_log.filename() == "lsm-default-qemu.log");
    CHECK(d.vm_toml.parent_path().filename() == "lsm-default");

    CHECK(parse_runtime_size_toml("") == std::make_pair(4, 4096));
    CHECK(parse_runtime_size_toml("cpus = 8\nmemory_mib = 16384\n") ==
          std::make_pair(8, 16384));
    CHECK(parse_runtime_size_toml("name = \"x\"\ncpus = 2\n") ==
          std::make_pair(2, 4096));
    // Only line-initial keys count, as before.
    CHECK(parse_runtime_size_toml(" cpus = 9\n") == std::make_pair(4, 4096));

    CHECK(diagnostic_report_filename("20261226-050000-000") ==
          "WSM-diagnostics-20261226-050000-000.txt");

    // write_diagnostic_report still lands in the first writable dir.
    const fs::path tmp = fs::temp_directory_path() / "lsm-diag-test-43";
    std::error_code ec;
    fs::remove_all(tmp, ec);
    fs::create_directories(tmp, ec);
    std::string out;
    CHECK(write_diagnostic_report({tmp / "missing", tmp}, "r.txt", "x", out));
    CHECK(fs::exists(tmp / "r.txt"));
    fs::remove_all(tmp, ec);

    if (failures) return 1;
    std::cout << "lsm_diagnostic_output_tests OK\n";
    return 0;
}
