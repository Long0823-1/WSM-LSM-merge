#pragma once
// Native FAT12/16/32 file access inside an EFI System Partition that
// lives at a byte offset in a raw disk image (parity item 28).
//
// This replaces the mcopy/mtools dependency of the OpenCore ESP paths
// (EFI/OC/config.plist read/write in smbios.cpp) on both OSes: Windows
// has no system mtools, and Linux no longer needs the package for
// SMBIOS/SIP edits. Header-only, no OS headers, so both builds and
// both test suites exercise the identical code.
//
// Safety contract: callers work on a converted copy and only replace
// the original after backup + re-read verification (smbios.cpp).
// Inside this header, anything structurally unexpected -- a bad BPB,
// mirrored FATs that disagree, a chain that loops / leaves the data
// region / runs through a free or bad cluster, a file size larger
// than its chain -- is an explicit error, never a guess. A write
// validates the whole edit (including free space) before touching a
// byte, so a refused write leaves the image unchanged. Only existing
// files are replaced; creating files/directories is out of scope.
#include <algorithm>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <string>
#include <unordered_set>
#include <vector>

namespace lsm::runtime {
namespace fat_esp_detail {

inline uint16_t le16(const uint8_t* p) {
  return static_cast<uint16_t>(p[0] | (p[1] << 8));
}
inline uint32_t le32(const uint8_t* p) {
  return static_cast<uint32_t>(p[0]) |
         (static_cast<uint32_t>(p[1]) << 8) |
         (static_cast<uint32_t>(p[2]) << 16) |
         (static_cast<uint32_t>(p[3]) << 24);
}
inline void put16(uint8_t* p, uint16_t v) {
  p[0] = static_cast<uint8_t>(v & 0xFF);
  p[1] = static_cast<uint8_t>((v >> 8) & 0xFF);
}
inline void put32(uint8_t* p, uint32_t v) {
  p[0] = static_cast<uint8_t>(v & 0xFF);
  p[1] = static_cast<uint8_t>((v >> 8) & 0xFF);
  p[2] = static_cast<uint8_t>((v >> 16) & 0xFF);
  p[3] = static_cast<uint8_t>((v >> 24) & 0xFF);
}
inline bool power_of_two(uint32_t v) { return v != 0 && (v & (v - 1)) == 0; }
inline std::string upper_ascii(std::string s) {
  for (char& c : s)
    if (c >= 'a' && c <= 'z') c = static_cast<char>(c - 'a' + 'A');
  return s;
}

struct Volume {
  std::fstream io;
  uint64_t esp_offset = 0;
  uint64_t image_size = 0;
  uint32_t bytes_per_sector = 0;
  uint32_t sectors_per_cluster = 0;
  uint32_t cluster_bytes = 0;
  uint32_t fat_type = 0;  // 12, 16 or 32
  uint32_t num_fats = 0;
  uint32_t active_fat = 0;   // index of the FAT that is authoritative
  bool fat_mirrored = true;  // false: only active_fat is maintained
  uint64_t fat_offset = 0;   // of FAT 0, relative to esp_offset
  uint64_t fat_bytes = 0;
  uint64_t root_dir_offset = 0;  // FAT12/16 fixed root directory
  uint64_t root_dir_bytes = 0;
  uint32_t root_cluster = 0;     // FAT32
  uint64_t data_offset = 0;      // first data sector, rel. to esp_offset
  uint32_t cluster_count = 0;    // valid clusters are 2..cluster_count+1
  uint32_t fsinfo_sector = 0;    // FAT32, 0 = none/invalid
  std::vector<uint8_t> fat;      // active FAT, loaded and verified

  uint32_t eoc_min() const {
    return fat_type == 12 ? 0xFF8u : fat_type == 16 ? 0xFFF8u : 0x0FFFFFF8u;
  }
  uint32_t eoc_value() const {
    return fat_type == 12 ? 0xFFFu : fat_type == 16 ? 0xFFFFu : 0x0FFFFFFFu;
  }
  uint32_t bad_value() const {
    return fat_type == 12 ? 0xFF7u : fat_type == 16 ? 0xFFF7u : 0x0FFFFFF7u;
  }
  bool valid_cluster(uint32_t c) const {
    return c >= 2 && c < cluster_count + 2;
  }
  uint64_t cluster_offset(uint32_t c) const {
    return esp_offset + data_offset +
           static_cast<uint64_t>(c - 2) * cluster_bytes;
  }
  uint32_t fat_get(uint32_t cluster) const {
    if (fat_type == 12) {
      size_t off = cluster + cluster / 2;
      uint32_t v = le16(fat.data() + off);
      return (cluster & 1) ? (v >> 4) : (v & 0xFFF);
    }
    if (fat_type == 16) return le16(fat.data() + cluster * 2);
    return le32(fat.data() + cluster * 4) & 0x0FFFFFFFu;
  }
  // Sets an entry in the in-memory FAT, preserving the reserved high
  // nibble of FAT32 entries and the neighbour nibble of FAT12 entries.
  void fat_set(uint32_t cluster, uint32_t value) {
    if (fat_type == 12) {
      size_t off = cluster + cluster / 2;
      uint16_t cur = le16(fat.data() + off);
      if (cluster & 1)
        cur = static_cast<uint16_t>((cur & 0x000F) | ((value & 0xFFF) << 4));
      else
        cur = static_cast<uint16_t>((cur & 0xF000) | (value & 0xFFF));
      put16(fat.data() + off, cur);
    } else if (fat_type == 16) {
      put16(fat.data() + cluster * 2, static_cast<uint16_t>(value));
    } else {
      uint32_t cur = le32(fat.data() + cluster * 4);
      put32(fat.data() + cluster * 4,
            (cur & 0xF0000000u) | (value & 0x0FFFFFFFu));
    }
  }
  bool read_at(uint64_t offset, uint8_t* buf, size_t len,
               std::string& error) {
    if (offset > image_size || len > image_size - offset) {
      error = "ESP access outside the disk image";
      return false;
    }
    io.clear();
    io.seekg(static_cast<std::streamoff>(offset));
    if (!io.read(reinterpret_cast<char*>(buf),
                 static_cast<std::streamsize>(len))) {
      error = "could not read the ESP in the disk image";
      return false;
    }
    return true;
  }
  bool write_at(uint64_t offset, const uint8_t* buf, size_t len,
                std::string& error) {
    if (offset > image_size || len > image_size - offset) {
      error = "ESP access outside the disk image";
      return false;
    }
    io.clear();
    io.seekp(static_cast<std::streamoff>(offset));
    if (!io.write(reinterpret_cast<const char*>(buf),
                  static_cast<std::streamsize>(len))) {
      error = "could not write the ESP in the disk image";
      return false;
    }
    return true;
  }
  // Follows a cluster chain, refusing loops and every value that is
  // not a valid next cluster or an end-of-chain mark.
  bool chain(uint32_t first, std::vector<uint32_t>& out,
             std::string& error) const {
    out.clear();
    std::unordered_set<uint32_t> seen;
    uint32_t c = first;
    while (true) {
      if (!valid_cluster(c)) {
        error = "corrupt FAT: cluster chain leaves the data region";
        return false;
      }
      if (!seen.insert(c).second) {
        error = "corrupt FAT: cluster chain loops";
        return false;
      }
      out.push_back(c);
      uint32_t next = fat_get(c);
      if (next >= eoc_min()) return true;
      if (next == 0) {
        error = "corrupt FAT: cluster chain runs through a free cluster";
        return false;
      }
      if (next == bad_value()) {
        error = "corrupt FAT: cluster chain runs through a bad cluster";
        return false;
      }
      c = next;
    }
  }
};

inline bool open_volume(const std::filesystem::path& image,
                        uint64_t esp_offset, bool writable, Volume& v,
                        std::string& error) {
  v = Volume{};
  v.esp_offset = esp_offset;
  v.io.open(image, std::ios::binary | std::ios::in |
                       (writable ? std::ios::out : std::ios::in));
  if (!v.io) {
    error = "could not open the disk image for ESP access: " +
            image.string();
    return false;
  }
  v.io.seekg(0, std::ios::end);
  std::streamoff end = v.io.tellg();
  if (end < 0) {
    error = "could not size the disk image for ESP access";
    return false;
  }
  v.image_size = static_cast<uint64_t>(end);
  std::vector<uint8_t> boot(512);
  if (!v.read_at(esp_offset, boot.data(), boot.size(), error)) {
    error = "no EFI System Partition boot sector at the ESP offset";
    return false;
  }
  if (boot[510] != 0x55 || boot[511] != 0xAA) {
    error = "ESP boot sector signature is missing (not a FAT volume)";
    return false;
  }
  v.bytes_per_sector = le16(boot.data() + 11);
  v.sectors_per_cluster = boot[13];
  uint32_t reserved = le16(boot.data() + 14);
  v.num_fats = boot[16];
  uint32_t root_entries = le16(boot.data() + 17);
  uint32_t total16 = le16(boot.data() + 19);
  uint32_t fat_size16 = le16(boot.data() + 22);
  uint32_t total32 = le32(boot.data() + 32);
  uint32_t fat_size32 = le32(boot.data() + 36);
  uint64_t total_sectors = total16 ? total16 : total32;
  uint64_t fat_sectors = fat_size16 ? fat_size16 : fat_size32;
  if ((v.bytes_per_sector != 512 && v.bytes_per_sector != 1024 &&
       v.bytes_per_sector != 2048 && v.bytes_per_sector != 4096) ||
      !power_of_two(v.sectors_per_cluster) || v.sectors_per_cluster > 128 ||
      reserved == 0 || v.num_fats == 0 || v.num_fats > 4 ||
      total_sectors == 0 || fat_sectors == 0) {
    error = "ESP FAT boot sector (BPB) is not plausible; refusing to "
            "touch it";
    return false;
  }
  v.cluster_bytes = v.bytes_per_sector * v.sectors_per_cluster;
  uint64_t root_dir_sectors =
      ((static_cast<uint64_t>(root_entries) * 32) +
       v.bytes_per_sector - 1) /
      v.bytes_per_sector;
  uint64_t first_data_sector =
      reserved + static_cast<uint64_t>(v.num_fats) * fat_sectors +
      root_dir_sectors;
  if (first_data_sector >= total_sectors) {
    error = "ESP FAT layout has no data region; refusing to touch it";
    return false;
  }
  uint64_t data_sectors = total_sectors - first_data_sector;
  uint64_t clusters = data_sectors / v.sectors_per_cluster;
  if (clusters == 0 || clusters > 0x0FFFFFEFu) {
    error = "ESP FAT cluster count is not plausible; refusing to touch it";
    return false;
  }
  v.cluster_count = static_cast<uint32_t>(clusters);
  v.fat_type = clusters < 4085 ? 12 : clusters < 65525 ? 16 : 32;
  if (v.fat_type == 32) {
    if (root_entries != 0 || fat_size16 != 0) {
      error = "ESP claims FAT32 cluster count but a FAT12/16 layout; "
              "refusing to touch it";
      return false;
    }
    v.root_cluster = le32(boot.data() + 44);
    if (!v.valid_cluster(v.root_cluster)) {
      error = "ESP FAT32 root cluster is invalid; refusing to touch it";
      return false;
    }
    uint16_t ext_flags = le16(boot.data() + 40);
    if (ext_flags & 0x0080) {  // mirroring disabled: one active FAT
      v.fat_mirrored = false;
      v.active_fat = ext_flags & 0x000F;
      if (v.active_fat >= v.num_fats) {
        error = "ESP FAT32 active-FAT index is invalid; refusing to "
                "touch it";
        return false;
      }
    }
    uint32_t fsinfo = le16(boot.data() + 48);
    if (fsinfo != 0 && fsinfo < reserved) v.fsinfo_sector = fsinfo;
  } else if (root_entries == 0 || fat_size32 != 0) {
    error = "ESP claims FAT12/16 cluster count but a FAT32 layout; "
            "refusing to touch it";
    return false;
  }
  uint64_t volume_bytes = total_sectors * v.bytes_per_sector;
  if (esp_offset > v.image_size || volume_bytes > v.image_size - esp_offset) {
    error = "ESP FAT volume extends past the end of the disk image";
    return false;
  }
  v.fat_offset = static_cast<uint64_t>(reserved) * v.bytes_per_sector;
  v.fat_bytes = fat_sectors * v.bytes_per_sector;
  v.root_dir_offset = v.fat_offset + v.num_fats * v.fat_bytes;
  v.root_dir_bytes = root_dir_sectors * v.bytes_per_sector;
  v.data_offset = first_data_sector * v.bytes_per_sector;
  // The FAT must have room for every cluster plus the two reserved
  // entries; a smaller FAT is a truncated/corrupt volume.
  uint64_t entry_bits = v.fat_type;
  if ((clusters + 2) * entry_bits > v.fat_bytes * 8) {
    error = "ESP FAT is too small for its cluster count; refusing to "
            "touch it";
    return false;
  }
  v.fat.assign(static_cast<size_t>(v.fat_bytes), 0);
  if (!v.read_at(esp_offset + v.fat_offset +
                     static_cast<uint64_t>(v.active_fat) * v.fat_bytes,
                 v.fat.data(), v.fat.size(), error))
    return false;
  // Mirrored copies must agree. If they do not, one of them is stale
  // or corrupt and there is no safe way to guess which; refuse
  // instead of editing on top of a guess. (FAT32 with mirroring
  // disabled maintains only the active copy, checked above.)
  if (v.fat_mirrored) {
    std::vector<uint8_t> other(static_cast<size_t>(v.fat_bytes));
    for (uint32_t i = 0; i < v.num_fats; ++i) {
      if (i == v.active_fat) continue;
      if (!v.read_at(esp_offset + v.fat_offset +
                         static_cast<uint64_t>(i) * v.fat_bytes,
                     other.data(), other.size(), error))
        return false;
      if (other != v.fat) {
        error = "ESP FAT copies disagree (corrupt or stale mirror); "
                "refusing to touch it";
        return false;
      }
    }
  }
  // Reserved entries: FAT[0] carries the media byte, FAT[1] the
  // end-of-chain mark (plus dirty/shutdown flags on FAT16/32).
  uint8_t media = boot[21];
  uint32_t mask = v.fat_type == 12 ? 0xFFFu
                  : v.fat_type == 16 ? 0xFFFFu
                                     : 0x0FFFFFFFu;
  // FAT[1] may have the clean-shutdown / no-IO-error flag bits
  // cleared on a dirty volume; set them before the EOC check.
  uint32_t fat1_flags =
      v.fat_type == 16 ? 0xC000u : v.fat_type == 32 ? 0x0C000000u : 0;
  if ((v.fat_get(0) & 0xFFu) != media ||
      (v.fat_get(0) & ~0xFFu & mask) != (mask & ~0xFFu) ||
      (v.fat_get(1) | fat1_flags) < v.eoc_min()) {
    error = "ESP FAT reserved entries are corrupt; refusing to touch it";
    return false;
  }
  return true;
}

struct DirEntry {
  uint64_t entry_offset = 0;  // absolute, in the image
  uint8_t attr = 0;
  uint32_t first_cluster = 0;
  uint32_t size = 0;
  std::string name;       // LFN when present and valid, else 8.3 name
  std::string short_name; // decoded 8.3 name
};

inline uint8_t lfn_checksum(const uint8_t* short_name) {
  uint8_t sum = 0;
  for (int i = 0; i < 11; ++i)
    sum = static_cast<uint8_t>(((sum & 1) << 7) + (sum >> 1) + short_name[i]);
  return sum;
}

// Reads one directory (root or a cluster chain) as raw 32-byte entries
// with their absolute offsets.
inline bool read_directory(Volume& v, bool root, uint32_t first_cluster,
                           std::vector<uint8_t>& raw,
                           std::vector<uint64_t>& offsets,
                           std::string& error) {
  raw.clear();
  offsets.clear();
  if (root && v.fat_type != 32) {
    raw.assign(static_cast<size_t>(v.root_dir_bytes), 0);
    if (!v.read_at(v.esp_offset + v.root_dir_offset, raw.data(), raw.size(),
                   error))
      return false;
    for (size_t i = 0; i + 32 <= raw.size(); i += 32)
      offsets.push_back(v.esp_offset + v.root_dir_offset + i);
    return true;
  }
  std::vector<uint32_t> clusters;
  if (!v.chain(root ? v.root_cluster : first_cluster, clusters, error))
    return false;
  raw.assign(clusters.size() * v.cluster_bytes, 0);
  for (size_t i = 0; i < clusters.size(); ++i) {
    uint64_t off = v.cluster_offset(clusters[i]);
    if (!v.read_at(off, raw.data() + i * v.cluster_bytes, v.cluster_bytes,
                   error))
      return false;
    for (uint32_t j = 0; j + 32 <= v.cluster_bytes; j += 32)
      offsets.push_back(off + j);
  }
  return true;
}

inline std::string decode_short_name(const uint8_t* e) {
  std::string name, ext;
  for (int i = 0; i < 8; ++i) {
    char c = static_cast<char>(e[i]);
    if (i == 0 && e[0] == 0x05) c = static_cast<char>(0xE5);
    if (c != ' ') name += c;
  }
  for (int i = 8; i < 11; ++i)
    if (e[i] != ' ') ext += static_cast<char>(e[i]);
  // NT lowercase flags (byte 12): 0x08 = name, 0x10 = extension.
  if (e[12] & 0x08)
    for (char& c : name)
      if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
  if (e[12] & 0x10)
    for (char& c : ext)
      if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
  return ext.empty() ? name : name + "." + ext;
}

// Finds `component` (one path element) in a directory. LFN entries are
// honoured only when their sequence and checksum check out; otherwise
// the 8.3 name decides. Matching is ASCII case-insensitive, like FAT.
inline bool find_in_directory(Volume& v, bool root, uint32_t first_cluster,
                              const std::string& component, DirEntry& out,
                              std::string& error) {
  std::vector<uint8_t> raw;
  std::vector<uint64_t> offsets;
  if (!read_directory(v, root, first_cluster, raw, offsets, error))
    return false;
  const std::string want = upper_ascii(component);
  // Pending LFN pieces, keyed by sequence number, reset on any
  // non-LFN entry.
  std::vector<std::string> lfn_parts;
  uint8_t lfn_sum = 0;
  bool lfn_ok = false;
  int lfn_expect = 0;
  for (size_t idx = 0; idx < offsets.size(); ++idx) {
    const uint8_t* e = raw.data() + idx * 32;
    if (e[0] == 0x00) break;  // no entries beyond this point
    if (e[0] == 0xE5) {       // deleted
      lfn_ok = false;
      lfn_parts.clear();
      continue;
    }
    uint8_t attr = e[11];
    if (attr == 0x0F) {  // LFN entry
      int seq = e[0] & 0x1F;
      bool last = (e[0] & 0x40) != 0;
      if (seq == 0 || seq > 20) {
        lfn_ok = false;
        lfn_parts.clear();
        continue;
      }
      if (last) {
        lfn_parts.assign(static_cast<size_t>(seq), "");
        lfn_sum = e[13];
        lfn_expect = seq;
        lfn_ok = true;
      }
      if (!lfn_ok || seq != lfn_expect || e[13] != lfn_sum) {
        lfn_ok = false;
        lfn_parts.clear();
        continue;
      }
      std::string part;
      static const int kPos[13] = {1, 3, 5, 7, 9, 14, 16,
                                   18, 20, 22, 24, 28, 30};
      for (int pos : kPos) {
        uint16_t ch = le16(e + pos);
        if (ch == 0x0000 || ch == 0xFFFF) break;
        if (ch < 0x80) {
          part += static_cast<char>(ch);
        } else if (ch < 0x800) {
          part += static_cast<char>(0xC0 | (ch >> 6));
          part += static_cast<char>(0x80 | (ch & 0x3F));
        } else {
          part += static_cast<char>(0xE0 | (ch >> 12));
          part += static_cast<char>(0x80 | ((ch >> 6) & 0x3F));
          part += static_cast<char>(0x80 | (ch & 0x3F));
        }
      }
      lfn_parts[static_cast<size_t>(seq - 1)] = part;
      --lfn_expect;
      continue;
    }
    std::string lfn;
    if (lfn_ok && lfn_expect == 0 && lfn_checksum(e) == lfn_sum)
      for (const auto& p : lfn_parts) lfn += p;
    lfn_ok = false;
    lfn_parts.clear();
    if (attr & 0x08) continue;  // volume label
    std::string short_name = decode_short_name(e);
    if (upper_ascii(short_name) != want && upper_ascii(lfn) != want)
      continue;
    out.entry_offset = offsets[idx];
    out.attr = attr;
    out.first_cluster =
        (static_cast<uint32_t>(le16(e + 20)) << 16) | le16(e + 26);
    out.size = le32(e + 28);
    out.short_name = short_name;
    out.name = lfn.empty() ? short_name : lfn;
    return true;
  }
  error = "not found in the ESP: " + component;
  return false;
}

inline std::vector<std::string> split_path(const std::string& path) {
  std::vector<std::string> parts;
  size_t begin = 0;
  while (begin < path.size()) {
    size_t slash = path.find('/', begin);
    std::string part = path.substr(
        begin, slash == std::string::npos ? slash : slash - begin);
    if (!part.empty() && part != ".") parts.push_back(part);
    if (slash == std::string::npos) break;
    begin = slash + 1;
  }
  return parts;
}

inline bool locate(Volume& v, const std::string& path, DirEntry& out,
                   std::string& error) {
  std::vector<std::string> parts = split_path(path);
  if (parts.empty()) {
    error = "empty ESP path";
    return false;
  }
  bool root = true;
  uint32_t dir_cluster = 0;
  for (size_t i = 0; i < parts.size(); ++i) {
    DirEntry entry;
    if (!find_in_directory(v, root, dir_cluster, parts[i], entry, error)) {
      error = path + " " + error;
      return false;
    }
    bool last = i + 1 == parts.size();
    if (!last) {
      if (!(entry.attr & 0x10)) {
        error = path + ": " + parts[i] + " is not a directory in the ESP";
        return false;
      }
      if (!v.valid_cluster(entry.first_cluster)) {
        error = "corrupt ESP: directory " + parts[i] +
                " has an invalid first cluster";
        return false;
      }
      root = false;
      dir_cluster = entry.first_cluster;
    } else {
      if (entry.attr & 0x10) {
        error = path + " is a directory in the ESP, not a file";
        return false;
      }
      out = entry;
      return true;
    }
  }
  error = "empty ESP path";
  return false;
}

}  // namespace fat_esp_detail

// Reads an existing file (e.g. "EFI/OC/config.plist") from the FAT
// volume at `esp_offset` in the raw image. `out` receives the exact
// bytes. Any structural problem is an explicit error.
inline bool fat_esp_read_file(const std::filesystem::path& image,
                              uint64_t esp_offset, const std::string& path,
                              std::string& out, std::string& error) {
  using namespace fat_esp_detail;
  Volume v;
  if (!open_volume(image, esp_offset, false, v, error)) return false;
  DirEntry entry;
  if (!locate(v, path, entry, error)) {
    error = "could not read " + path + " from ESP: " + error;
    return false;
  }
  out.clear();
  if (entry.size == 0) {
    if (entry.first_cluster != 0) {
      std::vector<uint32_t> clusters;
      if (!v.chain(entry.first_cluster, clusters, error)) return false;
    }
    return true;
  }
  if (!v.valid_cluster(entry.first_cluster)) {
    error = "corrupt ESP: " + path + " has an invalid first cluster";
    return false;
  }
  std::vector<uint32_t> clusters;
  if (!v.chain(entry.first_cluster, clusters, error)) return false;
  uint64_t capacity =
      static_cast<uint64_t>(clusters.size()) * v.cluster_bytes;
  if (entry.size > capacity) {
    error = "corrupt ESP: " + path +
            " is larger than its cluster chain";
    return false;
  }
  out.resize(entry.size);
  uint64_t done = 0;
  std::vector<uint8_t> buf(v.cluster_bytes);
  for (uint32_t c : clusters) {
    if (done >= entry.size) break;
    if (!v.read_at(v.cluster_offset(c), buf.data(), buf.size(), error))
      return false;
    size_t take = static_cast<size_t>(
        std::min<uint64_t>(v.cluster_bytes, entry.size - done));
    std::memcpy(&out[static_cast<size_t>(done)], buf.data(), take);
    done += take;
  }
  return true;
}

// Replaces an existing file's contents, reallocating its cluster
// chain when the size changes: old clusters are reused first, extra
// clusters come from the free pool, surplus clusters are freed, every
// maintained FAT copy is updated, and the directory entry's first
// cluster + size are rewritten. Refuses (leaving the image byte-for-
// byte unchanged) when the volume is structurally unexpected or the
// free space is insufficient. The result is re-read and compared
// before success is reported.
inline bool fat_esp_write_file(const std::filesystem::path& image,
                               uint64_t esp_offset, const std::string& path,
                               const std::string& data,
                               std::string& error) {
  using namespace fat_esp_detail;
  if (data.size() > 0xFFFFFFFFull) {
    error = path + " is too large for a FAT file";
    return false;
  }
  Volume v;
  if (!open_volume(image, esp_offset, true, v, error)) return false;
  DirEntry entry;
  if (!locate(v, path, entry, error)) {
    error = "could not write " + path + " into ESP: " + error;
    return false;
  }
  // Validate the existing chain before changing anything.
  std::vector<uint32_t> old_chain;
  if (entry.first_cluster != 0) {
    if (!v.chain(entry.first_cluster, old_chain, error)) return false;
  } else if (entry.size != 0) {
    error = "corrupt ESP: " + path + " has a size but no cluster chain";
    return false;
  }
  if (entry.size >
      static_cast<uint64_t>(old_chain.size()) * v.cluster_bytes) {
    error = "corrupt ESP: " + path + " is larger than its cluster chain";
    return false;
  }
  uint64_t needed = data.empty()
                        ? 0
                        : (data.size() + v.cluster_bytes - 1) /
                              v.cluster_bytes;
  if (needed > v.cluster_count) {
    error = "not enough free space in the ESP for " + path;
    return false;
  }
  // Plan the new chain: reuse the old one, then allocate free
  // clusters. Nothing is written until the plan fits.
  std::vector<uint32_t> new_chain;
  for (uint64_t i = 0; i < needed && i < old_chain.size(); ++i)
    new_chain.push_back(old_chain[static_cast<size_t>(i)]);
  if (needed > new_chain.size()) {
    std::unordered_set<uint32_t> old_set(old_chain.begin(), old_chain.end());
    for (uint32_t c = 2;
         c < v.cluster_count + 2 && new_chain.size() < needed; ++c) {
      if (v.fat_get(c) == 0 && !old_set.count(c)) new_chain.push_back(c);
    }
    if (new_chain.size() < needed) {
      error = "not enough free space in the ESP for " + path;
      return false;
    }
  }
  std::unordered_set<uint32_t> new_set(new_chain.begin(), new_chain.end());
  std::vector<uint32_t> freed;
  for (uint32_t c : old_chain)
    if (!new_set.count(c)) freed.push_back(c);
  int64_t free_delta = static_cast<int64_t>(freed.size()) -
                       static_cast<int64_t>(needed > old_chain.size()
                                                ? needed - old_chain.size()
                                                : 0);

  // 1. File data (zero-padded tail cluster, so no stale bytes of the
  //    previous contents leak past the new size).
  std::vector<uint8_t> buf(v.cluster_bytes);
  for (size_t i = 0; i < new_chain.size(); ++i) {
    std::fill(buf.begin(), buf.end(), 0);
    uint64_t begin = static_cast<uint64_t>(i) * v.cluster_bytes;
    size_t take = static_cast<size_t>(
        std::min<uint64_t>(v.cluster_bytes, data.size() - begin));
    std::memcpy(buf.data(), data.data() + begin, take);
    if (!v.write_at(v.cluster_offset(new_chain[i]), buf.data(), buf.size(),
                    error))
      return false;
  }
  // 2. FAT: link the new chain, free the surplus, write every
  //    maintained copy.
  for (size_t i = 0; i < new_chain.size(); ++i)
    v.fat_set(new_chain[i],
              i + 1 < new_chain.size() ? new_chain[i + 1] : v.eoc_value());
  for (uint32_t c : freed) v.fat_set(c, 0);
  for (uint32_t i = 0; i < v.num_fats; ++i) {
    if (!v.fat_mirrored && i != v.active_fat) continue;
    if (!v.write_at(v.esp_offset + v.fat_offset +
                        static_cast<uint64_t>(i) * v.fat_bytes,
                    v.fat.data(), v.fat.size(), error))
      return false;
  }
  // 3. Directory entry: first cluster + size, everything else kept.
  std::vector<uint8_t> raw_entry(32);
  if (!v.read_at(entry.entry_offset, raw_entry.data(), raw_entry.size(),
                 error))
    return false;
  uint32_t first = new_chain.empty() ? 0 : new_chain[0];
  put16(raw_entry.data() + 20, static_cast<uint16_t>(first >> 16));
  put16(raw_entry.data() + 26, static_cast<uint16_t>(first & 0xFFFF));
  put32(raw_entry.data() + 28, static_cast<uint32_t>(data.size()));
  if (!v.write_at(entry.entry_offset, raw_entry.data(), raw_entry.size(),
                  error))
    return false;
  // 4. FAT32 FSInfo free-cluster count, when it carries a known value.
  if (v.fat_type == 32 && v.fsinfo_sector != 0 && free_delta != 0) {
    std::vector<uint8_t> info(v.bytes_per_sector);
    uint64_t off = v.esp_offset +
                   static_cast<uint64_t>(v.fsinfo_sector) *
                       v.bytes_per_sector;
    if (v.read_at(off, info.data(), info.size(), error) &&
        le32(info.data()) == 0x41615252u &&
        le32(info.data() + 484) == 0x61417272u &&
        info[510] == 0x55 && info[511] == 0xAA) {
      uint32_t free_count = le32(info.data() + 488);
      if (free_count != 0xFFFFFFFFu) {
        int64_t updated = static_cast<int64_t>(free_count) + free_delta;
        put32(info.data() + 488,
              updated < 0 ? 0xFFFFFFFFu
                          : static_cast<uint32_t>(updated));
        uint32_t next_free = le32(info.data() + 492);
        if (next_free != 0xFFFFFFFFu &&
            (!v.valid_cluster(next_free) || v.fat_get(next_free) != 0)) {
          uint32_t hint = 0xFFFFFFFFu;
          for (uint32_t c = 2; c < v.cluster_count + 2; ++c)
            if (v.fat_get(c) == 0) {
              hint = c;
              break;
            }
          put32(info.data() + 492, hint);
        }
        if (!v.write_at(off, info.data(), info.size(), error))
          return false;
      }
    }
    error.clear();  // a missing/stale FSInfo is not a write failure
  }
  v.io.flush();
  if (!v.io) {
    error = "could not flush the ESP write to the disk image";
    return false;
  }
  v.io.close();
  // Re-read through a fresh open: the bytes on disk must be the bytes
  // requested, with mirrored FATs still in agreement.
  std::string back;
  if (!fat_esp_read_file(image, esp_offset, path, back, error))
    return false;
  if (back != data) {
    error = "ESP re-read verification failed for " + path;
    return false;
  }
  return true;
}

}  // namespace lsm::runtime
