// Setup options backend (Linux): storage root inspection and
// preparation. The csr profile / temporary-CSR SIP state layer is
// shared with Windows in setup_options_sip.cpp.
#include "lsm/setup_options.hpp"

#include "lsm/smbios.hpp"
#include "setup_options_internal.hpp"

#include <algorithm>
#include <cerrno>
#include <cctype>
#include <cstdio>
#include <ctime>
#include <cstdlib>
#include <cstring>
#include <fcntl.h>
#include <filesystem>
#include <fstream>
#include <map>
#include <set>
#include <sstream>
#include <sys/stat.h>
#include <sys/wait.h>
#include <sys/statvfs.h>
#include <sys/vfs.h>
#include <unistd.h>
#include <vector>

namespace fs = std::filesystem;
namespace lsm::runtime {
using setup_detail::expand_home;
using setup_detail::json_bool;
using setup_detail::json_str;
using setup_detail::same_path;

namespace {
// Prove writability by creating and removing a real temporary file.
bool probe_writable(const fs::path& dir, std::string& why) {
  std::string tmpl = (dir / ".lsm-write-test-XXXXXX").string();
  std::vector<char> buf(tmpl.begin(), tmpl.end());
  buf.push_back('\0');
  int fd = ::mkstemp(buf.data());
  if (fd < 0) {
    why = std::strerror(errno);
    return false;
  }
  bool ok = ::write(fd, "lsm", 3) == 3;
  if (!ok) why = std::strerror(errno);
  ::close(fd);
  ::unlink(buf.data());
  return ok;
}

bool has_vm_under(const fs::path& root) {
  std::error_code ec;
  fs::path vms = root / "runtime" / "reims-ctl" / "vms";
  for (auto& entry : fs::directory_iterator(vms, ec)) {
    if (!entry.is_directory(ec)) continue;
    if (fs::exists(entry.path() / "disk.qcow2", ec) ||
        fs::exists(entry.path() / "opencore.qcow2", ec))
      return true;
  }
  return fs::exists(root / "disk.qcow2", ec);
}

bool has_lsm_data(const fs::path& root) {
  std::error_code ec;
  const fs::path markers[] = {
      root / "runtime" / "reims-ctl" / "vms",
      root / "runtime" / "reims-ctl" / "qemu",
      root / "runtime" / "reims-ctl" / "prebuilt",
      root / "runtime" / "reims-ctl" / "installers",
      root / "runtime" / "config",
      root / "cache" / "cargo" / "bin" / "reims-ctl",
  };
  for (auto& marker : markers)
    if (fs::exists(marker, ec)) return true;
  return has_vm_under(root);
}

}  // namespace

namespace {
// Filesystem type name from statfs magic; tmpfs/ramfs are RAM-backed and
// must be warned about as VM storage (small, volatile, reboot-wiped).
void fill_filesystem_info(const fs::path& probe, StorageInfo& out) {
  struct statfs sfs {};
  if (::statfs(probe.c_str(), &sfs) != 0) return;
  switch (static_cast<unsigned long>(sfs.f_type)) {
    case 0x01021994UL: out.filesystem_type = "tmpfs"; break;
    case 0x858458f6UL: out.filesystem_type = "ramfs"; break;
    case 0xEF53UL: out.filesystem_type = "ext2/3/4"; break;
    case 0x9123683EUL: out.filesystem_type = "btrfs"; break;
    case 0x58465342UL: out.filesystem_type = "xfs"; break;
    case 0x2fc12fc1UL: out.filesystem_type = "zfs"; break;
    case 0xF2F52010UL: out.filesystem_type = "f2fs"; break;
    case 0x794c7630UL: out.filesystem_type = "overlayfs"; break;
    default: {
      char buf[32];
      std::snprintf(buf, sizeof buf, "0x%lx",
                    static_cast<unsigned long>(sfs.f_type));
      out.filesystem_type = buf;
    }
  }
  out.is_tmpfs = out.filesystem_type == "tmpfs" ||
                 out.filesystem_type == "ramfs";
  if (out.is_tmpfs)
    out.warning =
        "This storage location is on " + out.filesystem_type +
        " (RAM-backed, e.g. /tmp): it is usually far too small for a "
        "macOS VM and its contents vanish on reboot. Choose a folder on "
        "a real disk instead.";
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
  fs::path candidate = fs::path(expanded).lexically_normal();
  if (!candidate.is_absolute()) {
    error = "storage path must be absolute: " + path;
    out.error = error;
    return false;
  }
  out.path = candidate.string();
  std::error_code ec;
  auto status = fs::status(candidate, ec);
  out.exists = fs::exists(status);
  if (!out.exists && fs::is_symlink(fs::symlink_status(candidate, ec))) {
    error = "storage path is a broken symlink: " + out.path;
    out.exists = true;
    out.error = error;
    return false;
  }
  if (out.exists && !fs::is_directory(status)) {
    error = "storage path exists and is not a directory: " + out.path;
    out.error = error;
    return false;
  }
  // For a path that does not exist yet, inspect the nearest existing
  // ancestor: that is where creation would have to succeed.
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
  if (!out.writable)
    out.error = "storage path is not writable (" + probe.string() +
                "): " + why;
  struct statvfs vfs {};
  if (::statvfs(probe.c_str(), &vfs) == 0) {
    auto bytes = [](uint64_t blocks, uint64_t size) {
      __int128 total = static_cast<__int128>(blocks) * size;
      return total > UINT64_MAX ? UINT64_MAX
                                 : static_cast<uint64_t>(total);
    };
    out.free_bytes = bytes(vfs.f_bavail, vfs.f_frsize);
    out.total_bytes = bytes(vfs.f_blocks, vfs.f_frsize);
  } else if (out.error.empty()) {
    out.error = std::string("could not stat filesystem: ") +
                std::strerror(errno);
  }
  fill_filesystem_info(probe, out);
  out.has_vm = has_vm_under(candidate) ||
               has_vm_under(candidate / "LSM-Runtime");
  out.has_existing_data = has_lsm_data(candidate) ||
                          has_lsm_data(candidate / "LSM-Runtime");
  error.clear();
  return true;
}

bool carry_reims_runtime_assets(const std::string& source_root,
                                const std::string& dest_root,
                                std::string& error) {
  error.clear();
  if (source_root.empty() || dest_root.empty()) return true;
  std::string source_expanded, dest_expanded, ignored;
  if (!expand_home(source_root, source_expanded, ignored) ||
      !expand_home(dest_root, dest_expanded, ignored))
    return true;
  if (same_path(source_expanded, dest_expanded)) return true;
  fs::path source = fs::path(source_expanded).lexically_normal();
  fs::path dest = fs::path(dest_expanded).lexically_normal();
  std::error_code ec;
  if (!fs::is_directory(source, ec)) return true;
  const fs::path assets[] = {
      fs::path("runtime/reims-ctl/qemu"),
      fs::path("runtime/reims-ctl/prebuilt"),
      fs::path("runtime/reims-ctl/installers"),
      fs::path("runtime/reims-ctl/ambrosia"),
      fs::path("runtime/reims-ctl/install.toml"),
      fs::path("runtime/reims-ctl/bin/reims-ctl"),
      fs::path("cache/cargo/bin/reims-ctl"),
      fs::path("cache/cargo/bin/reims-util"),
      fs::path("cache/cargo/bin/reims-restore"),
      fs::path("bin/reims-ctl"),
  };
  for (auto& rel : assets) {
    fs::path from = source / rel;
    fs::path to = dest / rel;
    if (!fs::exists(fs::symlink_status(from, ec))) continue;
    if (fs::exists(fs::symlink_status(to, ec))) {
      // A dangling link is a broken import, not user data: replace it.
      if (fs::is_symlink(to, ec) && !fs::exists(to, ec)) fs::remove(to, ec);
      else continue;
    }
    // Link to the canonical target so a source asset that is itself a
    // symlink does not become a dangling link if the source root moves.
    fs::path target = fs::weakly_canonical(fs::absolute(from, ec), ec);
    if (ec) target = from;
    fs::create_directories(to.parent_path(), ec);
    if (fs::is_directory(target, ec))
      fs::create_directory_symlink(target, to, ec);
    else
      fs::create_symlink(target, to, ec);
    if (ec) {
      error = "could not link " + from.string() +
              " into the destination LSM root: " + ec.message();
      return false;
    }
  }
  return true;
}

namespace {
bool executable_file(const fs::path& p) {
  std::error_code ec;
  return fs::is_regular_file(p, ec) && ::access(p.c_str(), X_OK) == 0;
}
fs::path expanded_path(const std::string& path) {
  std::string expanded, ignored;
  if (!expand_home(path, expanded, ignored)) expanded = path;
  return fs::path(expanded).lexically_normal();
}
void add_candidate(std::vector<fs::path>& out, std::set<std::string>& seen,
                   const fs::path& p) {
  if (p.empty()) return;
  std::error_code ec;
  fs::path n = fs::weakly_canonical(p, ec);
  if (seen.insert(n.string()).second) out.push_back(n);
}
void add_child_candidates(std::vector<fs::path>& out,
                          std::set<std::string>& seen, const fs::path& base) {
  std::error_code ec;
  for (auto& e : fs::directory_iterator(base, ec))
    if (e.is_directory(ec)) add_candidate(out, seen, e.path());
}
bool link_missing_child(const fs::path& from, const fs::path& to,
                        std::string& error) {
  std::error_code ec;
  if (!fs::exists(from, ec)) return true;
  if (fs::exists(fs::symlink_status(to, ec))) {
    if (fs::is_symlink(to, ec) && !fs::exists(to, ec)) fs::remove(to, ec);
    else return true;
  }
  fs::create_directories(to.parent_path(), ec);
  fs::path target = fs::weakly_canonical(fs::absolute(from, ec), ec);
  if (ec) target = from;
  if (fs::is_directory(target, ec))
    fs::create_directory_symlink(target, to, ec);
  else
    fs::create_symlink(target, to, ec);
  if (ec) {
    error = "could not link " + from.string() + " to " + to.string() +
            ": " + ec.message();
    return false;
  }
  return true;
}
bool complete_incomplete_assets(const fs::path& source, const fs::path& dest,
                                std::string& error) {
  // Destination qemu/prebuilt/ambrosia may exist as empty or partial
  // directories from a broken import; fill only the missing children.
  const fs::path children[] = {
      fs::path("runtime/reims-ctl/qemu/current"),
      fs::path("runtime/reims-ctl/ambrosia/ambrosia-0.1.3.bin"),
  };
  for (auto& rel : children)
    if (!link_missing_child(source / rel, dest / rel, error)) return false;
  std::error_code ec;
  fs::path prebuilt = source / "runtime/reims-ctl/prebuilt";
  for (auto& e : fs::directory_iterator(prebuilt, ec)) {
    if (!link_missing_child(
            e.path(), dest / "runtime/reims-ctl/prebuilt" / e.path().filename(),
            error))
      return false;
  }
  return true;
}
fs::path exe_dir_path() {
  char buf[4096]{};
  ssize_t n = ::readlink("/proc/self/exe", buf, sizeof(buf) - 1);
  if (n <= 0) return fs::current_path();
  return fs::path(std::string(buf, static_cast<size_t>(n))).parent_path();
}
int run_install_reims(const fs::path& script, const fs::path& dest,
                      const std::function<void(const std::string&)>& progress,
                      std::string& output_tail) {
  int pipefd[2];
  if (::pipe(pipefd) != 0) return 127;
  pid_t pid = ::fork();
  if (pid < 0) {
    ::close(pipefd[0]);
    ::close(pipefd[1]);
    return 127;
  }
  if (pid == 0) {
    ::setenv("LSM_ROOT", dest.c_str(), 1);
    ::dup2(pipefd[1], STDOUT_FILENO);
    ::dup2(pipefd[1], STDERR_FILENO);
    int dn = ::open("/dev/null", O_RDONLY);
    if (dn >= 0) ::dup2(dn, STDIN_FILENO);
    ::close(pipefd[0]);
    ::close(pipefd[1]);
    ::execl("/bin/sh", "sh", script.c_str(), static_cast<char*>(nullptr));
    ::_exit(127);
  }
  ::close(pipefd[1]);
  std::string pending;
  char buf[4096];
  ssize_t n;
  while ((n = ::read(pipefd[0], buf, sizeof(buf))) > 0) {
    pending.append(buf, static_cast<size_t>(n));
    output_tail.append(buf, static_cast<size_t>(n));
    if (output_tail.size() > 8192)
      output_tail.erase(0, output_tail.size() - 8192);
    size_t pos;
    while ((pos = pending.find('\n')) != std::string::npos) {
      std::string line = pending.substr(0, pos);
      pending.erase(0, pos + 1);
      if (progress && !line.empty()) progress(line);
    }
  }
  ::close(pipefd[0]);
  int st = 0;
  ::waitpid(pid, &st, 0);
  return WIFEXITED(st) ? WEXITSTATUS(st) : 1;
}
std::string join_missing(const std::vector<std::string>& missing) {
  std::string out;
  for (size_t i = 0; i < missing.size(); ++i) {
    if (i) out += ", ";
    out += missing[i];
  }
  return out;
}
}  // namespace

namespace {
// reims-ctl finds VMs through a registry in its config dir
// ($XDG_CONFIG_HOME/reims-ctl/vms.toml, [[vm]] name/dir entries), not by
// scanning the vms folder. An imported VM folder alone is therefore
// invisible ("no VM named ...") until it is registered. LSM keeps the
// registry inside its root (xdg-config/) and registers every VM folder
// that holds a vm.toml, preserving existing entries.
bool register_reims_vms(const fs::path& dest) {
  std::error_code ec;
  fs::path vms = dest / "runtime/reims-ctl/vms";
  if (!fs::is_directory(vms, ec)) return true;
  fs::path registry = dest / "xdg-config/reims-ctl/vms.toml";
  std::string existing;
  {
    std::ifstream f(registry);
    existing.assign(std::istreambuf_iterator<char>(f),
                    std::istreambuf_iterator<char>());
  }
  auto esc = [](const std::string& s) {
    std::string o;
    for (char c : s) {
      if (c == '"' || c == '\\') o += '\\';
      o += c;
    }
    return o;
  };
  std::map<std::string, std::string> discovered;
  for (auto& e : fs::directory_iterator(vms, ec)) {
    if (!e.is_directory(ec) ||
        !fs::is_regular_file(e.path() / "vm.toml", ec))
      continue;
    // An empty installer = "" makes reims-ctl attach the VM folder as
    // an installer disk and QEMU exits; the key must be absent.
    {
      fs::path toml_path = e.path() / "vm.toml";
      std::ifstream in(toml_path);
      std::string text((std::istreambuf_iterator<char>(in)),
                       std::istreambuf_iterator<char>());
      std::string fixed;
      std::istringstream lines(text);
      std::string line;
      bool changed = false;
      while (std::getline(lines, line)) {
        std::string t = line;
        size_t a = t.find_first_not_of(" \t");
        if (a != std::string::npos) t = t.substr(a);
        if (t.rfind("installer", 0) == 0 &&
            (t.find("= \"\"") != std::string::npos ||
             t.find("=\"\"") != std::string::npos)) {
          changed = true;
          continue;
        }
        fixed += line + "\n";
      }
      if (changed) {
        std::ofstream out(toml_path, std::ios::trunc);
        out << fixed;
      }
    }
    std::string name = e.path().filename().string();
    fs::path dir = fs::weakly_canonical(fs::absolute(e.path(), ec), ec);
    discovered[name] = dir.string();
  }

  // Drop stale [[vm]] entries: a same-name entry pointing elsewhere (the
  // VM was moved/re-imported) makes reims-ctl report "no VM named ..."
  // or open the wrong folder, and entries for vanished folders under
  // this root are dead weight. Entries for other roots are preserved.
  auto quoted_value = [](const std::string& block, const std::string& key) {
    std::istringstream lines(block);
    std::string line;
    while (std::getline(lines, line)) {
      size_t a = line.find_first_not_of(" \t");
      if (a == std::string::npos) continue;
      std::string t = line.substr(a);
      if (t.rfind(key, 0) != 0) continue;
      size_t q1 = t.find('"');
      size_t q2 = q1 == std::string::npos ? q1 : t.find('"', q1 + 1);
      if (q1 != std::string::npos && q2 != std::string::npos)
        return t.substr(q1 + 1, q2 - q1 - 1);
    }
    return std::string();
  };
  std::string kept;
  std::set<std::string> registered;
  {
    std::istringstream lines(existing);
    std::string line, block;
    bool in_vm = false;
    auto flush = [&]() {
      if (block.empty()) return;
      if (!in_vm) {
        kept += block;
        block.clear();
        return;
      }
      std::string name = quoted_value(block, "name");
      std::string dir = quoted_value(block, "dir");
      auto found = discovered.find(name);
      bool stale = false;
      if (found != discovered.end() && dir != found->second) stale = true;
      std::string vms_prefix =
          fs::weakly_canonical(fs::absolute(vms, ec), ec).string() + "/";
      if (dir.rfind(vms_prefix, 0) == 0 &&
          (found == discovered.end() || dir != found->second))
        stale = true;
      if (!stale) {
        kept += block;
        if (found != discovered.end() && dir == found->second)
          registered.insert(name);
      }
      block.clear();
    };
    while (std::getline(lines, line)) {
      std::string t = line;
      size_t a = t.find_first_not_of(" \t");
      if (a != std::string::npos) t = t.substr(a);
      if (t == "[[vm]]") {
        flush();
        in_vm = true;
      } else if (!t.empty() && t.front() == '[') {
        flush();
        in_vm = false;
      }
      block += line + "\n";
    }
    flush();
  }
  std::string additions;
  for (auto& [name, dir] : discovered) {
    if (registered.count(name)) continue;
    additions += "[[vm]]\nname = \"" + esc(name) + "\"\ndir = \"" +
                 esc(dir) + "\"\n";
  }
  if (additions.empty() && kept == existing) return true;
  fs::create_directories(registry.parent_path(), ec);
  std::ofstream f(registry, std::ios::trunc);
  f << kept;
  if (!kept.empty() && kept.back() != '\n') f << "\n";
  f << additions;
  return static_cast<bool>(f);
}
}  // namespace

std::vector<std::string> missing_reims_runtime_assets(
    const std::string& root) {
  fs::path r = expanded_path(root);
  std::vector<std::string> missing;
  if (!executable_file(r / "cache/cargo/bin/reims-ctl") &&
      !executable_file(r / "runtime/reims-ctl/bin/reims-ctl") &&
      !executable_file(r / "bin/reims-ctl"))
    missing.push_back("LSM runtime control");
  if (!executable_file(
          r / "runtime/reims-ctl/qemu/current/bin/qemu-system-x86_64"))
    missing.push_back("QEMU");
  std::error_code ec;
  if (!fs::is_directory(r / "runtime/reims-ctl/ambrosia", ec))
    missing.push_back("ambrosia firmware");
  if (!fs::is_regular_file(r / "runtime/reims-ctl/install.toml", ec))
    missing.push_back("runtime install record");
  return missing;
}

namespace {
int run_capture_simple(const std::vector<std::string>& argv,
                       const std::string& ld_library_path,
                       std::string& output) {
  int pipefd[2];
  if (::pipe(pipefd) != 0) return 127;
  pid_t pid = ::fork();
  if (pid < 0) {
    ::close(pipefd[0]);
    ::close(pipefd[1]);
    return 127;
  }
  if (pid == 0) {
    if (!ld_library_path.empty()) {
      std::string value = ld_library_path;
      if (const char* old = std::getenv("LD_LIBRARY_PATH"); old && *old)
        value += ":" + std::string(old);
      ::setenv("LD_LIBRARY_PATH", value.c_str(), 1);
    }
    ::dup2(pipefd[1], STDOUT_FILENO);
    ::dup2(pipefd[1], STDERR_FILENO);
    int dn = ::open("/dev/null", O_RDONLY);
    if (dn >= 0) ::dup2(dn, STDIN_FILENO);
    ::close(pipefd[0]);
    ::close(pipefd[1]);
    std::vector<char*> a;
    for (auto& s : argv) a.push_back(const_cast<char*>(s.c_str()));
    a.push_back(nullptr);
    ::execvp(a[0], a.data());
    ::_exit(127);
  }
  ::close(pipefd[1]);
  char buf[4096];
  ssize_t n;
  output.clear();
  while ((n = ::read(pipefd[0], buf, sizeof(buf))) > 0)
    output.append(buf, static_cast<size_t>(n));
  ::close(pipefd[0]);
  int st = 0;
  ::waitpid(pid, &st, 0);
  return WIFEXITED(st) ? WEXITSTATUS(st) : 1;
}

// QEMU may need host shared libraries (libspice-server, libslirp,
// libcacard on Arch) that are not installed system-wide. Supply them
// user-locally under <root>/deps instead of failing VM start.
bool ensure_qemu_shared_libs(
    const fs::path& dest,
    const std::function<void(const std::string&)>& progress,
    std::string& error) {
  fs::path qemu =
      dest / "runtime/reims-ctl/qemu/current/bin/qemu-system-x86_64";
  std::error_code ec;
  if (!fs::is_regular_file(qemu, ec)) return true;
  fs::path deps_lib = dest / "deps/usr/lib";
  std::string out;
  if (run_capture_simple({qemu.string(), "--version"}, deps_lib.string(),
                         out) == 0)
    return true;
  if (out.find("shared libraries") == std::string::npos) return true;
  auto report = [&progress](const std::string& line) {
    if (progress) progress(line);
  };
  report("Fetching QEMU host libraries missing on this machine: " + out);
  fs::path deps = dest / "deps";
  fs::create_directories(deps, ec);
  for (const char* pkg : {"spice", "libslirp", "libcacard"}) {
    fs::path archive = deps / (std::string(pkg) + ".pkg.tar.zst");
    std::string url = "https://archlinux.org/packages/extra/x86_64/" +
                      std::string(pkg) + "/download/";
    std::string dl_out;
    int rc = run_capture_simple(
        {"curl", "-fsSL", "-o", archive.string(), url}, "", dl_out);
    if (rc != 0) {
      error = "QEMU cannot start (" + out +
              ") and downloading the Arch package '" + pkg +
              "' failed: " + dl_out +
              " Install spice, libslirp and libcacard with your package "
              "manager, then try again.";
      return false;
    }
    rc = run_capture_simple({"tar", "-xf", archive.string(), "-C",
                             deps.string()},
                            "", dl_out);
    if (rc != 0) {
      error = "QEMU cannot start (" + out + ") and extracting '" + pkg +
              "' into " + deps.string() + " failed: " + dl_out;
      return false;
    }
    fs::remove(archive, ec);
  }
  out.clear();
  if (run_capture_simple({qemu.string(), "--version"}, deps_lib.string(),
                         out) != 0) {
    error = "QEMU still cannot start after supplying host libraries: " +
            out +
            " Install the missing libraries with your package manager, "
            "then try again.";
    return false;
  }
  report("Supplied QEMU host libraries in " + deps.string());
  return true;
}
}  // namespace

bool ensure_reims_runtime_assets(
    const std::string& dest_root, const std::string& preferred_source,
    const std::function<void(const std::string&)>& progress,
    RuntimeAssetsStatus& status, std::string& error) {
  status = {};
  error.clear();
  fs::path dest = expanded_path(dest_root);
  status.missing = missing_reims_runtime_assets(dest.string());
  register_reims_vms(dest);
  if (status.missing.empty() &&
      !ensure_qemu_shared_libs(dest, progress, error)) {
    status.detail = error;
    return false;
  }
  if (status.missing.empty()) {
    status.ready = true;
    status.detail = "LSM runtime assets are ready in " + dest.string();
    return true;
  }
  auto report = [&progress](const std::string& line) {
    if (progress) progress(line);
  };
  report("Repairing missing LSM runtime components: " +
         join_missing(status.missing));

  std::vector<fs::path> candidates;
  std::set<std::string> seen;
  if (!preferred_source.empty())
    add_candidate(candidates, seen, expanded_path(preferred_source));
  if (const char* env = std::getenv("LSM_RUNTIME_SOURCE_ROOT");
      env && *env)
    add_candidate(candidates, seen, expanded_path(env));
  // Sibling roots next to the destination (same scan as Windows).
  add_child_candidates(candidates, seen, dest.parent_path());
  if (const char* home = std::getenv("HOME"); home && *home) {
    fs::path h(home);
    add_candidate(candidates, seen, h / ".local/share/lsm");
    add_candidate(candidates, seen, h / ".local/share/wsm");
    add_child_candidates(candidates, seen, h);
    add_child_candidates(candidates, seen, h / "LSM");
    add_child_candidates(candidates, seen, h / ".local/share");
  }
  for (auto& source : candidates) {
    if (same_path(source.string(), dest.string())) continue;
    if (missing_reims_runtime_assets(source.string()).size() >=
        status.missing.size())
      continue;
    report("Carrying LSM runtime assets from " + source.string());
    std::string carry_error;
    if (!carry_reims_runtime_assets(source.string(), dest.string(),
                                    carry_error) ||
        !complete_incomplete_assets(source, dest, carry_error)) {
      report("Could not carry runtime assets from " + source.string() +
             ": " + carry_error);
      continue;
    }
    status.missing = missing_reims_runtime_assets(dest.string());
    if (status.missing.empty()) {
      register_reims_vms(dest);
      if (!ensure_qemu_shared_libs(dest, progress, error)) {
        status.detail = error;
        return false;
      }
      status.ready = true;
      status.source_root = source.string();
      status.detail = "Repaired LSM runtime components from " +
                      source.string();
      report(status.detail);
      return true;
    }
  }

  // Last resort: fetch/build the runtime into this root.
  // install-reims.sh is the pre-rename name; existing installs may
  // still carry only that copy, so it stays as a fallback.
  std::vector<fs::path> scripts;
  for (const char* name : {"install-lsm-runtime.sh", "install-reims.sh"}) {
    scripts.push_back(exe_dir_path() / "../share/lsm" / name);
    scripts.push_back(dest / "share/lsm" / name);
    if (const char* home = std::getenv("HOME"); home && *home) {
      scripts.push_back(fs::path(home) / ".local/share/lsm" / name);
      scripts.push_back(fs::path(home) /
                        ".local/share/lsm-src/packaging/linux" / name);
    }
    scripts.push_back(fs::current_path() / "packaging/linux" / name);
  }
  for (auto& script : scripts) {
    std::error_code ec;
    fs::path normalized = fs::weakly_canonical(script, ec);
    if (!fs::is_regular_file(normalized, ec)) continue;
    report("Fetching/building missing LSM runtime components with " +
           normalized.string() + " (this can take a while)");
    std::string tail;
    int rc = run_install_reims(normalized, dest, progress, tail);
    status.missing = missing_reims_runtime_assets(dest.string());
    if (rc == 0 && status.missing.empty()) {
      register_reims_vms(dest);
      if (!ensure_qemu_shared_libs(dest, progress, error)) {
        status.detail = error;
        return false;
      }
      status.ready = true;
      status.detail = "Fetched/built LSM runtime components into " +
                      dest.string();
      report(status.detail);
      return true;
    }
    error = "Could not repair missing LSM runtime components (" +
            join_missing(status.missing) + ") in " + dest.string() +
            ": install-lsm-runtime.sh exited with code " + std::to_string(rc) +
            (tail.empty() ? std::string()
                          : ". Last output: " + tail) +
            " Check network/build tools, then try again.";
    status.detail = error;
    return false;
  }
  error = "Missing LSM runtime components (" +
          join_missing(status.missing) + ") in " + dest.string() +
          ", and no other LSM root or install-lsm-runtime.sh was found to "
          "repair them from. Re-run the LSM one-line installer, then "
          "try again.";
  status.detail = error;
  return false;
}

bool prepare_storage_root(const std::string& selected,
                          const std::string& current_root,
                          std::string& new_root, StorageInfo& info,
                          std::string& error) {
  StorageInfo selected_info;
  if (!inspect_storage_path(selected, selected_info, error)) {
    info = selected_info;
    return false;
  }
  fs::path base(selected_info.path);
  std::error_code ec;
  fs::path root;
  if (fs::is_directory(base / "runtime", ec) ||
      base.filename() == "LSM-Runtime") {
    root = base;  // already an LSM root (or named as one)
  } else if (fs::is_directory(base / "LSM-Runtime" / "runtime", ec)) {
    root = base / "LSM-Runtime";  // reuse the root prepared earlier
  } else {
    root = base / "LSM-Runtime";
  }
  new_root = root.string();

  const fs::path dirs[] = {
      root / "runtime" / "reims-ctl" / "vms",
      root / "cache" / "cargo" / "bin",
      root / "runtime" / "config",
      root / "logs",
      root / "fs",
  };
  for (auto& dir : dirs) {
    fs::create_directories(dir, ec);
    if (!fs::is_directory(dir, ec)) {
      error = "could not create storage directory " + dir.string() +
              (ec ? ": " + ec.message() : " (a file is in the way)");
      inspect_storage_path(new_root, info, error);
      return false;
    }
  }

  // Carry the reims runtime assets over from the current root by
  // symlink, so moving storage does not force a re-download/rebuild.
  // Anything already present in the new root wins.
  if (!carry_reims_runtime_assets(current_root, new_root, error)) {
    std::string inspect_error;
    inspect_storage_path(new_root, info, inspect_error);
    return false;
  }
  if (!inspect_storage_path(new_root, info, error)) return false;
  if (!info.writable) {
    error = info.error.empty() ? "prepared storage root is not writable"
                                : info.error;
    return false;
  }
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
