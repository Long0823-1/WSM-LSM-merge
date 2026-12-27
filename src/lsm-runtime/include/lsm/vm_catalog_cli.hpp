#pragma once
// Portable text for `lsm vm catalog` (shared by the Linux and Windows
// CLIs so both print the identical catalog). The catalog data itself
// lives in vm_install.cpp, which is plain C++ and compiled on both
// platforms. No OS headers: unit-testable on both platforms.
#include "lsm/vm_install.hpp"
#include <string>

namespace lsm::runtime {

// One catalog entry per line, with the legacy profile block for
// planned kinds. Byte-identical to the historical Linux CLI output.
inline std::string vm_catalog_cli_text() {
    std::string out;
    for (auto& os : vm_os_catalog()) {
        out += os.id;
        out += "\t";
        out += os.label;
        out += " ";
        out += os.version;
        out += "\t";
        out += vm_os_support_id(os.support);
        out += "\tSMBIOS ";
        out += os.smbios;
        out += "\t";
        out += os.route;
        if (os.note && *os.note) {
            out += "\t";
            out += os.note;
        }
        out += "\n";
        if (auto* profile = vm_legacy_profile(os.kind)) {
            out += "  legacy profile: cpu ";
            out += profile->qemu_cpu;
            out += "\n    nic ";
            out += profile->nic_device;
            out += "  gpu ";
            out += profile->gpu_device;
            out += "\n    opencore: ";
            out += profile->opencore;
            out += "\n    agent: ";
            out += profile->agent_mode;
            auto plan = legacy_installer_plan(os.kind, ".");
            if (plan.ok) {
                out += "\n    installer: ";
                out += plan.url;
            }
            std::string mr = macrecovery_command(os.kind);
            if (!mr.empty()) {
                out += "\n    macrecovery: ";
                out += mr;
            }
            out += "\n    promotion blockers: " +
                   std::to_string(legacy_promotion_blockers(os.kind).size()) +
                   " unmet (docs/LEGACY_MACOS.md)\n";
        }
    }
    return out;
}

// Parity item 189: the complete `lsm vm catalog` output is the
// catalog text alone -- Linux prints nothing after it. The
// Windows CLI appended a "Note: on Windows Tahoe and Golden
// Gate are installable ..." line, so the same command's output
// differed by one line (and scripts parsing the last line saw
// prose instead of a catalog entry). Both CLIs print this.
inline std::string vm_catalog_cli_output() {
    return vm_catalog_cli_text();
}

}  // namespace lsm::runtime
