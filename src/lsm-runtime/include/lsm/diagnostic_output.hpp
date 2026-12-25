#pragma once
#include <filesystem>
#include <cstdlib>
#include <fstream>
#include <string>
#include <utility>
#include <vector>

namespace lsm::runtime {
// Parity item 43: the Windows diagnostics export and /api/vm/status
// size report must describe the VM the daemon serves, like Linux
// (whose diagnostics/status follow its configured VM). They used to
// read a hardcoded "wsm-default" folder (diagnostics vm.toml/runtime
// log -- a name no install creates, so both were always "(missing)")
// and "lsm-default" daemon logs / vm.toml (status vcpus/ram), so a
// selected non-default VM was reported with the wrong VM's data.
// Paths are shared header-only helpers so both OS test suites pin
// them; Linux behaviour/strings are unchanged. The daemon log names
// keep the compatibility "<vm>-qemu.log"/"<vm>-serial.log" form the
// VM manager writes.
struct DiagnosticVmPaths {
    std::filesystem::path vm_dir;
    std::filesystem::path vm_toml;
    std::filesystem::path runtime_log;      // <vm>/qemu.log (RuntimeHost)
    std::filesystem::path daemon_qemu_log;  // logs/<vm>-qemu.log
    std::filesystem::path daemon_serial_log;
    std::filesystem::path disk;             // <vm>/disk.qcow2
    std::filesystem::path ovmf_vars;        // <vm>/OVMF_VARS.fd
};
inline DiagnosticVmPaths diagnostic_vm_paths(const std::filesystem::path& root,
                                             const std::string& vm) {
    DiagnosticVmPaths p;
    p.vm_dir = root / "runtime" / "reims-ctl" / "vms" / vm;
    p.vm_toml = p.vm_dir / "vm.toml";
    p.runtime_log = p.vm_dir / "qemu.log";
    p.daemon_qemu_log = root / "logs" / (vm + "-qemu.log");
    p.daemon_serial_log = root / "logs" / (vm + "-serial.log");
    p.disk = p.vm_dir / "disk.qcow2";
    p.ovmf_vars = p.vm_dir / "OVMF_VARS.fd";
    return p;
}
// Parity item 44: Linux reports vm_exists when ANY VM folder holds
// a disk.qcow2 (provisioner_linux / lsmd_linux any_vm_installed);
// the Windows legacy provision status checked only
// lsm-default/vm.toml, so a root whose only VM has another name
// reported no VM installed.
inline bool any_vm_installed(const std::filesystem::path& root) {
    std::error_code ec;
    const auto vms = root / "runtime" / "reims-ctl" / "vms";
    for (const auto& e : std::filesystem::directory_iterator(vms, ec))
        if (e.is_directory(ec) &&
            std::filesystem::exists(e.path() / "disk.qcow2", ec))
            return true;
    return false;
}
// cpus/memory_mib from a vm.toml text, with the historical defaults
// when a key is absent (the Windows status report's old parsing).
inline std::pair<int, int> parse_runtime_size_toml(const std::string& text) {
    int cpus = 4, mem = 4096;
    size_t pos = 0;
    while (pos < text.size()) {
        size_t eol = text.find('\n', pos);
        std::string line = text.substr(pos, eol == std::string::npos
                                                ? std::string::npos
                                                : eol - pos);
        if (line.rfind("cpus = ", 0) == 0) cpus = std::atoi(line.c_str() + 7);
        else if (line.rfind("memory_mib = ", 0) == 0)
            mem = std::atoi(line.c_str() + 13);
        if (eol == std::string::npos) break;
        pos = eol + 1;
    }
    return {cpus, mem};
}
// User-visible report name/title follow WSM branding on Windows
// (Linux keeps its "LSM Linux diagnostics" text).
inline std::string diagnostic_report_filename(const std::string& stamp) {
    return "WSM-diagnostics-" + stamp + ".txt";
}

inline bool write_diagnostic_report(const std::vector<std::filesystem::path>& directories,
                                    const std::string& filename, const std::string& text,
                                    std::string& output_path) {
    for (const auto& dir : directories) {
        if (dir.empty()) continue;
        const auto file = dir / filename;
        std::ofstream out(file, std::ios::binary | std::ios::trunc);
        if (!out) continue;
        out.write(text.data(), static_cast<std::streamsize>(text.size()));
        out.flush();
        if (!out) continue;
        const auto utf8 = file.u8string();
        output_path.assign(reinterpret_cast<const char*>(utf8.data()), utf8.size());
        return true;
    }
    return false;
}
}
