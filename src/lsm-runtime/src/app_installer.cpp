#include "lsm/app_installer.hpp"
#include "lsm/app_install_status.hpp"
#include "lsm/guest_app_path.hpp"
#include "lsm/guest_script_windows.hpp"
#include "lsm/app_icon_cache.hpp"
#include "lsm/app_icon_convert.hpp"
#include "lsm/app_library_save_answers.hpp"

#include <windows.h>

#include <cctype>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <sstream>

namespace lsm::runtime {

namespace fs = std::filesystem;

namespace {

std::string lower(std::string s) {
    for (auto& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

// A file name that's safe on the remote command line; keeps compound extensions (.tar.gz).
std::string safe_remote_name(const std::string& name) {
    std::string o;
    for (char c : name) o += (std::isalnum(static_cast<unsigned char>(c)) || c == '.' || c == '-' || c == '_') ? c : '_';
    return o.empty() ? std::string("package") : o;
}

std::vector<std::string> split(const std::string& s, char d) {
    std::vector<std::string> out;
    std::string cur;
    for (char c : s) {
        if (c == d) { out.push_back(cur); cur.clear(); }
        else cur += c;
    }
    out.push_back(cur);
    return out;
}

// Paths arrive as UTF-8 (HTTP body from the manager, Explorer handler, file picker). The narrow
// std::filesystem / CreateProcessA APIs read them in the ANSI code page instead, so any non-ASCII
// character (a Chinese, Cyrillic or accented folder name) made a present file "not found" (#123).
std::wstring widen(const std::string& s, UINT cp) {
    if (s.empty()) return {};
    const DWORD flags = cp == CP_UTF8 ? MB_ERR_INVALID_CHARS : 0;
    int n = MultiByteToWideChar(cp, flags, s.data(), static_cast<int>(s.size()), nullptr, 0);
    if (n <= 0) return {};
    std::wstring w(static_cast<size_t>(n), L'\0');
    MultiByteToWideChar(cp, flags, s.data(), static_cast<int>(s.size()), w.data(), n);
    return w;
}

std::string narrow_utf8(const std::wstring& w) {
    if (w.empty()) return {};
    int n = WideCharToMultiByte(CP_UTF8, 0, w.data(), static_cast<int>(w.size()), nullptr, 0, nullptr, nullptr);
    std::string s(static_cast<size_t>(n > 0 ? n : 0), '\0');
    if (n > 0) WideCharToMultiByte(CP_UTF8, 0, w.data(), static_cast<int>(w.size()), s.data(), n, nullptr, nullptr);
    return s;
}

// The file as Windows knows it: UTF-8 first, then the ANSI code page (older callers).
fs::path resolve_local(const std::string& utf8) {
    std::error_code ec;
    fs::path p(widen(utf8, CP_UTF8));
    if (!p.empty() && fs::exists(p, ec)) return p;
    fs::path a(widen(utf8, CP_ACP));
    if (!a.empty() && fs::exists(a, ec)) return a;
    return p.empty() ? a : p;
}

// Last path component of a UTF-8 path, without converting through the ANSI code page.
std::string utf8_filename(const std::string& path) {
    std::string p = path;
    while (!p.empty() && (p.back() == '\\' || p.back() == '/')) p.pop_back();
    const auto cut = p.find_last_of("\\/");
    return cut == std::string::npos ? p : p.substr(cut + 1);
}

std::string utf8_stem(const std::string& path) {
    std::string n = utf8_filename(path);
    const auto dot = n.find_last_of('.');
    return dot == std::string::npos || dot == 0 ? n : n.substr(0, dot);
}

bool ascii_only(const std::wstring& w) {
    for (wchar_t c : w) if (c > 126 || c < 32) return false;
    return true;
}

int run_hidden_w(std::wstring cmdline, DWORD timeout_ms) {
    STARTUPINFOW si{}; si.cb = sizeof(si);
    si.dwFlags = STARTF_USESHOWWINDOW; si.wShowWindow = SW_HIDE;
    PROCESS_INFORMATION pi{};
    if (!CreateProcessW(nullptr, cmdline.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr, nullptr, &si, &pi)) return -1;
    if (WaitForSingleObject(pi.hProcess, timeout_ms) != WAIT_OBJECT_0) TerminateProcess(pi.hProcess, 255);
    DWORD code = 255;
    GetExitCodeProcess(pi.hProcess, &code);
    CloseHandle(pi.hThread); CloseHandle(pi.hProcess);
    return static_cast<int>(code);
}

} // namespace

bool png_to_ico(const std::string& png_path, const std::string& ico_path) {
    std::ifstream in(png_path, std::ios::binary);
    if (!in) return false;
    std::string png((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    if (png.size() < 24 || png.compare(1, 3, "PNG") != 0) return false;
    auto u32 = [](uint32_t v, std::string& o) { for (int i = 0; i < 4; ++i) o += static_cast<char>((v >> (8 * i)) & 0xFF); };
    auto u16 = [](uint16_t v, std::string& o) { o += static_cast<char>(v & 0xFF); o += static_cast<char>(v >> 8); };
    std::string ico;
    u16(0, ico); u16(1, ico); u16(1, ico);               // ICONDIR: reserved, type=icon, count
    ico += '\0'; ico += '\0'; ico += '\0'; ico += '\0';  // 256x256 (0 = 256), no palette, reserved
    u16(1, ico); u16(32, ico);                           // planes, bpp
    u32(static_cast<uint32_t>(png.size()), ico);
    u32(22, ico);                                        // data offset
    ico += png;
    fs::create_directories(fs::path(ico_path).parent_path());
    std::ofstream out(ico_path, std::ios::binary | std::ios::trunc);
    out.write(ico.data(), static_cast<std::streamsize>(ico.size()));
    return static_cast<bool>(out);
}

AppInstaller::AppInstaller(std::string lsm_root, std::string vm_name, RuntimeHost& runtime, WindowStreamer& streamer,
                           AppRegistry& registry, std::mutex& registry_mu)
    : root_(std::move(lsm_root)), vm_name_(std::move(vm_name)), runtime_(runtime), streamer_(streamer), registry_(registry), registry_mu_(registry_mu) {}

AppInstaller::~AppInstaller() {
    if (worker_.joinable()) worker_.join();
}

uint64_t AppInstaller::start(const std::string& raw, bool open_after) {
    if (busy_.exchange(true)) return 0;
    // Linux contract (parity item 163): the
    // body is the path literally; no leading/
    // trailing space, quote or CR/LF is trimmed.
    const std::string path = app_install_body_path(raw);
    uint64_t job = next_job_.fetch_add(1);
    {
        std::lock_guard<std::mutex> lk(mu_);
        st_ = InstallStatus{};
        st_.job = job;
        st_.running = true;
        st_.file = utf8_filename(path);
        st_.stage = "Getting ready";
        st_.opens = open_after;
    }
    if (worker_.joinable()) worker_.join();
    worker_ = std::thread(&AppInstaller::run, this, job, path, open_after, false);
    return job;
}

AppBuiltinStartResult AppInstaller::start_builtin(const std::string& a, bool open_after) {
    // Parity item 212: vet the guest path before claiming the
    // busy flag, so an invalid path is refused as invalid (and
    // never marks the installer busy) instead of being reported
    // as a busy installer.
    if (app_builtin_start_gate(is_guest_app_path(a), busy_.load()) ==
        AppBuiltinStart::InvalidPath)
        return {AppBuiltinStart::InvalidPath, 0};
    // The exchange is the authoritative busy claim; a job that
    // finished since the gate read lets this start proceed.
    if (busy_.exchange(true)) return {AppBuiltinStart::Busy, 0};
    uint64_t job = next_job_.fetch_add(1);
    {
        std::lock_guard<std::mutex> lk(mu_);
        st_ = InstallStatus{};
        st_.job = job;
        st_.running = true;
        st_.file = guest_app_name(a);
        st_.stage = "Getting ready";
        st_.opens = open_after;
    }
    if (worker_.joinable()) worker_.join();
    worker_ = std::thread(&AppInstaller::run, this, job, a, open_after, true);
    return {AppBuiltinStart::Started, job};
}

InstallStatus AppInstaller::status() const {
    std::lock_guard<std::mutex> lk(mu_);
    return st_;
}

std::string AppInstaller::status_json() const {
    // Linux contract (parity item 86): the status names the
    // VM the job installs into, so the Manager keeps another
    // VM's install job out of the selected VM's library.
    InstallStatus s = status();
    AppInstallStatusFields f;
    f.job = s.job;
    f.running = s.running;
    f.done = s.done;
    f.ok = s.ok;
    f.opens = s.opens;
    f.percent = s.percent;
    f.stage = s.stage;
    f.file = s.file;
    f.error = s.error;
    f.vm_name = vm_name_;
    for (size_t i = 0; i < s.app_ids.size(); ++i)
        f.apps.emplace_back(s.app_ids[i],
                            i < s.app_names.size() ? s.app_names[i]
                                                   : std::string());
    return app_install_status_json(f);
}

void AppInstaller::set(int percent, const std::string& stage) {
    std::lock_guard<std::mutex> lk(mu_);
    st_.percent = percent;
    st_.stage = stage;
}

void AppInstaller::fail(const std::string& error) {
    std::lock_guard<std::mutex> lk(mu_);
    st_.running = false;
    st_.done = true;
    st_.ok = false;
    st_.error = error;
}

void AppInstaller::run(uint64_t, std::string path, bool open_after, bool builtin) {
    struct Release { std::atomic<bool>& b; ~Release() { b.store(false); } } release{busy_};
    std::error_code ec;
    fs::path source;
    if (!builtin) {
        source = path.empty() ? fs::path() : resolve_local(path);
        if (source.empty() || !fs::exists(source, ec)) { fail("That file couldn't be found. It may have been moved."); return; }
    }

    // 1. Runtime awake and reachable.
    set(5, "Starting the macOS runtime");
    std::string err;
    const bool was_running = runtime_.status().state == RtState::Running;
    if (!runtime_.ensure_running(err)) { fail("The macOS runtime couldn't start: " + err); return; }
    if (!was_running || !streamer_.watching()) streamer_.kick();
    bool up = false;
    for (int i = 0; i < 120 && !up; ++i) {
        up = streamer_.guest_exec("true", nullptr, 15000) == 0;
        if (!up) Sleep(2000);
    }
    if (!up) { fail("The macOS runtime didn't respond. Try again in a minute."); return; }

    const std::string inbox = "Library/Caches/LSM/inbox";
    // Parity item 275: a failed guest mkdir is named
    // here instead of surfacing later as a copy failure
    // (or, for a builtin, only an icon-fetch warning).
    if (streamer_.guest_exec("mkdir -p ~/" + inbox + " ~/Library/Caches/LSM/icons", nullptr, 20000) != 0) {
        fail(app_install_guest_workspace_error()); return;
    }
    if (!streamer_.copy_to_guest(find_guest_agent_script_windows(root_, "lsm-install.sh"),
                                 "Library/Caches/LSM/lsm-install.sh")) {
        fail("The installer couldn't be copied into the macOS runtime."); return;
    }
    std::string install_cmd;
    if (builtin) {
        // Ships with macOS: nothing to copy, the script only reports it (path vetted in start_builtin).
        set(45, "Adding " + guest_app_name(path));
        const std::string command = "zsh ~/Library/Caches/LSM/lsm-install.sh --builtin " +
                                    guest_shell_quote(path) + " ~/Library/Caches/LSM/icons";
        // SSH is launched through the Windows ANSI API; encode UTF-8 commands so Unicode app
        // names arrive unchanged and shell metacharacters remain inside the quoted argument.
        install_cmd = "printf %s " + guest_command_base64(command) + " | base64 -D | zsh";
    } else {
    // 2. Copy in. A folder (.app on Windows) is packed first; it can't be copied as one file.
    const std::string display_name = utf8_filename(path);
    set(20, "Copying " + display_name);
    std::string local, remote_name;
    std::string tmp_pack;     // removed after the copy
    const std::wstring staging_dir = widen(root_, CP_ACP) + L"\\cache\\tmp\\lsm-import";
    fs::create_directories(staging_dir, ec);
    if (fs::is_directory(source, ec)) {
        // tar runs with the wide command line, so the source folder may have any name.
        const std::wstring pack = staging_dir + L"\\lsm-pack-" + std::to_wstring(GetTickCount64()) + L".tar";
        std::wstring cmd = L"C:\\Windows\\System32\\tar.exe -cf \"" + pack + L"\" -C \"" +
                           source.parent_path().wstring() + L"\" \"" + source.filename().wstring() + L"\"";
        if (run_hidden_w(cmd, 10 * 60 * 1000) != 0) { fail("The app folder couldn't be packed for copying."); return; }
        tmp_pack = narrow_utf8(pack);
        local = fs::path(pack).string();
        remote_name = safe_remote_name(display_name) + ".tar";
    } else if (ascii_only(source.wstring())) {
        local = source.string();
        remote_name = safe_remote_name(display_name);
    } else {
        // scp gets an ANSI command line: hand it an ASCII name for the same file. A hard link
        // costs nothing on the same volume; elsewhere the file is copied once.
        const std::wstring ext = source.extension().wstring();
        const std::wstring staged = staging_dir + L"\\import-" + std::to_wstring(GetTickCount64()) +
                                    (ascii_only(ext) ? ext : std::wstring());
        if (!CreateHardLinkW(staged.c_str(), source.c_str(), nullptr) &&
            !CopyFileExW(source.c_str(), staged.c_str(), nullptr, nullptr, nullptr, 0)) {
            fail("The file couldn't be prepared for copying. Check that there is free space on the LSM drive."); return;
        }
        tmp_pack = narrow_utf8(staged);
        local = fs::path(staged).string();
        remote_name = safe_remote_name(display_name);
    }
    bool copied = streamer_.copy_to_guest(local, inbox + "/" + remote_name);
    if (!tmp_pack.empty()) fs::remove(fs::path(widen(tmp_pack, CP_UTF8)), ec);
    if (!copied) { fail("The file couldn't be copied into the macOS runtime."); return; }

    // 3. Install inside macOS.
    set(45, "Installing");
    install_cmd = "zsh ~/Library/Caches/LSM/lsm-install.sh ~/" + inbox + "/" + remote_name + " ~/Library/Caches/LSM/icons; "
                  "rc=$?; rm -f ~/" + inbox + "/" + remote_name + "; exit $rc";
    }
    struct Found { std::string id, name, ver, app, png; };
    std::vector<Found> found;
    std::string last_error;
    int rc = streamer_.guest_exec(
        install_cmd,
        nullptr, 120 * 60 * 1000,   // Xcode: unpacking a .xip and its first-launch setup
        [&](const std::string& line) {
            if (line.rfind("STAGE ", 0) == 0) set(60, line.substr(6));
            else if (line.rfind("ERROR ", 0) == 0) last_error = line.substr(6);
            else if (line.rfind("APP ", 0) == 0) {
                auto f = split(line.substr(4), '\t');
                if (f.size() >= 5 && !f[0].empty()) found.push_back({f[0], f[1], f[2], f[3], f[4]});
            }
        });
    if (rc != 0 || found.empty()) {
        std::string why = last_error.empty() ? "the installer stopped unexpectedly" : last_error;
        fail(std::string(builtin ? "Couldn't add " : "Couldn't install ") +
             (builtin ? guest_app_name(path) : utf8_stem(path)) + ": " + why + ".");
        return;
    }

    // 4. Icons and registry. No shortcut here (parity
    // item 156, lsm/app_install_status.hpp): like the
    // Linux install job, only the explicit per-app
    // operation creates one.
    set(85, app_install_library_stage());
    std::vector<std::string> ids, names;
    for (auto& a : found) {
        std::string png = app_icon_cache_path(root_, a.id, ".png");
        std::string ico = app_icon_cache_path(root_, a.id, ".ico");
        fs::create_directories(app_icon_cache_dir(root_), ec);
        // Parity item 270: a failed png_to_ico after the
        // icon PNG was copied from the guest is logged by
        // name (the shared item 269 decision the Linux
        // install job uses), not discarded. The install
        // itself still succeeds -- registration is its
        // product and the shortcut/icon routes retry the
        // conversion -- so stage and success bytes are
        // unchanged.
        // Parity item 271: the copy_from_guest fetch
        // itself was silent, so a guest that produced no
        // icon PNG (or a dropped SSH copy) registered
        // whatever stale PNG already sat in the cache
        // with nothing naming it. The fetch lands on a
        // .tmp sibling and renames over the cached PNG
        // only once it arrived whole, so a failed or
        // partial copy cannot truncate the previous icon
        // either; a failed fetch logs the shared
        // app_icon_fetch_warning line (previous cache
        // kept vs none available) and the install still
        // succeeds. No guest icon path at all stays
        // silent, like a conversion never attempted.
        const std::string png_tmp = png + ".tmp";
        bool fetched = false;
        if (!a.png.empty() &&
            streamer_.copy_from_guest(a.png, png_tmp)) {
            std::error_code rename_ec;
            fs::rename(png_tmp, png, rename_ec);
            if (rename_ec) {
                // Rename-over-existing is not portable;
                // retry once without the old cache file
                // (the item 261 library-save pattern).
                fs::remove(png, ec);
                rename_ec.clear();
                fs::rename(png_tmp, png, rename_ec);
            }
            fetched = !rename_ec;
        }
        if (fetched) {
            const bool converted = png_to_ico(png, ico);
            const std::string warning =
                app_icon_cache_warning(
                    a.name,
                    app_icon_cache_warm(
                        true, converted,
                        app_icon_cache_usable(ico)));
            if (!warning.empty())
                std::cerr << "[lsmd] " << warning << "\n";
        } else {
            fs::remove(png_tmp, ec);
            const std::string warning =
                app_icon_fetch_warning(
                    a.name,
                    app_icon_cache_warm(
                        !a.png.empty(), false,
                        app_icon_cache_usable(png)));
            if (!warning.empty())
                std::cerr << "[lsmd] " << warning << "\n";
        }

        AppBundleInfo info;
        info.id = a.id;
        info.name = a.name;
        info.version = a.ver;
        info.bundle_path = a.app;                         // path inside the runtime
        info.executable_path = a.app;
        // Parity item 272: an empty cached PNG is not
        // an icon. exists() registered a zero-byte
        // cache (a guest fetch that arrived empty, a
        // truncated earlier copy) as icon_path, so
        // has_icon/icon_count counted it and the icon
        // routes served nothing under its name; the
        // item 271 warning already judged the same
        // file unusable. Register only a usable cache;
        // upsert then keeps any previous icon_path.
        info.icon_path =
            app_icon_cache_usable(png) ? png : std::string();
        info.arch = BinaryArch::Universal;
        {
            std::lock_guard<std::mutex> lk(registry_mu_);
            // The provisioner's fresh-install apps-sync writes the
            // library file through its own AppRegistry, so this
            // in-memory copy can be stale (the six seeded apps).
            // Reload before upserting or saving here would clobber
            // the synced library back to those seeds (measured
            // 2026-12-27: 67 apps -> 6 right after ready).
            registry_.load();
            registry_.upsert(info);
            // Parity item 261: a library record
            // that never landed is a failed job
            // (the Linux error text), not an
            // "is installed" success.
            if (!registry_.save()) {
                fail(app_library_save_error());
                return;
            }
        }
        ids.push_back(a.id);
        names.push_back(a.name);
    }
    {
        std::lock_guard<std::mutex> lk(mu_);
        st_.app_ids = ids;
        st_.app_names = names;
    }

    // 5. Open it. Parity item 272: a failed open is
    // named (error field, final stage, daemon log),
    // not discarded under an "is installed" success;
    // the install still succeeds and the guest error
    // text (which can carry guest paths) is not
    // echoed.
    std::string open_warning;
    if (open_after) {
        set(95, "Opening " + names.front());
        std::string lerr;
        const bool launched = streamer_.launch_app(ids.front(), lerr);
        open_warning = app_install_open_warning(
            names.front(), open_after, launched);
        if (!open_warning.empty())
            std::cerr << "[lsmd] " << open_warning << "\n";
    }
    std::lock_guard<std::mutex> lk(mu_);
    st_.percent = 100;
    st_.stage = app_install_final_stage(
        names.front(), names.size(), builtin,
        !open_warning.empty());
    st_.error = open_warning;
    st_.running = false;
    st_.done = true;
    st_.ok = true;
}

} // namespace lsm::runtime
