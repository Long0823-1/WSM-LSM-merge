// Parity item 47: the Windows reims-ctl registry isolation
// decision. A root with any existing VM (vm.toml in any VM folder)
// is a legacy installation on the shared registry; only a root
// with no VM yet -- or one already isolated -- isolates.
#include "lsm/reims_registry.hpp"

#include <filesystem>
#include <fstream>
#include <iostream>

namespace fs = std::filesystem;
static int failures = 0;
#define CHECK(cond)                                                     \
    do {                                                                \
        if (!(cond)) {                                                  \
            std::cerr << "FAIL " << __LINE__ << ": " #cond "\n";        \
            ++failures;                                                 \
        }                                                               \
    } while (0)

static void make_vm(const fs::path& root, const char* name, bool toml) {
    const auto dir = root / "runtime" / "reims-ctl" / "vms" / name;
    fs::create_directories(dir);
    if (toml) std::ofstream(dir / "vm.toml") << "name = \"x\"\n";
}

int main() {
    using namespace lsm::runtime;
    const auto root = fs::temp_directory_path() / "lsm-reims-registry-tests";
    std::error_code ec;
    fs::remove_all(root, ec);
    fs::create_directories(root);

    // No VM yet: a new installation isolates, under its own root.
    CHECK(should_isolate_reims_registry(root));
    CHECK(isolated_reims_registry_dir(root) ==
          root / "runtime" / "config" / "reims-ctl");

    // A VM folder without vm.toml is not an installation yet.
    make_vm(root, "half-created", false);
    CHECK(should_isolate_reims_registry(root));

    // The historical wsm-default legacy VM keeps the shared registry.
    make_vm(root, "wsm-default", true);
    CHECK(!should_isolate_reims_registry(root));
    fs::remove_all(root / "runtime" / "reims-ctl" / "vms" / "wsm-default");

    // lsm-default (what installs create now) is legacy too: it used
    // to be switched to an empty isolated registry.
    make_vm(root, "lsm-default", true);
    CHECK(!should_isolate_reims_registry(root));
    fs::remove_all(root / "runtime" / "reims-ctl" / "vms" / "lsm-default");

    // So is a user-named VM.
    make_vm(root, "tahoe-main", true);
    CHECK(!should_isolate_reims_registry(root));

    // Once isolated, the persisted registry dir wins even after a
    // VM exists (the decision survives VM creation).
    fs::create_directories(isolated_reims_registry_dir(root));
    CHECK(should_isolate_reims_registry(root));

    fs::remove_all(root, ec);
    if (failures) {
        std::cerr << failures << " failure(s)\n";
        return 1;
    }
    std::cout << "lsm_reims_registry_tests OK\n";
    return 0;
}
