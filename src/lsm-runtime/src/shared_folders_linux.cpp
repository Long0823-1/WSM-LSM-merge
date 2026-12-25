#include "lsm/shared_folders_linux.hpp"

#include <algorithm>
#include <cctype>
#include <filesystem>
#include <fstream>
#include <set>
#include <sstream>
#ifndef _WIN32
#include <sys/stat.h>
#endif

namespace lsm::runtime {
namespace fs = std::filesystem;

std::string shared_folder_encode(const std::string& value) {
  static const char* hex = "0123456789ABCDEF";
  std::string out;
  for (unsigned char c : value) {
    if (std::isalnum(c) || c == '.' || c == '-' || c == '_' || c == '/' ||
        c == '~')
      out += static_cast<char>(c);
    else {
      out += '%';
      out += hex[c >> 4];
      out += hex[c & 15];
    }
  }
  return out;
}

std::string shared_folder_decode(const std::string& value) {
  std::string out;
  for (size_t i = 0; i < value.size(); ++i) {
    if (value[i] == '%' && i + 2 < value.size() &&
        std::isxdigit(static_cast<unsigned char>(value[i + 1])) &&
        std::isxdigit(static_cast<unsigned char>(value[i + 2]))) {
      out += static_cast<char>(
          std::stoi(value.substr(i + 1, 2), nullptr, 16));
      i += 2;
    } else {
      out += value[i];
    }
  }
  return out;
}

std::string shared_folders_config_path(const std::string& root,
                                       const std::string& vm_name) {
  return (fs::path(root) / "runtime" / "config" /
          ("shared-folders-" + vm_name + ".conf"))
      .string();
}

std::string shared_folders_serialize(
    const std::vector<SharedFolder>& folders) {
  std::ostringstream out;
  out << "# WSM shared folders for this VM. Managed by VM Settings.\n";
  for (const auto& f : folders) {
    out << "folder id=" << shared_folder_encode(f.id)
        << " name=" << shared_folder_encode(f.name)
        << " path=" << shared_folder_encode(f.host_path)
        << " read_only=" << (f.read_only ? "1" : "0") << "\n";
  }
  return out.str();
}

std::vector<SharedFolder> shared_folders_parse(const std::string& text) {
  std::vector<SharedFolder> folders;
  std::set<std::string> ids;
  std::istringstream in(text);
  std::string line;
  while (std::getline(in, line)) {
    if (!line.empty() && line.back() == '\r') line.pop_back();
    if (line.rfind("folder ", 0) != 0) continue;
    SharedFolder f;
    std::istringstream fields(line.substr(7));
    std::string field;
    while (fields >> field) {
      auto eq = field.find('=');
      if (eq == std::string::npos) continue;
      std::string key = field.substr(0, eq);
      std::string value = shared_folder_decode(field.substr(eq + 1));
      if (key == "id") f.id = value;
      else if (key == "name") f.name = value;
      else if (key == "path") f.host_path = value;
      else if (key == "read_only") f.read_only = value == "1";
    }
    if (f.id.empty() || f.name.empty() || f.host_path.empty()) continue;
    if (f.name.find('/') != std::string::npos || f.name == "." ||
        f.name == ".." || f.name == "home")
      continue;
    if (!ids.insert(f.id).second) continue;
    std::error_code ec;
    f.exists = fs::is_directory(f.host_path, ec);
    folders.push_back(f);
  }
  return folders;
}

std::vector<SharedFolder> load_shared_folders(const std::string& root,
                                              const std::string& vm_name) {
  std::ifstream in(shared_folders_config_path(root, vm_name));
  if (!in) return {};
  std::string text((std::istreambuf_iterator<char>(in)),
                   std::istreambuf_iterator<char>());
  return shared_folders_parse(text);
}

bool save_shared_folders(const std::string& root, const std::string& vm_name,
                         const std::vector<SharedFolder>& folders,
                         std::string& error) {
  fs::path file = shared_folders_config_path(root, vm_name);
  std::error_code ec;
  fs::create_directories(file.parent_path(), ec);
  fs::path tmp = file;
  tmp += ".tmp-lsm";
  {
    std::ofstream out(tmp, std::ios::trunc);
    if (!out) {
      error = "could not write shared folder settings";
      return false;
    }
    out << shared_folders_serialize(folders);
    out.close();
    if (!out) {
      fs::remove(tmp, ec);
      error = "could not write shared folder settings";
      return false;
    }
  }
#ifndef _WIN32
  ::chmod(tmp.c_str(), 0600);
#endif
  fs::rename(tmp, file, ec);
  if (ec) {
    fs::remove(tmp, ec);
    error = "could not save shared folder settings";
    return false;
  }
  return true;
}

bool validate_shared_folder_path(const std::string& root,
                                 const std::string& path,
                                 std::string& canonical, std::string& error) {
  if (path.empty() || !fs::path(path).is_absolute()) {
    error = "Choose an absolute folder path.";
    return false;
  }
  std::error_code ec;
  fs::path canon = fs::canonical(path, ec);
  if (ec || !fs::is_directory(canon, ec)) {
    error = "That folder does not exist on this host: " + path;
    return false;
  }
  if (canon == canon.root_path()) {
    error = "A whole filesystem root cannot be shared. Choose a folder.";
    return false;
  }
  // Never share WSM's VM storage back into a guest: macOS could
  // modify a running VM's disk/OpenCore files through the share.
  fs::path vms = fs::weakly_canonical(
      fs::path(root) / "runtime" / "reims-ctl" / "vms", ec);
  std::string c = canon.generic_string(), v = vms.generic_string();
  if (c == v || c.rfind(v + "/", 0) == 0 ||
      v.rfind(c + "/", 0) == 0) {
    error = "WSM's VM storage folder cannot be shared into macOS.";
    return false;
  }
  canonical = c;
  return true;
}

namespace {
std::string slugify(const std::string& name) {
  std::string out;
  for (unsigned char c : name) {
    if (std::isalnum(c) || c == '.' || c == '-' || c == '_')
      out += static_cast<char>(c);
    else if (!out.empty() && out.back() != '-')
      out += '-';
  }
  while (!out.empty() && (out.front() == '.' || out.front() == '-'))
    out.erase(out.begin());
  while (!out.empty() && out.back() == '-') out.pop_back();
  if (out.empty()) out = "folder";
  if (out == "home") out = "home-folder";
  return out;
}
} // namespace

bool add_shared_folder(std::vector<SharedFolder>& folders,
                       const std::string& root, const std::string& path,
                       bool read_only, SharedFolder& added,
                       std::string& error) {
  std::string canonical;
  if (!validate_shared_folder_path(root, path, canonical, error))
    return false;
  for (auto& f : folders) {
    if (f.host_path == canonical) {
      f.read_only = read_only;
      f.exists = true;
      added = f;
      return true;
    }
  }
  std::string base = slugify(fs::path(canonical).filename().string());
  std::set<std::string> used;
  for (const auto& f : folders) {
    used.insert(f.id);
    used.insert(f.name);
  }
  std::string name = base;
  for (int n = 2; used.count(name); ++n)
    name = base + "-" + std::to_string(n);
  SharedFolder f;
  f.id = name;
  f.name = name;
  f.host_path = canonical;
  f.read_only = read_only;
  f.exists = true;
  folders.push_back(f);
  added = f;
  return true;
}

bool remove_shared_folder(std::vector<SharedFolder>& folders,
                          const std::string& id) {
  auto it = std::find_if(folders.begin(), folders.end(),
                         [&](const SharedFolder& f) { return f.id == id; });
  if (it == folders.end()) return false;
  folders.erase(it);
  return true;
}

std::string shared_folder_guest_script(const std::string& guest_url) {
  // Runs in the macOS guest over SSH (login user). Installs a
  // LaunchAgent so ~/Linux remounts at every login/reboot, and
  // mounts immediately. The token URL lives only in the guest
  // user's own files (mode 600).
  if (guest_url.empty()) {
    return "launchctl bootout gui/$(id -u)/com.lsm.shared-folders "
           "2>/dev/null; "
           "rm -f \"$HOME/Library/LaunchAgents/com.lsm.shared-folders.plist\" "
           "\"$HOME/Library/Application Support/LSM/mount-shared-folders.sh\"; "
           "mount | grep -q \" on $HOME/Linux \" && umount \"$HOME/Linux\"; "
           "true";
  }
  for (char c : guest_url)
    if (c == '\'' || c == '"' || c == '\\' || c == '\n') return {};
  std::string script =
      "mkdir -p \"$HOME/Library/LaunchAgents\" "
      "\"$HOME/Library/Application Support/LSM\" \"$HOME/Linux\"; "
      "cat > \"$HOME/Library/Application Support/LSM/"
      "mount-shared-folders.sh\" <<'LSM_EOF'\n"
      "#!/bin/sh\n"
      "mkdir -p \"$HOME/Linux\"\n"
      "mount | grep -q \" on $HOME/Linux \" && exit 0\n"
      "/sbin/mount_webdav -S -v Linux '" +
      guest_url +
      "' \"$HOME/Linux\"\n"
      "LSM_EOF\n"
      "chmod 600 \"$HOME/Library/Application Support/LSM/"
      "mount-shared-folders.sh\"; "
      "cat > \"$HOME/Library/LaunchAgents/com.lsm.shared-folders.plist\" "
      "<<'LSM_EOF'\n"
      "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
      "<!DOCTYPE plist PUBLIC \"-//Apple//DTD PLIST 1.0//EN\" "
      "\"http://www.apple.com/DTDs/PropertyList-1.0.dtd\">\n"
      "<plist version=\"1.0\"><dict>\n"
      "<key>Label</key><string>com.lsm.shared-folders</string>\n"
      "<key>ProgramArguments</key><array><string>/bin/sh</string>"
      "<string>__HOME__/Library/Application Support/LSM/"
      "mount-shared-folders.sh</string></array>\n"
      "<key>RunAtLoad</key><true/>\n"
      "</dict></plist>\n"
      "LSM_EOF\n"
      "sed -i '' \"s|__HOME__|$HOME|g\" "
      "\"$HOME/Library/LaunchAgents/com.lsm.shared-folders.plist\"; "
      "chmod 600 \"$HOME/Library/LaunchAgents/com.lsm.shared-folders.plist\"; "
      "launchctl bootout gui/$(id -u)/com.lsm.shared-folders 2>/dev/null; "
      "launchctl bootstrap gui/$(id -u) "
      "\"$HOME/Library/LaunchAgents/com.lsm.shared-folders.plist\" "
      "2>/dev/null; "
      // Remount so added/removed folders appear immediately instead
      // of serving Finder's cached root listing.
      "mount | grep -q \" on $HOME/Linux \" && umount \"$HOME/Linux\"; "
      "/bin/sh \"$HOME/Library/Application Support/LSM/"
      "mount-shared-folders.sh\"; "
      "mount | grep -q \" on $HOME/Linux \"";
  return script;
}

namespace {

// JSON escaping exactly as the Linux daemon's esc() has always done
// it, so the shared status/error JSON stays byte-identical there.
std::string json_esc(const std::string& s) {
  std::string o;
  for (char c : s) {
    if (c == '"' || c == '\\') o += '\\';
    if (c == '\n') o += "\\n";
    else if (c == '\r') o += "\\r";
    else o += c;
  }
  return o;
}

std::string url_decode(const std::string& s) {
  std::string o;
  for (size_t i = 0; i < s.size(); ++i) {
    if (s[i] == '%' && i + 2 < s.size() &&
        std::isxdigit(static_cast<unsigned char>(s[i + 1])) &&
        std::isxdigit(static_cast<unsigned char>(s[i + 2]))) {
      o += static_cast<char>(std::stoi(s.substr(i + 1, 2), nullptr, 16));
      i += 2;
    } else if (s[i] == '+') o += ' ';
    else o += s[i];
  }
  return o;
}

std::string query_get(const std::string& q, const std::string& key) {
  for (size_t s = 0; s <= q.size();) {
    auto e = q.find('&', s);
    std::string part =
        q.substr(s, e == std::string::npos ? std::string::npos : e - s);
    auto eq = part.find('=');
    if (eq != std::string::npos && part.substr(0, eq) == key)
      return url_decode(part.substr(eq + 1));
    if (e == std::string::npos) break;
    s = e + 1;
  }
  return {};
}

// Minimal JSON field readers, same semantics as the Linux daemon's
// json_string/json_bool (the Manager sends flat objects only).
std::string json_string(const std::string& body, const std::string& key) {
  std::string pat = "\"" + key + "\"";
  size_t p = body.find(pat);
  if (p == std::string::npos) return {};
  p = body.find(':', p + pat.size());
  if (p == std::string::npos) return {};
  ++p;
  while (p < body.size() &&
         (body[p] == ' ' || body[p] == '\t' || body[p] == '\n' ||
          body[p] == '\r'))
    ++p;
  if (p >= body.size() || body[p] != '"') return {};
  std::string o;
  for (++p; p < body.size(); ++p) {
    char c = body[p];
    if (c == '"') return o;
    if (c == '\\' && p + 1 < body.size()) {
      char n = body[++p];
      if (n == 'n') o += '\n';
      else if (n == 't') o += '\t';
      else if (n == 'r') o += '\r';
      else if (n == 'u' && p + 4 < body.size()) {
        unsigned cp = 0;
        bool ok = true;
        for (int i = 1; i <= 4; ++i) {
          char h = body[p + i];
          cp <<= 4;
          if (h >= '0' && h <= '9') cp += h - '0';
          else if (h >= 'a' && h <= 'f') cp += h - 'a' + 10;
          else if (h >= 'A' && h <= 'F') cp += h - 'A' + 10;
          else ok = false;
        }
        p += 4;
        if (ok) {
          if (cp < 0x80) o += static_cast<char>(cp);
          else if (cp < 0x800) {
            o += static_cast<char>(0xC0 | (cp >> 6));
            o += static_cast<char>(0x80 | (cp & 63));
          } else {
            o += static_cast<char>(0xE0 | (cp >> 12));
            o += static_cast<char>(0x80 | ((cp >> 6) & 63));
            o += static_cast<char>(0x80 | (cp & 63));
          }
        }
      } else o += n;
    } else o += c;
  }
  return o;
}

bool json_bool(const std::string& body, const std::string& key,
               bool fallback) {
  std::string pat = "\"" + key + "\"";
  size_t p = body.find(pat);
  if (p == std::string::npos) return fallback;
  p = body.find(':', p + pat.size());
  if (p == std::string::npos) return fallback;
  std::string rest = body.substr(p + 1, 16);
  if (rest.find("true") != std::string::npos && rest.find("true") < 4)
    return true;
  if (rest.find("false") != std::string::npos && rest.find("false") < 4)
    return false;
  return fallback;
}

bool valid_vm_name(const std::string& s) {
  if (s.empty() || s.size() > 63 || s.front() == '-' || s.front() == '.' ||
      s.find("..") != std::string::npos)
    return false;
  for (unsigned char c : s)
    if (!(std::isalnum(c) || c == '-' || c == '_' || c == '.')) return false;
  return true;
}

} // namespace

std::string shared_folders_status_json(
    const std::string& vm_name, const std::vector<SharedFolder>& folders,
    bool running, bool mounted) {
  std::ostringstream o;
  o << "{\"ok\":true,\"vm_name\":\"" << json_esc(vm_name) << "\""
    << ",\"running\":" << (running ? "true" : "false")
    << ",\"mounted\":" << (mounted ? "true" : "false")
    << ",\"guest_path\":\"~/Linux\",\"folders\":[";
  bool first = true;
  for (auto& f : folders) {
    if (!first) o << ",";
    first = false;
    o << "{\"id\":\"" << json_esc(f.id) << "\",\"name\":\""
      << json_esc(f.name) << "\",\"host_path\":\"" << json_esc(f.host_path)
      << "\",\"guest_path\":\"~/Linux/" << json_esc(f.name)
      << "\",\"read_only\":" << (f.read_only ? "true" : "false")
      << ",\"exists\":" << (f.exists ? "true" : "false") << "}";
  }
  o << "]}";
  return o.str();
}

std::string shared_folders_error_json(const std::string& error) {
  return "{\"ok\":false,\"error\":\"" + json_esc(error) + "\"}";
}

std::string shared_folders_api_response(const SharedFoldersApiContext& ctx,
                                        const std::string& method,
                                        const std::string& path,
                                        const std::string& query,
                                        const std::string& body,
                                        int& http_code) {
  std::string name = query_get(query, "name");
  if (name.empty()) name = query_get(query, "vm");
  if (name.empty()) name = ctx.default_vm;
  if (!valid_vm_name(name)) {
    http_code = 400;
    return shared_folders_error_json("invalid VM name");
  }
  // single_vm (Windows): another VM's config is readable/writable
  // (saved-only, like its app library); only the served VM can be
  // running/mounted here, so the status and the saved-message below
  // never claim the other VM's guest can see the folders.
  const bool served = !ctx.single_vm || name == ctx.default_vm;
  if (ctx.vm_exists && !ctx.vm_exists(name)) {
    http_code = 404;
    return shared_folders_error_json("VM not found: " + name);
  }
  auto status = [&] {
    bool running = served && ctx.running && ctx.running(name);
    return shared_folders_status_json(
        name, load_shared_folders(ctx.root, name), running,
        running && ctx.mounted && ctx.mounted(name));
  };
  if (method == "GET") {
    http_code = 200;
    return status();
  }
  if (method != "POST") {
    http_code = 405;
    return shared_folders_error_json("method not allowed");
  }
  auto folders = load_shared_folders(ctx.root, name);
  if (path == "/api/vm/shared-folders/remove") {
    std::string id = json_string(body, "id");
    if (id.empty()) id = body;
    if (!remove_shared_folder(folders, id)) {
      http_code = 404;
      return shared_folders_error_json("shared folder not found");
    }
  } else {
    std::string folder_path = json_string(body, "path");
    bool read_only = json_bool(body, "read_only", false);
    if (path == "/api/vm/shared-folders/pick" && folder_path.empty()) {
      folder_path = ctx.pick_folder ? ctx.pick_folder() : std::string{};
      if (folder_path.empty()) {
        http_code = 409;
        return shared_folders_error_json("No folder was chosen.");
      }
    }
    SharedFolder added;
    std::string err;
    if (!add_shared_folder(folders, ctx.root, folder_path, read_only, added,
                           err)) {
      http_code = 400;
      return shared_folders_error_json(err);
    }
  }
  std::string err;
  if (!save_shared_folders(ctx.root, name, folders, err)) {
    http_code = 500;
    return shared_folders_error_json(err);
  }
  bool running = served && ctx.running && ctx.running(name);
  if (ctx.on_change) ctx.on_change(name, running);
  http_code = 200;
  return std::string("{\"ok\":true,\"vm_name\":\"") + json_esc(name) +
         "\",\"message\":\"" +
         (running
              ? "Shared folders updated; mounting in macOS at ~/Linux."
              : "Shared folders saved; they mount at ~/Linux when this VM "
                "starts.") +
         "\",\"shared\":" + status() + "}";
}

bool shared_folder_webdav_map(const std::vector<SharedFolderMount>& mounts,
                              const std::string& rel,
                              SharedFolderWebDavTarget& target) {
  target = SharedFolderWebDavTarget{};
  std::vector<std::string> segs;
  std::string cur;
  for (char c : rel + "/") {
    if (c == '/') {
      if (!cur.empty()) segs.push_back(cur);
      cur.clear();
    } else cur.push_back(c);
  }
  // The mount name segment (guest_url_for appends /Linux/) is not a
  // share name; the Linux server strips it the same way.
  if (!segs.empty() && segs[0] == "Linux") segs.erase(segs.begin());
  if (segs.empty()) {
    target.root = true;
    return true;
  }
  for (auto& s : segs) {
    if (s == "." || s == "..") return false;
    for (unsigned char c : s)
      if (c < 0x20 || c == '\\' || c == ':' || c == '*' || c == '?' ||
          c == '"' || c == '<' || c == '>' || c == '|')
        return false;
  }
  const SharedFolderMount* mount = nullptr;
  for (auto& m : mounts)
    if (m.name == segs[0]) mount = &m;
  if (!mount) return false;
  target.share_name = mount->name;
  target.read_only = mount->read_only;
  target.segs = segs;
  target.litter = segs.size() > 1 &&
                  (segs.back().rfind("._", 0) == 0 ||
                   segs.back() == ".DS_Store");
  std::error_code ec;
  fs::path base = fs::canonical(mount->host_path, ec);
  if (ec) return false;
  fs::path joined = base;
  for (size_t i = 1; i < segs.size(); ++i) joined /= segs[i];
  joined = fs::weakly_canonical(joined, ec);
  if (ec) return false;
  // Resolve symlinks in the existing part so a link inside the share
  // cannot escape it; the non-existing tail is appended afterwards
  // (same rule as the Linux server's safe_join).
  fs::path existing = joined;
  std::vector<fs::path> tail;
  while (!existing.empty() && !fs::exists(existing, ec)) {
    tail.push_back(existing.filename());
    existing = existing.parent_path();
  }
  fs::path resolved = fs::canonical(existing, ec);
  if (ec) return false;
  for (auto it = tail.rbegin(); it != tail.rend(); ++it) resolved /= *it;
  // Component-wise prefix check (case-insensitive on Windows, where
  // the typed tail may differ in case from the canonical base).
  auto component = [](const fs::path& p, size_t index) {
    size_t i = 0;
    for (auto& part : p) {
      if (i++ == index) return part.generic_string();
    }
    return std::string{};
  };
  size_t base_parts = 0;
  for (auto& part : base) { (void)part; ++base_parts; }
  size_t resolved_parts = 0;
  for (auto& part : resolved) { (void)part; ++resolved_parts; }
  if (resolved_parts < base_parts) return false;
  for (size_t i = 0; i < base_parts; ++i) {
    std::string b = component(base, i), r = component(resolved, i);
#ifdef _WIN32
    for (auto& c : b) c = static_cast<char>(std::tolower(
        static_cast<unsigned char>(c)));
    for (auto& c : r) c = static_cast<char>(std::tolower(
        static_cast<unsigned char>(c)));
#endif
    if (b != r) return false;
  }
  target.path = resolved;
  return true;
}

} // namespace lsm::runtime
