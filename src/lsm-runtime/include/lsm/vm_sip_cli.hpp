#pragma once
// Portable helpers for `lsm vm sip …` (shared by the Linux and
// Windows CLIs): the offline `show` text and VM-name validation. The
// csr/boot-args values themselves are read from opencore.qcow2 by
// smbios.cpp (compiled on both platforms; needs qemu-img and mcopy
// from mtools on PATH). No OS headers: unit-testable on both
// platforms.
#include <cstdint>
#include <cstdio>
#include <string>

namespace lsm::runtime {

// A VM name is a single folder name under runtime/reims-ctl/vms.
// Reject anything that could escape that folder on either OS.
inline bool vm_sip_cli_valid_name(const std::string& name) {
    if (name.empty() || name == "." || name == "..") return false;
    return name.find_first_of("/\\") == std::string::npos &&
           name.find("..") == std::string::npos;
}

// Offline `lsm vm sip show <name>` output. Byte-identical to the
// historical Linux CLI output; the Linux CLI appends its temporary
// CSR state block after this when one exists.
inline std::string vm_sip_show_text(const std::string& name, uint32_t csr,
                                    const std::string& boot_args) {
    char hex[16];
    std::snprintf(hex, sizeof hex, "0x%X", csr);
    return "VM: " + name + "\ncsr-active-config: " + hex +
           "\nboot-args: " + (boot_args.empty() ? "(empty)" : boot_args) +
           "\n";
}

}  // namespace lsm::runtime
