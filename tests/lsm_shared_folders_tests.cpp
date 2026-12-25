// Shared-folder configuration layer (shared Linux/Windows code).
#include "lsm/shared_folders_linux.hpp"
#include <filesystem>
#include <iostream>
namespace fs = std::filesystem;
static int failures = 0;
#define CHECK(x) do { if (!(x)) { std::cerr << "FAIL " << __LINE__ << ": " #x "\n"; ++failures; } } while (0)
int main() {
  std::error_code ec;
  fs::path base = fs::temp_directory_path(ec) / "wsm-shared-folders-tests";
  fs::remove_all(base, ec);
  fs::path root = base / "root", docs = base / "My Docs";
  fs::create_directories(root / "runtime" / "reims-ctl" / "vms", ec);
  fs::create_directories(docs, ec);
  using namespace lsm::runtime;
  std::vector<SharedFolder> folders;
  SharedFolder added; std::string err;
  CHECK(add_shared_folder(folders, root.string(), docs.string(), true, added, err));
  CHECK(added.read_only);
  CHECK(save_shared_folders(root.string(), "Tahoe", folders, err));
  auto loaded = load_shared_folders(root.string(), "Tahoe");
  CHECK(loaded.size() == 1);
  if (loaded.size() == 1) {
    std::error_code eq_ec;
    CHECK(fs::equivalent(loaded[0].host_path, docs, eq_ec));
    CHECK(loaded[0].read_only);
    CHECK(loaded[0].exists);
  }
  // Per-VM isolation and rejection rules.
  CHECK(load_shared_folders(root.string(), "GoldenGate").empty());
  std::string canon;
  CHECK(!validate_shared_folder_path(root.string(), "relative", canon, err));
  CHECK(!validate_shared_folder_path(
      root.string(), (root / "runtime" / "reims-ctl" / "vms").string(), canon, err));
  CHECK(remove_shared_folder(folders, added.id));
  CHECK(folders.empty());
  fs::remove_all(base, ec);
  if (failures) { std::cerr << failures << " failure(s)\n"; return 1; }
  std::cout << "lsm_shared_folders_tests: all checks passed\n";
  return 0;
}
