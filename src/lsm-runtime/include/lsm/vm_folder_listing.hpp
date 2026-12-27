#pragma once
// Parity item 204: the daemon's VM-folder listing
// (the Linux daemon's vm_names(), used for the
// install catalog and existing-VM check, the SSH
// port allocation, the Golden Gate assembly
// other-VM resources, the temporary-CSR tick and
// the remaining-VMs answer after a delete) counts
// a linked VM folder only when the link target
// holds vm.toml: a VM folder may live on a large
// secondary mount, linked back into
// runtime/reims-ctl/vms, and a stray link to some
// other folder is not a VM. The Windows daemon
// duplicated that enumeration at every one of
// those sites without the link check, so a
// junction/symlink to a folder without vm.toml
// counted as an existing VM there -- blocking an
// install under that name, listing in the
// catalog, and surviving as a "remaining" VM
// after a delete. The listing lives here so both
// OSes pin it; the rule is the Linux one
// verbatim, so Linux behaviour is unchanged. On
// Windows a link is a symlink or any reparse
// point (a junction is the usual way to link a
// VM folder there, and std::filesystem does not
// report every junction as a symlink). The
// /api/vms answer keeps its own enumeration on
// both OSes, exactly as Linux has it.
#include <algorithm>
#include <filesystem>
#include <string>
#include <system_error>
#include <vector>
#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

namespace lsm::runtime {

// One entry of runtime/reims-ctl/vms: listed when
// it is a directory (links followed) with a valid
// VM name, and -- for a linked folder -- its
// target holds vm.toml. A plain folder needs no
// vm.toml, exactly as on Linux.
inline bool vm_folder_listed(bool is_directory, bool is_link,
                             bool has_vm_toml, bool valid_name) {
    if (!is_directory) return false;
    if (is_link && !has_vm_toml) return false;
    return valid_name;
}

// The sorted VM names under a vms directory, by
// the rule above. Each daemon passes its own
// VM-name validation, unchanged.
template <typename ValidName>
inline std::vector<std::string> vm_folder_names(
    const std::filesystem::path& vms, ValidName valid_name) {
    std::vector<std::string> names;
    std::error_code ec;
    for (const auto& e :
         std::filesystem::directory_iterator(vms, ec)) {
        std::error_code entry_ec;
        const bool is_directory = e.is_directory(entry_ec);
        bool is_link = e.is_symlink(entry_ec);
#ifdef _WIN32
        if (!is_link) {
            const DWORD attrs =
                GetFileAttributesW(e.path().c_str());
            is_link = attrs != INVALID_FILE_ATTRIBUTES &&
                      (attrs & FILE_ATTRIBUTE_REPARSE_POINT) != 0;
        }
#endif
        const bool has_vm_toml =
            is_link &&
            std::filesystem::exists(e.path() / "vm.toml",
                                    entry_ec);
        const std::string name = e.path().filename().string();
        if (vm_folder_listed(is_directory, is_link, has_vm_toml,
                             valid_name(name)))
            names.push_back(name);
    }
    std::sort(names.begin(), names.end());
    return names;
}

}  // namespace lsm::runtime
