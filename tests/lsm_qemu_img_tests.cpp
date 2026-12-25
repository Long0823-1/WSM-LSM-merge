// qemu-img resolution, shared by disk import/resize and the SMBIOS
// ESP paths. Linux keeps the bare PATH name; Windows prefers the
// qemu-img.exe the runtime build places under
// <root>/runtime/reims-ctl/qemu/current/bin (the provisioner /
// RuntimeHost / goldengate-install.ps1 layout) and only then falls
// back to PATH, so a clean Windows install no longer needs QEMU on
// PATH for disk import. These tests pin the candidate path, the
// fallback, and the missing-tool messages on both OSes.
#include "lsm/qemu_img.hpp"
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>
#include <vector>
static int failures = 0;
#define CHECK(x) do { if (!(x)) { std::cerr << "FAIL " << __LINE__ << ": " #x "\n"; ++failures; } } while (0)

namespace fs = std::filesystem;
using namespace lsm::runtime;

int main() {
  // Candidate layout, both spellings pinned on both OSes.
  auto win = qemu_img_candidates("/data/root", true);
  CHECK(win.size() == 1);
  CHECK(win[0].generic_string() ==
        "/data/root/runtime/reims-ctl/qemu/current/bin/qemu-img.exe");
  auto lin = qemu_img_candidates("/data/root", false);
  CHECK(lin.size() == 1);
  CHECK(lin[0].generic_string() ==
        "/data/root/runtime/reims-ctl/qemu/current/bin/qemu-img");
  CHECK(qemu_img_candidates("", true).empty());
  CHECK(qemu_img_candidates("", false).empty());

  // No bundled copy: bare name, so the runner's PATH search (and
  // its 127 "not found") behaves exactly as before.
  const fs::path tmp = fs::temp_directory_path() / "lsm-qemu-img-tests";
  std::error_code ec;
  fs::remove_all(tmp, ec);
  fs::create_directories(tmp, ec);
  CHECK(resolve_qemu_img(tmp, true) == "qemu-img");
  CHECK(resolve_qemu_img(tmp, false) == "qemu-img");
  CHECK(resolve_qemu_img("", true) == "qemu-img");

  // A directory where the exe belongs is not a tool.
  const fs::path cand = qemu_img_candidates(tmp, true)[0];
  fs::create_directories(cand, ec);
  CHECK(resolve_qemu_img(tmp, true) == "qemu-img");
  fs::remove_all(cand, ec);

  // Bundled copy present: it wins over PATH.
  fs::create_directories(cand.parent_path(), ec);
  std::ofstream(cand) << "MZ";
  CHECK(resolve_qemu_img(tmp, true) == cand.string());
  // The Windows .exe does not satisfy the Linux spelling.
  CHECK(resolve_qemu_img(tmp, false) == "qemu-img");
  const fs::path cand_lin = qemu_img_candidates(tmp, false)[0];
  std::ofstream(cand_lin) << "elf";
  CHECK(resolve_qemu_img(tmp, false) == cand_lin.string());
  fs::remove_all(tmp, ec);

  // This host's command: Linux is always the bare PATH name
  // (unchanged); Windows is the bundled path or the bare fallback,
  // never anything else.
#ifdef _WIN32
  const std::string cmd = qemu_img_command();
  CHECK(cmd == "qemu-img" ||
        cmd.find("qemu-img.exe") != std::string::npos);
#else
  CHECK(qemu_img_command() == "qemu-img");
#endif

  // Missing-tool messages: Linux byte-identical, Windows names
  // both searched places.
  CHECK(qemu_img_missing_message(false, "/x/disk.img") ==
        "qemu-img is not installed; it is required to import /x/disk.img");
  CHECK(qemu_img_missing_message(true, "C:\\x\\disk.img") ==
        "qemu-img was not found in the WSM runtime or on PATH; "
        "it is required to import C:\\x\\disk.img");

  if (failures) {
    std::cerr << failures << " qemu-img check(s) failed\n";
    return 1;
  }
  std::cout << "qemu-img tests passed\n";
  return 0;
}
