// Native FAT ESP access (parity item 28), portable across Linux and
// Windows: synthetic FAT12/16/32 volumes are built in-test at a byte
// offset inside a raw image (the converted-opencore.raw shape
// smbios.cpp hands to lsm/fat_esp.hpp), with EFI/OC/config.plist
// behind an LFN entry like a real OpenCore ESP. No mtools, no
// qemu-img, no OS headers in the code under test.
#include "lsm/fat_esp.hpp"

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
      std::cerr << "FAIL " << __LINE__ << ": " #x "\n";                \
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

static void put16(std::vector<uint8_t>& b, size_t off, uint16_t v) {
  b[off] = static_cast<uint8_t>(v & 0xFF);
  b[off + 1] = static_cast<uint8_t>((v >> 8) & 0xFF);
}
static void put32(std::vector<uint8_t>& b, size_t off, uint32_t v) {
  for (int i = 0; i < 4; ++i)
    b[off + i] = static_cast<uint8_t>((v >> (8 * i)) & 0xFF);
}
static uint32_t get32(const std::vector<uint8_t>& b, size_t off) {
  uint32_t v = 0;
  for (int i = 3; i >= 0; --i) v = (v << 8) | b[off + i];
  return v;
}
static std::string pattern(size_t n, char seed) {
  std::string s(n, ' ');
  for (size_t i = 0; i < n; ++i)
    s[i] = static_cast<char>(seed + (i * 7 + i / 13) % 26);
  return s;
}

// Minimal synthetic FAT volume with EFI/OC/config.plist (LFN) and a
// KEEP.TXT in the root that must never be disturbed.
struct EspImage {
  std::vector<uint8_t> bytes;
  uint64_t esp = 1024 * 1024;  // ESP offset inside the raw image
  uint32_t fat_type = 0;
  uint32_t spc = 1;
  uint32_t cluster_bytes = 512;
  uint32_t reserved = 0;
  uint32_t fat_sectors = 0;
  uint32_t root_entries = 0;
  uint32_t clusters = 0;
  uint32_t next_cluster = 2;
  uint64_t config_lfn_offset = 0;  // absolute, for corruption tests
  std::string config_initial;
  std::string keep_initial;

  uint64_t fat_offset(int copy) const {
    return esp + (reserved + static_cast<uint64_t>(copy) * fat_sectors) * 512;
  }
  uint64_t root_dir_offset() const {
    return esp + (reserved + 2ull * fat_sectors) * 512;
  }
  uint64_t data_offset() const {
    uint64_t root_sectors = (static_cast<uint64_t>(root_entries) * 32 + 511) / 512;
    return esp + (reserved + 2ull * fat_sectors + root_sectors) * 512;
  }
  uint64_t cluster_offset(uint32_t c) const {
    return data_offset() + static_cast<uint64_t>(c - 2) * cluster_bytes;
  }
  void fat_set(uint32_t cluster, uint32_t value) {
    for (int copy = 0; copy < 2; ++copy) {
      uint64_t base = fat_offset(copy);
      if (fat_type == 12) {
        size_t off = static_cast<size_t>(base + cluster + cluster / 2);
        uint16_t cur = static_cast<uint16_t>(bytes[off] | (bytes[off + 1] << 8));
        if (cluster & 1)
          cur = static_cast<uint16_t>((cur & 0x000F) | ((value & 0xFFF) << 4));
        else
          cur = static_cast<uint16_t>((cur & 0xF000) | (value & 0xFFF));
        put16(bytes, off, cur);
      } else if (fat_type == 16) {
        put16(bytes, static_cast<size_t>(base + cluster * 2),
              static_cast<uint16_t>(value));
      } else {
        put32(bytes, static_cast<size_t>(base + cluster * 4), value);
      }
    }
  }
  uint32_t eoc() const {
    return fat_type == 12 ? 0xFFFu : fat_type == 16 ? 0xFFFFu : 0x0FFFFFFFu;
  }
  // Allocates a chain holding `data` (zero-padded), returns first cluster.
  uint32_t alloc(const std::string& data) {
    uint32_t count = static_cast<uint32_t>(
        (data.size() + cluster_bytes - 1) / cluster_bytes);
    if (count == 0) count = 1;
    uint32_t first = next_cluster;
    for (uint32_t i = 0; i < count; ++i) {
      uint32_t c = next_cluster++;
      fat_set(c, i + 1 < count ? c + 1 : eoc());
      uint64_t off = cluster_offset(c);
      size_t begin = static_cast<size_t>(i) * cluster_bytes;
      size_t take = data.size() > begin
                        ? std::min<size_t>(cluster_bytes, data.size() - begin)
                        : 0;
      if (take) std::memcpy(bytes.data() + off, data.data() + begin, take);
    }
    return first;
  }
  void dir_entry(uint64_t off, const char* short11, uint8_t attr,
                 uint32_t first_cluster, uint32_t size) {
    std::memcpy(bytes.data() + off, short11, 11);
    bytes[off + 11] = attr;
    put16(bytes, static_cast<size_t>(off + 20),
          static_cast<uint16_t>(first_cluster >> 16));
    put16(bytes, static_cast<size_t>(off + 26),
          static_cast<uint16_t>(first_cluster & 0xFFFF));
    put32(bytes, static_cast<size_t>(off + 28), size);
  }
  static uint8_t lfn_checksum(const char* short11) {
    uint8_t sum = 0;
    for (int i = 0; i < 11; ++i)
      sum = static_cast<uint8_t>(((sum & 1) << 7) + (sum >> 1) +
                                 static_cast<uint8_t>(short11[i]));
    return sum;
  }
  // Writes LFN entries for `name` ending just before `entry_off`
  // (entries occupy the slots before it); returns bytes consumed.
  uint64_t lfn_entries(uint64_t entry_off, const std::string& name,
                       const char* short11) {
    int parts = static_cast<int>((name.size() + 12) / 13);
    uint8_t sum = lfn_checksum(short11);
    static const int kPos[13] = {1, 3, 5, 7, 9, 14, 16,
                                 18, 20, 22, 24, 28, 30};
    for (int p = parts; p >= 1; --p) {
      uint64_t off = entry_off - static_cast<uint64_t>(p) * 32;
      bytes[off] = static_cast<uint8_t>(p | (p == parts ? 0x40 : 0));
      bytes[off + 11] = 0x0F;
      bytes[off + 13] = sum;
      for (int i = 0; i < 13; ++i) {
        size_t idx = static_cast<size_t>(p - 1) * 13 + i;
        uint16_t ch = idx < name.size()
                          ? static_cast<uint8_t>(name[idx])
                          : idx == name.size() ? 0x0000 : 0xFFFF;
        put16(bytes, static_cast<size_t>(off + kPos[i]), ch);
      }
    }
    return static_cast<uint64_t>(parts) * 32;
  }
  uint32_t free_clusters() const {
    // Count zero entries in FAT copy 0.
    uint32_t free_count = 0;
    for (uint32_t c = 2; c < clusters + 2; ++c) {
      uint32_t v;
      uint64_t base = fat_offset(0);
      if (fat_type == 12) {
        size_t off = static_cast<size_t>(base + c + c / 2);
        uint16_t raw = static_cast<uint16_t>(bytes[off] | (bytes[off + 1] << 8));
        v = (c & 1) ? (raw >> 4) : (raw & 0xFFF);
      } else if (fat_type == 16) {
        size_t off = static_cast<size_t>(base + c * 2);
        v = static_cast<uint16_t>(bytes[off] | (bytes[off + 1] << 8));
      } else {
        v = get32(bytes, static_cast<size_t>(base + c * 4)) & 0x0FFFFFFFu;
      }
      if (v == 0) ++free_count;
    }
    return free_count;
  }
  void refresh_fsinfo() {
    if (fat_type != 32) return;
    uint64_t off = esp + 512;  // FSInfo sector 1
    std::memset(bytes.data() + off, 0, 512);
    put32(bytes, static_cast<size_t>(off), 0x41615252u);
    put32(bytes, static_cast<size_t>(off + 484), 0x61417272u);
    put32(bytes, static_cast<size_t>(off + 488), free_clusters());
    uint32_t hint = 0xFFFFFFFFu;
    for (uint32_t c = 2; c < clusters + 2; ++c) {
      // Reuse free scan per cluster via a one-cluster image check:
      // simpler to recompute from FAT copy 0 directly.
      uint32_t v = get32(bytes, static_cast<size_t>(fat_offset(0) + c * 4)) &
                   0x0FFFFFFFu;
      if (v == 0) { hint = c; break; }
    }
    put32(bytes, static_cast<size_t>(off + 492), hint);
    bytes[off + 510] = 0x55;
    bytes[off + 511] = 0xAA;
    std::memcpy(bytes.data() + esp + 7 * 512, bytes.data() + off, 512);
  }
  bool save(const fs::path& path) const {
    std::ofstream f(path, std::ios::binary | std::ios::trunc);
    f.write(reinterpret_cast<const char*>(bytes.data()),
            static_cast<std::streamsize>(bytes.size()));
    return static_cast<bool>(f);
  }
};

static EspImage build(uint32_t fat_type) {
  EspImage img;
  img.fat_type = fat_type;
  uint32_t total_sectors;
  if (fat_type == 32) {
    total_sectors = 67000; img.spc = 1; img.reserved = 32; img.root_entries = 0;
  } else if (fat_type == 16) {
    total_sectors = 16384; img.spc = 2; img.reserved = 4; img.root_entries = 512;
  } else {
    total_sectors = 2880; img.spc = 1; img.reserved = 1; img.root_entries = 224;
  }
  img.cluster_bytes = 512 * img.spc;
  // Solve the FAT size for the cluster count it implies.
  uint32_t fat_sectors = 1;
  for (int i = 0; i < 8; ++i) {
    uint64_t root_sectors =
        (static_cast<uint64_t>(img.root_entries) * 32 + 511) / 512;
    uint64_t data = total_sectors - img.reserved - 2ull * fat_sectors -
                    root_sectors;
    img.clusters = static_cast<uint32_t>(data / img.spc);
    uint64_t need = (static_cast<uint64_t>(img.clusters) + 2) * fat_type;
    fat_sectors = static_cast<uint32_t>((need + 4095) / 4096);
  }
  img.fat_sectors = fat_sectors;
  img.bytes.assign(static_cast<size_t>(img.esp) +
                       static_cast<size_t>(total_sectors) * 512,
                   0);
  // Boot sector / BPB.
  uint64_t b = img.esp;
  img.bytes[b] = 0xEB; img.bytes[b + 1] = 0x58; img.bytes[b + 2] = 0x90;
  std::memcpy(img.bytes.data() + b + 3, "LSMESP  ", 8);
  put16(img.bytes, static_cast<size_t>(b + 11), 512);
  img.bytes[b + 13] = static_cast<uint8_t>(img.spc);
  put16(img.bytes, static_cast<size_t>(b + 14),
        static_cast<uint16_t>(img.reserved));
  img.bytes[b + 16] = 2;
  put16(img.bytes, static_cast<size_t>(b + 17),
        static_cast<uint16_t>(img.root_entries));
  if (total_sectors < 65536)
    put16(img.bytes, static_cast<size_t>(b + 19),
          static_cast<uint16_t>(total_sectors));
  img.bytes[b + 21] = 0xF8;
  if (fat_type != 32)
    put16(img.bytes, static_cast<size_t>(b + 22),
          static_cast<uint16_t>(fat_sectors));
  put16(img.bytes, static_cast<size_t>(b + 24), 63);
  put16(img.bytes, static_cast<size_t>(b + 26), 255);
  put32(img.bytes, static_cast<size_t>(b + 28),
        static_cast<uint32_t>(img.esp / 512));
  if (total_sectors >= 65536)
    put32(img.bytes, static_cast<size_t>(b + 32), total_sectors);
  if (fat_type == 32) {
    put32(img.bytes, static_cast<size_t>(b + 36), fat_sectors);
    put16(img.bytes, static_cast<size_t>(b + 40), 0);  // mirroring on
    put32(img.bytes, static_cast<size_t>(b + 44), 2);  // root cluster
    put16(img.bytes, static_cast<size_t>(b + 48), 1);  // FSInfo
    put16(img.bytes, static_cast<size_t>(b + 50), 6);  // backup boot
    std::memcpy(img.bytes.data() + b + 82, "FAT32   ", 8);
  } else {
    std::memcpy(img.bytes.data() + b + 54,
                fat_type == 16 ? "FAT16   " : "FAT12   ", 8);
  }
  img.bytes[b + 510] = 0x55;
  img.bytes[b + 511] = 0xAA;
  if (fat_type == 32)
    std::memcpy(img.bytes.data() + b + 6 * 512, img.bytes.data() + b, 512);
  // Reserved FAT entries.
  img.fat_set(0, (img.eoc() & ~0xFFu) | 0xF8u);
  img.fat_set(1, img.eoc());

  img.config_initial = pattern(1500, 'a');
  img.keep_initial = pattern(100, 'K');

  // Directory clusters first so FAT32 root is cluster 2.
  uint32_t root_cluster = 0;
  uint64_t root_off;
  if (fat_type == 32) {
    root_cluster = img.alloc(std::string(img.cluster_bytes, '\0'));
    root_off = img.cluster_offset(root_cluster);
  } else {
    root_off = img.root_dir_offset();
  }
  uint32_t efi_cluster = img.alloc(std::string(img.cluster_bytes, '\0'));
  uint32_t oc_cluster = img.alloc(std::string(img.cluster_bytes, '\0'));
  uint32_t config_cluster = img.alloc(img.config_initial);
  uint32_t keep_cluster = img.alloc(img.keep_initial);

  img.dir_entry(root_off, "ESP        ", 0x08, 0, 0);  // volume label
  img.dir_entry(root_off + 32, "EFI        ", 0x10, efi_cluster, 0);
  img.dir_entry(root_off + 64, "KEEP    TXT", 0x20, keep_cluster,
                static_cast<uint32_t>(img.keep_initial.size()));

  uint64_t efi_off = img.cluster_offset(efi_cluster);
  img.dir_entry(efi_off, ".          ", 0x10, efi_cluster, 0);
  img.dir_entry(efi_off + 32, "..         ", 0x10, root_cluster, 0);
  img.dir_entry(efi_off + 64, "OC         ", 0x10, oc_cluster, 0);

  uint64_t oc_off = img.cluster_offset(oc_cluster);
  img.dir_entry(oc_off, ".          ", 0x10, oc_cluster, 0);
  img.dir_entry(oc_off + 32, "..         ", 0x10, efi_cluster, 0);
  // config.plist behind a one-part LFN, short alias CONFIG~1.PLI.
  uint64_t entry_off = oc_off + 96;
  img.config_lfn_offset = entry_off - 32;
  img.lfn_entries(entry_off, "config.plist", "CONFIG~1PLI");
  img.dir_entry(entry_off, "CONFIG~1PLI", 0x20, config_cluster,
                static_cast<uint32_t>(img.config_initial.size()));
  img.refresh_fsinfo();
  return img;
}

static std::vector<uint8_t> slurp(const fs::path& path) {
  std::ifstream f(path, std::ios::binary);
  return std::vector<uint8_t>(std::istreambuf_iterator<char>(f),
                              std::istreambuf_iterator<char>());
}
static bool fat_copies_equal(const std::vector<uint8_t>& bytes,
                             const EspImage& img) {
  size_t n = static_cast<size_t>(img.fat_sectors) * 512;
  return std::memcmp(bytes.data() + img.fat_offset(0),
                     bytes.data() + img.fat_offset(1), n) == 0;
}

int main() {
  std::mt19937_64 rng{std::random_device{}() ^
                      static_cast<uint64_t>(current_pid())};
  fs::path root = fs::temp_directory_path() /
                  ("lsm-fat-esp-tests-" + std::to_string(rng()));
  fs::create_directories(root);
  std::string e, out;

  for (uint32_t fat_type : {32u, 16u, 12u}) {
    EspImage img = build(fat_type);
    // The builder really produced the claimed FAT type.
    if (fat_type == 32) CHECK(img.clusters >= 65525);
    if (fat_type == 16) CHECK(img.clusters >= 4085 && img.clusters < 65525);
    if (fat_type == 12) CHECK(img.clusters < 4085);
    fs::path path = root / ("esp" + std::to_string(fat_type) + ".raw");
    CHECK(img.save(path));

    // Read via LFN, case-insensitively, and via the 8.3 alias.
    CHECK(fat_esp_read_file(path, img.esp, "EFI/OC/config.plist", out, e));
    CHECK(out == img.config_initial);
    CHECK(fat_esp_read_file(path, img.esp, "efi/oc/CONFIG.PLIST", out, e));
    CHECK(out == img.config_initial);
    CHECK(fat_esp_read_file(path, img.esp, "EFI/OC/CONFIG~1.PLI", out, e));
    CHECK(out == img.config_initial);
    CHECK(fat_esp_read_file(path, img.esp, "KEEP.TXT", out, e));
    CHECK(out == img.keep_initial);
    CHECK(!fat_esp_read_file(path, img.esp, "EFI/OC/nope.plist", out, e));
    CHECK(!e.empty());
    CHECK(!fat_esp_read_file(path, img.esp, "EFI/OC", out, e));

    // Same-size write.
    std::string same = pattern(img.config_initial.size(), 'z');
    CHECK(fat_esp_write_file(path, img.esp, "EFI/OC/config.plist", same, e));
    CHECK(fat_esp_read_file(path, img.esp, "EFI/OC/config.plist", out, e));
    CHECK(out == same);

    // Grow across many clusters; neighbour file and FAT mirror intact.
    uint32_t free_before = 0;
    if (fat_type == 32)
      free_before = get32(slurp(path), static_cast<size_t>(img.esp + 512 + 488));
    std::string big = pattern(20000, 'b');
    CHECK(fat_esp_write_file(path, img.esp, "EFI/OC/config.plist", big, e));
    CHECK(fat_esp_read_file(path, img.esp, "EFI/OC/config.plist", out, e));
    CHECK(out == big);
    CHECK(fat_esp_read_file(path, img.esp, "KEEP.TXT", out, e));
    CHECK(out == img.keep_initial);
    CHECK(fat_copies_equal(slurp(path), img));
    if (fat_type == 32) {
      uint32_t free_after =
          get32(slurp(path), static_cast<size_t>(img.esp + 512 + 488));
      uint32_t grew_clusters =
          static_cast<uint32_t>((big.size() + img.cluster_bytes - 1) /
                                img.cluster_bytes) -
          static_cast<uint32_t>(
              (img.config_initial.size() + img.cluster_bytes - 1) /
              img.cluster_bytes);
      CHECK(free_before - free_after == grew_clusters);
    }

    // Shrink, shrink to zero, grow back from zero.
    std::string small = pattern(37, 's');
    CHECK(fat_esp_write_file(path, img.esp, "EFI/OC/config.plist", small, e));
    CHECK(fat_esp_read_file(path, img.esp, "EFI/OC/config.plist", out, e));
    CHECK(out == small);
    CHECK(fat_copies_equal(slurp(path), img));
    CHECK(fat_esp_write_file(path, img.esp, "EFI/OC/config.plist", "", e));
    CHECK(fat_esp_read_file(path, img.esp, "EFI/OC/config.plist", out, e));
    CHECK(out.empty());
    CHECK(fat_esp_write_file(path, img.esp, "EFI/OC/config.plist",
                             img.config_initial, e));
    CHECK(fat_esp_read_file(path, img.esp, "EFI/OC/config.plist", out, e));
    CHECK(out == img.config_initial);
    CHECK(fat_copies_equal(slurp(path), img));

    // Writing a missing file refuses and changes nothing.
    std::vector<uint8_t> before = slurp(path);
    CHECK(!fat_esp_write_file(path, img.esp, "EFI/OC/new.plist", "x", e));
    CHECK(slurp(path) == before);
  }

  // Insufficient free space: explicit error, image untouched.
  {
    EspImage img = build(16);
    // Mark nearly every free cluster allocated in both FATs.
    uint32_t left = 4;
    for (uint32_t c = 2; c < img.clusters + 2; ++c) {
      // Probe copy 0 through a fresh save-free check: entries the
      // builder allocated are non-zero; free ones get filled.
      size_t off = static_cast<size_t>(img.fat_offset(0) + c * 2);
      uint16_t v = static_cast<uint16_t>(img.bytes[off] |
                                         (img.bytes[off + 1] << 8));
      if (v == 0) {
        if (left) { --left; continue; }
        img.fat_set(c, img.eoc());
      }
    }
    fs::path path = root / "esp-full.raw";
    CHECK(img.save(path));
    std::vector<uint8_t> before = slurp(path);
    std::string huge = pattern(64 * 1024, 'h');
    CHECK(!fat_esp_write_file(path, img.esp, "EFI/OC/config.plist", huge, e));
    CHECK(e.find("not enough free space") != std::string::npos);
    CHECK(slurp(path) == before);
    // The old contents still read back.
    CHECK(fat_esp_read_file(path, img.esp, "EFI/OC/config.plist", out, e));
    CHECK(out == img.config_initial);
  }

  // Corrupt volumes are refused, never guessed at.
  {
    EspImage img = build(32);
    fs::path path = root / "esp-corrupt.raw";

    // Mirrored FATs disagree.
    EspImage bad = img;
    bad.bytes[static_cast<size_t>(bad.fat_offset(1) + 40)] ^= 0xFF;
    CHECK(bad.save(path));
    CHECK(!fat_esp_read_file(path, img.esp, "EFI/OC/config.plist", out, e));
    CHECK(e.find("FAT copies disagree") != std::string::npos);
    std::vector<uint8_t> before = slurp(path);
    CHECK(!fat_esp_write_file(path, img.esp, "EFI/OC/config.plist", "x", e));
    CHECK(slurp(path) == before);

    // Cluster chain loops (config chain points at itself).
    bad = img;
    // First config cluster: after root/EFI/OC directory clusters.
    bad.fat_set(5, 5);
    CHECK(bad.save(path));
    CHECK(!fat_esp_read_file(path, img.esp, "EFI/OC/config.plist", out, e));
    CHECK(e.find("loops") != std::string::npos);

    // Chain runs into a free cluster.
    bad = img;
    bad.fat_set(5, 40000);
    CHECK(bad.save(path));
    CHECK(!fat_esp_read_file(path, img.esp, "EFI/OC/config.plist", out, e));
    CHECK(!e.empty());

    // Implausible BPB.
    bad = img;
    put16(bad.bytes, static_cast<size_t>(bad.esp + 11), 0);
    CHECK(bad.save(path));
    CHECK(!fat_esp_read_file(path, img.esp, "EFI/OC/config.plist", out, e));
    CHECK(!e.empty());

    // Broken LFN checksum: the long name no longer matches, the 8.3
    // alias still does (no guessing at a damaged LFN).
    bad = img;
    bad.bytes[static_cast<size_t>(bad.config_lfn_offset + 13)] ^= 0xFF;
    CHECK(bad.save(path));
    CHECK(!fat_esp_read_file(path, img.esp, "EFI/OC/config.plist", out, e));
    CHECK(fat_esp_read_file(path, img.esp, "EFI/OC/CONFIG~1.PLI", out, e));
    CHECK(out == img.config_initial);
  }

  std::error_code ec;
  fs::remove_all(root, ec);
  if (failures) {
    std::cerr << failures << " fat_esp checks failed\n";
    return 1;
  }
  std::cout << "fat_esp tests OK\n";
  return 0;
}
