// Runtime-asset carry decision + Windows asset list (parity item
// 36), shared by both OSes. Linux carries assets as symlinks;
// Windows now junctions directory trees instead of copying the
// multi-GB QEMU tree, merges by copying when the destination
// already holds files, and replaces a dangling link. The asset
// list must cover every location the Windows completeness check
// accepts, including bin/reims-ctl.exe and
// runtime/reims-ctl/bin/reims-ctl.exe, which the old copy list
// missed (a source root complete only via those paths could not
// repair a destination).
#include "lsm/runtime_asset_carry.hpp"

#include <filesystem>
#include <iostream>
#include <set>
#include <string>

static int failures = 0;
#define CHECK(x)                                                       \
  do {                                                                 \
    if (!(x)) {                                                        \
      std::cerr << "FAIL " << __LINE__ << ": " << #x << "\n";          \
      ++failures;                                                      \
    }                                                                  \
  } while (0)

namespace fs = std::filesystem;
using namespace lsm::runtime;

int main() {
  using S = CarryDestState;
  using A = CarryAction;
  // Directory trees link when the destination is absent, empty, or
  // a dangling link; merge-copy when it already holds files; an
  // existing file or live link wins.
  CHECK(runtime_asset_carry_action(true, S::Absent) == A::LinkDir);
  CHECK(runtime_asset_carry_action(true, S::EmptyDir) == A::LinkDir);
  CHECK(runtime_asset_carry_action(true, S::DanglingLink) == A::LinkDir);
  CHECK(runtime_asset_carry_action(true, S::NonEmptyDir) == A::CopyTree);
  CHECK(runtime_asset_carry_action(true, S::File) == A::Skip);
  CHECK(runtime_asset_carry_action(true, S::Other) == A::Skip);
  // Files copy when absent or dangling; an existing destination
  // file (or directory in the way) wins.
  CHECK(runtime_asset_carry_action(false, S::Absent) == A::CopyOneFile);
  CHECK(runtime_asset_carry_action(false, S::DanglingLink) == A::CopyOneFile);
  CHECK(runtime_asset_carry_action(false, S::File) == A::Skip);
  CHECK(runtime_asset_carry_action(false, S::EmptyDir) == A::Skip);
  CHECK(runtime_asset_carry_action(false, S::NonEmptyDir) == A::Skip);
  CHECK(runtime_asset_carry_action(false, S::Other) == A::Skip);

  // The Windows carry list covers the Linux carry list (with .exe
  // names) and every reims-ctl location the completeness check
  // accepts, with no duplicates.
  std::set<std::string> paths;
  for (auto& p : windows_runtime_asset_paths())
    CHECK(paths.insert(p.generic_string()).second);
  for (const char* rel :
       {"runtime/reims-ctl/qemu", "runtime/reims-ctl/prebuilt",
        "runtime/reims-ctl/installers", "runtime/reims-ctl/ambrosia",
        "runtime/reims-ctl/install.toml",
        "runtime/reims-ctl/bin/reims-ctl.exe",
        "runtime/reims-ctl/bin/reims-ctl", "cache/cargo/bin/reims-ctl",
        "cache/cargo/bin/reims-ctl.exe", "cache/cargo/bin/reims-util",
        "cache/cargo/bin/reims-util.exe", "cache/cargo/bin/reims-restore",
        "cache/cargo/bin/reims-restore.exe", "bin/reims-ctl.exe",
        "bin/reims-ctl"})
    CHECK(paths.count(rel) == 1);
  CHECK(paths.size() == 15);

  if (failures) {
    std::cerr << failures << " failure(s)\n";
    return 1;
  }
  std::cout << "lsm_runtime_asset_carry_tests: all passed\n";
  return 0;
}
