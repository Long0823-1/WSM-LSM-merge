// Parity item 204: the daemon VM-folder listing
// counts a linked VM folder (symlink/junction)
// only when its target holds vm.toml, the Linux
// daemon's vm_names() rule; the Windows daemon's
// duplicated enumerations had no link check, so a
// link to a folder without vm.toml counted as an
// existing VM. Linux behaviour unchanged.
#include "lsm/vm_folder_listing.hpp"

#include <cassert>
#include <cctype>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>
#include <vector>

namespace fs = std::filesystem;

static bool valid_name(const std::string& s) {
    if (s.empty() || s.size() > 63 || s.front() == '-' ||
        s.front() == '.' ||
        s.find("..") != std::string::npos)
        return false;
    for (unsigned char c : s)
        if (!(std::isalnum(c) || c == '-' || c == '_' ||
              c == '.'))
            return false;
    return true;
}

int main() {
    using namespace lsm::runtime;

    // The listing rule, every combination that
    // matters: a plain folder needs no vm.toml, a
    // linked folder does, and a non-directory or
    // an invalid name never lists.
    assert(vm_folder_listed(true, false, false, true));
    assert(vm_folder_listed(true, false, true, true));
    assert(vm_folder_listed(true, true, true, true));
    assert(!vm_folder_listed(true, true, false, true));
    assert(!vm_folder_listed(false, false, true, true));
    assert(!vm_folder_listed(false, true, true, true));
    assert(!vm_folder_listed(true, false, true, false));
    assert(!vm_folder_listed(true, true, true, false));

    std::error_code ec;
    const fs::path base =
        fs::temp_directory_path(ec) /
        "lsm-vm-folder-listing-tests";
    fs::remove_all(base, ec);
    const fs::path vms = base / "vms";
    const fs::path elsewhere = base / "elsewhere";
    fs::create_directories(vms, ec);
    assert(!ec);
    fs::create_directories(elsewhere / "linked-vm", ec);
    fs::create_directories(elsewhere / "not-a-vm", ec);
    assert(!ec);
    std::ofstream(elsewhere / "linked-vm" / "vm.toml")
        << "name = \"linked-vm\"\n";

    // Plain folders list with or without vm.toml;
    // a plain file and an invalid name do not.
    fs::create_directories(vms / "plain-vm", ec);
    fs::create_directories(vms / "bare-folder", ec);
    std::ofstream(vms / "plain-vm" / "vm.toml") << "x\n";
    std::ofstream(vms / "a-file") << "x\n";
    fs::create_directories(vms / ".hidden", ec);
    assert(!ec);

    // Linked folders: with vm.toml lists, without
    // does not, and a broken link does not. Where
    // link creation needs a privilege the platform
    // withholds, the predicate asserts above still
    // pin the rule.
    std::error_code link_ec;
    fs::create_directory_symlink(elsewhere / "linked-vm",
                                 vms / "linked-vm", link_ec);
    const bool links_ok = !link_ec;
    if (links_ok) {
        fs::create_directory_symlink(elsewhere / "not-a-vm",
                                     vms / "stray-link",
                                     link_ec);
        assert(!link_ec);
        fs::create_directory_symlink(elsewhere / "missing",
                                     vms / "broken-link",
                                     link_ec);
        assert(!link_ec);
    }

    const std::vector<std::string> names =
        vm_folder_names(vms, valid_name);
    // Sorted order (item 268: the old want appended
    // "linked-vm" after "plain-vm", which the sorted
    // listing never matched; assert() was compiled out).
    std::vector<std::string> want = {"bare-folder", "plain-vm"};
    if (links_ok) want = {"bare-folder", "linked-vm", "plain-vm"};
    // Sorted, exactly the listed folders.
    assert(names == want);

    // A missing vms directory lists nothing.
    assert(vm_folder_names(base / "no-such-dir", valid_name)
               .empty());

    fs::remove_all(base, ec);
    std::cout << "lsm_vm_folder_listing_tests ok\n";
    return 0;
}
