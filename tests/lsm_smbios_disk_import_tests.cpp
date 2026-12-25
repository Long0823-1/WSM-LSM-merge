// SMBIOS + disk-image import tests, portable across Linux and Windows.
// Ported from the corresponding sections of lsm_linux_tests.cpp so the
// Windows build of smbios.cpp / disk_import.cpp is exercised in CI.
// External tools (qemu-img; gzip on Linux) are optional: when absent, the clear
// "not installed" error path is asserted instead of skipping silently.
// All identifiers below are dummy values.
#include "lsm/disk_import.hpp"
#include "lsm/smbios.hpp"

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

static bool no_import_temps(const fs::path& dir) {
  std::error_code ec;
  for (auto& en : fs::directory_iterator(dir, ec))
    if (en.path().filename().string().rfind(".lsm-import-", 0) == 0)
      return false;
  return true;
}

int main() {
  std::mt19937_64 rng{std::random_device{}() ^
                      static_cast<uint64_t>(current_pid())};
  auto root = fs::temp_directory_path() /
              ("lsm-smbios-disk-test-" + std::to_string(rng()));
  fs::create_directories(root);
  std::string e;

  // --- SMBIOS generation / validation -------------------------------------
  SmbiosIdentity a, b;
  CHECK(!smbios_models().empty());
  CHECK(smbios_find_model("iMac20,1") != nullptr);
  CHECK(smbios_find_model("Nope1,1") == nullptr);
  CHECK(smbios_generate("iMac20,1", 42, a, e));
  CHECK(smbios_generate("iMac20,1", 42, b, e));
  CHECK(a.system_serial_number == b.system_serial_number);
  CHECK(a.system_serial_number.size() == 12);
  CHECK(a.mlb.size() == 17);
  CHECK(a.system_uuid.size() == 36);
  CHECK(a.rom.size() == 12);
  CHECK(smbios_validate(a, e));
  CHECK(!smbios_generate("Nope1,1", 1, b, e));
  SmbiosIdentity bad = a;
  bad.rom = "XYZ";
  CHECK(!smbios_validate(bad, e));
  bad = a;
  bad.system_uuid = "not-a-uuid";
  CHECK(!smbios_validate(bad, e));
  // Redacted JSON must not leak the identifiers.
  std::string red = smbios_redacted_json(a);
  CHECK(red.find(a.system_serial_number) == std::string::npos);
  CHECK(red.find(a.mlb) == std::string::npos);
  CHECK(red.find("\"identifiers_redacted\":true") != std::string::npos);

  // --- config.plist read / apply / partial edit ----------------------------
  fs::path cfgp = root / "config.plist";
  {
    std::ofstream f(cfgp);
    f << "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n<plist version=\"1.0\">\n"
         "<dict>\n"
         "\t<key>PlatformInfo</key>\n\t<dict>\n\t\t<key>Generic</key>\n\t\t<dict>\n"
         "\t\t\t<key>SystemProductName</key>\n\t\t\t<string>iMac19,1</string>\n"
         "\t\t\t<key>ROM</key>\n\t\t\t<data>AAECAwQFBg==</data>\n"
         "\t\t</dict>\n\t</dict>\n</dict>\n</plist>\n";
  }
  SmbiosIdentity cur;
  CHECK(smbios_read_config(cfgp.string(), cur, e));
  CHECK(cur.system_product_name == "iMac19,1");
  CHECK(cur.rom == "00010203040506");
  std::string backup;
  CHECK(smbios_apply_config(cfgp.string(), a, backup, e));
  CHECK(fs::exists(backup));
  SmbiosIdentity back;
  CHECK(smbios_read_config(cfgp.string(), back, e));
  CHECK(back.system_product_name == a.system_product_name);
  CHECK(back.system_serial_number == a.system_serial_number);
  CHECK(back.mlb == a.mlb);
  CHECK(back.system_uuid == a.system_uuid);
  CHECK(back.rom == a.rom);
  CHECK(back.board_product == a.board_product);
  // Partial free-form edit keeps the other fields (dummy values only).
  SmbiosIdentity partial;
  partial.system_serial_number = "C02ABC123PN5";
  partial.rom = "02:11:22:33:44:55";
  CHECK(smbios_apply_config(cfgp.string(), partial, backup, e));
  CHECK(smbios_read_config(cfgp.string(), back, e));
  CHECK(back.system_serial_number == "C02ABC123PN5");
  CHECK(back.rom == "021122334455");
  CHECK(back.mlb == a.mlb);

  // --- csr-active-config edit (same translation unit) ----------------------
  {
    fs::path csr_cfg = root / "csr-config.plist";
    {
      std::ofstream f(csr_cfg);
      f << "<?xml version=\"1.0\"?>\n<plist version=\"1.0\">\n<dict>\n"
           "\t<key>PlatformInfo</key>\n\t<dict>\n\t\t<key>Generic</key>\n\t\t<dict>\n"
           "\t\t\t<key>SystemProductName</key>\n\t\t\t<string>iMac20,1</string>\n"
           "\t\t</dict>\n\t</dict>\n</dict>\n</plist>\n";
    }
    uint32_t csr = 99;
    bool present = true;
    CHECK(opencore_config_read_csr(csr_cfg.string(), csr, present, e));
    CHECK(!present && csr == 0);
    CHECK(opencore_config_set_csr(csr_cfg.string(), 0x02, backup, e));
    CHECK(fs::exists(backup));
    CHECK(opencore_config_read_csr(csr_cfg.string(), csr, present, e));
    CHECK(present && csr == 0x02);
  }

  // --- OpenCore ESP in qcow2: unreadable image + running-VM guard ----------
  {
    fs::path oc = root / "opencore.qcow2";
    {
      std::ofstream f(oc, std::ios::binary);
      std::vector<char> zeros(4096, 0);
      f.write(zeros.data(), zeros.size());
    }
    SmbiosIdentity id;
    // Not a qcow2 (or qemu-img/mtools absent): must fail cleanly.
    CHECK(!smbios_read_opencore_qcow2(oc.string(), id, e));
    CHECK(!e.empty());
    // A live qemu.pid beside the image blocks apply without the override.
    {
      std::ofstream f(root / "qemu.pid");
      f << current_pid() << "\n";
    }
    CHECK(!smbios_apply_opencore_qcow2(oc.string(), a, backup, e));
    CHECK(e.find("VM is running") != std::string::npos);
    std::error_code ec;
    fs::remove(root / "qemu.pid", ec);
  }

  // --- Disk image inspect ---------------------------------------------------
  fs::path part = root / "part.img";
  {
    std::ofstream f(part, std::ios::binary);
    std::vector<char> bytes(4 * 1024 * 1024, 0);
    std::memcpy(bytes.data() + 32, "NXSB", 4);
    f.write(bytes.data(), bytes.size());
  }
  DiskImageInfo info;
  CHECK(disk_inspect(part.string(), info, e));
  CHECK(info.format == "raw");
  CHECK(info.filesystem == "APFS");
  CHECK(info.classification == "partition-image");
  CHECK(disk_info_json(info).find("\"gzip_compressed\":false") !=
        std::string::npos);

  fs::path vmdk = root / "fake.vmdk";
  {
    std::ofstream f(vmdk, std::ios::binary);
    std::vector<char> bytes(4096, 0);
    std::memcpy(bytes.data(), "KDMV", 4);
    f.write(bytes.data(), bytes.size());
  }
  CHECK(disk_inspect(vmdk.string(), info, e));
  CHECK(info.format == "vmdk" || info.format == "raw");

  // Free-space pre-flight.
  CHECK(disk_check_free_space(root.string(), 1, e));
  CHECK(!disk_check_free_space(root.string(), UINT64_MAX / 2, e));
  CHECK(e.find("not enough free space") != std::string::npos);

  // --- Disk import: wrap-gpt (needs qemu-img for the convert step) ----------
  {
    fs::path dest = root / "imported";
    DiskImportResult res;
    if (disk_import(part.string(), dest.string(), "macos-part",
                    DiskImportMode::Auto, res, e)) {
      CHECK(res.mode_used == "wrap-gpt");
      CHECK(fs::exists(res.output_path));
      CHECK(fs::exists(res.wrapped_path));
      DiskImageInfo wrapped;
      CHECK(disk_inspect(res.wrapped_path, wrapped, e));
      CHECK(wrapped.has_gpt);
      CHECK(wrapped.partitions.size() == 2);
      CHECK(wrapped.partitions[1].name == "macOS");
      // Source untouched; overwrite refused.
      CHECK(disk_inspect(part.string(), info, e));
      CHECK(info.classification == "partition-image");
      DiskImportResult again;
      CHECK(!disk_import(part.string(), dest.string(), "macos-part",
                         DiskImportMode::Auto, again, e));
      CHECK(e.find("already exists") != std::string::npos);
    } else {
      // Without qemu-img this is the expected, clearly reported failure,
      // and nothing may be published or left behind.
      std::cerr << "disk import unavailable here: " << e << "\n";
      CHECK(e.find("qemu-img") != std::string::npos);
      CHECK(!fs::exists(dest / "macos-part.qcow2"));
      CHECK(!fs::exists(dest / "macos-part-wrapped.raw"));
      CHECK(no_import_temps(dest));
    }
  }

  // Output conflict is detected before any work.
  {
    fs::path dest = root / "imported-conflict";
    fs::create_directories(dest);
    { std::ofstream(dest / "macos-part.qcow2") << "existing"; }
    DiskImportResult r;
    CHECK(!disk_import(part.string(), dest.string(), "macos-part",
                       DiskImportMode::Auto, r, e));
    CHECK(e.find("already exists") != std::string::npos);
    CHECK(!fs::exists(dest / "macos-part-wrapped.raw"));
    CHECK(no_import_temps(dest));
  }

  // --- gzip-compressed raw partition image ----------------------------------
  // Embedded fixture: gzip (mtime 0) of a 256 KiB dummy APFS partition
  // image ("NXSB" at offset 32, marker bytes every 64 KiB).
  static const uint8_t kGz[] = {
      0x1f,0x8b,0x08,0x00,0x00,0x00,0x00,0x00,0x02,0xff,0xed,0xd0,0x31,0x0d,0x00,0x20,
      0x10,0x04,0xb0,0x97,0x70,0x9a,0x10,0xc0,0xc2,0x82,0x7f,0x25,0xbc,0x02,0xc2,0x4a,
      0xd2,0x4a,0x68,0xd5,0xdd,0xdc,0x6b,0x14,0x00,0x00,0x00,0xf0,0xb5,0x28,0x00,0x00,
      0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,
      0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,
      0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,
      0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0xa0,0x45,0x01,
      0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,
      0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,
      0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,
      0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x2d,
      0x0a,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,
      0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,
      0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,
      0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,
      0x68,0x51,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,
      0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,
      0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,
      0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0xc0,0x83,0x03,
      0xaf,0x65,0xda,0x5d,0x00,0x00,0x04,0x00,
  };
  fs::path gz = root / "apfs-part.img.gz";
  {
    std::ofstream f(gz, std::ios::binary);
    f.write(reinterpret_cast<const char*>(kGz), sizeof(kGz));
  }
  if (disk_inspect(gz.string(), info, e)) {
    // gzip present: classification comes from the decompressed prefix.
    CHECK(info.gzip_compressed);
    CHECK(info.format == "raw");
    CHECK(info.filesystem == "APFS");
    CHECK(info.classification == "partition-image");
    CHECK(info.uncompressed_bytes == 256ull * 1024);
    CHECK(disk_info_json(info).find("\"gzip_compressed\":true") !=
          std::string::npos);
    fs::path dest = root / "imported-gz";
    DiskImportResult r;
    if (disk_import(gz.string(), dest.string(), "apfs-gz",
                    DiskImportMode::Auto, r, e)) {
      CHECK(r.mode_used == "wrap-gpt");
      CHECK(fs::exists(r.output_path));
      CHECK(fs::exists(r.wrapped_path));
      CHECK(r.info.uncompressed_bytes == 256ull * 1024);
      CHECK(r.info.virtual_bytes == 256ull * 1024);
      CHECK(no_import_temps(dest));
    } else {
      // Decompression worked; only the qemu-img convert may be missing.
      std::cerr << "gzip import unavailable here: " << e << "\n";
      CHECK(e.find("qemu-img") != std::string::npos);
      CHECK(!fs::exists(dest / "apfs-gz.qcow2"));
      CHECK(!fs::exists(dest / "apfs-gz-wrapped.raw"));
      CHECK(no_import_temps(dest));
    }
    // Truncated gzip fails and leaves nothing behind.
    fs::path bad_gz = root / "apfs-bad.img.gz";
    {
      std::ofstream f(bad_gz, std::ios::binary);
      f.write(reinterpret_cast<const char*>(kGz), 100);
    }
    fs::path dest2 = root / "imported-gz-bad";
    DiskImportResult r2;
    CHECK(!disk_import(bad_gz.string(), dest2.string(), "apfs-bad",
                       DiskImportMode::Auto, r2, e));
    CHECK(!fs::exists(dest2 / "apfs-bad.qcow2"));
    CHECK(!fs::exists(dest2 / "apfs-bad-wrapped.raw"));
    CHECK(no_import_temps(dest2));
  } else {
#ifdef _WIN32
    // Windows decompresses natively (lsm/gzip_inflate.hpp): inspect
    // must succeed with no gzip.exe on PATH.
    std::cerr << "native gzip inspect failed: " << e << "\n";
    CHECK(false);
#else
    // No gzip on PATH: clear error, no guessing.
    std::cerr << "gzip unavailable here: " << e << "\n";
    CHECK(e.find("gzip is not installed") != std::string::npos);
#endif
  }

  // .gz suffix without gzip magic is rejected, not treated as raw.
  {
    fs::path fake = root / "not-gzip.img.gz";
    std::ofstream f(fake, std::ios::binary);
    std::vector<char> bytes(4096, 0);
    std::memcpy(bytes.data() + 32, "NXSB", 4);
    f.write(bytes.data(), bytes.size());
    f.close();
    CHECK(!disk_inspect(fake.string(), info, e));
    CHECK(e.find("no gzip magic") != std::string::npos);
  }

  // --- Resize: shrink refused without confirmation; grow needs qemu-img -----
  {
    fs::path img = root / "resize.img";
    {
      std::ofstream f(img, std::ios::binary);
      std::vector<char> bytes(1024 * 1024, 0);
      f.write(bytes.data(), bytes.size());
    }
    std::string note;
    CHECK(!disk_resize(img.string(), 512 * 1024, false, note, e));
    CHECK(e.find("refusing to shrink") != std::string::npos);
    if (disk_resize(img.string(), 2 * 1024 * 1024, false, note, e)) {
      CHECK(fs::file_size(img) == 2ull * 1024 * 1024);
      CHECK(!note.empty());
    } else {
      std::cerr << "disk resize unavailable here: " << e << "\n";
      CHECK(e.find("qemu-img") != std::string::npos);
    }
  }

  std::error_code ec;
  fs::remove_all(root, ec);
  if (failures) {
    std::cerr << failures << " failure(s)\n";
    return 1;
  }
  std::cout << "lsm_smbios_disk_import_tests: ok\n";
  return 0;
}
