#include "lsm/guest_app_sync.hpp"
#include "lsm/app_icon_convert.hpp"
#include "lsm/fresh_install.hpp"
#include "lsm/guest_session_policy.hpp"
#include "lsm/shell_integration.hpp"
#include "lsm/paths.hpp"
#include "lsm/qmp_unix.hpp"
#include <algorithm>
#include <cctype>
#include <chrono>
#include <cstdlib>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <set>
#include <sstream>
#ifdef _WIN32
#include <windows.h>
#else
#include <sys/wait.h>
#include <unistd.h>
#endif

namespace lsm::runtime {
namespace fs = std::filesystem;

std::string guest_app_list_remote_command() {
  // One level of grouping folders (Utilities etc.) under each standard
  // location, plus Finder. -prune keeps find out of bundle internals.
  // Explicit finds: the guest login shell is zsh, which does not
  // word-split unquoted variables, so a spec-list loop finds nothing.
  return "find /Applications -maxdepth 2 \\( -type d -o -type l \\) -name '*.app' -prune -print 2>/dev/null; "
         "find /System/Applications -maxdepth 3 \\( -type d -o -type l \\) -name '*.app' -prune -print 2>/dev/null; "
         "[ -d \"$HOME/Applications\" ] && find \"$HOME/Applications\" -maxdepth 2 \\( -type d -o -type l \\) -name '*.app' -prune -print 2>/dev/null; "
         "[ -d /System/Library/CoreServices/Finder.app ] && echo /System/Library/CoreServices/Finder.app; "
         "true";
}

namespace {
std::string shell_quote(const std::string& value) {
  std::string out = "'";
  for (char c : value) {
    if (c == '\'') out += "'\\''";
    else out += c;
  }
  return out + "'";
}

std::string js_quote(const std::string& value) {
  std::string out = "\"";
  for (char c : value) {
    if (c == '"' || c == '\\') out += '\\';
    if (c == '\n' || c == '\r') continue;
    out += c;
  }
  return out + "\"";
}

bool valid_bundle_id(const std::string& id) {
  if (id.empty()) return false;
  for (unsigned char c : id)
    if (!(std::isalnum(c) || c == '.' || c == '-' || c == '_')) return false;
  return true;
}

std::string utc_now_iso() {
  std::time_t now = std::time(nullptr);
  std::tm tm{};
#ifdef _WIN32
  gmtime_s(&tm, &now);
#else
  gmtime_r(&now, &tm);
#endif
  char buf[32]{};
  std::strftime(buf, sizeof(buf), "%Y-%m-%dT%H:%M:%SZ", &tm);
  return buf;
}
} // namespace

std::vector<AppBundleInfo> parse_guest_app_list(const std::string& text) {
  std::vector<AppBundleInfo> apps;
  std::set<std::string> seen;
  std::istringstream in(text);
  std::string line;
  while (std::getline(in, line)) {
    if (!line.empty() && line.back() == '\r') line.pop_back();
    std::vector<std::string> fields;
    size_t begin = 0;
    while (true) {
      size_t tab = line.find('\t', begin);
      fields.push_back(line.substr(begin, tab == std::string::npos
                                              ? std::string::npos
                                              : tab - begin));
      if (tab == std::string::npos) break;
      begin = tab + 1;
    }
    if (fields.size() < 4) continue;
    AppBundleInfo info;
    info.id = fields[0];
    info.name = fields[1].empty() ? fields[0] : fields[1];
    info.version = fields[2];
    info.bundle_path = fields[3];
    info.source = "guest";
    if (fields.size() > 4 && !fields[4].empty()) {
      info.icon_source = "CFBundleIconFile";
      info.icon_path = info.bundle_path + "/Contents/Resources/" + fields[4];
      if (fields[4].find('.') == std::string::npos) info.icon_path += ".icns";
    } else if (fields.size() > 5 && !fields[5].empty()) {
      info.icon_source = "CFBundleIconName";
      info.icon_path = info.bundle_path + "/Contents/Resources/Assets.car";
    } else if (fields.size() > 6 && fields[6] == "1") {
      info.icon_source = "Assets.car";
      info.icon_path = info.bundle_path + "/Contents/Resources/Assets.car";
    }
    bool ok = valid_bundle_id(info.id) && info.bundle_path.rfind("/", 0) == 0 &&
              info.bundle_path.find("..") == std::string::npos;
    if (ok && seen.insert(info.id).second) apps.push_back(info);
  }
  return apps;
}

std::string guest_app_icon_archive_remote_command(
    const std::vector<AppBundleInfo>& apps) {
  // NSWorkspace resolves the same icon Finder shows, including
  // CFBundleIconName/Assets.car apps with no .icns. sips is the fallback
  // for a plain .icns. Failures are per-app; the archive still returns.
  // One osascript process for the whole batch: spawning it per app
  // took minutes for a fresh install's 67 apps in the guest
  // (measured 2026-12-26) and blocked the daemon meanwhile.
  std::string script =
      "tmp=$(mktemp -d /tmp/lsm-app-icons.XXXXXX) || exit 1; "
      "archive=/tmp/lsm-app-icons.tgz; rm -f \"$archive\"; ";
  std::string items;
  for (const auto& app : apps) {
    if (!valid_bundle_id(app.id)) continue;
    if (!items.empty()) items += ",";
    items += "[" + js_quote(app.bundle_path) + "," + js_quote(app.id) + "]";
  }
  std::string osascript_line;
  if (!items.empty()) {
    std::string js =
        "ObjC.import('AppKit');"
        "var ws=$.NSWorkspace.sharedWorkspace;"
        "var dir=$.NSProcessInfo.processInfo.environment"
        ".objectForKey('LSM_ICON_DIR').js;"
        "var items=[" + items + "];"
        "var fm=$.NSFileManager.defaultManager;"
        "items.forEach(function(it){try{"
        "if(fm.fileExistsAtPath(dir+'/'+it[1]+'.png'))return;"
        "var img=ws.iconForFile(it[0]);"
        "if(img){img.size=$.NSMakeSize(256,256);"
        "var rep=$.NSBitmapImageRep.imageRepWithData(img.TIFFRepresentation);"
        "var png=rep.representationUsingTypeProperties(4,$());"
        "if(png)png.writeToFileAtomically(dir+'/'+it[1]+'.png',true);}"
        "}catch(e){}});";
    osascript_line = "LSM_ICON_DIR=\"$tmp\" osascript -l JavaScript -e " +
              shell_quote(js) + " >/dev/null 2>&1 || true; ";
  }
  // sips on a plain .icns is far cheaper in the guest than
  // NSWorkspace icon rendering (~17 s/app measured 2026-12-26);
  // run it first and let osascript fill only what is missing.
  for (const auto& app : apps) {
    if (!valid_bundle_id(app.id)) continue;
    if (!app.icon_path.empty() &&
        app.icon_path.size() > 5 &&
        app.icon_path.substr(app.icon_path.size() - 5) == ".icns") {
      script += "[ -s \"$tmp/" + app.id + ".png\" ] || sips -s format png " +
                shell_quote(app.icon_path) + " --out \"$tmp/" + app.id +
                ".png\" >/dev/null 2>&1 || true; ";
    }
    script += "[ -s \"$tmp/" + app.id + ".png\" ] || rm -f \"$tmp/" + app.id + ".png\"; ";
  }
  script += osascript_line;
  for (const auto& app : apps) {
    if (!valid_bundle_id(app.id)) continue;
    script += "[ -s \"$tmp/" + app.id + ".png\" ] || rm -f \"$tmp/" + app.id + ".png\"; ";
  }
  script +=
      "tar -czf \"$archive\" -C \"$tmp\" . >/dev/null 2>&1; rc=$?; "
      "rm -rf \"$tmp\"; [ $rc -eq 0 ] && echo \"$archive\"; exit $rc";
  return script;
}

namespace {
int run_capture(const std::vector<std::string>& argv, std::string& out) {
#ifdef _WIN32
  // Windows: CreateProcess with stdout+stderr merged into one pipe,
  // mirroring the POSIX fork/exec capture below. ssh.exe/scp.exe are
  // the Windows OpenSSH client (optional feature); tar.exe ships with
  // Windows. A spawn failure names the program instead of failing
  // silently.
  out.clear();
  if (argv.empty()) return 127;
  auto quote = [](const std::string& a) {
    if (!a.empty() && a.find_first_of(" \t\"") == std::string::npos)
      return a;
    std::string q = "\"";
    size_t backslashes = 0;
    for (char c : a) {
      if (c == '\\') { ++backslashes; continue; }
      if (c == '"') q.append(backslashes * 2 + 1, '\\');
      else q.append(backslashes, '\\');
      backslashes = 0;
      q += c;
    }
    q.append(backslashes * 2, '\\');
    return q + "\"";
  };
  std::string cmdline;
  for (size_t i = 0; i < argv.size(); ++i) {
    if (i) cmdline += ' ';
    cmdline += quote(argv[i]);
  }
  SECURITY_ATTRIBUTES sa{sizeof(sa), nullptr, TRUE};
  HANDLE read_pipe = nullptr, write_pipe = nullptr;
  if (!CreatePipe(&read_pipe, &write_pipe, &sa, 0)) return 127;
  SetHandleInformation(read_pipe, HANDLE_FLAG_INHERIT, 0);
  HANDLE nul = CreateFileA("NUL", GENERIC_READ,
                           FILE_SHARE_READ | FILE_SHARE_WRITE, &sa,
                           OPEN_EXISTING, 0, nullptr);
  STARTUPINFOA si{};
  si.cb = sizeof(si);
  si.dwFlags = STARTF_USESTDHANDLES;
  si.hStdInput = nul;
  si.hStdOutput = write_pipe;
  si.hStdError = write_pipe;
  PROCESS_INFORMATION pi{};
  std::vector<char> mutable_cmd(cmdline.begin(), cmdline.end());
  mutable_cmd.push_back('\0');
  BOOL ok = CreateProcessA(nullptr, mutable_cmd.data(), nullptr, nullptr,
                           TRUE, CREATE_NO_WINDOW, nullptr, nullptr, &si,
                           &pi);
  CloseHandle(write_pipe);
  if (nul != INVALID_HANDLE_VALUE) CloseHandle(nul);
  if (!ok) {
    CloseHandle(read_pipe);
    out = "could not run '" + argv[0] +
          "' (on Windows, ssh/scp need the OpenSSH client optional "
          "feature)";
    return 127;
  }
  char buf[8192];
  DWORD n = 0;
  while (ReadFile(read_pipe, buf, sizeof(buf), &n, nullptr) && n > 0)
    out.append(buf, n);
  CloseHandle(read_pipe);
  WaitForSingleObject(pi.hProcess, INFINITE);
  DWORD code = 1;
  GetExitCodeProcess(pi.hProcess, &code);
  CloseHandle(pi.hThread);
  CloseHandle(pi.hProcess);
  return static_cast<int>(code);
#else
  int pipefd[2];
  if (::pipe(pipefd) != 0) return 127;
  pid_t pid = ::fork();
  if (pid < 0) return 127;
  if (pid == 0) {
    ::dup2(pipefd[1], STDOUT_FILENO);
    ::dup2(pipefd[1], STDERR_FILENO);
    ::close(pipefd[0]); ::close(pipefd[1]);
    std::vector<char*> a;
    for (auto& v : argv) a.push_back(const_cast<char*>(v.c_str()));
    a.push_back(nullptr);
    ::execvp(a[0], a.data());
    ::_exit(127);
  }
  ::close(pipefd[1]);
  char buf[8192]; ssize_t n; out.clear();
  while ((n = ::read(pipefd[0], buf, sizeof(buf))) > 0)
    out.append(buf, static_cast<size_t>(n));
  ::close(pipefd[0]);
  int st = 0; ::waitpid(pid, &st, 0);
  return WIFEXITED(st) ? WEXITSTATUS(st) : 1;
#endif
}

std::vector<std::string> ssh_base_argv(int ssh_port, const std::string& key_path) {
  std::vector<std::string> argv = {"ssh", "-o", "BatchMode=yes", "-o",
                                   "ConnectTimeout=5", "-p",
                                   std::to_string(ssh_port)};
  if (!key_path.empty()) {
    argv.push_back("-i"); argv.push_back(key_path);
    argv.push_back("-o"); argv.push_back("IdentitiesOnly=yes");
  }
  argv.push_back("-o"); argv.push_back("StrictHostKeyChecking=no");
  argv.push_back("-o");
#ifdef _WIN32
  argv.push_back("UserKnownHostsFile=NUL");
#else
  argv.push_back("UserKnownHostsFile=/dev/null");
#endif
  argv.push_back("-o"); argv.push_back("LogLevel=ERROR");
  return argv;
}

bool is_png_file(const fs::path& path) {
  std::ifstream f(path, std::ios::binary);
  unsigned char magic[8]{};
  f.read(reinterpret_cast<char*>(magic), sizeof(magic));
  const unsigned char png[8] = {0x89, 'P', 'N', 'G', 0x0D, 0x0A, 0x1A, 0x0A};
  return f.gcount() == 8 && std::equal(std::begin(png), std::end(png), magic);
}

std::string generic_icon_path() {
  std::vector<fs::path> candidates = {
      fs::path(core::resolve_lsm_root()) / "manager" / "lsm.png",
#ifndef _WIN32
      fs::path(core::linux_home_dir()) / ".local/share/icons/hicolor/256x256/apps/lsm.png",
      fs::path(core::linux_home_dir()) / ".local/share/lsm/manager/lsm.png",
#endif
  };
  for (const auto& candidate : candidates) {
    std::error_code ec;
    if (fs::is_regular_file(candidate, ec)) return candidate.string();
  }
  return {};
}
} // namespace

int install_guest_app_icons(const std::string& archive_path,
                            const std::string& cache_dir,
                            std::vector<AppBundleInfo>& apps) {
  std::string listing;
  if (run_capture({"tar", "-tzf", archive_path}, listing) != 0) return 0;
  std::set<std::string> wanted;
  for (const auto& app : apps) wanted.insert(app.id + ".png");
  std::istringstream in(listing);
  std::string entry;
  while (std::getline(in, entry)) {
    if (!entry.empty() && entry.back() == '\r') entry.pop_back();
    std::string name = entry;
    if (name.rfind("./", 0) == 0) name = name.substr(2);
    if (name.empty() || name == ".") continue;
    // Only flat <bundle-id>.png entries we asked for; anything else
    // (paths, traversal, links) rejects the whole archive.
    if (name.find('/') != std::string::npos || !wanted.count(name)) return 0;
  }
  std::error_code ec;
  fs::path cache(cache_dir);
  fs::create_directories(cache, ec);
  fs::path staging = cache / ".staging";
  fs::remove_all(staging, ec);
  fs::create_directories(staging, ec);
  std::string out;
  if (run_capture({"tar", "-xzf", archive_path, "-C", staging.string()}, out) != 0) {
    fs::remove_all(staging, ec);
    return 0;
  }
  int installed = 0;
  for (auto& app : apps) {
    fs::path src = staging / (app.id + ".png");
    if (!is_png_file(src)) continue;
    fs::path dst = cache / (app.id + ".png");
    fs::path tmp = cache / (app.id + ".png.tmp");
    fs::copy_file(src, tmp, fs::copy_options::overwrite_existing, ec);
    if (ec) { ec.clear(); continue; }
    fs::rename(tmp, dst, ec);
    if (ec) { ec.clear(); fs::remove(tmp, ec); continue; }
    app.icon_path = dst.string();
    app.icon_source = "guest";
    ++installed;
  }
  fs::remove_all(staging, ec);
  return installed;
}

bool sync_guest_apps(AppRegistry& registry, int ssh_port, int& synced,
                     std::string& error) {
  // Windows naming: WSM_* first, LSM_* as compatibility alias. Linux
  // keeps LSM_* first, exactly as before.
#ifdef _WIN32
  const char* target_env = (std::getenv("WSM_GUEST_SSH_TARGET")?std::getenv("WSM_GUEST_SSH_TARGET"):std::getenv("LSM_GUEST_SSH_TARGET"));
  const char* key_env = (std::getenv("WSM_GUEST_SSH_KEY")?std::getenv("WSM_GUEST_SSH_KEY"):std::getenv("LSM_GUEST_SSH_KEY"));
#else
  const char* target_env = (std::getenv("LSM_GUEST_SSH_TARGET")?std::getenv("LSM_GUEST_SSH_TARGET"):std::getenv("WSM_GUEST_SSH_TARGET"));
  const char* key_env = (std::getenv("LSM_GUEST_SSH_KEY")?std::getenv("LSM_GUEST_SSH_KEY"):std::getenv("WSM_GUEST_SSH_KEY"));
#endif
  std::string target = target_env ? target_env : "";
  std::string key = key_env ? key_env : "";
  // No legacy guest-ssh.conf fallback here: this overload has no VM
  // name, so it cannot prove the unscoped file belongs to the VM
  // being synced (a deleted GoldenGate's settings were used for
  // Tahoe). Callers with a VM name load the scoped per-VM config and
  // pass target/key explicitly.
  if (target.empty()) {
    synced = 0;
#ifdef _WIN32
    error = "macOS app sync is not connected yet. Run 'lsm "
            "guest-agent offline-repair' (first-boot repair, no macOS "
            "password), or enable Remote Login in macOS and set "
            "WSM_GUEST_SSH_TARGET=user@127.0.0.1 (the LSM_* name is "
            "also accepted). Cached apps and icons remain available.";
#else
    error = "macOS app sync is not connected yet. Use Repair guest integration "
            "in the LSM Manager (one Recovery restart, no macOS password), or "
            "enable Remote Login in macOS and set LSM_GUEST_SSH_TARGET=user@127.0.0.1. "
            "Cached apps and icons remain available.";
#endif
    return false;
  }
  return sync_guest_apps(registry, ssh_port, target, key, synced, error);
}

bool sync_guest_apps(AppRegistry& registry, int ssh_port,
                     const std::string& target, const std::string& key_path,
                     int& synced, std::string& error) {
  synced = 0;
  if (target.empty()) { error = "guest SSH target is empty"; return false; }
  {
    lsm::core::QmpUnixClient qmp;
    std::string ignored;
    auto hostfwd = [&](int host_port, int guest_port) {
      qmp.execute("{\"execute\":\"human-monitor-command\",\"arguments\":"
                  "{\"command-line\":\"hostfwd_add net0 tcp:127.0.0.1:" +
                      std::to_string(host_port) + "-:" +
                      std::to_string(guest_port) + "\"}}",
                  ignored, 1500);
    };
    hostfwd(ssh_port, 22);
    hostfwd(core::resolve_agent_port(), 4445);
  }
  // The guest script enumerates bundles and reads Info.plist values with
  // PlistBuddy, so binary plists and Assets.car apps are included.
  std::string remote_list =
      "(" + guest_app_list_remote_command() + ") | while IFS= read -r app; do "
      "[ -d \"$app\" ] || continue; plist=\"$app/Contents/Info.plist\"; "
      "[ -f \"$plist\" ] || continue; "
      "id=$(/usr/libexec/PlistBuddy -c 'Print :CFBundleIdentifier' \"$plist\" 2>/dev/null || true); "
      "[ -n \"$id\" ] || continue; "
      "name=$(/usr/libexec/PlistBuddy -c 'Print :CFBundleDisplayName' \"$plist\" 2>/dev/null || "
      "/usr/libexec/PlistBuddy -c 'Print :CFBundleName' \"$plist\" 2>/dev/null || basename \"$app\" .app); "
      "ver=$(/usr/libexec/PlistBuddy -c 'Print :CFBundleShortVersionString' \"$plist\" 2>/dev/null || true); "
      "icon=$(/usr/libexec/PlistBuddy -c 'Print :CFBundleIconFile' \"$plist\" 2>/dev/null || true); "
      "icon_name=$(/usr/libexec/PlistBuddy -c 'Print :CFBundleIconName' \"$plist\" 2>/dev/null || true); "
      "assets=0; [ -f \"$app/Contents/Resources/Assets.car\" ] && assets=1; "
      "printf '%s\\t%s\\t%s\\t%s\\t%s\\t%s\\t%s\\n' \"$id\" \"$name\" \"$ver\" \"$app\" \"$icon\" \"$icon_name\" \"$assets\"; "
      "done";
  auto argv = ssh_base_argv(ssh_port, key_path);
  argv.push_back(target);
  argv.push_back(remote_list);
  std::string out;
  int rc = run_capture(argv, out);
  if (rc != 0) {
    error = "guest app discovery over SSH failed: " + out +
            " Cached apps and icons remain available.";
    return false;
  }
  auto apps = parse_guest_app_list(out);
  if (apps.empty()) {
    error = "no macOS apps with bundle IDs were found in the guest";
    return false;
  }

  // Fetch icons as archives; failure only means generic icons.
  // Batched: the remote command embeds one osascript per app, so
  // a full 67-app fresh install built a ~27 KB command that the
  // Windows CreateProcess/ssh command line could not carry and
  // no icons arrived at all (measured 2026-12-26, icon_count 6
  // of 67). Twelve apps per archive keeps each command small on
  // both platforms; Linux behaviour is otherwise unchanged.
  std::string cache_dir = registry.icon_cache_dir();
  for (size_t begin = 0; begin < apps.size(); begin += 12) {
    const size_t end = std::min(apps.size(), begin + 12);
    std::vector<AppBundleInfo> batch(apps.begin() + begin,
                                     apps.begin() + end);
    auto icon_argv = ssh_base_argv(ssh_port, key_path);
    icon_argv.push_back(target);
    icon_argv.push_back(guest_app_icon_archive_remote_command(batch));
    std::string icon_out;
    if (run_capture(icon_argv, icon_out) != 0) continue;
    std::string remote_archive = icon_out;
    while (!remote_archive.empty() &&
           (remote_archive.back() == '\n' || remote_archive.back() == '\r'))
      remote_archive.pop_back();
    auto nl = remote_archive.rfind('\n');
    if (nl != std::string::npos) remote_archive = remote_archive.substr(nl + 1);
    if (remote_archive.empty() || remote_archive.front() != '/') continue;
    std::error_code ec;
    fs::create_directories(cache_dir, ec);
    fs::path local_archive = fs::path(cache_dir) / ".guest-icons.tgz";
    std::vector<std::string> scp_argv = {"scp", "-o", "BatchMode=yes", "-o",
                                         "ConnectTimeout=5", "-P",
                                         std::to_string(ssh_port)};
    if (!key_path.empty()) {
      scp_argv.push_back("-i"); scp_argv.push_back(key_path);
      scp_argv.push_back("-o"); scp_argv.push_back("IdentitiesOnly=yes");
    }
    scp_argv.push_back("-o"); scp_argv.push_back("StrictHostKeyChecking=no");
    scp_argv.push_back("-o");
#ifdef _WIN32
    scp_argv.push_back("UserKnownHostsFile=NUL");
#else
    scp_argv.push_back("UserKnownHostsFile=/dev/null");
#endif
    scp_argv.push_back("-o"); scp_argv.push_back("LogLevel=ERROR");
    scp_argv.push_back(target + ":" + remote_archive);
    scp_argv.push_back(local_archive.string());
    std::string scp_out;
    if (run_capture(scp_argv, scp_out) == 0) {
      install_guest_app_icons(local_archive.string(), cache_dir, batch);
      for (size_t i = 0; i < batch.size(); ++i) {
        if (batch[i].icon_source == "guest") {
          apps[begin + i].icon_path = batch[i].icon_path;
          apps[begin + i].icon_source = batch[i].icon_source;
        }
      }
    }
    fs::remove(local_archive, ec);
  }

  registry.load();
  std::set<std::string> current_ids;
  std::string synced_at = utc_now_iso();
  std::string generic = generic_icon_path();
  for (auto& app : apps) {
    current_ids.insert(app.id);
    app.last_synced_at = synced_at;
    AppBundleInfo previous;
    if (registry.find(app.id, previous) &&
        (app.icon_path.empty() || app.icon_path.find("/Contents/") != std::string::npos) &&
        // Parity item 272: only a usable previous
        // icon is kept; an empty cache file must not
        // replace the guest source path either.
        app_icon_cache_usable(previous.icon_path)) {
      app.icon_path = previous.icon_path;
      app.icon_source = previous.icon_source;
    }
    registry.upsert(app);
    // No shortcuts here: apps-sync must not place macOS app
    // shortcuts on the Linux desktop (or applications menu) every
    // time. A shortcut is created only when the user asks for that
    // one app in the launcher (Manager context menu / CLI).
    // Existing shortcuts are left untouched.
    (void)generic;
    ++synced;
  }
  // Apps uninstalled in the guest leave the library and shortcuts.
  for (const auto& old : registry.list()) {
    if (old.source == "guest" && !current_ids.count(old.id)) {
      registry.remove_app(old.id);
      // Registry file is config/apps/<vm>.json for per-VM libraries.
      std::string vm_name = fs::path(registry.storage_file()).stem().string();
      if (fs::path(registry.storage_file()).parent_path().filename() != "apps")
        vm_name.clear();
      // The legacy (pre-per-VM) shortcut survives while another
      // VM's library still lists this app.
      bool listed_elsewhere = false;
      if (!vm_name.empty()) {
        std::error_code dec;
        for (const auto& e : fs::directory_iterator(
                 fs::path(registry.storage_file()).parent_path(), dec)) {
          if (e.path().extension() != ".json" ||
              e.path().stem().string() == vm_name) continue;
          AppRegistry other(e.path().string());
          other.load();
          AppBundleInfo info;
          if (other.find(old.id, info)) { listed_elsewhere = true; break; }
        }
      }
      remove_app_shortcuts(old.name, old.id, vm_name, !listed_elsewhere);
    }
  }
  if (!registry.save()) {
    error = "could not save the app registry";
    return false;
  }
  return true;
}


namespace {
// The Linux daemon's esc(): quote/backslash escaped, newline and
// carriage return as \n / \r, everything else verbatim.
std::string apps_json_escape(const std::string& s) {
  std::string o;
  for (char c : s) {
    if (c == '"' || c == '\\') o += '\\';
    if (c == '\n') o += "\\n";
    else if (c == '\r') o += "\\r";
    else o += c;
  }
  return o;
}

std::string apps_url_decode(const std::string& s) {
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

std::string apps_query_get(const std::string& q, const std::string& key) {
  for (size_t s = 0; s <= q.size();) {
    auto e = q.find('&', s);
    std::string part =
        q.substr(s, e == std::string::npos ? std::string::npos : e - s);
    auto eq = part.find('=');
    if (eq != std::string::npos && part.substr(0, eq) == key)
      return apps_url_decode(part.substr(eq + 1));
    if (e == std::string::npos) break;
    s = e + 1;
  }
  return {};
}

// Platform environment naming: WSM_* first on Windows, LSM_* first on
// Linux, the other name stays as the alias. Empty counts as unset.
std::string apps_env_first(const char* wsm_name, const char* lsm_name) {
#ifdef _WIN32
  const char* names[2] = {wsm_name, lsm_name};
#else
  const char* names[2] = {lsm_name, wsm_name};
#endif
  for (const char* name : names) {
    const char* v = std::getenv(name);
    if (v && *v) return v;
  }
  return {};
}

int apps_env_port() {
  std::string v = apps_env_first("WSM_SSH_PORT", "LSM_SSH_PORT");
  if (!v.empty()) {
    char* end = nullptr;
    long port = std::strtol(v.c_str(), &end, 10);
    if (end && !*end && port >= 1024 && port <= 65535)
      return static_cast<int>(port);
  }
  return 2222;
}

} // namespace

bool apps_sync_valid_vm_name(const std::string& name) {
  if (name.empty() || name.size() > 63 || name.front() == '-' ||
      name.front() == '.' || name.find("..") != std::string::npos)
    return false;
  for (unsigned char c : name)
    if (!(std::isalnum(c) || c == '-' || c == '_' || c == '.'))
      return false;
  return true;
}

std::string apps_sync_vm_from_query(const std::string& query,
                                    const std::string& fallback) {
  std::string name = apps_query_get(query, "vm");
  if (name.empty()) name = apps_query_get(query, "name");
  if (name.empty()) name = fallback;
  return name;
}

std::string apps_library_status_json(const AppRegistry& registry,
                                     const std::string& vm_name,
                                     bool current, bool guest_connected) {
  std::string last;
  int icons = 0;
  for (const auto& app : registry.list()) {
    if (app.last_synced_at > last) last = app.last_synced_at;
    // Parity item 272: icon_count counts usable
    // icons, not empty cache files.
    if (app_icon_cache_usable(app.icon_path)) ++icons;
  }
  std::ostringstream o;
  o << "{\"ok\":true,\"vm_name\":\"" << apps_json_escape(vm_name) << "\""
    << ",\"current\":" << (current ? "true" : "false")
    << ",\"count\":" << registry.list().size()
    << ",\"icon_count\":" << icons
    << ",\"last_synced_at\":\"" << apps_json_escape(last) << "\""
    << ",\"guest_connected\":" << (guest_connected ? "true" : "false")
    << ",\"cache_available\":"
    << (registry.list().empty() ? "false" : "true") << "}";
  return o.str();
}

std::string apps_sync_error_json(const std::string& error) {
  return "{\"ok\":false,\"error\":\"" + apps_json_escape(error) + "\"}";
}

std::string apps_sync_success_json(const std::string& vm_name, int synced,
                                   const std::string& status_json) {
  return "{\"ok\":true,\"vm_name\":\"" + apps_json_escape(vm_name) +
         "\",\"synced\":" + std::to_string(synced) +
         ",\"status\":" + status_json + "}";
}

std::string apps_sync_not_connected_error(const std::string& vm_name) {
#ifdef _WIN32
  // Fresh installs record the guest SSH route automatically (item
  // 13) and first-boot repair is the Windows counterpart of the
  // Manager's Repair guest integration (item 7; the Manager banner
  // stays hidden on Windows, so name the CLI route). The env route
  // remains for imported disks.
  return "App sync is not connected for " + vm_name +
         " yet. Start that VM and run 'lsm guest-agent "
         "offline-repair', or enable Remote Login in macOS and set "
         "WSM_GUEST_SSH_TARGET=user@127.0.0.1 (and WSM_GUEST_SSH_KEY "
         "if needed; the LSM_* names are also accepted), then retry. "
         "Cached apps for " +
         vm_name + " remain available.";
#else
  return "App sync is not connected for " + vm_name +
         " yet. Start that VM and use Repair guest integration, or "
         "enable Remote Login in it. Cached apps for " +
         vm_name + " remain available.";
#endif
}

GuestAppsSyncRoute resolve_guest_apps_sync_route(const std::string& root,
                                                 const std::string& vm_name) {
  GuestAppsSyncRoute route;
  route.ssh_port = apps_env_port();
  {
    std::ifstream toml(fs::path(root) / "runtime" / "reims-ctl" / "vms" /
                       vm_name / "vm.toml");
    std::string line;
    while (std::getline(toml, line)) {
      auto eq = line.find('=');
      if (eq == std::string::npos) continue;
      std::string k = line.substr(0, eq);
      while (!k.empty() && (k.back() == ' ' || k.back() == '\t'))
        k.pop_back();
      if (k == "ssh_port") {
        // Only a valid port overrides; the Linux daemon likewise
        // ignores an out-of-range vm.toml ssh_port.
        char* end = nullptr;
        long port = std::strtol(line.c_str() + eq + 1, &end, 10);
        if (end != line.c_str() + eq + 1 && port > 0 && port < 65536)
          route.ssh_port = static_cast<int>(port);
      }
    }
  }
  {
    // Parity item 68: same fresh-install backfill the Linux
    // daemon/CLI run. A VM whose finish never wrote
    // guest-ssh-<vm>.conf (older GoldenGate finish, or a root
    // imported from Linux) still carries its chosen account in
    // fresh-install-<vm>.state; without this the Windows daemon
    // endpoint and `lsm apps-sync` reported it not connected
    // (or fell through to the environment route) while Linux
    // synced it. The backfill is strictly per-VM: the legacy
    // unscoped state/conf are never attributed to this VM.
    GuestSshConfig cfg;
    if (load_or_backfill_guest_ssh_config(root, vm_name, cfg)) {
      route.target = cfg.target;
      route.key = cfg.key;
    }
  }
  if (route.target.empty()) {
    route.target = apps_env_first("WSM_GUEST_SSH_TARGET",
                                  "LSM_GUEST_SSH_TARGET");
    std::string key =
        apps_env_first("WSM_GUEST_SSH_KEY", "LSM_GUEST_SSH_KEY");
    if (!key.empty()) route.key = key;
  }
  return route;
}

std::string apps_library_status_response(const std::string& root,
                                         const std::string& query,
                                         const std::string& current_vm,
                                         bool guest_connected,
                                         int& http_code) {
  std::string name = apps_sync_vm_from_query(query, current_vm);
  if (!apps_sync_valid_vm_name(name)) {
    http_code = 400;
    return apps_sync_error_json("invalid VM name");
  }
  migrate_legacy_app_registry(root, current_vm);
  AppRegistry registry(app_registry_path(root, name));
  registry.load();
  http_code = 200;
  return apps_library_status_json(registry, name, name == current_vm,
                                  guest_connected && name == current_vm);
}

std::string apps_sync_guest_response(const std::string& root,
                                     const std::string& query,
                                     const std::string& current_vm,
                                     bool guest_connected,
                                     const GuestAppsSyncFn& sync_fn,
                                     int& http_code) {
  std::string name = apps_sync_vm_from_query(query, current_vm);
  if (!apps_sync_valid_vm_name(name)) {
    http_code = 400;
    return apps_sync_error_json("invalid VM name");
  }
  migrate_legacy_app_registry(root, current_vm);
  AppRegistry registry(app_registry_path(root, name));
  GuestAppsSyncRoute route = resolve_guest_apps_sync_route(root, name);
  if (route.ssh_port <= 0 || route.target.empty()) {
    http_code = 409;
    return apps_sync_error_json(apps_sync_not_connected_error(name));
  }
  int synced = 0;
  std::string err;
  if (!sync_fn(registry, route.ssh_port, route.target, route.key, synced,
               err)) {
    http_code = 409;
    return apps_sync_error_json(err);
  }
  // The sync saved the registry; reload so the status counts match
  // what is on disk.
  registry.load();
  http_code = 200;
  return apps_sync_success_json(
      name, synced,
      apps_library_status_json(registry, name, name == current_vm,
                               guest_connected && name == current_vm));
}

} // namespace lsm::runtime
