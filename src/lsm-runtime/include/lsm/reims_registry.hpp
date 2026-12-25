#pragma once
#include <filesystem>
#include <system_error>

namespace lsm::runtime {
// Legacy installations use reims-ctl's shared registry. New installations get a registry
// under their own root, persisted by the directory so it survives the VM being created.
//
// Parity item 47: "legacy" used to mean only a wsm-default/vm.toml, but
// installs have created lsm-default (or a user-named VM) for a long
// time, so an existing root whose VM had any other name was treated as
// a new installation and silently switched to an empty isolated
// registry the shared registry's VM was not registered in. Any VM
// folder holding a vm.toml counts as an existing installation, the
// same any-VM rule as item 44; only a root with no VM yet isolates.
inline std::filesystem::path isolated_reims_registry_dir(
    const std::filesystem::path& root) {
    return root / "runtime" / "config" / "reims-ctl";
}
inline bool should_isolate_reims_registry(const std::filesystem::path& root) {
    std::error_code ec;
    if (std::filesystem::is_directory(isolated_reims_registry_dir(root), ec))
        return true;
    const auto vms = root / "runtime" / "reims-ctl" / "vms";
    for (const auto& e : std::filesystem::directory_iterator(vms, ec)) {
        std::error_code entry_ec;
        if (e.is_directory(entry_ec) &&
            std::filesystem::exists(e.path() / "vm.toml", entry_ec))
            return false;
    }
    return true;
}
}  // namespace lsm::runtime
