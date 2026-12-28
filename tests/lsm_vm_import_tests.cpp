// VM folder import/export/delete tests, portable across Linux and
// Windows. Ported from the corresponding section of lsm_linux_tests.cpp
// so the Windows build of vm_import.cpp is exercised in CI. Runtime
// assets use the platform binary names (reims-ctl / reims-ctl.exe).
#include "lsm/setup_options.hpp"
#include "lsm/vm_import.hpp"

#include <cctype>
#include <chrono>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <random>
#include <string>
#include <vector>
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <winioctl.h>
#else
#include <unistd.h>
#endif

namespace fs = std::filesystem;
using namespace lsm::runtime;

static int failures = 0;
#define CHECK(x)                                                       \
  do {                                                                 \
    if (!(x)) {                                                        \
      std::cerr << "FAIL " << __LINE__ << ": " << #x << "\n";          \
      ++failures;                                                      \
    }                                                                  \
  } while (0)

static long current_pid() {
#ifdef _WIN32
  return static_cast<long>(GetCurrentProcessId());
#else
  return static_cast<long>(::getpid());
#endif
}

// TOML basic-string escaping, as vm.toml writers produce for paths.
static std::string toml_path(const fs::path& p) {
  std::string s = p.string(), out;
  for (char c : s) {
    if (c == '\\' || c == '"') out += '\\';
    out += c;
  }
  return out;
}

// Path strings differ in separator form between canon() results and
// paths built with "/" components on Windows; compare generically.
static bool same_path(const std::string& a, const std::string& b) {
  std::error_code ec;
  if (fs::equivalent(a, b, ec)) return true;
  // One side may not exist yet (export destination): canonicalise the
  // parent (resolves 8.3 short names / case on Windows) and re-attach
  // the final component.
  auto norm = [](const std::string& s) {
    std::error_code e2;
    fs::path p(s);
    fs::path parent = fs::canonical(p.parent_path(), e2);
    fs::path joined = e2 ? fs::weakly_canonical(p, e2)
                         : parent / p.filename();
    std::string g = joined.generic_string();
#ifdef _WIN32
    for (auto& c : g) c = static_cast<char>(tolower((unsigned char)c));
#endif
    return g;
  };
  return norm(a) == norm(b);
}

static std::string read_text(const fs::path& p) {
  std::ifstream f(p);
  return {std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>()};
}

int main() {
  std::mt19937_64 rng{std::random_device{}() ^
                      static_cast<uint64_t>(current_pid())};
  fs::path root = fs::temp_directory_path() /
                  ("lsm-vm-import-tests-" + std::to_string(current_pid()) +
                   "-" + std::to_string(rng()));
  std::error_code ec;
  fs::remove_all(root, ec);
  fs::create_directories(root);

  std::string e;
  auto write_qcow2 = [](const fs::path& path) {
    std::ofstream f(path, std::ios::binary);
    std::vector<char> b(1024 * 1024, 0);
    std::memcpy(b.data(), "QFI\xfb", 4);
    b[7] = 3;  // version 3
    uint64_t vs = 8ull << 30;
    for (int i = 0; i < 8; ++i)
      b[24 + i] = static_cast<char>(vs >> (56 - 8 * i));
    f.write(b.data(), b.size());
  };
  auto make_vm = [&](const fs::path& dir, const std::string& name,
                     bool external_disk) {
    fs::create_directories(dir);
    fs::path disk = external_disk ? dir.parent_path() / (name + "-external.qcow2")
                                  : dir / "disk.qcow2";
    write_qcow2(disk);
    write_qcow2(dir / "opencore.qcow2");
    { std::ofstream(dir / "OVMF_CODE.fd") << "code"; }
    { std::ofstream(dir / "OVMF_VARS.fd") << "vars"; }
    { std::ofstream(dir / "lsm-settings.conf") << "display_mode=desktop\n"; }
    std::ofstream(dir / "vm.toml")
        << "name = \"" << name << "\"\nprofile = \"q35-x86_64\"\ncpus = 4\n"
        << "memory_mib = 8192\ndisk = \"" << toml_path(disk) << "\"\n"
        << "disk_format = \"qcow2\"\n[network]\nssh_port = 12229\n[q35]\n"
        << "opencore = \"opencore.qcow2\"\n"
        << "firmware_code = \"OVMF_CODE.fd\"\n"
        << "firmware_vars = \"OVMF_VARS.fd\"\n"
        << "installer = \"/old/root/agent/lsm-guest-agent.iso\"\n";
    return disk;
  };
  auto make_runtime = [&](const fs::path& src_root) {
    fs::create_directories(src_root / "cache/cargo/bin");
    fs::create_directories(src_root / "runtime/reims-ctl/qemu/current/bin");
    fs::create_directories(src_root / "runtime/reims-ctl/prebuilt");
    fs::create_directories(src_root / "runtime/reims-ctl/ambrosia");
#ifdef _WIN32
    const char* ctl = "reims-ctl.exe";
    const char* util = "reims-util.exe";
    const char* qemu = "qemu-system-x86_64.exe";
#else
    const char* ctl = "reims-ctl";
    const char* util = "reims-util";
    const char* qemu = "qemu-system-x86_64";
#endif
    { std::ofstream(src_root / "cache/cargo/bin" / ctl) << "reims"; }
    { std::ofstream(src_root / "cache/cargo/bin" / util) << "util"; }
    { std::ofstream(src_root / "runtime/reims-ctl/qemu/current/bin" / qemu)
          << "qemu"; }
    { std::ofstream(src_root / "runtime/reims-ctl/prebuilt/ReimsGraphics.rom")
          << "rom"; }
    { std::ofstream(src_root / "runtime/reims-ctl/ambrosia/ambrosia-0.1.3.bin")
          << "amb"; }
    { std::ofstream(src_root / "runtime/reims-ctl/install.toml") << "x"; }
    fs::permissions(src_root / "cache/cargo/bin" / ctl, fs::perms::owner_all);
    fs::permissions(src_root / "runtime/reims-ctl/qemu/current/bin" / qemu,
                    fs::perms::owner_all);
  };

  fs::path src_root = root / "old-lsm";
  fs::path vm1 = src_root / "runtime/reims-ctl/vms/alpha";
  fs::path ext_disk = make_vm(vm1, "alpha", true);
  make_vm(src_root / "runtime/reims-ctl/vms/beta", "beta", false);
  make_runtime(src_root);
  CHECK(missing_reims_runtime_assets(src_root.string()).empty());
  {
    // Clean-Windows root shape (DESKTOP-AQUBLRL, 2026-12-28): the
    // Windows runtime build places reims-ctl + QEMU + install.toml
    // but no ambrosia/ (ARM64 UEFI firmware). Fresh-install
    // preflight must accept it on Windows; Linux still requires
    // ambrosia because its runtime installer produces it.
    fs::path clean_root = root / "clean-root";
    make_runtime(clean_root);
    fs::remove_all(clean_root / "runtime/reims-ctl/ambrosia");
    auto clean_missing = missing_reims_runtime_assets(clean_root.string());
#ifdef _WIN32
    CHECK(clean_missing.empty());
#else
    CHECK(clean_missing.size() == 1 &&
          clean_missing[0] == "ambrosia firmware");
#endif
  }
  uint64_t ext_size = fs::file_size(ext_disk);

  std::vector<VmImportCandidate> cands;
  CHECK(vm_import_inspect(src_root.string(), cands, e));
  CHECK(cands.size() == 2);
  CHECK(cands[0].name == "alpha");
  CHECK(cands[0].cpus == 4);
  CHECK(cands[0].memory_mib == 8192);
  CHECK(cands[0].display_mode == "desktop");
  CHECK(cands[0].agent_iso_mounted);
  CHECK(cands[0].error.empty());
  CHECK(same_path(cands[0].source_root, src_root.string()));
  CHECK(!cands[0].warnings.empty());  // external disk reference reported
  CHECK(vm_import_candidates_json(cands).find("\"alpha\"") !=
        std::string::npos);
  // Single VM folder inspect.
  std::vector<VmImportCandidate> one;
  CHECK(vm_import_inspect(vm1.string(), one, e));
  CHECK(one.size() == 1);

  // Import alpha under a new name into a fresh root; the runtime assets
  // are carried over so the imported VM can actually start there.
  fs::path dest_root = root / "new-lsm";
  VmImportOptions opt;
  opt.dest_name = "alpha-copy";
  opt.ssh_port = 2222;
  VmImportResult res;
  CHECK(vm_import_copy(cands[0], dest_root.string(), opt, res, e));
  if (!e.empty()) std::cerr << "import error: " << e << "\n";
  fs::path dest = dest_root / "runtime/reims-ctl/vms/alpha-copy";
  CHECK(same_path(res.dest_dir, dest.string()));
  CHECK(fs::exists(dest / "disk.qcow2"));
  CHECK(fs::exists(dest / "opencore.qcow2"));
  CHECK(fs::exists(dest / "OVMF_CODE.fd"));
  CHECK(fs::exists(dest / "OVMF_VARS.fd"));
  CHECK(fs::exists(dest / "lsm-vm.json"));
  CHECK(missing_reims_runtime_assets(dest_root.string()).empty());
  {
    std::string toml = read_text(dest / "vm.toml");
    CHECK(toml.find("name = \"alpha-copy\"") != std::string::npos);
    CHECK(toml.find(toml_path(fs::weakly_canonical(dest / "disk.qcow2"))) !=
          std::string::npos);
    CHECK(toml.find(toml_path(ext_disk)) == std::string::npos);
    CHECK(toml.find("ssh_port = 2222") != std::string::npos);
    CHECK(toml.find("installer") == std::string::npos);
  }
  CHECK(read_text(dest / "lsm-settings.conf")
            .find("display_mode=desktop") != std::string::npos);
  // Source untouched; name conflict refused without modification.
  CHECK(fs::file_size(ext_disk) == ext_size);
  VmImportResult again;
  CHECK(!vm_import_copy(cands[0], dest_root.string(), opt, again, e));
  CHECK(e.find("already exists") != std::string::npos);

  // Broken VM (missing firmware) is reported, not imported.
  fs::path broken = root / "broken-vm";
  make_vm(broken, "broken", false);
  fs::remove(broken / "OVMF_VARS.fd");
  std::vector<VmImportCandidate> bc;
  CHECK(vm_import_inspect(broken.string(), bc, e));
  CHECK(bc.size() == 1);
  CHECK(!bc[0].error.empty());
  VmImportOptions bopt;
  bopt.dest_name = "broken-copy";
  VmImportResult bres;
  CHECK(!vm_import_copy(bc[0], dest_root.string(), bopt, bres, e));
  CHECK(!fs::exists(dest_root / "runtime/reims-ctl/vms/broken-copy"));

  // Moved/renamed root: vm.toml still records the disk under the old
  // absolute root; inspect must rebase it onto the new root.
  {
    fs::path old_root = root / "moved-old";
    fs::path vm = old_root / "runtime/reims-ctl/vms/gamma";
    fs::path sibling = old_root / "runtime/reims-ctl/vms/gamma-disk";
    fs::create_directories(sibling);
    fs::path disk = sibling / "imported.qcow2";
    write_qcow2(disk);
    make_vm(vm, "gamma", false);
    { std::ofstream(vm / "vm.toml", std::ios::app)
          << "disk = \"" << toml_path(disk) << "\"\n"; }
    fs::path new_root = root / "moved-new";
    fs::rename(old_root, new_root);
    std::vector<VmImportCandidate> moved;
    CHECK(vm_import_inspect(new_root.string(), moved, e));
    CHECK(moved.size() == 1);
    CHECK(moved[0].error.empty());
    CHECK(same_path(moved[0].disk_path,
                    (new_root /
                     "runtime/reims-ctl/vms/gamma-disk/imported.qcow2")
                        .string()));
  }

  // Import intermediates / unreferenced disk images are not copied,
  // and the estimate uses allocated (sparse) size, not apparent size.
  {
    fs::path vm = root / "delta-vm";
    make_vm(vm, "delta", false);
    fs::create_directories(vm / "imported");
    fs::path wrapped = vm / "imported/wrapped.raw";
    { std::ofstream f(wrapped, std::ios::binary); }
#ifdef _WIN32
    HANDLE h = CreateFileA(wrapped.string().c_str(), GENERIC_WRITE, 0,
                           nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL,
                           nullptr);
    if (h != INVALID_HANDLE_VALUE) {
      DWORD returned = 0;
      DeviceIoControl(h, FSCTL_SET_SPARSE, nullptr, 0, nullptr, 0,
                      &returned, nullptr);
      CloseHandle(h);
    }
#endif
    fs::resize_file(wrapped, 300ull << 20);
    write_qcow2(vm / "extra.qcow2");
    std::vector<VmImportCandidate> dc;
    CHECK(vm_import_inspect(vm.string(), dc, e));
    CHECK(dc.size() == 1);
    CHECK(dc[0].error.empty());
    CHECK(dc[0].excluded_files >= 2);
    CHECK(dc[0].excluded_bytes >= (300ull << 20));
    CHECK(dc[0].total_bytes < (100ull << 20));
    VmImportOptions dopt;
    dopt.dest_name = "delta-copy";
    VmImportResult dres;
    CHECK(vm_import_copy(dc[0], dest_root.string(), dopt, dres, e));
    fs::path ddest = dest_root / "runtime/reims-ctl/vms/delta-copy";
    CHECK(fs::exists(ddest / "disk.qcow2"));
    CHECK(!fs::exists(ddest / "imported"));
    CHECK(!fs::exists(ddest / "extra.qcow2"));
    CHECK(fs::file_size(ddest / "disk.qcow2") ==
          fs::file_size(vm / "disk.qcow2"));
  }

  // Not a VM at all.
  std::vector<VmImportCandidate> none;
  fs::create_directories(root / "empty-dir");
  CHECK(!vm_import_inspect((root / "empty-dir").string(), none, e));

  // Export beta with runtime, then import the export back.
  {
    fs::path export_parent = root / "exports";
    fs::create_directories(export_parent);
    VmExportInfo einfo;
    CHECK(vm_export_inspect(src_root.string(), "beta",
                            export_parent.string(), true, einfo, e));
    CHECK(einfo.required_bytes > 0);
    CHECK(einfo.free_bytes >= einfo.required_bytes);
    CHECK(same_path(einfo.dest_dir,
                    (export_parent / "beta.lsm-vm").string()));
    VmExportOptions eopt;
    VmExportResult eres;
    CHECK(vm_export_copy(src_root.string(), "beta", export_parent.string(),
                         eopt, nullptr, eres, e));
    if (!e.empty()) std::cerr << "export error: " << e << "\n";
    CHECK(fs::exists(
        export_parent / "beta.lsm-vm/runtime/reims-ctl/vms/beta/disk.qcow2"));
    CHECK(missing_reims_runtime_assets(
              (export_parent / "beta.lsm-vm").string())
              .empty());
    CHECK(fs::exists(
        export_parent / "beta.lsm-vm/xdg-config/reims-ctl/vms.toml"));
    // Existing destination refused, source untouched.
    CHECK(!vm_export_copy(src_root.string(), "beta", export_parent.string(),
                          eopt, nullptr, eres, e));
    CHECK(fs::exists(src_root / "runtime/reims-ctl/vms/beta/disk.qcow2"));
    std::vector<VmImportCandidate> ecands;
    CHECK(vm_import_inspect((export_parent / "beta.lsm-vm").string(), ecands,
                            e));
    CHECK(ecands.size() == 1);
    CHECK(ecands[0].error.empty());
    fs::path reimport_root = root / "reimport-lsm";
    VmImportOptions ropt;
    ropt.dest_name = "beta-back";
    VmImportResult rres;
    CHECK(vm_import_copy(ecands[0], reimport_root.string(), ropt, rres, e));
    CHECK(fs::exists(
        reimport_root / "runtime/reims-ctl/vms/beta-back/disk.qcow2"));
    CHECK(missing_reims_runtime_assets(reimport_root.string()).empty());
  }

  // Export without runtime still re-imports as a VM folder root.
  {
    fs::path export_parent = root / "exports-nort";
    fs::create_directories(export_parent);
    VmExportOptions eopt;
    eopt.include_runtime = false;
    VmExportResult eres;
    CHECK(vm_export_copy(src_root.string(), "beta", export_parent.string(),
                         eopt, nullptr, eres, e));
    CHECK(!fs::exists(export_parent / "beta.lsm-vm/runtime/reims-ctl/qemu"));
    std::vector<VmImportCandidate> ecands;
    CHECK(vm_import_inspect((export_parent / "beta.lsm-vm").string(), ecands,
                            e));
    CHECK(ecands.size() == 1);
    CHECK(ecands[0].error.empty());
  }

  // Delete: confirmation required, only the VM folder is removed.
  {
    VmDeleteInfo info;
    CHECK(vm_delete_inspect(dest_root.string(), "delta-copy", info, e));
    CHECK(info.total_bytes > 0);
    CHECK(!info.running);
    CHECK(!vm_delete(dest_root.string(), "delta-copy", "wrong", info, e));
    CHECK(fs::exists(dest_root / "runtime/reims-ctl/vms/delta-copy"));
    CHECK(vm_delete(dest_root.string(), "delta-copy", "delta-copy", info, e));
    CHECK(!fs::exists(dest_root / "runtime/reims-ctl/vms/delta-copy"));
    CHECK(fs::exists(dest_root / "runtime/reims-ctl/vms/alpha-copy"));
    CHECK(!vm_delete_inspect(dest_root.string(), "delta-copy", info, e));
  }

  // Sibling-root repair: an isolated root copied without
  // cache/cargo/bin (the G83 fresh-install root) repairs from the
  // complete root beside it, with no preferred source given.
  {
    fs::path fresh_root = root / "fresh-root";
    // runtime/ was copied (QEMU present); only cache/cargo/bin is gone.
    fs::create_directories(fresh_root / "runtime/reims-ctl/qemu/current/bin");
#ifdef _WIN32
    { std::ofstream(fresh_root /
                    "runtime/reims-ctl/qemu/current/bin/qemu-system-x86_64.exe")
          << "qemu"; }
#else
    { std::ofstream(fresh_root /
                    "runtime/reims-ctl/qemu/current/bin/qemu-system-x86_64")
          << "qemu"; }
    fs::permissions(fresh_root /
                        "runtime/reims-ctl/qemu/current/bin/qemu-system-x86_64",
                    fs::perms::owner_all);
#endif
    fs::create_directories(fresh_root / "runtime/reims-ctl/ambrosia");
    { std::ofstream(fresh_root / "runtime/reims-ctl/install.toml") << "x"; }
    CHECK(!missing_reims_runtime_assets(fresh_root.string()).empty());
    RuntimeAssetsStatus status;
    CHECK(ensure_reims_runtime_assets(fresh_root.string(), "", nullptr,
                                      status, e));
    if (!e.empty()) std::cerr << "sibling repair error: " << e << "\n";
    CHECK(status.ready);
    CHECK(missing_reims_runtime_assets(fresh_root.string()).empty());
#ifdef _WIN32
    CHECK(fs::exists(fresh_root / "cache/cargo/bin/reims-ctl.exe"));
#else
    CHECK(fs::exists(fresh_root / "cache/cargo/bin/reims-ctl"));
#endif
  }

  // Linked carry (parity item 36): repairing an empty root links
  // the directory trees instead of copying them (symlink on Linux,
  // junction on Windows), so the QEMU tree is not duplicated.
  {
    fs::path linked_root = root / "linked-root";
    fs::create_directories(linked_root);
    RuntimeAssetsStatus status;
    CHECK(ensure_reims_runtime_assets(linked_root.string(),
                                      src_root.string(), nullptr, status,
                                      e));
    if (!e.empty()) std::cerr << "linked carry error: " << e << "\n";
    CHECK(status.ready);
    CHECK(missing_reims_runtime_assets(linked_root.string()).empty());
    for (const char* rel :
         {"runtime/reims-ctl/qemu", "runtime/reims-ctl/prebuilt",
          "runtime/reims-ctl/ambrosia"}) {
#ifdef _WIN32
      // A junction is a reparse point, not a symlink.
      const DWORD attrs =
          GetFileAttributesW((linked_root / rel).c_str());
      CHECK(attrs != INVALID_FILE_ATTRIBUTES &&
            (attrs & FILE_ATTRIBUTE_REPARSE_POINT));
#else
      std::error_code lec;
      CHECK(fs::is_symlink(linked_root / rel, lec));
#endif
    }
    // Re-carry with the links in place (one file asset removed to
    // force the repair path) keeps the links and never copies the
    // source onto itself through them.
    fs::remove(linked_root / "runtime/reims-ctl/install.toml");
    CHECK(ensure_reims_runtime_assets(linked_root.string(),
                                      src_root.string(), nullptr, status,
                                      e));
    CHECK(status.ready);
#ifdef _WIN32
    CHECK(read_text(src_root /
                    "runtime/reims-ctl/qemu/current/bin/"
                    "qemu-system-x86_64.exe") == "qemu");
#else
    CHECK(read_text(src_root /
                    "runtime/reims-ctl/qemu/current/bin/"
                    "qemu-system-x86_64") == "qemu");
#endif
#ifdef _WIN32
    CHECK(read_text(linked_root /
                    "runtime/reims-ctl/qemu/current/bin/"
                    "qemu-system-x86_64.exe") == "qemu");
#else
    CHECK(read_text(linked_root /
                    "runtime/reims-ctl/qemu/current/bin/"
                    "qemu-system-x86_64") == "qemu");
#endif
    // A destination tree that already holds files merges by
    // copying and keeps its own entries (existing entries win).
    fs::path merge_root = root / "merge-root";
    fs::create_directories(merge_root / "runtime/reims-ctl/qemu");
    { std::ofstream(merge_root / "runtime/reims-ctl/qemu/keep.txt")
          << "keep"; }
    CHECK(ensure_reims_runtime_assets(merge_root.string(),
                                      src_root.string(), nullptr, status,
                                      e));
    CHECK(status.ready);
    CHECK(read_text(merge_root / "runtime/reims-ctl/qemu/keep.txt") ==
          "keep");
#ifdef _WIN32
    CHECK(fs::exists(merge_root /
                     "runtime/reims-ctl/qemu/current/bin/"
                     "qemu-system-x86_64.exe"));
#else
    CHECK(fs::exists(merge_root /
                     "runtime/reims-ctl/qemu/current/bin/"
                     "qemu-system-x86_64"));
#endif
  }

  // A source root complete only via bin/reims-ctl(.exe) (no
  // cache/cargo/bin) still repairs a destination: the carry list
  // covers every location the completeness check accepts.
  {
    fs::path bin_src = root / "bin-only-src";
    fs::create_directories(bin_src / "bin");
    fs::create_directories(bin_src / "runtime/reims-ctl/qemu/current/bin");
    fs::create_directories(bin_src / "runtime/reims-ctl/ambrosia");
#ifdef _WIN32
    { std::ofstream(bin_src / "bin/reims-ctl.exe") << "reims"; }
    { std::ofstream(bin_src /
                    "runtime/reims-ctl/qemu/current/bin/"
                    "qemu-system-x86_64.exe")
          << "qemu"; }
#else
    { std::ofstream(bin_src / "bin/reims-ctl") << "reims"; }
    { std::ofstream(bin_src /
                    "runtime/reims-ctl/qemu/current/bin/qemu-system-x86_64")
          << "qemu"; }
    fs::permissions(bin_src / "bin/reims-ctl", fs::perms::owner_all);
    fs::permissions(bin_src /
                        "runtime/reims-ctl/qemu/current/bin/"
                        "qemu-system-x86_64",
                    fs::perms::owner_all);
#endif
    { std::ofstream(bin_src / "runtime/reims-ctl/install.toml") << "x"; }
    CHECK(missing_reims_runtime_assets(bin_src.string()).empty());
    fs::path bin_dest = root / "bin-only-dest";
    fs::create_directories(bin_dest);
    RuntimeAssetsStatus status;
    CHECK(ensure_reims_runtime_assets(bin_dest.string(), bin_src.string(),
                                      nullptr, status, e));
    if (!e.empty()) std::cerr << "bin-only carry error: " << e << "\n";
    CHECK(status.ready);
    CHECK(missing_reims_runtime_assets(bin_dest.string()).empty());
  }

#ifndef _WIN32
  // A dangling link at the destination is a broken earlier carry,
  // not user data: it is replaced (Linux symlink rule; the Windows
  // junction path follows the same decision table).
  {
    fs::path dangling_root = root / "dangling-root";
    fs::create_directories(dangling_root / "runtime/reims-ctl");
    fs::create_directory_symlink(root / "gone-qemu",
                                 dangling_root / "runtime/reims-ctl/qemu");
    RuntimeAssetsStatus status;
    CHECK(ensure_reims_runtime_assets(dangling_root.string(),
                                      src_root.string(), nullptr, status,
                                      e));
    CHECK(status.ready);
    CHECK(read_text(dangling_root /
                    "runtime/reims-ctl/qemu/current/bin/qemu-system-x86_64") ==
          "qemu");
  }
#endif

  fs::remove_all(root, ec);
  if (failures) {
    std::cerr << failures << " failure(s)\n";
    return 1;
  }
  std::cout << "lsm_vm_import_tests: all passed\n";
  return 0;
}
