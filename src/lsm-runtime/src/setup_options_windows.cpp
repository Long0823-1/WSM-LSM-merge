#include "lsm/setup_options.hpp"

// Windows storage inspection for the setup assistant. The Linux
// implementation lives in setup_options_linux.cpp; this file provides
// the same inspect_storage_path/storage_info_json contract with
// Windows semantics (drive letters / UNC, NTFS etc., no tmpfs).

#include <windows.h>

#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <random>
#include <sstream>

namespace lsm::runtime {
namespace fs = std::filesystem;
namespace {

std::string json_str(const std::string& s) {
  std::string out = "\"";
  for (unsigned char c : s) {
    switch (c) {
      case '"': out += "\\\""; break;
      case '\\': out += "\\\\"; break;
      case '\n': out += "\\n"; break;
      case '\r': out += "\\r"; break;
      case '\t': out += "\\t"; break;
      default:
        if (c < 0x20) {
          char buf[8];
          std::snprintf(buf, sizeof buf, "\\u%04x", c);
          out += buf;
        } else {
          out += static_cast<char>(c);
        }
    }
  }
  out += '"';
  return out;
}
const char* json_bool(bool v) { return v ? "true" : "false"; }

bool expand_home(const std::string& path, std::string& out,
                 std::string& error) {
  if (path.empty()) {
    error = "storage path is empty";
    return false;
  }
  if (path[0] != '~') {
    out = path;
    return true;
  }
  if (path.size() > 1 && path[1] != '/' && path[1] != '\\') {
    error = "~user storage paths are not supported: " + path;
    return false;
  }
  const char* home = std::getenv("USERPROFILE");
  if (!home || !*home) {
    error = "USERPROFILE is not set";
    return false;
  }
  out = std::string(home) + path.substr(1);
  return true;
}

bool has_lsm_data(const fs::path& root) {
  std::error_code ec;
  return fs::is_directory(root / "runtime" / "reims-ctl", ec) ||
         fs::is_directory(root / "runtime" / "config", ec);
}

bool has_vm_under(const fs::path& root) {
  std::error_code ec;
  const fs::path vms = root / "runtime" / "reims-ctl" / "vms";
  if (!fs::is_directory(vms, ec)) return false;
  for (const auto& entry : fs::directory_iterator(vms, ec)) {
    if (!entry.is_directory(ec)) continue;
    if (fs::is_regular_file(entry.path() / "vm.toml", ec) ||
        fs::is_regular_file(entry.path() / "disk.qcow2", ec))
      return true;
  }
  return false;
}

bool probe_writable(const fs::path& dir, std::string& why) {
  std::random_device rd;
  for (int attempt = 0; attempt < 8; ++attempt) {
    std::ostringstream name;
    name << ".lsm-storage-probe-" << GetCurrentProcessId() << "-"
         << rd() << ".tmp";
    const fs::path probe = dir / name.str();
    std::error_code ec;
    if (fs::exists(probe, ec)) continue;
    {
      std::ofstream f(probe, std::ios::binary | std::ios::trunc);
      if (!f) {
        why = "could not create a test file";
        return false;
      }
      f << "lsm\n";
      if (!f) {
        why = "could not write a test file";
        fs::remove(probe, ec);
        return false;
      }
    }
    fs::remove(probe, ec);
    return true;
  }
  why = "could not pick a free test file name";
  return false;
}

void fill_filesystem_info(const fs::path& probe, StorageInfo& out) {
  std::error_code ec;
  const fs::path abs = fs::absolute(probe, ec);
  std::wstring root = abs.root_name().wstring();
  if (!root.empty() && root.rfind(L"\\\\", 0) != 0) root += L"\\";
  if (root.empty()) root = abs.wstring();
  wchar_t fs_name[MAX_PATH + 1] = {};
  if (GetVolumeInformationW(root.c_str(), nullptr, 0, nullptr, nullptr,
                            nullptr, fs_name, MAX_PATH)) {
    const int len = WideCharToMultiByte(CP_UTF8, 0, fs_name, -1, nullptr, 0,
                                        nullptr, nullptr);
    if (len > 1) {
      std::string name(static_cast<size_t>(len - 1), '\0');
      WideCharToMultiByte(CP_UTF8, 0, fs_name, -1, name.data(), len, nullptr,
                          nullptr);
      out.filesystem_type = name;
    }
  }
  out.is_tmpfs = false;  // Windows has no tmpfs; RAM disks report their FS.
  const UINT drive_type = GetDriveTypeW(root.c_str());
  if (drive_type == DRIVE_REMOTE) {
    out.warning =
        "This storage location is on a network drive. VM disk "
        "performance and file locking over the network are usually "
        "poor; choose a folder on a local disk instead.";
  } else if (drive_type == DRIVE_REMOVABLE) {
    out.warning =
        "This storage location is on removable media. Make sure it "
        "stays attached and is fast enough for a macOS VM disk.";
  }
  if (!out.filesystem_type.empty() &&
      out.filesystem_type != "NTFS" && out.filesystem_type != "ReFS" &&
      out.warning.empty()) {
    out.warning = "This storage location uses " + out.filesystem_type +
                  "; NTFS is recommended for large VM disk images "
                  "(FAT32 cannot hold files over 4 GB).";
  }
}

}  // namespace

bool inspect_storage_path(const std::string& path, StorageInfo& out,
                          std::string& error) {
  out = StorageInfo{};
  std::string expanded;
  if (!expand_home(path, expanded, error)) {
    out.error = error;
    return false;
  }
  fs::path candidate = fs::u8path(expanded).lexically_normal();
  if (!candidate.is_absolute()) {
    error = "storage path must be absolute: " + path;
    out.error = error;
    return false;
  }
  const auto u8 = candidate.u8string();
  out.path.assign(reinterpret_cast<const char*>(u8.data()), u8.size());
  std::error_code ec;
  const auto status = fs::status(candidate, ec);
  out.exists = fs::exists(status);
  if (!out.exists && fs::is_symlink(fs::symlink_status(candidate, ec))) {
    error = "storage path is a broken link: " + out.path;
    out.exists = true;
    out.error = error;
    return false;
  }
  if (out.exists && !fs::is_directory(status)) {
    error = "storage path exists and is not a directory: " + out.path;
    out.error = error;
    return false;
  }
  fs::path probe = candidate;
  while (!fs::is_directory(probe, ec)) {
    if (!probe.has_parent_path() || probe.parent_path() == probe) {
      error = "no existing parent directory for storage path: " + out.path;
      out.error = error;
      return false;
    }
    probe = probe.parent_path();
  }
  std::string why;
  out.writable = probe_writable(probe, why);
  if (!out.writable) {
    const auto pu8 = probe.u8string();
    out.error = "storage path is not writable (" +
                std::string(reinterpret_cast<const char*>(pu8.data()),
                            pu8.size()) +
                "): " + why;
  }
  const auto space = fs::space(probe, ec);
  if (!ec) {
    out.free_bytes = space.available;
    out.total_bytes = space.capacity;
  } else if (out.error.empty()) {
    out.error = "could not read free space: " + ec.message();
  }
  fill_filesystem_info(probe, out);
  out.has_vm = has_vm_under(candidate) ||
               has_vm_under(candidate / "LSM-Runtime");
  out.has_existing_data = has_lsm_data(candidate) ||
                          has_lsm_data(candidate / "LSM-Runtime");
  error.clear();
  return true;
}

std::string storage_info_json(const StorageInfo& info) {
  return "{\"path\":" + json_str(info.path) +
         ",\"exists\":" + json_bool(info.exists) +
         ",\"writable\":" + json_bool(info.writable) +
         ",\"has_existing_data\":" + json_bool(info.has_existing_data) +
         ",\"has_vm\":" + json_bool(info.has_vm) +
         ",\"free_bytes\":" + std::to_string(info.free_bytes) +
         ",\"total_bytes\":" + std::to_string(info.total_bytes) +
         ",\"filesystem_type\":" + json_str(info.filesystem_type) +
         ",\"is_tmpfs\":" + json_bool(info.is_tmpfs) +
         ",\"warning\":" + json_str(info.warning) +
         ",\"error\":" + json_str(info.error) + "}";
}

}  // namespace lsm::runtime
