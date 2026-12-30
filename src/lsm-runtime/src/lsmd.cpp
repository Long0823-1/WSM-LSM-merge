#include "lsm/child_processes.hpp"
#include "lsm/tray_icon.hpp"
#include "lsm/process_identity.hpp"
#include "lsm/host_probe.hpp"
#include "lsm/vm_manager.hpp"
#include "lsm/paths.hpp"
#include "lsm/runtime_ready.hpp"
#include "lsm/qmp_unix.hpp"
#include "lsm/compositor.hpp"
#include "lsm/services.hpp"
#include "lsm/app_registry.hpp"
#include "lsm/guest_bridge.hpp"
#include "lsm/guest_session_policy.hpp"
#include "lsm/guest_app_sync.hpp"
#include "lsm/shell_integration.hpp"
#include "lsm/shell_association_target.hpp"
#include "lsm/app_icon_cache.hpp"
#include "lsm/app_icon_convert.hpp"
#include "lsm/recent_apps.hpp"
#include "lsm/hidden_apps.hpp"
#include "lsm/post_setup_cleanup.hpp"
#include "lsm/runtime_password_paths.hpp"
#include "lsm/setup_lock.hpp"
#include "lsm/protocol.hpp"
#include "lsm/provisioner.hpp"
#include "lsm/webdav_server.hpp"
#include "lsm/runtime_host.hpp"
#include "lsm/window_streamer.hpp"
#include "lsm/app_installer.hpp"
#include "lsm/app_install_status.hpp"
#include "lsm/app_launch_status.hpp"
#include "lsm/daemon_diagnostic_answers.hpp"
#include "lsm/vm_power_answers.hpp"
#include "lsm/window_list_answers.hpp"
#include "lsm/guest_connected_answers.hpp"
#include "lsm/stream_status_answers.hpp"
#include "lsm/vm_list_answers.hpp"
#include "lsm/vm_folder_listing.hpp"
#include "lsm/vm_settings_answers.hpp"
#include "lsm/vm_export_delete_answers.hpp"
#include "lsm/vm_sip_answers.hpp"
#include "lsm/disk_answers.hpp"
#include "lsm/vm_select_answers.hpp"
#include "lsm/apps_shortcut_remove_answers.hpp"
#include "lsm/setup_storage_answers.hpp"
#include "lsm/path_answers.hpp"
#include "lsm/vm_install_answers.hpp"
#include "lsm/vm_status_answers.hpp"
#include "lsm/diagnostic_output.hpp"
#include "lsm/setup_repair_contract.hpp"
#include "lsm/reims_registry.hpp"
#include "lsm/usb_passthrough.hpp"
#include "lsm/usb_cli.hpp"
#include "lsm/usb_daemon_answers.hpp"
#include "lsm/usb_devices_answers.hpp"
#include "lsm/usb_selection.hpp"
#include "lsm/shared_folder_cleanup.hpp"
#include "lsm/vm_delete_cleanup.hpp"
#include "lsm/vm_delete_state_cleanup.hpp"
#include "lsm/shared_folders_linux.hpp"
#include "lsm/guest_performance.hpp"
#include "lsm/dock_visibility.hpp"
#include "lsm/cpu_pinning.hpp"
#include "lsm/intel_igpu_preset.hpp"
#include "lsm/guest_script_windows.hpp"
#include "lsm/import_job_state.hpp"
#include "lsm/display_backend.hpp"
#include "lsm/display_mode_answers.hpp"
#include "lsm/display_scale_answers.hpp"
#include "lsm/runtime_storage.hpp"
#include "lsm/home_path.hpp"
#include "lsm/runtime_idle.hpp"
#include "lsm/updater.hpp"
#include "lsm/update_install_answers.hpp"
#include "lsm/vm_compact_answers.hpp"
#include "lsm/template_save_answers.hpp"
#include "lsm/setup_input_answers.hpp"
#include "lsm/provision_stop_answers.hpp"
#include "lsm/stream_dump_answers.hpp"
#include "lsm/fs_open_answers.hpp"
#include "lsm/stream_key_answers.hpp"
#include "lsm/version.hpp"
#include "lsm/disk_import.hpp"
#include "lsm/smbios.hpp"
#include "lsm/vm_import.hpp"
#include "lsm/vm_import_export_contract.hpp"
#include "lsm/setup_options.hpp"
#include "lsm/import_agent_iso_cli.hpp"
#include "lsm/fresh_install.hpp"
#include "lsm/vm_install.hpp"
#include "lsm/goldengate_install.hpp"
#include "lsm/install_progress.hpp"
#include "lsm/setup_progress_answers.hpp"
#include "lsm/provision_status_answers.hpp"
#include "lsm/desktop_open_answers.hpp"
#include "lsm/internal_save_answers.hpp"
#include "lsm/secret_file.hpp"
#include "lsm/daemon_route_methods.hpp"
#include "lsm/daemon_unknown_route_answers.hpp"
#include "lsm/daemon_toggle_answers.hpp"
#include "lsm/ui_scale_answers.hpp"
#include "lsm/daemon_error_answers.hpp"
#include "lsm/daemon_misc_answers.hpp"
#include "lsm/share_answers.hpp"
#include "lsm/compositor_test_answers.hpp"
#include "lsm/smbios_apply_answers.hpp"
#include "lsm/daemon_json_string.hpp"
#include "lsm/fresh_install_account_fields.hpp"
#include "lsm/daemon_json_value.hpp"
#include "lsm/daemon_kv.hpp"
#include "lsm/daemon_query.hpp"
#include "lsm/daemon_http_request.hpp"
#include "lsm/daemon_http_response.hpp"
#include "lsm/daemon_http_send.hpp"
#include "lsm/daemon_args.hpp"
#include "lsm/daemon_ui_file.hpp"
#include "lsm/setup_plan_answers.hpp"
#include "lsm/runtime_command_answers.hpp"
#include "lsm/vm_install_catalog_answers.hpp"
#include <shobjidl.h>

#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <winioctl.h>
#include <commdlg.h>
#include <shellapi.h>
#include <shlobj.h>
#include <tlhelp32.h>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <functional>
#include <chrono>
#include <cctype>
#include <random>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <iostream>
#include <map>
#include <mutex>
#include <set>
#include <sstream>
#include <string>
#include <thread>
#include <utility>
#include <vector>

#pragma comment(lib, "ws2_32.lib")
#pragma comment(lib, "shell32.lib")
#pragma comment(lib, "comdlg32.lib")

namespace {

std::string read_file_text(const std::string& path) {
    std::ifstream f(path, std::ios::binary);
    if (!f) return {};
    std::ostringstream ss;
    ss << f.rdbuf();
    return ss.str();
}

// The Linux request reader (parity item 109): headers are read
// within the shared 128 KiB budget, then exactly Content-Length
// body bytes. Returns the whole request; empty means the
// connection died or stalled mid-headers and no handler runs,
// and headers_too_large means answer the shared 431 instead.
std::string read_full_http_request(SOCKET client, bool& headers_too_large) {
    headers_too_large = false;
    DWORD timeout_ms = static_cast<DWORD>(
        lsm::runtime::kDaemonHttpRecvTimeoutSeconds * 1000);
    setsockopt(client, SOL_SOCKET, SO_RCVTIMEO, reinterpret_cast<const char*>(&timeout_ms), sizeof(timeout_ms));

    std::string req;
    char buf[8192];
    size_t header_end = std::string::npos;
    while (req.size() < lsm::runtime::kDaemonHttpHeaderLimit &&
           (header_end = lsm::runtime::daemon_http_header_end(req)) ==
               std::string::npos) {
        int n = recv(client, buf, sizeof(buf), 0);
        if (n <= 0) return {};
        req.append(buf, static_cast<size_t>(n));
    }
    if (header_end == std::string::npos) {
        headers_too_large = true;
        return {};
    }
    const auto head = lsm::runtime::daemon_http_parse_head(
        req.substr(0, header_end));
    while (req.size() - (header_end + 4) < head.content_length) {
        const size_t want = std::min(
            sizeof(buf),
            head.content_length - (req.size() - (header_end + 4)));
        int n = recv(client, buf, static_cast<int>(want), 0);
        if (n <= 0) break;
        req.append(buf, static_cast<size_t>(n));
    }
    return req;
}

std::string pick_macos_file_dialog() {
    std::string out;
    // Run GetOpenFileNameW on a dedicated STA thread so it never deadlocks lsmd's MTA thread
    std::thread sta_dlg([&]() {
        HRESULT hr = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
        wchar_t file_buf[MAX_PATH * 4] = {};
        HWND owner = FindWindowW(L"LsmNativeManagerWindow", nullptr);
        if (owner) SetForegroundWindow(owner);
        OPENFILENAMEW ofn{};
        ofn.lStructSize = sizeof(ofn);
        ofn.hwndOwner = owner;
        ofn.lpstrFilter = L"macOS Apps & Installers (*.dmg;*.pkg;*.zip;*.gz;*.tgz;*.mpkg)\0*.dmg;*.pkg;*.zip;*.gz;*.tgz;*.mpkg\0All Files (*.*)\0*.*\0";
        ofn.lpstrFile = file_buf;
        ofn.nMaxFile = MAX_PATH * 4;
        ofn.lpstrTitle = L"Select a macOS Application (.dmg, .pkg, .zip)";
        ofn.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR;
        if (GetOpenFileNameW(&ofn)) {
            int len = WideCharToMultiByte(CP_UTF8, 0, file_buf, -1, nullptr, 0, nullptr, nullptr);
            if (len > 1) {
                out.resize(static_cast<size_t>(len - 1));
                WideCharToMultiByte(CP_UTF8, 0, file_buf, -1, out.data(), len, nullptr, nullptr);
            }
        }
        if (SUCCEEDED(hr)) CoUninitialize();
    });
    sta_dlg.join();
    return out;
}

std::string extract_http_body(const std::string& req) {
    return lsm::runtime::daemon_http_body(req);
}

std::string pick_storage_folder(const wchar_t* title = L"Choose a drive or folder for the macOS runtime") {
    std::string result;
    std::thread dialog([&] {
        const HRESULT initialized = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
        IFileOpenDialog* picker = nullptr;
        if (SUCCEEDED(CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&picker)))) {
            picker->SetOptions(FOS_PICKFOLDERS | FOS_FORCEFILESYSTEM | FOS_PATHMUSTEXIST | FOS_NOCHANGEDIR);
            picker->SetTitle(title);
            if (SUCCEEDED(picker->Show(FindWindowW(L"LsmNativeManagerWindow", nullptr)))) {
                IShellItem* item = nullptr;
                if (SUCCEEDED(picker->GetResult(&item))) {
                    PWSTR path = nullptr;
                    if (SUCCEEDED(item->GetDisplayName(SIGDN_FILESYSPATH, &path))) {
                        const int count = WideCharToMultiByte(CP_UTF8, 0, path, -1, nullptr, 0, nullptr, nullptr);
                        std::vector<char> utf8(count);
                        WideCharToMultiByte(CP_UTF8, 0, path, -1, utf8.data(), count, nullptr, nullptr);
                        result = utf8.data(); CoTaskMemFree(path);
                    }
                    item->Release();
                }
            }
            picker->Release();
        }
        if (SUCCEEDED(initialized)) CoUninitialize();
    });
    dialog.join(); return result;
}

std::atomic<bool> g_running{true};

BOOL WINAPI console_ctrl_handler(DWORD) {
    g_running.store(false);
    return TRUE;
}

// The Linux response head (parity item 111): reason phrase
// always "X", Content-Length first, charset-carrying JSON
// default, and CORS limited to the Manager origin instead of
// "*". The Manager is served from this daemon's own origin,
// so the narrower CORS changes nothing for it; the resolved
// manager port follows an explicit --port because main
// records it in the environment (parity item 110).
std::string http_response(
    int code, const std::string& body,
    const std::string& content_type =
        "application/json; charset=utf-8") {
    return lsm::runtime::daemon_http_response(
        code, body, lsm::core::resolve_manager_port(),
        content_type);
}

// Send a whole daemon response (parity item 222): the Linux
// send_all loop, so a partial Winsock send no longer truncates
// a large answer under a head promising the full
// Content-Length. Chunks stay within int range for send().
bool send_all_response(SOCKET client, const std::string& resp) {
    return lsm::runtime::daemon_http_send_all(
        resp, [client](const char* p, std::size_t n) -> long long {
            return send(client, p,
                        static_cast<int>(
                            std::min<std::size_t>(n, 1u << 20)),
                        0);
        });
}

// Visible error page for a missing Manager UI. Plain-text 404s render
// black-on-black inside the Manager window (transparent WebView2 over
// the dark window background), which looked like a hung black screen;
// carry our own dark background and light text instead.
std::string ui_not_found_page(const std::string& page, const std::string& ui_dir) {
    std::string shown_dir;
    for (char c : ui_dir) {
        if (c == '&') shown_dir += "&amp;";
        else if (c == '<') shown_dir += "&lt;";
        else if (c == '>') shown_dir += "&gt;";
        else shown_dir += c;
    }
    return "<!doctype html><html><head><meta charset=\"utf-8\">"
           "<title>WSM</title></head>"
           "<body style=\"background:#10121a;color:#f3f5fb;"
           "font-family:'Segoe UI',system-ui,sans-serif;margin:48px\">"
           "<h1>WSM Manager UI not found</h1>"
           "<p>The " + page + " page could not be loaded. The UI files "
           "were expected in:</p><p><code>" + shown_dir + "</code></p>"
           "<p>Reinstall WSM, or run the Manager from the folder that "
           "contains the <code>ui</code> folder.</p>"
           "</body></html>";
}

// The Manager UI sources are shared with the Linux build, where the
// product is LSM (Linux Subsystem for macOS); on Windows it is WSM
// (Windows Subsystem for macOS). Rewrite the product name while
// serving, leaving identifiers such as window.LSM_LOCALE_CATALOG and
// paths such as ~/Linux untouched.
std::string wsm_branding(std::string text) {
    // Product name and host-platform phrases. Deliberately phrase-
    // based, not a blanket Linux->Windows swap: guest paths such as
    // ~/Linux and identifiers must survive untouched.
    static const std::pair<const char*, const char*> phrases[] = {
        {"Linux Subsystem for macOS", "Windows Subsystem for macOS"},
        {"Mac apps, at home on Linux", "Mac apps, at home on Windows"},
        {"at home on Linux", "at home on Windows"},
        {"this Linux PC", "this Windows PC"},
        {"Linux shortcuts", "Windows shortcuts"},
        {"on your Linux desktop", "on your Windows desktop"},
        {"your Linux desktop", "your Windows desktop"},
        {"Start with Linux", "Start with Windows"},
        {"the Linux host", "the Windows host"},
        {"folder not found on Linux", "folder not found on Windows"},
        {"your Linux home is", "your Windows home is"},
        {"Enter a Linux folder path", "Enter a Windows folder path"},
        {"in a Linux terminal", "in a Windows terminal"},
        {"returns it to Linux", "returns it to Windows"},
        // Parity item 239 (audit C): shared-folder and
        // placeholder wording that still named Linux on
        // Windows. The guest-side ~/Linux paths are not
        // phrases here and stay untouched.
        {"Linux folders in macOS", "Windows folders in macOS"},
        {"Linux folder path", "Windows folder path"},
        {"Linux home in macOS", "Windows home in macOS"},
        {"Your Linux home is", "Your Windows home is"},
        {"Linux file manager", "Windows file manager"},
        {"/home/you/Documents", "C:\Users\you\Documents"},
        {"/home/you/.local/share/lsm", "C:\Users\you\AppData\Local\LSM"},
        {"/home/you/macos.img.gz", "C:\Users\you\macos.img.gz"},
        {"KVM is not available. Check /dev/kvm permissions and "
         "virtualization in BIOS/UEFI.",
         "Windows Hypervisor Platform (WHPX) is not available. "
         "Enable virtualization in BIOS/UEFI and the Windows "
         "Hypervisor Platform feature, then check again."},
    };
    for (const auto& [from, to] : phrases) {
        const std::string f = from, t = to;
        for (size_t pos = 0; (pos = text.find(f, pos)) != std::string::npos; pos += t.size())
            text.replace(pos, f.size(), t);
    }
    for (size_t pos = 0; (pos = text.find("LSM", pos)) != std::string::npos; pos += 3) {
        const bool prev_ok = pos == 0 ||
            !(std::isalnum(static_cast<unsigned char>(text[pos - 1])) || text[pos - 1] == '_');
        const size_t after = pos + 3;
        const bool next_ok = after >= text.size() ||
            !(std::isalnum(static_cast<unsigned char>(text[after])) || text[after] == '_');
        if (prev_ok && next_ok) text.replace(pos, 3, "WSM");
    }
    return text;
}

// Parity item 239 (audit C): storage validate and apply must
// judge the same destination by the same conditions. The
// destination derivation (append LSM-Runtime unless the
// folder already is one) and the mode-specific free-space
// floor live here once: fresh needs the full install floor,
// an import only its required bytes plus slack.
std::filesystem::path storage_dest_for(const std::string& expanded) {
    std::filesystem::path dest = std::filesystem::u8path(expanded);
    if (dest.filename() != "LSM-Runtime" &&
        !std::filesystem::is_directory(dest / "runtime"))
        dest /= "LSM-Runtime";
    return dest;
}
uint64_t storage_min_free_bytes(const std::string& body) {
    if (lsm::runtime::daemon_json_string(body, "mode") == "import") {
        const long long required =
            lsm::runtime::daemon_json_ll(body, "required_bytes", 0);
        return (required > 0 ? static_cast<uint64_t>(required) : 0) +
               (64ull << 20);
    }
    return lsm::runtime::kFreshInstallStorageMinFreeBytes;
}
std::string path_utf8(const std::filesystem::path& path) {
    const auto u8 = path.u8string();
    return std::string(reinterpret_cast<const char*>(u8.data()), u8.size());
}

// True when another VM's app library still lists this app, so its
// legacy (pre-per-VM) shortcut must survive this VM's removal.
bool app_listed_in_other_vm(const std::string& root,
                            const std::string& exclude_vm,
                            const std::string& app_id) {
    std::error_code ec;
    const auto dir = std::filesystem::path(root) / "runtime" / "config" / "apps";
    for (const auto& e : std::filesystem::directory_iterator(dir, ec)) {
        if (e.path().extension() != ".json") continue;
        const std::string vm = e.path().stem().string();
        if (vm == exclude_vm) continue;
        lsm::runtime::AppRegistry reg(
            lsm::runtime::app_registry_path(root, vm));
        reg.load();
        lsm::runtime::AppBundleInfo info;
        if (reg.find(app_id, info)) return true;
    }
    return false;
}

// The app's icon as PNG: the PNG payload stored inside the .ico written at import time.
std::string icon_png_cached(const std::string& root, const lsm::runtime::AppBundleInfo& info) {
    std::string ico = lsm::runtime::app_icon_cache_path(root, info.id, ".ico");
    // Parity item 201: rebuild a missing/empty/stale .ico
    // from the current icon_path (usually the apps-sync
    // cached PNG), not only a missing one.
    // Parity item 269: a failed refresh is logged by
    // name; the answer bytes/status are unchanged (the
    // stale .ico below, or the 404 when none remains).
    if (lsm::runtime::app_icon_cache_refresh_needed(ico, info.icon_path)) {
        const bool converted =
            lsm::runtime::convert_icns_to_ico(info.icon_path, ico);
        const std::string warning =
            lsm::runtime::app_icon_cache_warning(
                info.name,
                lsm::runtime::app_icon_cache_warm(
                    true, converted,
                    lsm::runtime::app_icon_cache_usable(ico)));
        if (!warning.empty())
            std::cerr << "[lsmd] " << warning << "\n";
    }
    std::ifstream f(ico, std::ios::binary);
    if (!f) return {};
    std::string d((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    auto p = d.find("\x89PNG");
    return p == std::string::npos ? std::string{} : d.substr(p);
}

// Collects logs to the actual Desktop (which can be redirected to OneDrive), with fallbacks.
bool export_diagnostics(const std::string& root, const std::string& vm,
                        std::string& out_path) {
    namespace fs = std::filesystem;
    char user[256] = {}; DWORD n = sizeof(user); GetUserNameA(user, &n);
    char prof[MAX_PATH] = {}; GetEnvironmentVariableA("USERPROFILE", prof, MAX_PATH);
    auto redact = [&](std::string s) {
        for (const std::string& needle : {std::string(prof), std::string(user)}) {
            if (needle.size() < 2) continue;
            for (size_t p; (p = s.find(needle)) != std::string::npos;) s.replace(p, needle.size(), "<redacted>");
        }
        return s;
    };
    auto tail = [](const fs::path& p, size_t max) {
        std::ifstream f(p, std::ios::binary);
        if (!f) return std::string("(missing)\n");
        std::string d((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
        return d.size() > max ? d.substr(d.size() - max) : d;
    };
    std::ostringstream r;
    r << "WSM diagnostic report\nVM: " << vm << "\n\n";
    r << "Daemon build: " << lsm::kLsmVersion << " / desktop-recovery / paced-input / system-apps (" << __DATE__ << " " << __TIME__ << ")\n";
    MEMORYSTATUSEX ms{}; ms.dwLength = sizeof(ms); GlobalMemoryStatusEx(&ms);
    r << "Host RAM: " << (ms.ullTotalPhys >> 20) << " MiB total, " << (ms.ullAvailPhys >> 20) << " MiB free\n";
    r << "Host commit: " << (ms.ullAvailPageFile >> 20) << " MiB available, " << (ms.ullTotalPageFile >> 20) << " MiB limit\n";
    // The served VM's files (parity item 43), not a hardcoded folder.
    const auto vm_paths = lsm::runtime::diagnostic_vm_paths(fs::path(root), vm);
    r << "\n== vm.toml ==\n" << tail(vm_paths.vm_toml, 8192);
    r << "\n== runtime log (tail) ==\n" << tail(vm_paths.runtime_log, 64 * 1024);
    r << "\n== setup log (tail) ==\n" << tail(fs::path(root) / "logs" / "provision.log", 64 * 1024);
    r << "\n== daemon runtime log (tail) ==\n" << tail(vm_paths.daemon_qemu_log, 32 * 1024);
    r << "\n== serial (tail) ==\n" << tail(vm_paths.daemon_serial_log, 16 * 1024);
    {
        std::error_code aec;
        const fs::path apps_dir = fs::path(root) / "runtime" / "config" / "apps";
        for (const auto& e : fs::directory_iterator(apps_dir, aec)) {
            if (e.path().extension() == ".json")
                r << "\n== apps/" << e.path().filename().string() << " ==\n"
                  << tail(e.path(), 32 * 1024);
        }
        r << "\n== apps.json (legacy) ==\n"
          << tail(fs::path(root) / "runtime" / "config" / "apps.json", 32 * 1024);
    }
    char stamp[32]; SYSTEMTIME st; GetLocalTime(&st);
    snprintf(stamp, sizeof(stamp), "%04d%02d%02d-%02d%02d%02d-%03d", st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond, st.wMilliseconds);
    std::vector<fs::path> locations;
    PWSTR desktop = nullptr;
    if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_Desktop, 0, nullptr, &desktop)) && desktop) locations.emplace_back(desktop);
    CoTaskMemFree(desktop);
    std::error_code ec;
    const fs::path logs = fs::path(root) / "logs";
    fs::create_directories(logs, ec);
    locations.push_back(logs);
    wchar_t temp[MAX_PATH]{};
    DWORD temp_len = GetTempPathW(MAX_PATH, temp);
    if (temp_len > 0 && temp_len < MAX_PATH) locations.emplace_back(temp);
    const bool saved = lsm::runtime::write_diagnostic_report(locations, lsm::runtime::diagnostic_report_filename(stamp), redact(r.str()), out_path);
    if (saved) {
        for (const char* screen : {"installer-error-screen", "last-installer-screen", "last-account-screen", "last-signin-screen"}) {
            std::vector<uint8_t> bmp;
            if (!lsm::core::ppm_file_to_bmp_bytes((logs / (std::string(screen) + ".ppm")).string(), bmp)) continue;
            fs::path image(out_path); image.replace_extension(std::string(".") + screen + ".bmp");
            std::ofstream output(image, std::ios::binary);
            output.write(reinterpret_cast<const char*>(bmp.data()), static_cast<std::streamsize>(bmp.size()));
            if (output) std::ofstream(out_path, std::ios::app) << "\nSaved setup failure image: " << image.filename().string() << "\n";
        }
    }
    return saved;
}

// WindowMode (rootless app windows) is the LSM implementation
// standard and the default: the QEMU desktop window stays parked
// off-screen and Mac apps appear as individual Windows windows via
// the compositor. Desktop mode is the explicit alternative: the full
// macOS desktop window is shown and rootless windows hide. The mode
// is persisted by the daemon (runtime\config\display-mode) and
// exposed at /api/settings/display-mode, same contract as Linux.
std::atomic<bool> g_desktop_mode{false};

// The macOS runtime must stay invisible in WindowMode: any top-level
// window owned by a QEMU process is parked off-screen.
void hide_runtime_windows_once() {
    if (g_desktop_mode.load()) return;
    std::vector<DWORD> pids;
    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    PROCESSENTRY32W pe{}; pe.dwSize = sizeof(pe);
    if (snap == INVALID_HANDLE_VALUE) return;
    if (Process32FirstW(snap, &pe)) do {
        if (_wcsicmp(pe.szExeFile, L"qemu-system-x86_64.exe") == 0) pids.push_back(pe.th32ProcessID);
    } while (Process32NextW(snap, &pe));
    CloseHandle(snap);
    if (pids.empty()) return;
    EnumWindows([](HWND h, LPARAM l) -> BOOL {
        auto* v = reinterpret_cast<std::vector<DWORD>*>(l);
        DWORD pid = 0; GetWindowThreadProcessId(h, &pid);
        // SW_HIDE would stall reims-vgpu's swapchain and freeze the guest's display, so the window
        // stays rendered but off-screen, out of the taskbar and Alt+Tab, and click-through.
        for (DWORD p : *v) if (p == pid) {
            wchar_t cls[64]{}; GetClassNameW(h, cls, 64);
            if (wcscmp(cls, L"IME") == 0 || wcscmp(cls, L"MSCTFIME UI") == 0) continue;
            RECT r{}; GetWindowRect(h, &r);
            LONG_PTR ex = GetWindowLongPtrW(h, GWL_EXSTYLE);
            if ((ex & WS_EX_TOOLWINDOW) && r.left <= -30000) continue;  // already parked
            ex = (ex | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE | WS_EX_TRANSPARENT) & ~WS_EX_APPWINDOW;
            SetWindowLongPtrW(h, GWL_EXSTYLE, ex);
            SetWindowPos(h, HWND_BOTTOM, -32000, -32000, r.right - r.left, r.bottom - r.top,
                         SWP_NOACTIVATE | SWP_SHOWWINDOW | SWP_FRAMECHANGED);
        }
        return TRUE;
    }, reinterpret_cast<LPARAM>(&pids));
}

// Desktop mode: bring the parked QEMU window back on-screen as a
// normal taskbar window and activate it. Returns true when a QEMU
// window was verifiably raised. The window was never SW_HIDE-n (that
// stalls reims-vgpu's swapchain), so unparking is just style +
// position, and re-parking on return to WindowMode is the inverse.
// Parity item 236: every Win32 result is checked (shared
// lsm/desktop_open_answers.hpp); raised is claimed only for a
// window whose class/rect/style read, style rewrite and on-screen
// move all succeeded, so desktop/open cannot answer already_open
// over a window that stayed parked or click-through.
// SetForegroundWindow stays best-effort after the verified move:
// the foreground lock can refuse a background daemon even when the
// window is shown, and that must not turn a visible desktop into
// needs_restart.
bool show_runtime_windows_once() {
    std::vector<DWORD> pids;
    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    PROCESSENTRY32W pe{}; pe.dwSize = sizeof(pe);
    if (snap == INVALID_HANDLE_VALUE) return false;
    if (Process32FirstW(snap, &pe)) do {
        if (_wcsicmp(pe.szExeFile, L"qemu-system-x86_64.exe") == 0) pids.push_back(pe.th32ProcessID);
    } while (Process32NextW(snap, &pe));
    CloseHandle(snap);
    if (pids.empty()) return false;
    struct Ctx {
        std::vector<DWORD>* pids;
        lsm::runtime::RuntimeWindowRaiseResult result;
    };
    Ctx ctx{&pids, {}};
    // An EnumWindows failure before any window is raised leaves
    // raised at zero, which already answers false below.
    EnumWindows([](HWND h, LPARAM l) -> BOOL {
        auto* ctx = reinterpret_cast<Ctx*>(l);
        DWORD pid = 0; GetWindowThreadProcessId(h, &pid);
        for (DWORD p : *ctx->pids) if (p == pid) {
            bool class_read = false, rect_read = false,
                 style_read = false, style_written = false,
                 moved = false, gone = false;
            wchar_t cls[64]{};
            class_read = GetClassNameW(h, cls, 64) > 0;
            if (!class_read)
                gone = GetLastError() == ERROR_INVALID_WINDOW_HANDLE;
            else if (wcscmp(cls, L"IME") == 0 || wcscmp(cls, L"MSCTFIME UI") == 0)
                continue;
            RECT r{};
            if (class_read) {
                rect_read = GetWindowRect(h, &r) != FALSE;
                if (!rect_read)
                    gone = GetLastError() == ERROR_INVALID_WINDOW_HANDLE;
            }
            LONG_PTR ex = 0;
            if (rect_read) {
                // Zero is a valid style and a valid previous
                // style; only GetLastError tells failure apart.
                SetLastError(0);
                ex = GetWindowLongPtrW(h, GWL_EXSTYLE);
                style_read = ex != 0 || GetLastError() == 0;
                if (!style_read)
                    gone = GetLastError() == ERROR_INVALID_WINDOW_HANDLE;
            }
            if (style_read) {
                ex = (ex & ~(WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE | WS_EX_TRANSPARENT)) | WS_EX_APPWINDOW;
                SetLastError(0);
                style_written = SetWindowLongPtrW(h, GWL_EXSTYLE, ex) != 0 ||
                                GetLastError() == 0;
                if (!style_written)
                    gone = GetLastError() == ERROR_INVALID_WINDOW_HANDLE;
            }
            if (style_written) {
                const int w = r.right - r.left, hh = r.bottom - r.top;
                int x = r.left, y = r.top;
                if (x <= -30000 || y <= -30000) {
                    // Was parked: center on the primary monitor work area.
                    RECT work{}; SystemParametersInfoW(SPI_GETWORKAREA, 0, &work, 0);
                    x = work.left + ((work.right - work.left) - w) / 2;
                    y = work.top + ((work.bottom - work.top) - hh) / 2;
                    if (x < work.left) x = work.left;
                    if (y < work.top) y = work.top;
                }
                moved = SetWindowPos(h, HWND_TOP, x, y, w, hh,
                                     SWP_SHOWWINDOW | SWP_FRAMECHANGED) != FALSE;
                if (!moved)
                    gone = GetLastError() == ERROR_INVALID_WINDOW_HANDLE;
            }
            const auto outcome = lsm::runtime::runtime_window_raise_outcome(
                class_read, rect_read, style_read, style_written, moved, gone);
            lsm::runtime::runtime_window_raise_record(ctx->result, outcome);
            if (outcome == lsm::runtime::RuntimeWindowRaiseOutcome::Raised)
                SetForegroundWindow(h);  // best-effort activation, see above
        }
        return TRUE;
    }, reinterpret_cast<LPARAM>(&ctx));
    return lsm::runtime::runtime_windows_raised(ctx.result);
}

struct ProvisionState {
    std::mutex mutex;
    bool running = false;
    std::string stage = "idle";
    int percent = 0;
    int exit_code = 0;
    HANDLE proc = nullptr;
    std::vector<std::string> logs;

    void append_log(const std::string& line) {
        std::lock_guard<std::mutex> lock(mutex);
        logs.push_back(line);
        if (logs.size() > 250) logs.erase(logs.begin());

        // Infer real progress stage from reims-ctl / deploy-agent output
        if (line.find("download") != std::string::npos || line.find("Download") != std::string::npos || line.find("Fetching") != std::string::npos) {
            stage = "Downloading macOS installer from Apple...";
            if (percent < 35) percent = 35;
        } else if (line.find("OpenCore") != std::string::npos || line.find("opencore") != std::string::npos) {
            stage = "Configuring OpenCore & LSM Metal drivers...";
            if (percent < 65) percent = 65;
        } else if (line.find("disk") != std::string::npos || line.find("qcow2") != std::string::npos || line.find("Creating") != std::string::npos) {
            stage = "Allocating APFS virtual disk on " + lsm::core::resolve_lsm_root() + "...";
            if (percent < 80) percent = 80;
        } else if (line.find("Starting") != std::string::npos || line.find("QEMU") != std::string::npos) {
            stage = "Booting WHPX macOS environment...";
            if (percent < 92) percent = 92;
        } else if (line.find("Guest agent deployed") != std::string::npos) {
            stage = "LSM Guest Agent installed and running";
            percent = 100;
        }
    }

    bool start_command(const std::string& cmdline, const std::string& initial_stage) {
        std::lock_guard<std::mutex> lock(mutex);
        if (running) return false;
        logs.clear();
        running = true;
        stage = initial_stage;
        percent = 10;
        exit_code = 0;

        SECURITY_ATTRIBUTES sa{};
        sa.nLength = sizeof(sa);
        sa.bInheritHandle = TRUE;
        HANDLE hRead = nullptr, hWrite = nullptr;
        if (!CreatePipe(&hRead, &hWrite, &sa, 0)) {
            running = false;
            stage = "Failed to create output pipe";
            return false;
        }
        SetHandleInformation(hRead, HANDLE_FLAG_INHERIT, 0);

        SetEnvironmentVariableA("XDG_DATA_HOME", (lsm::core::resolve_lsm_root() + "\\runtime").c_str());
        SetEnvironmentVariableA("XDG_CACHE_HOME", (lsm::core::resolve_lsm_root() + "\\cache").c_str());

        STARTUPINFOA si{};
        si.cb = sizeof(si);
        si.dwFlags = STARTF_USESTDHANDLES;
        si.hStdOutput = hWrite;
        si.hStdError = hWrite;
        PROCESS_INFORMATION pi{};

        std::string mutable_cmd = cmdline;
        BOOL ok = lsm::runtime::create_owned_process_a(nullptr, mutable_cmd.data(), nullptr, nullptr, TRUE,
                                 CREATE_NO_WINDOW, nullptr, (lsm::core::resolve_lsm_root() + "\\runtime").c_str(), &si, &pi);
        CloseHandle(hWrite);
        if (!ok) {
            CloseHandle(hRead);
            running = false;
            stage = "Failed to launch provisioning process";
            return false;
        }
        CloseHandle(pi.hThread);
        proc = pi.hProcess;

        std::thread([this, hRead, hProc = pi.hProcess]() {
            char buf[512];
            DWORD read = 0;
            std::string partial;
            while (ReadFile(hRead, buf, sizeof(buf) - 1, &read, nullptr) && read > 0) {
                buf[read] = '\0';
                partial += buf;
                size_t pos = 0;
                while ((pos = partial.find('\n')) != std::string::npos) {
                    std::string line = partial.substr(0, pos);
                    if (!line.empty() && line.back() == '\r') line.pop_back();
                    if (!line.empty()) append_log(line);
                    partial.erase(0, pos + 1);
                }
            }
            if (!partial.empty()) append_log(partial);
            CloseHandle(hRead);

            WaitForSingleObject(hProc, INFINITE);
            DWORD code = 0;
            GetExitCodeProcess(hProc, &code);

            {
                std::lock_guard<std::mutex> lk(mutex);
                // Cleared before the handle
                // closes (parity item 213):
                // cancel() reads `proc` under
                // this mutex, so a non-null
                // handle is still open.
                proc = nullptr;
                exit_code = static_cast<int>(code);
                running = false;
                if (code == 0) {
                    percent = 100;
                    stage = "Completed successfully";
                } else {
                    stage = "Exited with code " + std::to_string(code);
                }
            }
            CloseHandle(hProc);
        }).detach();
        return true;
    }

    // Parity item 213: report whether
    // the legacy job is actually
    // stopped. No process, or one that
    // already exited before the reader
    // thread cleared the handle, is
    // stopped; only a live process
    // TerminateProcess refuses is a
    // failure. The mutex is the same
    // one the reader thread clears
    // `proc` under, so the handle
    // cannot be closed mid-check.
    bool cancel() {
        std::lock_guard<std::mutex> lock(mutex);
        if (!proc) return true;
        if (WaitForSingleObject(proc, 0) ==
            WAIT_OBJECT_0)
            return true;
        return TerminateProcess(proc, 1) != FALSE;
    }

    // Parity item 97: the legacy job state is
    // appended after the Linux setup-progress
    // fields (see provision_status_answers.hpp);
    // it no longer answers /api/provision/status
    // on its own.
    lsm::runtime::LegacyProvisionStatus legacy_status() {
        std::lock_guard<std::mutex> lock(mutex);
        lsm::runtime::LegacyProvisionStatus legacy;
        legacy.running = running;
        legacy.stage = stage;
        legacy.percent = percent;
        legacy.exit_code = exit_code;
        legacy.reims_ctl_ready = std::filesystem::exists(
            lsm::core::resolve_lsm_root() +
            "\\cache\\cargo\\bin\\reims-ctl.exe");
        legacy.qemu_ready = std::filesystem::exists(
            lsm::core::resolve_lsm_root() +
            "\\runtime\\reims-ctl\\qemu\\current\\bin\\qemu-system-x86_64.exe");
        legacy.logs = logs;
        return legacy;
    }
};

std::string vm_state_to_string(lsm::core::VmState s) {
    switch (s) {
        case lsm::core::VmState::NotInstalled:    return "not_installed";
        case lsm::core::VmState::Stopped:         return "stopped";
        case lsm::core::VmState::Starting:        return "starting";
        case lsm::core::VmState::Booting:         return "booting";
        case lsm::core::VmState::WaitingForGuest: return "waiting_for_guest";
        case lsm::core::VmState::Ready:           return "ready";
        case lsm::core::VmState::Paused:          return "paused";
        case lsm::core::VmState::Stopping:        return "stopping";
        case lsm::core::VmState::Crashed:         return "crashed";
    }
    return "unknown";
}

} // namespace

// What kind of drive holds the runtime. macOS reads its disk constantly; on a spinning or USB
// disk everything (boot, app launch, even drawing) waits on it, so LSM says so.
struct StorageInfo { std::string bus; bool spinning = false; bool removable = false; };
StorageInfo probe_storage(const std::string& path) {
    StorageInfo out;
    if (path.size() < 2 || path[1] != ':') return out;
    std::string dev = std::string("\\\\.\\") + path.substr(0, 2);
    HANDLE h = CreateFileA(dev.c_str(), 0, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, 0, nullptr);
    if (h == INVALID_HANDLE_VALUE) return out;
    DWORD got = 0;
    STORAGE_PROPERTY_QUERY q{};
    q.PropertyId = StorageDeviceProperty; q.QueryType = PropertyStandardQuery;
    std::vector<uint8_t> buf(1024);
    if (DeviceIoControl(h, IOCTL_STORAGE_QUERY_PROPERTY, &q, sizeof(q), buf.data(), static_cast<DWORD>(buf.size()), &got, nullptr)) {
        auto* d = reinterpret_cast<STORAGE_DEVICE_DESCRIPTOR*>(buf.data());
        out.removable = d->RemovableMedia != 0;
        switch (d->BusType) {
            case BusTypeUsb: out.bus = "usb"; break;
            case BusTypeNvme: out.bus = "nvme"; break;
            case BusTypeSata: case BusTypeAta: out.bus = "sata"; break;
            default: out.bus = "other"; break;
        }
    }
    q.PropertyId = StorageDeviceSeekPenaltyProperty;
    DEVICE_SEEK_PENALTY_DESCRIPTOR sp{};
    if (DeviceIoControl(h, IOCTL_STORAGE_QUERY_PROPERTY, &q, sizeof(q), &sp, sizeof(sp), &got, nullptr))
        out.spinning = sp.IncursSeekPenalty != 0;
    CloseHandle(h);
    return out;
}

struct WindowStreamerHook { lsm::runtime::WindowStreamer* streamer; lsm::runtime::RuntimeHost* runtime; };
WindowStreamerHook* g_end_hook = nullptr;

LRESULT CALLBACK end_session_proc(HWND h, UINT msg, WPARAM wp, LPARAM lp) {
    if (msg == WM_QUERYENDSESSION) {
        ShutdownBlockReasonCreate(h, L"Closing your Mac apps safely");
        return TRUE;
    }
    if (msg == WM_ENDSESSION && wp && g_end_hook) {
        auto st = g_end_hook->runtime->status().state;
        if (st == lsm::runtime::RtState::Paused) { std::string e; g_end_hook->runtime->resume(e); Sleep(1500); }
        if (st == lsm::runtime::RtState::Running || st == lsm::runtime::RtState::Paused) {
            g_end_hook->streamer->quick("sync; sudo shutdown -h now", nullptr, 8000);
            for (int i = 0; i < 90 && g_end_hook->runtime->status().pid; ++i) Sleep(500);   // up to 45 s
        }
        ShutdownBlockReasonDestroy(h);
        return 0;
    }
    return DefWindowProcW(h, msg, wp, lp);
}

// cpus and memory (MB) of the runtime, as reims-ctl will start it.
// Size of the served VM (parity item 43), not a hardcoded lsm-default.
std::pair<int, int> runtime_size(const std::string& vm) {
    const auto paths = lsm::runtime::diagnostic_vm_paths(
        std::filesystem::path(lsm::core::resolve_lsm_root()), vm);
    std::ifstream f(paths.vm_toml);
    std::string text((std::istreambuf_iterator<char>(f)),
                     std::istreambuf_iterator<char>());
    return lsm::runtime::parse_runtime_size_toml(text);
}

int main(int argc, char** argv) {
    SetConsoleCtrlHandler(console_ctrl_handler, TRUE);
    if (!lsm::runtime::initialize_child_processes()) return 1;

    WSADATA wsa{};
    if (WSAStartup(MAKEWORD(2, 2), &wsa) != 0) {
        std::cerr << "[lsmd] WSAStartup failed\n";
        return 1;
    }

    // Linux daemon arguments (parity item 110): --root/--port
    // name the root and Manager port this daemon serves. An
    // explicit choice is recorded in the environment first so
    // every root/port resolver below (selected VM, registry
    // isolation, UI dir, child processes) follows the same
    // root instead of the default installation.
    const auto daemon_args = lsm::runtime::parse_daemon_args(
        argc, argv, lsm::core::resolve_lsm_root(),
        lsm::core::resolve_manager_port());
    if (daemon_args.root_given && !daemon_args.root.empty()) {
        SetEnvironmentVariableA("WSM_ROOT", daemon_args.root.c_str());
        SetEnvironmentVariableA("LSM_ROOT", daemon_args.root.c_str());
    }
    if (daemon_args.port_given) {
        const std::string port_text =
            std::to_string(daemon_args.port);
        SetEnvironmentVariableA("WSM_MANAGER_PORT", port_text.c_str());
        SetEnvironmentVariableA("LSM_MANAGER_PORT", port_text.c_str());
    }
    const std::string lsm_root = daemon_args.root;
    const uint16_t daemon_port = daemon_args.port;
    // Keep existing installations on their legacy registry; isolate new installations so
    // another copy's lsm-default cannot block creation or be accidentally controlled.
    if (!GetEnvironmentVariableA("REIMS_CTL_CONFIG_DIR", nullptr, 0) &&
        lsm::runtime::should_isolate_reims_registry(lsm_root)) {
        const auto registry_dir = lsm::runtime::isolated_reims_registry_dir(lsm_root);
        std::error_code ec;
        std::filesystem::create_directories(registry_dir, ec);
        if (ec || !SetEnvironmentVariableA("REIMS_CTL_CONFIG_DIR", registry_dir.string().c_str())) {
            std::cerr << "[lsmd] Failed to configure the isolated runtime registry\n";
            return 1;
        }
    }
    // The UI may live in the install/source tree while lsm_root is a
    // user-chosen storage folder; resolve it independently so the
    // Manager is never served a 404 from a root that has no UI.
    // A root holding a complete VM under a non-default name (imported
    // or provisioned by an older build) has no runtime-ready marker;
    // adopt it before resolving the current VM so the Manager opens
    // its main UI and serves that VM instead of the setup wizard.
    if (const std::string adopted = lsm::core::adopt_existing_runtime(lsm_root);
        !adopted.empty())
        std::cerr << "[lsmd] Adopted existing VM '" << adopted
                  << "' as the ready runtime\n";
    const std::string ui_dir = lsm::core::resolve_manager_ui_dir(lsm_root);
    std::cerr << "[lsmd] WSM root: " << lsm_root << ", Manager UI: " << ui_dir << "\n";

    lsm::core::VmManager vm;
    lsm::core::VmConfig vm_cfg;
    lsm::core::compute_recommended_guest_resources(vm_cfg.vcpus, vm_cfg.ram_mb);
    vm_cfg.shared_dir = lsm_root + "\\fs";
    ProvisionState provision;
    const std::string current_vm = lsm::core::resolve_vm_name();
    {
        // Parity item 63: a setup-running marker left by a daemon
        // that died mid-setup used to block every later start
        // forever ("macOS is still being set up"), because the
        // marker named no owner. It records its owner now, and
        // readers already ignore a dead owner's marker; sweep it
        // here too, plus a legacy ownerless marker when no other
        // daemon answers on the Manager port (a live daemon's
        // setup is never cleared from under it).
        bool other_daemon_live = false;
        SOCKET probe = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
        if (probe != INVALID_SOCKET) {
            sockaddr_in addr{};
            addr.sin_family = AF_INET;
            addr.sin_port = htons(daemon_port);
            addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
            other_daemon_live =
                connect(probe, reinterpret_cast<sockaddr*>(&addr),
                        sizeof(addr)) == 0;
            closesocket(probe);
        }
        if (lsm::runtime::clear_stale_setup_lock(lsm_root,
                                                 other_daemon_live))
            std::cerr << "[lsmd] Cleared a stale setup-running "
                         "marker from a previous daemon\n";
    }
    lsm::runtime::Provisioner provisioner(lsm_root);
    // Parity item 48: setup/resume/repair drive the served VM,
    // not the provisioner constructor's lsm-default.
    provisioner.set_vm_name(current_vm);
    lsm::runtime::RuntimeHost runtime(lsm_root, current_vm);
    lsm::compositor::RootlessCompositor compositor;
    lsm::services::ClipboardBridge clipboard;
    lsm::services::WasapiAudioBridge audio;
    lsm::services::SharedFolderManager shared_folders;
    // Per-VM app library (Linux layout): runtime\config\apps\<vm>.json.
    // The legacy single apps.json belonged to the VM that was current
    // before per-VM libraries; migrate it to that VM once so another
    // VM never inherits its apps.
    lsm::runtime::migrate_legacy_app_registry(lsm_root, current_vm);
    lsm::runtime::AppRegistry apps(
        lsm::runtime::app_registry_path(lsm_root, current_vm));
    apps.load();
    const std::string hidden_apps_file =
        lsm::runtime::hidden_apps_path(lsm_root, current_vm);
    // Parity item 255: the legacy owner claims below (and
    // their copies) discarded their results, so a claim that
    // never landed let a VM served later claim the record
    // too. Persisted means read back after close (items
    // 248/252/253); a failure logs the shared line naming
    // the record and VM, answers unchanged.
    auto claim_legacy_owner = [&](const std::string& record,
                                  const std::string& owner_file) {
        {
            std::ofstream out(owner_file, std::ios::trunc);
            out << current_vm << "\n";
            out.close();
        }
        std::string saved;
        {
            std::ifstream in(owner_file);
            std::getline(in, saved);
            while (!saved.empty() &&
                   (saved.back() == '\r' ||
                    saved.back() == '\n' ||
                    saved.back() == ' '))
                saved.pop_back();
        }
        const std::string log =
            lsm::runtime::legacy_owner_claim_log(
                record, current_vm,
                lsm::runtime::internal_save_readback_matches(
                    current_vm, saved));
        if (!log.empty())
            std::cerr << "[lsmd] " << log << "\n";
    };
    auto copy_legacy_record = [&](const std::string& record,
                                  const std::string& from,
                                  const std::string& to) {
        std::error_code cec;
        std::filesystem::copy_file(from, to, cec);
        const std::string log =
            lsm::runtime::legacy_record_copy_log(
                record, current_vm, !cec);
        if (!log.empty())
            std::cerr << "[lsmd] " << log << "\n";
    };
    {
        // Parity item 69: pre-per-VM hidden-apps.txt was copied
        // into whichever VM was served, with no owner recorded,
        // so every VM served later copied it too and apps removed
        // from one VM stayed hidden in all of them. Claim it once
        // for the VM served at first start (or for the recorded
        // legacy app-library owner), like recent-apps below.
        const std::string legacy_hidden =
            lsm::runtime::legacy_hidden_apps_path(lsm_root);
        const std::string hidden_owner_file =
            lsm::runtime::legacy_hidden_apps_owner_path(lsm_root);
        std::error_code hec;
        if (!hidden_apps_file.empty() &&
            std::filesystem::is_regular_file(legacy_hidden, hec)) {
            std::string recorded;
            {
                std::ifstream f(hidden_owner_file);
                std::getline(f, recorded);
                while (!recorded.empty() &&
                       (recorded.back() == '\r' ||
                        recorded.back() == '\n' ||
                        recorded.back() == ' '))
                    recorded.pop_back();
            }
            // A legacy app-library owner whose VM folder is gone
            // no longer attributes the list; it must not block
            // every later VM from claiming it forever.
            std::string library_owner =
                lsm::runtime::legacy_app_registry_owner(lsm_root);
            if (!library_owner.empty() &&
                (!lsm::runtime::served_vm_name_valid(library_owner) ||
                 !std::filesystem::is_directory(
                     lsm_root + "\\runtime\\reims-ctl\\vms\\" +
                         library_owner,
                     hec)))
                library_owner.clear();
            hec.clear();
            if (lsm::runtime::hidden_apps_legacy_claimable(
                    recorded, library_owner, current_vm)) {
                if (lsm::runtime::hidden_apps_should_migrate(
                        std::filesystem::exists(hidden_apps_file, hec),
                        true, recorded, library_owner, current_vm)) {
                    copy_legacy_record("hidden-apps list",
                                       legacy_hidden,
                                       hidden_apps_file);
                }
                // Claim even when the per-VM list already existed
                // (or the copy failed and a later start of this
                // same VM retries it): the legacy list is this
                // VM's, never a later-served VM's.
                if (recorded.empty())
                    claim_legacy_owner("hidden-apps list",
                                       hidden_owner_file);
            }
        }
    }
    {
        // Parity item 59: the streamer's recent-apps list was one
        // file shared by every VM, so another VM's recent apps
        // were prewarmed in this VM's guest. It is per-VM now
        // (recent-apps-<vm>.txt, the streamer's pinned VM). The
        // legacy shared list is copied once to the VM served at
        // first start -- like hidden-apps above -- only when that
        // VM has no per-VM list yet, and the claiming VM is
        // recorded so a VM served later never inherits it.
        const std::string recent_file =
            lsm::runtime::recent_apps_path(lsm_root, current_vm);
        const std::string legacy_recent =
            lsm::runtime::legacy_recent_apps_path(lsm_root);
        const std::string recent_owner_file =
            lsm::runtime::legacy_recent_apps_owner_path(lsm_root);
        std::error_code rec;
        if (!recent_file.empty() &&
            std::filesystem::is_regular_file(legacy_recent, rec)) {
            std::string recorded;
            {
                std::ifstream f(recent_owner_file);
                std::getline(f, recorded);
                while (!recorded.empty() &&
                       (recorded.back() == '\r' ||
                        recorded.back() == '\n' ||
                        recorded.back() == ' '))
                    recorded.pop_back();
            }
            if (lsm::runtime::recent_apps_legacy_claimable(
                    recorded, current_vm)) {
                if (lsm::runtime::recent_apps_should_migrate(
                        std::filesystem::exists(recent_file, rec), true,
                        recorded, current_vm)) {
                    copy_legacy_record("recent-apps list",
                                       legacy_recent, recent_file);
                }
                // Claim even when the per-VM list already existed
                // (or the copy failed and a later start of this
                // same VM retries it): the legacy list is this
                // VM's, never a later-served VM's.
                if (recorded.empty())
                    claim_legacy_owner("recent-apps list",
                                       recent_owner_file);
            }
        }
    }

    {
        // Parity item 60: the post-setup cleanup one-shot
        // (setup-cleaned) and the Settings compact request
        // (compact-pending) were single markers shared by every
        // VM, so a VM provisioned after another VM's cleanup
        // never got its own, and a compact asked for one VM was
        // consumed by whichever VM was served at the idle tick.
        // Both are per-VM now (setup-cleaned-<vm>,
        // compact-pending-<vm>); each legacy shared marker is
        // copied once to the VM served at first start and
        // claimed in its .<marker>-legacy-owner file, like
        // recent-apps above, so a VM served later never
        // inherits it.
        const auto claim_legacy_marker =
            [&](const std::string& record,
                const std::string& per_vm_file,
                const std::string& legacy_file,
                const std::string& owner_file) {
                std::error_code mec;
                if (per_vm_file.empty() ||
                    !std::filesystem::is_regular_file(legacy_file, mec))
                    return;
                std::string recorded;
                {
                    std::ifstream f(owner_file);
                    std::getline(f, recorded);
                    while (!recorded.empty() &&
                           (recorded.back() == '\r' ||
                            recorded.back() == '\n' ||
                            recorded.back() == ' '))
                        recorded.pop_back();
                }
                if (!lsm::runtime::post_setup_legacy_claimable(
                        recorded, current_vm))
                    return;
                if (lsm::runtime::post_setup_should_migrate(
                        std::filesystem::exists(per_vm_file, mec), true,
                        recorded, current_vm)) {
                    copy_legacy_record(record, legacy_file,
                                       per_vm_file);
                }
                // Claim even when the per-VM marker already
                // existed (or the copy failed and a later start
                // of this same VM retries it): the legacy marker
                // is this VM's, never a later-served VM's.
                if (recorded.empty())
                    claim_legacy_owner(record, owner_file);
            };
        claim_legacy_marker(
            "setup-cleaned marker",
            lsm::runtime::setup_cleaned_path(lsm_root, current_vm),
            lsm::runtime::legacy_setup_cleaned_path(lsm_root),
            lsm::runtime::legacy_setup_cleaned_owner_path(lsm_root));
        claim_legacy_marker(
            "compact-pending marker",
            lsm::runtime::compact_pending_path(lsm_root, current_vm),
            lsm::runtime::legacy_compact_pending_path(lsm_root),
            lsm::runtime::legacy_compact_pending_owner_path(lsm_root));
    }

    {
        // Parity item 62: the saved guest-account password was one
        // file shared by every VM (runtime\config\guest\password),
        // so a password change for the served VM overwrote every
        // other VM's saved password. It is per-VM now
        // (password-<vm>); the legacy shared files are claimed once
        // by the VM served at first start, like recent-apps above,
        // so a VM served later never inherits another's password.
        lsm::runtime::migrate_legacy_runtime_password(lsm_root,
                                                      current_vm);
    }

    lsm::runtime::GuestBridge guest_bridge(compositor, clipboard, audio,
                                           lsm_root + "\\logs\\window-stream.log");
    // Mac app windows on the Windows desktop (window list over SSH, pixels and input over QMP).
    lsm::runtime::WindowStreamer streamer(compositor, lsm_root, current_vm);
    std::mutex apps_mu;  // the registry is shared by HTTP requests and the installer thread
    lsm::runtime::AppInstaller installer(lsm_root, current_vm, runtime, streamer, apps, apps_mu);
    lsm::runtime::Updater updater(lsm_root);
    // Update checks: first a few minutes after start (never competing with a cold boot), then
    // the updater's own once-a-day rule; automatic installs only while macOS is stopped.
    std::thread([&] {
        Sleep(3 * 60 * 1000);
        for (;;) {
            const bool stopped = runtime.status().pid == 0 && !provisioner.busy() && !installer.busy() &&
                                 !lsm::runtime::setup_lock_active(lsm_root);
            updater.tick(stopped);
            Sleep(10 * 60 * 1000);
        }
    }).detach();

    lsm::compositor::InputCallbacks input_cbs{};
    // Parity item 290: name a connected bridge
    // key/button send failure once per episode
    // in window-stream.log instead of dropping
    // the input silently; disconnected stays a
    // silent no-op.
    std::atomic<bool> input_send_warned{false};
    // Parity item 300: bridge presses whose send
    // landed are recorded, so focus/capture lost
    // can release them in the guest instead of
    // leaving them stuck there (the streamer
    // already releases its own held input).
    lsm::runtime::HeldBridgeInput held_bridge_input;
    auto send_bridge_input = [&](lsm::proto::MsgType type,
                                 const void* ev, uint32_t size) {
        const bool was_connected = guest_bridge.is_connected();
        const bool sent = guest_bridge.send_frame(
            lsm::proto::Channel::Window, type, ev, size);
        if (sent) { input_send_warned.store(false); return true; }
        const std::string warning =
            lsm::runtime::bridge_input_send_warning(
                sent, was_connected,
                input_send_warned.load());
        if (!warning.empty()) {
            input_send_warned.store(true);
            std::ofstream(lsm_root + "\\logs\\window-stream.log",
                          std::ios::app)
                << warning << "\n";
        }
        return false;
    };
    input_cbs.on_key = [&](const lsm::proto::InputKeyEvent& ev) {
        if (streamer.on_key(ev)) return;
        const bool sent = send_bridge_input(
            lsm::proto::MsgType::InputKey, &ev, sizeof(ev));
        held_bridge_input.note_key(ev.window_id, ev.vk_code,
                                   ev.mac_keycode,
                                   ev.pressed != 0, sent);
    };
    // Parity item 299: bridge (non-streamer)
    // pointer input arrives window-local but the
    // guest agent posts it at absolute guest
    // coordinates, so translate by the tracked
    // guest origin (as the Linux compositor
    // already reports it). With no tracked origin
    // a press/scroll is held back and named once
    // per episode instead of landing near the
    // top-left of the guest screen; a release
    // still passes so a held button cannot stick,
    // and move stays best-effort.
    std::atomic<int64_t> bridge_vanished_warn_ms{0};
    auto bridge_point = [&](uint64_t window_id, int32_t x, int32_t y) {
        int ox = 0, oy = 0;
        const bool known =
            compositor.window_guest_origin(window_id, ox, oy);
        return lsm::runtime::bridge_pointer_guest_point(
            known, ox, oy, x, y);
    };
    auto warn_bridge_vanished =
        [&](lsm::runtime::CoveredWindowInput input) {
            const int64_t now =
                static_cast<int64_t>(GetTickCount64());
            const bool already_warned =
                now - bridge_vanished_warn_ms.load() < 10000;
            const std::string warning =
                lsm::runtime::vanished_window_pointer_warning(
                    input, already_warned);
            if (!warning.empty()) {
                bridge_vanished_warn_ms.store(now);
                std::ofstream(lsm_root + "\\logs\\window-stream.log",
                              std::ios::app)
                    << warning << "\n";
            }
        };
    input_cbs.on_mouse_move = [&](const lsm::proto::InputMouseMoveEvent& ev) {
        if (streamer.on_mouse_move(ev)) return;
        const auto point = bridge_point(ev.window_id, ev.x, ev.y);
        if (!point.deliver) return;
        // Item 300: a held bridge button releases
        // at the last guest point it was seen.
        held_bridge_input.note_pointer_move(point.x, point.y);
        lsm::proto::InputMouseMoveEvent out = ev;
        out.x = point.x; out.y = point.y;
        guest_bridge.send_frame(lsm::proto::Channel::Window, lsm::proto::MsgType::InputMouseMove, &out, sizeof(out));
    };
    input_cbs.on_mouse_button = [&](const lsm::proto::InputMouseButtonEvent& ev) {
        if (streamer.on_mouse_button(ev)) return;
        const auto point = bridge_point(ev.window_id, ev.x, ev.y);
        if (!point.deliver && ev.pressed) {
            if (ev.button <= 4)  // item 313: side buttons warn too
                warn_bridge_vanished(
                    lsm::runtime::CoveredWindowInput::Click);
            return;
        }
        lsm::proto::InputMouseButtonEvent out = ev;
        if (point.deliver) { out.x = point.x; out.y = point.y; }
        const bool sent = send_bridge_input(
            lsm::proto::MsgType::InputMouseButton, &out, sizeof(out));
        held_bridge_input.note_button(out.window_id, out.x, out.y,
                                      out.button, out.clicks,
                                      out.pressed != 0, sent);
    };
    input_cbs.on_scroll = [&](const lsm::proto::InputScrollEvent& ev) {
        if (streamer.on_scroll(ev)) return;
        const auto point = bridge_point(ev.window_id, ev.x, ev.y);
        if (!point.deliver) {
            warn_bridge_vanished(
                lsm::runtime::CoveredWindowInput::Scroll);
            return;
        }
        lsm::proto::InputScrollEvent out = ev;
        out.x = point.x; out.y = point.y;
        guest_bridge.send_frame(lsm::proto::Channel::Window, lsm::proto::MsgType::InputScroll, &out, sizeof(out));
    };
    // Parity item 291: name a connected discrete
    // window-action (close/minimize/maximize/
    // restore) send failure once per episode;
    // move/resize/focus stay best-effort and
    // disconnected stays a silent no-op.
    std::atomic<bool> window_action_send_warned{false};
    // Parity item 292: name a connected
    // rootless-visibility send failure once per
    // episode (apply_display_mode below).
    std::atomic<bool> rootless_visible_send_warned{false};
    input_cbs.on_window_action = [&](const lsm::proto::WindowActionEvent& ev) {
        if (streamer.on_window_action(ev)) return;
        const bool was_connected = guest_bridge.is_connected();
        const bool sent = guest_bridge.send_frame(
            lsm::proto::Channel::Window,
            lsm::proto::MsgType::WindowAction, &ev, sizeof(ev));
        if (sent) { window_action_send_warned.store(false); return; }
        const std::string warning =
            lsm::runtime::bridge_window_action_send_warning(
                sent, was_connected,
                window_action_send_warned.load(), ev.action);
        if (!warning.empty()) {
            window_action_send_warned.store(true);
            std::ofstream(lsm_root + "\\logs\\window-stream.log",
                          std::ios::app)
                << warning << "\n";
        }
    };

    input_cbs.hit_caption = [&](uint64_t id, int x, int y) { return streamer.hit_caption(id, x, y); };
    input_cbs.on_files_dropped = [&](uint64_t id, const std::vector<std::wstring>& paths) { streamer.open_dropped_files(id, paths); };
    // Parity item 300: focus/capture lost also
    // releases bridge-held keys/buttons in the
    // guest (buttons first, modifiers 0), not
    // only the streamer's QMP input. A release
    // whose send fails is recorded again, so the
    // next focus loss retries it; with nothing
    // held this sends nothing, so the extra
    // capture-changed call after a normal
    // button-up is harmless.
    input_cbs.on_focus_lost = [&](uint64_t) {
        streamer.on_focus_lost();
        const auto releases = held_bridge_input.take_releases();
        for (const auto& held : releases.buttons) {
            lsm::proto::InputMouseButtonEvent ev{};
            ev.window_id = held.window_id;
            ev.x = held.x; ev.y = held.y;
            ev.button = held.button;
            ev.clicks = held.clicks;
            ev.pressed = 0;
            if (!send_bridge_input(
                    lsm::proto::MsgType::InputMouseButton,
                    &ev, sizeof(ev)))
                held_bridge_input.note_button(
                    held.window_id, held.x, held.y,
                    held.button, held.clicks, true, true);
        }
        for (const auto& held : releases.keys) {
            lsm::proto::InputKeyEvent ev{};
            ev.window_id = held.window_id;
            ev.vk_code = held.vk_code;
            ev.mac_keycode = held.mac_keycode;
            ev.pressed = 0;
            if (!send_bridge_input(
                    lsm::proto::MsgType::InputKey,
                    &ev, sizeof(ev)))
                held_bridge_input.note_key(
                    held.window_id, held.vk_code,
                    held.mac_keycode, true, true);
        }
    };
    input_cbs.on_resize = [&](uint64_t id, int phase, int edge, int x, int y, int w, int h) {
        streamer.on_resize_drag(id, phase, edge, x, y, w, h);
    };

    // Settings > "Mac app size": "auto" (default) follows Windows' display scaling of the
    // primary monitor (150 % -> 1.5x), else a fixed percentage. Mac apps used to show at 100 %
    // on 150 %/200 % displays, with text far too small to read.
    // LSM display-scale semantics (parity item 11): "auto" follows the
    // Windows primary-monitor DPI, or a manual multiplier 0.5-3 (exact,
    // no 25% rounding, below 100% allowed like Linux). Persisted at
    // runtime\config\display-scale; the older ui-scale percent file is
    // migrated on first read and kept in sync as a legacy alias.
    auto read_scale_file = [&](const char* name) {
        std::ifstream f(lsm_root + "\\runtime\\config\\" + name);
        std::string v; std::getline(f, v);
        while (!v.empty() && (v.back() == '\r' || v.back() == ' ')) v.pop_back();
        return v;
    };
    auto display_scale_setting = [&]() {
        std::string v = read_scale_file("display-scale");
        if (!v.empty()) {
            if (v == "auto") return v;
            const double d = std::atof(v.c_str());
            if (d >= 0.5 && d <= 3) return v;
            return std::string("auto");
        }
        const std::string legacy = read_scale_file("ui-scale");
        if (legacy == "auto" || legacy.empty()) return std::string("auto");
        const int pct = std::atoi(legacy.c_str());
        if (pct < 50 || pct > 300) return std::string("auto");
        char buf[32];
        std::snprintf(buf, sizeof(buf), "%g", pct / 100.0);
        return std::string(buf);
    };
    // Parity item 248: verified save.
    // Both files are read back raw
    // and judged by the shared
    // display_scale_persisted();
    // callers apply to the session
    // only on true, so the session
    // never claims a scale that
    // did not persist.
    auto save_display_scale = [&](const std::string& v) {
        std::error_code sec;
        std::filesystem::create_directories(lsm_root + "\\runtime\\config", sec);
        { std::ofstream f(lsm_root + "\\runtime\\config\\display-scale");
          f << v << "\n"; }
        // Legacy alias for older Manager/CLI builds.
        { std::ofstream f(lsm_root + "\\runtime\\config\\ui-scale");
          f << lsm::runtime::display_scale_legacy_alias(v) << "\n"; }
        auto read_back = [&](const char* name, bool& ok) {
            std::ifstream f(lsm_root + "\\runtime\\config\\" + name);
            std::string s;
            ok = static_cast<bool>(std::getline(f, s));
            while (!s.empty() && (s.back() == '\r' || s.back() == ' '))
                s.pop_back();
            return s;
        };
        bool ok = false, legacy_ok = false;
        const std::string back = read_back("display-scale", ok);
        const std::string legacy_back = read_back("ui-scale", legacy_ok);
        return lsm::runtime::display_scale_persisted(
            v, back, ok, legacy_back, legacy_ok);
    };
    auto host_dpi_scale = [&]() {
        const UINT dpi = GetDpiForSystem();
        return dpi > 0 ? static_cast<double>(dpi) / 96.0 : 1.0;
    };
    auto apply_ui_scale = [&]() {
        const std::string v = display_scale_setting();
        float k = v == "auto" ? static_cast<float>(host_dpi_scale())
                              : static_cast<float>(std::atof(v.c_str()));
        // Parity item 288: the pref first (a manual
        // pref re-applies its scale inside), so the
        // judged set_ui_scale is the last word and
        // a failed rescale post is named instead of
        // discarded behind the success answer; the
        // pending post retries on the next apply.
        compositor.set_scale_pref(v);
        if (const std::string warning =
                lsm::runtime::ui_scale_apply_warning(
                    compositor.set_ui_scale(k));
            !warning.empty())
            std::cerr << "[lsmd] " << warning << "\n";
    };
    auto ui_scale_setting = [&]() {
        const std::string v = display_scale_setting();
        if (v == "auto") return v;
        return std::to_string(std::llround(std::atof(v.c_str()) * 100.0));
    };

    std::string err;
    // Parity item 289: a failed asynchronous
    // host-window creation on the compositor
    // pump is named in window-stream.log (the
    // queued create already read as synced).
    compositor.set_create_failure_log_path(
        lsm_root + "\\logs\\window-stream.log");
    if (compositor.start(input_cbs, err)) {
        std::cout << "[lsmd] DirectComposition compositor ready on " << compositor.gpu_adapter_name() << "\n";
    } else {
        std::cerr << "[lsmd] Compositor warning: " << err << "\n";
    }
    // After start(): the compositor makes the process per-monitor DPI-aware, before which
    // GetDpiForSystem() always reports 96 (100 %).
    apply_ui_scale();

    // Display mode: WindowMode (window, default) or full desktop.
    // Persisted like ui-scale; applied to the compositor (rootless
    // windows visible only in WindowMode) and to the QEMU window
    // parking threads via g_desktop_mode.
    auto display_mode_setting = [&]() {
        std::ifstream f(lsm_root + "\\runtime\\config\\display-mode");
        std::string v; std::getline(f, v);
        while (!v.empty() && (v.back() == '\r' || v.back() == ' ')) v.pop_back();
        return v == "desktop" ? std::string("desktop") : std::string("window");
    };
    // Dock visibility follows the display mode (lsm/dock_visibility.hpp):
    // hidden in WindowMode so it stays out of rootless window crops,
    // visible in Desktop mode. The trim hides it on every streamer
    // connect and nothing undid that, so the desktop came up with
    // no Dock (2026-12-26). Applied over the streamer's shell
    // session like guest_performance: on every display-mode apply,
    // and forced once when the guest (re)appears (the tick below);
    // the guest script dedups via its marker + the live autohide
    // value, so an unchanged mode restarts nothing. Failures back
    // off like guest_performance.
    std::mutex dock_mu;
    std::string dock_applied;  // mode last applied to the guest
    bool dock_applying = false;
    int dock_failures = 0;
    std::chrono::steady_clock::time_point dock_retry_after{};
    std::function<void(bool)> dock_visibility_apply_async = [&](bool force) {
        const std::string mode = display_mode_setting();
        const std::string script =
            lsm::runtime::dock_visibility_guest_script(mode);
        if (script.empty()) return;
        {
            std::lock_guard<std::mutex> lock(dock_mu);
            if (!force && dock_applied == mode) return;
            if (dock_applying) return;
            if (!force &&
                dock_retry_after > std::chrono::steady_clock::now())
                return;
            if (!streamer.watching() ||
                lsm::runtime::setup_lock_active(lsm_root))
                return;
            dock_applying = true;
        }
        std::thread([&, mode, script] {
            std::string out;
            // Not user activity: showing/hiding the Dock must not
            // keep macOS awake.
            const int rc = streamer.quick(script, &out, 25000, false);
            std::lock_guard<std::mutex> lock(dock_mu);
            dock_applying = false;
            if (rc == 0) {
                dock_applied = mode;
                dock_failures = 0;
                std::cerr << "[lsmd] dock visibility " << mode
                          << " applied in " << current_vm << "\n";
            } else {
                const int fails = ++dock_failures;
                const int delay = std::min(300, 30 << std::min(4, fails - 1));
                dock_retry_after = std::chrono::steady_clock::now() +
                                   std::chrono::seconds(delay);
                if (fails == 1 || fails % 10 == 0)
                    std::cerr << "[lsmd] dock visibility apply failed for "
                              << current_vm << " (attempt " << fails
                              << ", retry in " << delay << "s): " << out
                              << "\n";
            }
        }).detach();
    };
    // Returns true when a QEMU desktop window was found (raised in
    // Desktop mode). A VM started with REIMS_VGPU_WINDOW=0 has no
    // desktop window to raise; callers must say a restart is needed
    // instead of claiming the desktop opened.
    // Parity item 248: verified
    // persist, judged by the shared
    // display_mode_persisted() on
    // the raw file read back. The
    // settings endpoints persist
    // through here first and apply
    // to the session only on true.
    auto persist_display_mode = [&](const std::string& mode) {
        std::error_code dec;
        std::filesystem::create_directories(lsm_root + "\\runtime\\config", dec);
        { std::ofstream f(lsm_root + "\\runtime\\config\\display-mode");
          f << mode << "\n"; }
        std::ifstream f(lsm_root + "\\runtime\\config\\display-mode");
        std::string back;
        const bool ok = static_cast<bool>(std::getline(f, back));
        while (!back.empty() && (back.back() == '\r' || back.back() == ' '))
            back.pop_back();
        return lsm::runtime::display_mode_persisted(mode, back, ok);
    };
    auto apply_display_mode = [&](const std::string& mode, bool persist) {
        // Persist before applying
        // (item 248): the Dock apply
        // below re-reads the file, so
        // it must already hold the
        // new mode. Callers that must
        // not diverge session from
        // persisted state gate on
        // persist_display_mode()
        // themselves and pass false;
        // the desktop-open callers
        // still show the desktop for
        // this session and only log a
        // persistence failure.
        if (persist && !persist_display_mode(mode))
            std::cerr << "[lsmd] could not persist display mode "
                      << mode << "\n";
        const bool desktop = mode == "desktop";
        g_desktop_mode.store(desktop);
        // Parity item 288: name a failed show/hide
        // post instead of discarding it behind the
        // success answer; the pending post retries
        // on the next display-mode apply.
        if (const std::string warning =
                lsm::runtime::windows_visibility_warning(
                    !desktop,
                    compositor.set_windows_visible(!desktop));
            !warning.empty())
            std::cerr << "[lsmd] " << warning << "\n";
        // Tell the guest agent too (Linux parity): in Desktop mode
        // it stops rootless capture instead of streaming menus the
        // host then has to hide. No-op while the bridge is down.
        // Parity item 292: name a connected failure once per
        // episode instead of discarding it -- nothing re-sends
        // this until the next mode apply, so the guest would
        // keep the old capture state behind a success answer.
        lsm::proto::RootlessVisibleEvent ev{};
        ev.visible = desktop ? 0u : 1u;
        const bool was_connected = guest_bridge.is_connected();
        const bool sent = guest_bridge.send_frame(
            lsm::proto::Channel::Window,
            lsm::proto::MsgType::SetRootlessVisible,
            &ev, sizeof(ev));
        if (sent) {
            rootless_visible_send_warned.store(false);
        } else if (const std::string warning =
                       lsm::runtime::rootless_visible_send_warning(
                           sent, was_connected,
                           rootless_visible_send_warned.load(),
                           ev.visible != 0);
                   !warning.empty()) {
            rootless_visible_send_warned.store(true);
            std::ofstream(lsm_root + "\\logs\\window-stream.log",
                          std::ios::app)
                << warning << "\n";
        }
        // Dock follows the mode (visible on the desktop, hidden in
        // WindowMode). Forced: the guest script itself dedups, and
        // a guest re-hidden by the trim must self-heal even when
        // the mode did not change. No-op until the guest is up;
        // the tick below forces it again when the guest appears.
        dock_visibility_apply_async(true);
        if (desktop) return show_runtime_windows_once();
        hide_runtime_windows_once();
        return true;
    };
    apply_display_mode(display_mode_setting(), false);

    // ---- Per-VM settings / VM list / select (queue item 2) ----
    // Same on-disk contract as Linux: <vm>/lsm-settings.conf key=value
    // for display_mode/guest_performance, vm.toml for resources.
    // The daemon still serves one VM at a time (provisioner/streamer/
    // app library are single-VM), so selecting another VM persists
    // runtime\config\selected-vm for the next daemon start and answers
    // 409 restart_required instead of pretending to switch live.
    auto trim_copy = [](std::string v) {
        size_t b = v.find_first_not_of(" \t\r\n");
        if (b == std::string::npos) return std::string();
        size_t e = v.find_last_not_of(" \t\r\n");
        return v.substr(b, e - b + 1);
    };
    auto valid_vm_name = [](const std::string& name) {
        return lsm::core::valid_vm_name_windows(name);
    };
    auto vm_dir_for = [&](const std::string& name) {
        return lsm_root + "\\runtime\\reims-ctl\\vms\\" + name;
    };
    // Linux contract (parity item 204, shared
    // header): the VM-folder listing behind the
    // install catalog/check, SSH port allocation,
    // assembly other-VM resources, the CSR tick
    // and the delete remaining-VMs answer counts
    // a linked folder (junction/symlink) only
    // when its target holds vm.toml, as the Linux
    // daemon's vm_names() does.
    auto vm_names = [&]() {
        return lsm::runtime::vm_folder_names(
            std::filesystem::path(lsm_root) / "runtime" /
                "reims-ctl" / "vms",
            valid_vm_name);
    };
    // Shared with Linux (parity item 107):
    // only '%XX' with two hex digits
    // decodes, the key matches literally.
    auto query_get = [&](const std::string& query, const std::string& key) {
        return lsm::runtime::daemon_query_get(query, key);
    };
    // Linux contract (parity item 134):
    // key=value bodies are read
    // literally, with no trimming
    // of line, key or value; one
    // trailing carriage return per
    // line is dropped. The SMBIOS
    // apply and disk import/resize
    // routes use the raw reader
    // below, carriage return kept,
    // as on Linux.
    auto parse_kv = [&](const std::string& body) {
        return lsm::runtime::daemon_parse_kv(body);
    };
    // Linux contract (parity item 144):
    // an integer value is read whole,
    // with no trimming, so a trailing
    // space is the 400 integer error
    // and an overflowing value fails
    // instead of saturating.
    auto parse_ll = [&](const std::string& text, long long& out) {
        return lsm::runtime::daemon_parse_ll(text, out);
    };
    auto vm_setting = [&](const std::string& name, const std::string& key) {
        std::ifstream f(vm_dir_for(name) + "\\lsm-settings.conf");
        for (std::string line; std::getline(f, line);) {
            auto eq = line.find('=');
            if (eq == std::string::npos) continue;
            if (trim_copy(line.substr(0, eq)) == key) return trim_copy(line.substr(eq + 1));
        }
        return std::string();
    };
    auto save_vm_setting = [&](const std::string& name, const std::string& key,
                               const std::string& value) {
        const std::string dir = vm_dir_for(name);
        std::error_code ec;
        std::filesystem::create_directories(dir, ec);
        if (ec) return false;
        std::vector<std::string> lines;
        {
            std::ifstream f(dir + "\\lsm-settings.conf");
            for (std::string line; std::getline(f, line);) {
                line = trim_copy(line);
                if (line.empty()) continue;
                auto eq = line.find('=');
                if (eq != std::string::npos && trim_copy(line.substr(0, eq)) == key) continue;
                lines.push_back(line);
            }
        }
        lines.push_back(key + "=" + value);
        std::ofstream out(dir + "\\lsm-settings.conf", std::ios::trunc);
        if (!out) return false;
        for (const auto& line : lines) out << line << "\n";
        out.close();
        // Parity item 252: persisted means read
        // back, as with the display-mode file
        // (item 248) -- the stream state before
        // close cannot see a failed flush.
        return static_cast<bool>(out) &&
               vm_setting(name, key) == value;
    };
    // Parity item 252: the desktop press saves
    // display_mode=desktop per-VM at four sites
    // (desktop/open and the current-VM vm/action
    // desktop, running and stopped) and every
    // one discarded the result, so a save that
    // never landed silently reverted to the
    // saved mode at the next daemon start. The
    // press stays session-first (the desktop is
    // shown and answered as before); a failed
    // save is logged naming the VM through the
    // shared line. A VM folder that is not there
    // is not created for the save, as the
    // desktop/open sites already had it.
    auto save_desktop_mode_for_current_vm = [&]() {
        if (!std::filesystem::is_directory(
                vm_dir_for(current_vm)))
            return;
        const std::string log =
            lsm::runtime::desktop_open_mode_persist_log(
                current_vm,
                save_vm_setting(current_vm,
                                "display_mode",
                                "desktop"));
        if (!log.empty())
            std::cerr << "[lsmd] " << log << "\n";
    };
    auto toml_value_from_text = [&](const std::string& toml, const std::string& key) {
        std::istringstream in(toml);
        for (std::string line; std::getline(in, line);) {
            std::string t = trim_copy(line);
            auto eq = t.find('=');
            if (eq == std::string::npos) continue;
            if (trim_copy(t.substr(0, eq)) != key) continue;
            std::string v = trim_copy(t.substr(eq + 1));
            if (v.size() >= 2 && ((v.front() == '"' && v.back() == '"') ||
                                  (v.front() == '\'' && v.back() == '\'')))
                v = v.substr(1, v.size() - 2);
            return v;
        }
        return std::string();
    };
    auto toml_value = [&](const std::string& name, const std::string& key) {
        return toml_value_from_text(read_file_text(vm_dir_for(name) + "\\vm.toml"), key);
    };
    auto set_toml_value = [&](const std::string& name, const std::string& section,
                              const std::string& key, const std::string& raw_value,
                              std::string& err) {
        const std::string path = vm_dir_for(name) + "\\vm.toml";
        std::string toml = read_file_text(path);
        if (toml.empty() && !std::filesystem::exists(path)) {
            err = "vm.toml not found for " + name;
            return false;
        }
        std::vector<std::string> lines;
        {
            std::istringstream in(toml);
            for (std::string line; std::getline(in, line);) {
                if (!line.empty() && line.back() == '\r') line.pop_back();
                lines.push_back(line);
            }
        }
        auto section_of = [&](const std::string& line, std::string& out) {
            std::string t = trim_copy(line);
            if (t.size() >= 2 && t.front() == '[' && t.back() == ']') {
                out = trim_copy(t.substr(1, t.size() - 2));
                return true;
            }
            return false;
        };
        std::string current_section;
        long long section_start = -1, section_end = -1, replace_at = -1;
        for (size_t i = 0; i < lines.size(); ++i) {
            std::string sec;
            if (section_of(lines[i], sec)) {
                if (current_section == section && section_start >= 0 && section_end < 0)
                    section_end = static_cast<long long>(i);
                current_section = sec;
                if (sec == section) section_start = static_cast<long long>(i);
                continue;
            }
            if (current_section != section) continue;
            auto eq = lines[i].find('=');
            if (eq != std::string::npos && trim_copy(lines[i].substr(0, eq)) == key)
                replace_at = static_cast<long long>(i);
        }
        if (section.empty()) {
            // Top level is everything before the first [section].
            section_start = -1;
            section_end = static_cast<long long>(lines.size());
            current_section.clear();
            replace_at = -1;
            for (size_t i = 0; i < lines.size(); ++i) {
                std::string sec;
                if (section_of(lines[i], sec)) { section_end = static_cast<long long>(i); break; }
                auto eq = lines[i].find('=');
                if (eq != std::string::npos && trim_copy(lines[i].substr(0, eq)) == key)
                    replace_at = static_cast<long long>(i);
            }
        } else if (section_start >= 0 && section_end < 0) {
            section_end = static_cast<long long>(lines.size());
        }
        const std::string new_line = key + " = " + raw_value;
        if (replace_at >= 0) lines[static_cast<size_t>(replace_at)] = new_line;
        else if (!section.empty() && section_start < 0) {
            if (!lines.empty() && !trim_copy(lines.back()).empty()) lines.push_back("");
            lines.push_back("[" + section + "]");
            lines.push_back(new_line);
        } else {
            lines.insert(lines.begin() + static_cast<size_t>(section_end), new_line);
        }
        std::string out_text;
        for (const auto& line : lines) out_text += line + "\n";
        const std::string backup = path + ".bak-lsm-" + std::to_string(GetTickCount64());
        { std::ofstream b(backup, std::ios::binary | std::ios::trunc); b << toml; }
        const std::string tmp = path + ".tmp-lsm";
        {
            std::ofstream f(tmp, std::ios::binary | std::ios::trunc);
            f << out_text;
            if (!f) { err = "could not write vm.toml"; return false; }
        }
        if (!MoveFileExA(tmp.c_str(), path.c_str(),
                         MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
            err = "could not replace vm.toml";
            std::error_code ec; std::filesystem::remove(tmp, ec);
            return false;
        }
        return true;
    };
    auto vm_running = [&](const std::string& name) {
        if (name == current_vm) return runtime.status().pid != 0;
        std::ifstream f(vm_dir_for(name) + "\\qemu.pid");
        DWORD pid = 0;
        if (!(f >> pid) || !pid) return false;
        return lsm::runtime::process_runs_executable(
            pid, lsm_root + "\\runtime\\reims-ctl\\qemu\\current\\bin\\qemu-system-x86_64.exe");
    };
    // Parity item 221: installed means both disks
    // (the Linux vm_installed judgement), not
    // vm.toml alone.
    auto vm_disks_installed_for =
        [&](const std::string& name) {
            std::error_code ec;
            return lsm::runtime::vm_disks_installed(
                std::filesystem::exists(
                    vm_dir_for(name) + "\\disk.qcow2",
                    ec),
                std::filesystem::exists(
                    vm_dir_for(name) +
                        "\\opencore.qcow2",
                    ec));
        };
    auto vm_display_mode = [&](const std::string& name) {
        if (name == current_vm) return display_mode_setting();
        std::string saved = vm_setting(name, "display_mode");
        return (saved == "window" || saved == "desktop") ? saved : std::string("window");
    };
    auto vm_guest_performance = [&](const std::string& name) {
        std::string saved = vm_setting(name, "guest_performance");
        return (saved == "off" || saved == "balanced" || saved == "performance")
                   ? saved : std::string("balanced");
    };
    // cpu_pinning (parity queue item 18): global setting, default
    // on, exactly like Linux (Settings::cpu_pinning in
    // linux-settings.txt; Windows keeps the value in
    // runtime\\config\\cpu-pinning like display-mode). Each QEMU
    // vCPU thread is pinned to its own host core and the
    // emulator/reims/IO threads to the reserved tail cores
    // (lsm/cpu_pinning.hpp mirrors the Linux arithmetic); off
    // restores every thread to the process affinity mask. Applied
    // on settings POST and re-applied from the 5 s tick because
    // reims spawns new graphics threads while running, like the
    // Linux idle loop. Threads are identified by the
    // "CPU <n>/<accel>" names QEMU sets; if no vCPU thread can be
    // identified nothing is pinned, so unnamed vCPUs are never
    // confined to the tail cores by mistake.
    auto cpu_pinning_setting = [&]() {
        return lsm::runtime::cpu_pinning_parse(
            read_file_text(lsm_root + "\\runtime\\config\\cpu-pinning"));
    };
    auto save_cpu_pinning = [&](bool enabled) {
        std::error_code ec;
        std::filesystem::create_directories(lsm_root + "\\runtime\\config", ec);
        if (ec) return false;
        // Binary: keep the persisted bytes exactly "on\n"/"off\n"
        // (text mode would write CRLF on Windows).
        const std::string path =
            lsm_root + "\\runtime\\config\\cpu-pinning";
        std::ofstream out(path,
                          std::ios::binary | std::ios::trunc);
        out << lsm::runtime::cpu_pinning_serialize(enabled);
        out.close();
        // Parity item 267: persisted means read back after
        // close (items 248/252/253); the stream state before
        // close cannot see a failed flush, and cpu_pinning_parse
        // defaults to on, so a lost "off" would silently revert
        // at the next start behind a saved answer.
        std::ifstream in(path, std::ios::binary);
        const std::string back(
            (std::istreambuf_iterator<char>(in)),
            std::istreambuf_iterator<char>());
        return lsm::runtime::cpu_pinning_persisted(
            enabled, static_cast<bool>(out), back,
            in.good() || in.eof());
    };
    std::mutex cpu_pin_mu;
    DWORD cpu_pin_pid = 0;
    std::set<DWORD> cpu_pin_tids;
    DWORD cpu_pin_warned_pid = 0;
    std::function<void(bool)> cpu_pinning_apply = [&](bool force) {
        const bool enabled = cpu_pinning_setting();
        const DWORD pid = runtime.status().pid;
        std::lock_guard<std::mutex> lock(cpu_pin_mu);
        // Only ever touch our QEMU: the pid could be stale and
        // reused by an unrelated process (same guard as Linux).
        if (!pid || !lsm::runtime::process_runs_executable(
                        pid, lsm_root + "\\runtime\\reims-ctl\\qemu\\current"
                                        "\\bin\\qemu-system-x86_64.exe")) {
            cpu_pin_pid = 0;
            cpu_pin_tids.clear();
            return;
        }
        if (pid != cpu_pin_pid) {
            cpu_pin_pid = pid;
            cpu_pin_tids.clear();
            force = true;
        }
        // Global CPU index -> (processor group, bit in group), in
        // group order, so >64-CPU hosts pin into the right group.
        struct CpuRef { WORD group; int bit; };
        std::vector<CpuRef> host;
        DWORD info_len = 0;
        GetLogicalProcessorInformationEx(RelationGroup, nullptr, &info_len);
        if (info_len > 0) {
            std::vector<char> buf(info_len);
            auto* info = reinterpret_cast<
                PSYSTEM_LOGICAL_PROCESSOR_INFORMATION_EX>(buf.data());
            if (GetLogicalProcessorInformationEx(RelationGroup, info,
                                                 &info_len)) {
                for (DWORD off = 0; off < info_len;) {
                    auto* entry = reinterpret_cast<
                        PSYSTEM_LOGICAL_PROCESSOR_INFORMATION_EX>(
                        buf.data() + off);
                    if (entry->Relationship == RelationGroup) {
                        for (WORD g = 0; g < entry->Group.ActiveGroupCount; ++g) {
                            const KAFFINITY mask =
                                entry->Group.GroupInfo[g].ActiveProcessorMask;
                            for (int bit = 0; bit < 64; ++bit)
                                if (mask & (KAFFINITY(1) << bit))
                                    host.push_back({g, bit});
                        }
                    }
                    if (!entry->Size) break;
                    off += entry->Size;
                }
            }
        }
        if (host.empty()) {
            const DWORD n = GetActiveProcessorCount(ALL_PROCESSOR_GROUPS);
            for (DWORD c = 0; c < n && c < 64; ++c)
                host.push_back({0, static_cast<int>(c)});
        }
        if (!lsm::runtime::cpu_pinning_plan(
                 static_cast<long>(host.size())).active)
            return;
        HANDLE snapshot = CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD, 0);
        if (snapshot == INVALID_HANDLE_VALUE) return;
        struct QemuThread { DWORD tid; std::string name; HANDLE handle; };
        std::vector<QemuThread> threads;
        THREADENTRY32 entry{};
        entry.dwSize = sizeof(entry);
        if (Thread32First(snapshot, &entry)) {
            do {
                if (entry.th32OwnerProcessID != pid) continue;
                HANDLE thread = OpenThread(
                    THREAD_SET_INFORMATION | THREAD_QUERY_LIMITED_INFORMATION,
                    FALSE, entry.th32ThreadID);
                if (!thread) continue;
                std::string name;
                PWSTR desc = nullptr;
                if (SUCCEEDED(GetThreadDescription(thread, &desc)) && desc) {
                    for (PWSTR w = desc; *w; ++w)
                        name.push_back(*w < 128 ? static_cast<char>(*w) : '?');
                    LocalFree(desc);
                }
                threads.push_back({entry.th32ThreadID, name, thread});
            } while (Thread32Next(snapshot, &entry));
        }
        CloseHandle(snapshot);
        size_t vcpu_threads = 0;
        for (const auto& t : threads)
            if (lsm::runtime::cpu_pinning_vcpu_index(t.name) >= 0)
                ++vcpu_threads;
        if (enabled && vcpu_threads == 0) {
            if (cpu_pin_warned_pid != pid) {
                cpu_pin_warned_pid = pid;
                std::cerr << "[lsmd] cpu pinning: no named vCPU threads "
                             "in QEMU pid " << pid
                          << "; leaving affinity unchanged\n";
            }
            for (const auto& t : threads) CloseHandle(t.handle);
            return;
        }
        // Off restores the process affinity mask (the Windows
        // default a thread starts with), like Linux restoring the
        // full CPU set.
        DWORD_PTR process_mask = 0, system_mask = 0;
        if (!enabled) {
            HANDLE process = OpenProcess(PROCESS_QUERY_INFORMATION, FALSE, pid);
            if (process) {
                GetProcessAffinityMask(process, &process_mask, &system_mask);
                CloseHandle(process);
            }
        }
        size_t applied = 0;
        for (const auto& t : threads) {
            if (!force && cpu_pin_tids.count(t.tid)) continue;
            bool ok = false;
            if (!enabled && process_mask) {
                ok = SetThreadAffinityMask(t.handle, process_mask) != 0;
            } else {
                const std::vector<int> cpus = lsm::runtime::cpu_pinning_cpus(
                    enabled, static_cast<long>(host.size()), t.name);
                // A thread lives in one processor group: use the
                // group holding most of its planned CPUs (exact for
                // a vCPU's single core; the tail only spans groups
                // on >64-CPU hosts).
                std::map<WORD, KAFFINITY> masks;
                for (int c : cpus)
                    if (c >= 0 && static_cast<size_t>(c) < host.size())
                        masks[host[static_cast<size_t>(c)].group] |=
                            KAFFINITY(1) << host[static_cast<size_t>(c)].bit;
                WORD best_group = 0;
                KAFFINITY best_mask = 0;
                int best_bits = -1;
                for (const auto& [group, mask] : masks) {
                    int bits = 0;
                    for (int bit = 0; bit < 64; ++bit)
                        if (mask & (KAFFINITY(1) << bit)) ++bits;
                    if (bits > best_bits) {
                        best_bits = bits;
                        best_group = group;
                        best_mask = mask;
                    }
                }
                if (best_mask) {
                    GROUP_AFFINITY affinity{};
                    affinity.Mask = best_mask;
                    affinity.Group = best_group;
                    ok = SetThreadGroupAffinity(t.handle, &affinity,
                                                nullptr) != FALSE;
                }
            }
            if (ok) {
                cpu_pin_tids.insert(t.tid);
                ++applied;
            }
        }
        for (const auto& t : threads) CloseHandle(t.handle);
        if (force && applied > 0)
            std::cerr << "[lsmd] cpu pinning " << (enabled ? "on" : "off")
                      << ": set affinity on " << applied << " QEMU threads ("
                      << vcpu_threads << " vCPU) of " << host.size()
                      << " host CPUs\n";
    };
    // guest_performance delivery (parity with the Linux daemon,
    // which sends SetGuestPerformance to the in-guest agent and
    // re-sends it periodically so an agent restart re-applies).
    // The Windows daemon does not run that bridge, so the current
    // VM's saved mode is applied over the streamer's shell session
    // with the same preference set the agent writes
    // (lsm/guest_performance.hpp; the guest script dedups via a
    // marker file, so re-applying an unchanged mode restarts
    // nothing). Applied on settings POST for the current VM, on a
    // 5 s tick when the saved mode differs from the applied one,
    // and forced once when the guest (re)appears. Another VM's mode
    // is only saved, exactly like Linux: it applies when that VM is
    // the one being served. Failures back off like shared folders.
    std::mutex guest_perf_mu;
    std::string guest_perf_applied;  // mode last applied to the guest
    bool guest_perf_applying = false;
    int guest_perf_failures = 0;
    std::chrono::steady_clock::time_point guest_perf_retry_after{};
    std::function<void(bool)> guest_performance_apply_async = [&](bool force) {
        const std::string mode = vm_guest_performance(current_vm);
        const std::string script =
            lsm::runtime::guest_performance_guest_script(mode);
        if (script.empty()) return;
        {
            std::lock_guard<std::mutex> lock(guest_perf_mu);
            if (!force && guest_perf_applied == mode) return;
            if (guest_perf_applying) return;
            if (!force &&
                guest_perf_retry_after > std::chrono::steady_clock::now())
                return;
            if (!streamer.watching() ||
                lsm::runtime::setup_lock_active(lsm_root))
                return;
            guest_perf_applying = true;
        }
        std::thread([&, mode, script] {
            std::string out;
            // Not user activity: trimming visual effects must not
            // keep macOS awake.
            const int rc = streamer.quick(script, &out, 25000, false);
            std::lock_guard<std::mutex> lock(guest_perf_mu);
            guest_perf_applying = false;
            if (rc == 0) {
                guest_perf_applied = mode;
                guest_perf_failures = 0;
                std::cerr << "[lsmd] guest performance " << mode
                          << " applied in " << current_vm << "\n";
            } else {
                const int fails = ++guest_perf_failures;
                const int delay = std::min(300, 30 << std::min(4, fails - 1));
                guest_perf_retry_after = std::chrono::steady_clock::now() +
                                         std::chrono::seconds(delay);
                if (fails == 1 || fails % 10 == 0)
                    std::cerr << "[lsmd] guest performance apply failed for "
                              << current_vm << " (attempt " << fails
                              << ", retry in " << delay << "s): " << out
                              << "\n";
            }
        }).detach();
    };
    std::thread([&] {
        bool was_watching = false;
        for (;;) {
            Sleep(5000);
            const bool watching = streamer.watching();
            // Guest (re)appeared: force one apply so a fresh guest
            // (or a lost marker) gets the saved mode; the guest
            // script no-ops when the mode is already applied.
            guest_performance_apply_async(watching && !was_watching);
            // Same for Dock visibility: the trim hides the Dock on
            // streamer connect, so a desktop-mode guest needs it
            // shown again once it is up.
            dock_visibility_apply_async(watching && !was_watching);
            was_watching = watching;
            // Pin QEMU threads as they appear (reims spawns new
            // graphics threads while running), like Linux.
            cpu_pinning_apply(false);
        }
    }).detach();
    auto format_scale = [](double v) {
        char buf[32];
        std::snprintf(buf, sizeof(buf), "%.2f", v);
        std::string s = buf;
        while (!s.empty() && s.back() == '0') s.pop_back();
        if (!s.empty() && s.back() == '.') s.pop_back();
        return s.empty() ? std::string("1") : s;
    };
    auto rootless_scale_string = [&]() {
        return display_scale_setting();
    };
    // Linux contract (parity item 127):
    // {"ok":false,"error":"..."} with
    // the Linux escaping.
    auto err_json = [](const std::string& message) {
        return lsm::runtime::daemon_error_json(message);
    };
    auto csr_hex = [](uint32_t v) {
        char buf[16];
        std::snprintf(buf, sizeof(buf), "0x%X", v);
        return std::string(buf);
    };
    auto csr_profile_for = [](uint32_t v) {
        if (v == 0) return std::string("sip");
        if (v == 0x2) return std::string("minimal");
        if (v == 0xFFF) return std::string("oclp");
        return std::string("custom");
    };
    // Same shape as Linux sip_status_json (lsmd_linux.cpp).
    auto sip_status_json = [&](const std::string& name, bool running) {
        const std::string oc = vm_dir_for(name) + "\\opencore.qcow2";
        uint32_t csr = 0; bool present = false;
        std::string boot_args, err;
        bool ok = lsm::runtime::opencore_read_csr_qcow2(oc, csr, present, err);
        bool boot_present = false;
        if (ok) ok = lsm::runtime::opencore_read_boot_args_qcow2(
            oc, boot_args, boot_present, err);
        lsm::runtime::TemporaryCsrState st;
        const bool have_state =
            lsm::runtime::load_temporary_csr_state(lsm_root, name, st);
        std::string backup = have_state ? st.backup_path : "";
        std::error_code ec;
        if (backup.empty() || !std::filesystem::exists(backup, ec)) {
            std::string newest;
            std::filesystem::file_time_type newest_time{};
            for (auto& e : std::filesystem::directory_iterator(vm_dir_for(name), ec)) {
                const std::string fn = e.path().filename().string();
                if (fn.rfind("opencore.qcow2.bak", 0) != 0) continue;
                auto t = e.last_write_time(ec);
                if (ec) continue;
                if (newest.empty() || t > newest_time) {
                    newest = e.path().string(); newest_time = t;
                }
            }
            backup = newest;
        }
        lsm::runtime::CsrOptions cur;
        cur.profile = csr_profile_for(csr); cur.value = csr;
        cur.temporary = have_state ? st.temporary : true;
        cur.boot_args = boot_args; cur.boot_args_set = true;
        lsm::runtime::VmSipStatusAnswer a;
        a.ok = ok; a.error = ok ? "" : err;
        a.csr_value = csr;
        a.csr_value_hex = csr_hex(csr);
        a.csr_present = present;
        a.profile = csr_profile_for(csr);
        a.boot_args = boot_args;
        a.running = running;
        a.temporary_active =
            have_state && st.temporary && !st.pending_apply;
        a.pending_apply = have_state && st.pending_apply;
        a.pending_restore =
            have_state && st.pending_restore;
        a.pending_csr_hex =
            have_state && st.pending_apply
                ? csr_hex(st.pending_csr) : "";
        a.original_csr_hex =
            have_state ? csr_hex(st.original_csr) : "";
        a.original_boot_args =
            have_state ? st.original_boot_args : "";
        a.backup_path = backup;
        a.can_restore = have_state || !backup.empty();
        a.options_json =
            lsm::runtime::csr_options_json(cur);
        return lsm::runtime::vm_sip_status_json(a);
    };
    auto vm_settings_json = [&](const std::string& name, int& code) {
        if (!valid_vm_name(name)) { code = 400; return err_json("invalid VM name"); }
        const std::string dir = vm_dir_for(name);
        std::error_code ec;
        if (!std::filesystem::is_directory(dir, ec)) {
            code = 404;
            return err_json("VM not found: " + name);
        }
        code = 200;
        const bool current = name == current_vm;
        const bool running = vm_running(name);
        // Linux contract (parity item 95): a VM
        // running in window mode has no desktop
        // window (the daemon hides the runtime
        // windows), so it is running_headless.
        const bool headless =
            running && vm_display_mode(name) == "window";
        const std::string toml = read_file_text(dir + "\\vm.toml");
        auto toml_ll = [&](const std::string& key, long long fallback) {
            long long v = fallback;
            return parse_ll(toml_value_from_text(toml, key), v) ? v : fallback;
        };
        long long cpus = toml_ll("cpus", 4);
        long long memory = toml_ll("memory_mib", 5120);
        lsm::runtime::DiskImageInfo disk;
        std::string disk_err;
        const bool disk_ok = lsm::runtime::disk_inspect(dir + "\\disk.qcow2", disk, disk_err);
        std::string smbios = "null";
        lsm::runtime::SmbiosIdentity identity;
        std::string smbios_err;
        if (std::filesystem::exists(dir + "\\opencore.qcow2") &&
            lsm::runtime::smbios_read_opencore_qcow2(dir + "\\opencore.qcow2", identity, smbios_err))
            smbios = lsm::runtime::smbios_to_json(identity);
        const std::string iso = lsm_root + "\\agent\\lsm-guest-agent.iso";
        const std::string installer = toml_value_from_text(toml, "installer");
        const bool iso_mounted = !installer.empty() &&
            std::filesystem::path(installer).filename().string() == "lsm-guest-agent.iso";
        std::vector<std::string> imported_files;
        for (auto& e : std::filesystem::directory_iterator(dir + "\\imported", ec))
            imported_files.push_back(e.path().filename().string());
        std::sort(imported_files.begin(), imported_files.end());
        // Parity item 79: report the recorded origin like Linux
        // (per-VM state, legacy unscoped state for the current VM
        // only) instead of a hardcoded "unknown".
        const auto origin = lsm::runtime::load_vm_origin(lsm_root, name,
                                                         current);
        lsm::runtime::VmDeleteInfo del_info;
        std::string del_err;
        const bool del_ok = lsm::runtime::vm_delete_inspect(lsm_root, name, del_info, del_err);
        const UINT dpi = GetDpiForSystem();
        const double host_scale = host_dpi_scale();
        const double effective_scale = compositor.effective_scale() > 0
            ? compositor.effective_scale() : host_scale;
        const int screen_w = GetSystemMetrics(SM_CXSCREEN);
        const int screen_h = GetSystemMetrics(SM_CYSCREEN);
        std::string monitors = "[]";
        if (screen_w > 0 && screen_h > 0) {
            monitors = "[{\"name\":\"primary\",\"width\":" + std::to_string(screen_w) +
                       ",\"height\":" + std::to_string(screen_h) +
                       ",\"scale\":" + format_scale(host_scale) +
                       ",\"dpi\":" + std::to_string(dpi) + "}]";
        }
        const bool guest_connected = current && streamer.watching();
        // Parity item 117: the settings answer is built by the
        // shared header (Linux bytes/escaping); Windows keeps
        // its backend/applies/install-route values, scale
        // formatting and sorted imported-file order.
        lsm::runtime::VmSettingsAnswer a;
        a.name = name;
        a.current = current;
        a.state = lsm::runtime::vm_run_state(running, headless);
        a.running = running;
        a.headless = headless;
        a.display_mode = vm_display_mode(name);
        a.rootless_backend = "auto";
        a.rootless_backend_active = "directcomposition";
        a.rootless_backend_note =
            "Windows WindowMode uses DirectComposition; "
            "x11/wayland backends are Linux-only.";
        a.rootless_scale = rootless_scale_string();
        a.guest_performance = vm_guest_performance(name);
        a.cpu_pinning = cpu_pinning_setting();
        a.guest_resolution =
            toml_value_from_text(toml, "resolution");
        a.guest_resolution_auto =
            toml_value_from_text(toml, "LSM_AUTO_RESOLUTION") != "0";
        a.guest_refresh_rate =
            toml_value_from_text(toml, "refresh_rate");
        a.host_scale = format_scale(host_scale);
        a.effective_scale = format_scale(effective_scale);
        a.guest_density =
            format_scale(compositor.guest_density());
        a.monitors_json = monitors;
        a.cpus = cpus;
        a.memory_mib = memory;
        a.disk_path = dir + "\\disk.qcow2";
        a.disk_ok = disk_ok;
        a.disk_virtual_bytes = disk.virtual_bytes;
        a.disk_file_bytes = disk.file_bytes;
        a.disk_format = disk.format;
        a.smbios_json = smbios;
        a.sip_json = sip_status_json(name, running);
        a.agent_iso_path = iso;
        a.agent_iso_built = std::filesystem::exists(iso);
        a.agent_iso_mounted = iso_mounted;
        a.install_routes = {
            "iso: LSM_AGENT volume (install.command "
            "double-click unverified on Windows)",
            "ssh: lsm guest-agent install with "
            "WSM_GUEST_SSH_TARGET set (parity queue item 30)"};
        a.guest_agent_connected = guest_connected;
        a.screen_recording = "unknown";
        a.session_status = guest_connected
            ? "logged-in session connected" : "unknown";
        a.import_origin = origin.origin;
        a.import_phase = origin.phase;
        a.import_files = imported_files;
        a.delete_ok = del_ok;
        a.delete_bytes = del_info.total_bytes;
        a.delete_running = del_info.running;
        a.delete_warnings = del_info.warnings;
        a.delete_error = del_err;
        a.applies_display_mode =
            "immediately-current-or-next-select";
        a.applies_rootless_backend = "directcomposition-only";
        a.applies_rootless_scale = "immediately";
        a.applies_guest_performance = "immediately";
        a.applies_cpu_pinning = "immediately";
        return lsm::runtime::vm_settings_json(a);
    };
    auto vm_list_json = [&]() {
        std::vector<std::string> names;
        std::error_code ec;
        const std::string vms = lsm_root + "\\runtime\\reims-ctl\\vms";
        for (auto& e : std::filesystem::directory_iterator(vms, ec)) {
            std::error_code entry_ec;
            if (!e.is_directory(entry_ec)) continue;
            std::string name = e.path().filename().string();
            if (valid_vm_name(name)) names.push_back(name);
        }
        std::sort(names.begin(), names.end());
        // Linux contract (parity item 95): window
        // mode runs without the desktop window, so
        // a running VM there is running_headless,
        // not "running" (which the Manager renders
        // as "Running with desktop window").
        std::vector<lsm::runtime::VmListEntry> entries;
        for (const auto& name : names) {
            const bool running = vm_running(name);
            entries.push_back(
                {name, name == current_vm, running,
                 running &&
                     vm_display_mode(name) == "window"});
        }
        return lsm::runtime::vm_list_json(current_vm,
                                          entries);
    };
    auto save_selected_vm = [&](const std::string& name) {
        std::error_code ec;
        std::filesystem::create_directories(lsm_root + "\\runtime\\config", ec);
        if (ec) return false;
        std::ofstream out(lsm_root + "\\runtime\\config\\selected-vm", std::ios::trunc);
        if (!out) return false;
        out << name << "\n";
        out.close();
        // Parity item 253: persisted means
        // read back after close (items
        // 248/252); the stream state before
        // close cannot see a failed flush,
        // so even the checked vm/select
        // save could claim a selection the
        // next start never saw.
        std::ifstream in(lsm_root + "\\runtime\\config\\selected-vm");
        std::string saved;
        std::getline(in, saved);
        while (!saved.empty() &&
               (saved.back() == '\r' || saved.back() == '\n'))
            saved.pop_back();
        return static_cast<bool>(out) && saved == name;
    };
    // Parity item 253: the internal
    // selected-vm saves (import finish,
    // install starts, vm/delete fixups)
    // answer for something else and
    // discarded this result, so a save
    // that never landed silently served
    // the previously selected (or deleted)
    // VM at the next start. Log the
    // failure naming the VM, as item 250's
    // internal Linux saves log; answers
    // are unchanged.
    auto save_selected_vm_logged = [&](const std::string& name) {
        const std::string log =
            lsm::runtime::selected_vm_persist_log(
                name, save_selected_vm(name));
        if (!log.empty())
            std::cerr << "[lsmd] " << log << "\n";
    };
    // JSON string fields are read through
    // lsm::runtime::daemon_json_string, the
    // Linux reader (parity item 106): JSON
    // escapes decode (\n, \t, \r, \uXXXX
    // to UTF-8) and a non-string value reads
    // as empty instead of stealing the next
    // string in the body.
    auto vm_select_json = [&](const std::string& name, int& code) {
        // Linux contract (parity item 180,
        // shared header): a rejection is
        // 400, a missing VM included, not
        // the 404 Windows answered.
        const bool valid = valid_vm_name(name);
        std::error_code ec;
        const auto rejection =
            lsm::runtime::vm_select_rejection(
                valid,
                valid && std::filesystem::is_directory(
                             vm_dir_for(name), ec),
                name);
        if (rejection.code) {
            code = rejection.code;
            return err_json(rejection.error);
        }
        if (!save_selected_vm(name)) {
            code = 500;
            return err_json("could not save selected VM");
        }
        if (name == current_vm) {
            code = 200;
            return lsm::runtime::vm_select_current_json(current_vm);
        }
        code = 409;
        return lsm::runtime::vm_select_restart_required_json(
            "Selected VM '" + name + "' for the next WSM start. Restart WSM to switch; "
            "the Windows daemon still serves one VM at a time.",
            current_vm, name);
    };
    auto vm_settings_post = [&](const std::string& name, const std::string& body, int& code) {
        if (!valid_vm_name(name)) { code = 400; return err_json("invalid VM name"); }
        const std::string dir = vm_dir_for(name);
        std::error_code ec;
        if (!std::filesystem::is_directory(dir, ec)) {
            code = 404;
            return err_json("VM not found: " + name);
        }
        auto kv = parse_kv(body);
        const bool running = vm_running(name);
        // Intel iGPU comfort preset (lsm/intel_igpu_preset.hpp):
        // preset=intel-igpu expands to the tuned CPU/memory/
        // resolution/refresh/effects/pinning/scale values for
        // this host, then the normal validation and apply below
        // run unchanged. Explicit keys in the same POST win.
        if (kv.count("preset")) {
            if (!lsm::runtime::intel_igpu_preset_value_valid(kv["preset"])) {
                code = 400; return err_json("preset must be intel-igpu");
            }
            SYSTEM_INFO si{};
            GetSystemInfo(&si);
            MEMORYSTATUSEX ms{};
            ms.dwLength = sizeof(ms);
            const long long host_ram_mib =
                GlobalMemoryStatusEx(&ms)
                    ? static_cast<long long>(ms.ullTotalPhys / (1024ULL * 1024ULL))
                    : 0;
            const auto preset = lsm::runtime::intel_igpu_preset(
                static_cast<long>(si.dwNumberOfProcessors), host_ram_mib);
            auto fill = [&](const char* key, const std::string& value) {
                if (!kv.count(key)) kv[key] = value;
            };
            fill("cpus", std::to_string(preset.cpus));
            fill("memory_mib", std::to_string(preset.memory_mib));
            fill("guest_resolution", preset.guest_resolution);
            fill("guest_refresh_rate", preset.guest_refresh_rate);
            fill("guest_performance", preset.guest_performance);
            fill("cpu_pinning", preset.cpu_pinning ? "on" : "off");
            fill("rootless_scale", preset.rootless_scale);
        }
        auto has = [&](const char* key) { return kv.find(key) != kv.end(); };
        auto get = [&](const char* key) {
            auto it = kv.find(key);
            return it == kv.end() ? std::string() : it->second;
        };
        // Validate everything before mutating anything.
        if (has("display_mode") && get("display_mode") != "window" && get("display_mode") != "desktop") {
            code = 400; return err_json("display mode must be window or desktop");
        }
        if (has("rootless_backend")) {
            // Same decision as /api/settings/display-backend
            // (parity item 77, shared header), but on the exact
            // form value (parity item 148): parse_kv keeps the
            // value's spaces, so "auto " is the Linux 400, not
            // trimmed into acceptance by the endpoint's body
            // reading.
            const auto decision =
                lsm::runtime::display_backend_windows_decision_for_value(
                    get("rootless_backend"));
            if (decision.code != 200) {
                code = decision.code;
                return err_json(decision.error);
            }
        }
        if (has("rootless_scale")) {
            // The Linux form reading (parity item 166, shared
            // header): atof() of the exact form value, so a
            // numeric prefix with trailing junk ("1.5x") is
            // accepted and stored verbatim, as on Linux and
            // as the display-scale endpoint already reads it
            // (item 147), instead of the whole trimmed value
            // having to parse as one number.
            if (!lsm::runtime::vm_settings_rootless_scale_valid(
                    get("rootless_scale"))) {
                code = 400; return err_json("rootless scale must be auto or 0.5-3");
            }
        }
        if (has("guest_performance")) {
            const std::string mode = get("guest_performance");
            if (mode != "off" && mode != "balanced" && mode != "performance") {
                code = 400; return err_json("guest performance must be off, balanced or performance");
            }
        }
        if (has("cpu_pinning")) {
            const std::string v = get("cpu_pinning");
            if (v != "on" && v != "off") {
                code = 400; return err_json("cpu pinning must be on or off");
            }
        }
        if (has("guest_resolution")) {
            static const char* allowed[] = {"auto", "1280x720", "1600x900", "1920x1080",
                                            "2560x1440", "3200x1800", "3840x2160"};
            bool ok = false;
            for (auto a : allowed) if (get("guest_resolution") == a) ok = true;
            if (!ok) {
                code = 400;
                return err_json("guest resolution must be auto or one of 1280x720, 1600x900, "
                                "1920x1080, 2560x1440, 3200x1800, 3840x2160");
            }
        }
        if (has("guest_refresh_rate")) {
            static const char* allowed[] = {"auto", "60", "90", "120", "144", "240"};
            bool ok = false;
            for (auto a : allowed) if (get("guest_refresh_rate") == a) ok = true;
            if (!ok) {
                code = 400;
                return err_json("guest refresh rate must be one of auto, 60, 90, 120, 144, 240");
            }
        }
        long long cpus = 0, memory = 0;
        const bool has_resources = has("cpus") || has("memory_mib");
        if (has_resources) {
            long long parsed = 0;
            cpus = parse_ll(toml_value(name, "cpus"), parsed) ? parsed : 4;
            memory = parse_ll(toml_value(name, "memory_mib"), parsed) ? parsed : 5120;
            if ((has("cpus") && !parse_ll(get("cpus"), cpus)) ||
                (has("memory_mib") && !parse_ll(get("memory_mib"), memory))) {
                code = 400; return err_json("CPU and memory values must be integers");
            }
            if (cpus < 1 || cpus > 64 || memory < 1024 || memory > 262144) {
                code = 400; return err_json("CPU or memory value is out of range");
            }
        }
        long long hdd_gib = 0;
        lsm::runtime::DiskImageInfo disk;
        bool hdd_shrink = false;
        if (has("hdd_gib")) {
            if (running) {
                code = 409; return err_json("Stop the VM before changing virtual HDD capacity.");
            }
            if (!parse_ll(get("hdd_gib"), hdd_gib) || hdd_gib < 8 || hdd_gib > 16384) {
                code = 400; return err_json("virtual HDD capacity must be between 8 and 16384 GiB");
            }
            std::string disk_err;
            if (!lsm::runtime::disk_inspect(dir + "\\disk.qcow2", disk, disk_err)) {
                code = 409; return err_json(disk_err);
            }
            hdd_shrink = static_cast<uint64_t>(hdd_gib) * (1ull << 30) < disk.virtual_bytes;
            if (hdd_shrink && get("confirm_shrink") != "shrink") {
                code = 409; return err_json("HDD shrink requires confirm_shrink=shrink");
            }
        }
        // Apply.
        if (has("display_mode")) {
            const std::string previous_vm_mode =
                vm_setting(name, "display_mode");
            if (!save_vm_setting(name, "display_mode", get("display_mode"))) {
                code = 500; return err_json("could not save VM display mode");
            }
            if (name == current_vm) {
                // Item 248: the global file
                // must persist (verified)
                // before the session
                // follows; on failure the
                // per-VM save is rolled
                // back so global, per-VM
                // and session stay agreed.
                if (!persist_display_mode(get("display_mode"))) {
                    // Parity item 253: a failed
                    // rollback leaves per-VM and
                    // global disagreeing behind
                    // the 500; log it naming
                    // the VM.
                    const std::string log =
                        lsm::runtime::display_mode_rollback_log(
                            name, previous_vm_mode,
                            save_vm_setting(
                                name, "display_mode",
                                previous_vm_mode));
                    if (!log.empty())
                        std::cerr << "[lsmd] " << log
                                  << "\n";
                    code = lsm::runtime::
                        display_mode_persist_http_code(false);
                    return lsm::runtime::
                        display_mode_persist_error_json();
                }
                apply_display_mode(get("display_mode"), false);
            }
        }
        if (has("rootless_scale")) {
            if (!save_display_scale(get("rootless_scale"))) {
                code = lsm::runtime::
                    display_scale_persist_http_code(false);
                return lsm::runtime::
                    display_scale_persist_error_json();
            }
            apply_ui_scale();
        }
        if (has("guest_performance")) {
            // Per-VM only, never mirrored globally. For the current
            // VM it is applied into the guest immediately (over the
            // streamer shell session; the tick retries with backoff
            // if the guest is not up yet), like the Linux daemon's
            // send on POST. Another VM's mode applies when that VM
            // is served.
            if (!save_vm_setting(name, "guest_performance", get("guest_performance"))) {
                code = 500; return err_json("could not save guest performance");
            }
            if (name == current_vm) guest_performance_apply_async(true);
        }
        if (has("cpu_pinning")) {
            // Global like Linux, not per-VM: saving from any VM's
            // settings page changes the one setting and applies to
            // the running QEMU immediately.
            if (!save_cpu_pinning(get("cpu_pinning") == "on")) {
                code = 500; return err_json("could not save CPU pinning");
            }
            cpu_pinning_apply(true);
        }
        if (has("guest_resolution")) {
            const std::string res = get("guest_resolution");
            std::string out;
            const int rc = provisioner.reims(
                "set " + name + " --env LSM_AUTO_RESOLUTION=" + (res == "auto" ? "1" : "0"), &out);
            std::string toml_err;
            if (rc != 0 && !set_toml_value(name, "extra_env", "LSM_AUTO_RESOLUTION",
                                           std::string("\"") + (res == "auto" ? "1" : "0") + "\"",
                                           toml_err)) {
                code = 409; return err_json("Could not save guest resolution mode: " + toml_err);
            }
            if (res != "auto" &&
                !set_toml_value(name, "display", "resolution", "\"" + res + "\"", toml_err)) {
                code = 409; return err_json("Could not save guest resolution: " + toml_err);
            }
        }
        if (has("guest_refresh_rate")) {
            const std::string rate = get("guest_refresh_rate");
            std::string out;
            const int rc = provisioner.reims("set " + name + " --refresh-rate " + rate, &out);
            if (rc != 0) {
                std::string toml_err;
                if (!set_toml_value(name, "display", "refresh_rate", "\"" + rate + "\"", toml_err)) {
                    code = 409; return err_json("Could not save guest refresh rate: " + toml_err);
                }
            }
        }
        if (has_resources) {
            bool saved = false;
            std::string res_err;
            if (name == current_vm)
                saved = runtime.set_resources(static_cast<int>(cpus),
                                              static_cast<uint64_t>(memory), res_err);
            if (!saved) {
                std::string out;
                saved = provisioner.reims("set " + name + " --cpus " + std::to_string(cpus) +
                                          " --memory " + std::to_string(memory) + "M", &out) == 0;
            }
            if (!saved) {
                std::string toml_err;
                saved = set_toml_value(name, "", "cpus", std::to_string(cpus), toml_err) &&
                        set_toml_value(name, "", "memory_mib", std::to_string(memory), toml_err);
                if (!saved) {
                    code = 409;
                    return err_json("Could not save CPU/memory: " +
                                    (toml_err.empty() ? res_err : toml_err));
                }
            }
        }
        if (has("hdd_gib")) {
            std::string note, disk_err;
            if (!lsm::runtime::disk_resize(dir + "\\disk.qcow2",
                                           static_cast<uint64_t>(hdd_gib) * (1ull << 30),
                                           hdd_shrink, note, disk_err)) {
                code = 409; return err_json(disk_err);
            }
            code = 200;
            // Shared with Linux (parity item 128).
            return lsm::runtime::vm_settings_hdd_note_json(note);
        }
        return vm_settings_json(name, code);
    };

    // ---- setup import job (queue item 4) -------------------------------
    // Same contract as Linux: POST /api/setup/import starts a background
    // job and GET /api/setup/progress reports it with mode:"import".
    // The source is never modified. csr/boot-args chosen for the
    // import are applied to the imported VM's OpenCore inside the
    // job (queue item 25). The job is persisted to
    // runtime\config\install-job.state (the Linux daemon's file and
    // format, queue item 17) so it survives a daemon restart: a job
    // running when lsmd stopped comes back failed + interrupted, a
    // ready/failed job stays visible until the next job starts.
    struct ImportJob {
        std::mutex mu;
        bool active = false, running = false, ready = false, failed = false;
        bool resumable = false;
        std::string state = "idle", stage = "preflight", title, detail, error;
        std::string vm_name, os_kind = "import", source_kind, resume_hint, dest_dir;
        bool input_locked = false, qemu_visible = false;
        unsigned long long bytes_done = 0, bytes_total = 0;
        int stage_index = 1;
        long long started = 0, stage_started = 0;
    };
    ImportJob import_job;
    std::thread import_thread;
    std::mutex import_start_mu;
    // JSON boolean/number fields are read
    // with the Linux readers (parity item
    // 108, lsm/daemon_json_value.hpp).
    auto import_running = [&]() {
        std::lock_guard<std::mutex> lk(import_job.mu);
        return import_job.running;
    };
    const std::string import_job_state_file =
        lsm_root + "\\runtime\\config\\install-job.state";
    auto persist_import_job = [&]() {
        lsm::runtime::ImportJobState snap;
        {
            std::lock_guard<std::mutex> lk(import_job.mu);
            if (!import_job.active) return;
            snap.active = true;
            snap.running = import_job.running;
            snap.ready = import_job.ready;
            snap.failed = import_job.failed;
            snap.resumable = import_job.resumable;
            snap.state = import_job.state;
            snap.stage = import_job.stage;
            snap.stage_index = import_job.stage_index;
            snap.vm_name = import_job.vm_name;
            snap.os_kind = import_job.os_kind;
            snap.bytes_done = import_job.bytes_done;
            snap.bytes_total = import_job.bytes_total;
            snap.source_kind = import_job.source_kind;
            snap.started = import_job.started;
            snap.stage_started = import_job.stage_started;
            snap.title = import_job.title;
            snap.detail = import_job.detail;
            snap.error = import_job.error;
            snap.resume_hint = import_job.resume_hint;
            snap.dest_dir = import_job.dest_dir;
        }
        std::error_code ec;
        std::filesystem::create_directories(
            std::filesystem::path(import_job_state_file).parent_path(), ec);
        const std::string tmp = import_job_state_file + ".tmp";
        bool persisted = true;
        {
            std::ofstream f(tmp, std::ios::trunc);
            if (!f) persisted = false;
            else {
                f << lsm::runtime::serialize_import_job_state(snap);
                f.close();
                persisted = static_cast<bool>(f);
            }
        }
        if (persisted) {
            std::filesystem::rename(tmp, import_job_state_file, ec);
            if (ec) {  // rename-over-existing is not portable; retry once
                ec.clear();
                std::filesystem::remove(import_job_state_file, ec);
                ec.clear();
                std::filesystem::rename(tmp, import_job_state_file, ec);
            }
            persisted = !ec;
        }
        // Parity item 253: a state file that
        // never landed loses the resume
        // point a daemon restart restores
        // from; log it instead of returning
        // silently.
        const std::string log =
            lsm::runtime::import_job_persist_log(persisted);
        if (!log.empty())
            std::cerr << "[lsmd] " << log << "\n";
    };
    {
        // Restore the persisted job (queue item 17), like the Linux
        // daemon's load_persisted_import_job at startup.
        lsm::runtime::ImportJobState restored;
        lsm::runtime::ImportJobInterruptedText interrupted;
        const std::string persisted_job = read_file_text(import_job_state_file);
        if (persisted_job.find("os_kind=goldengate") != std::string::npos) {
            // Linux install wording, like the Linux daemon's loader.
            interrupted.title = "Install interrupted";
            interrupted.error =
                "lsmd stopped while the install was running; "
                "the partial VM folder was kept.";
            interrupted.resume_hint.clear();  // filled from stage below
        } else {
            interrupted.title = "Import interrupted";
            interrupted.error =
                "WSM stopped while the import was running; the source was "
                "not modified and any partial VM folder was kept.";
            interrupted.resume_hint =
                "Fix the cause and retry the import; the source is never modified.";
        }
        if (lsm::runtime::parse_import_job_state(
                persisted_job, restored, interrupted)) {
            std::lock_guard<std::mutex> lk(import_job.mu);
            import_job.active = true;
            import_job.running = false;
            import_job.ready = restored.ready;
            import_job.failed = restored.failed;
            import_job.resumable = restored.resumable;
            import_job.state = restored.state;
            import_job.stage = restored.stage;
            import_job.stage_index = restored.stage_index;
            import_job.title = restored.title;
            import_job.detail = restored.detail;
            import_job.error = restored.error;
            import_job.resume_hint = restored.resume_hint;
            import_job.vm_name = restored.vm_name;
            import_job.os_kind = restored.os_kind.empty() ? "import"
                                                          : restored.os_kind;
            import_job.source_kind = restored.source_kind;
            import_job.bytes_done = restored.bytes_done;
            import_job.bytes_total = restored.bytes_total;
            import_job.input_locked = false;
            import_job.qemu_visible = false;
            if (import_job.failed && import_job.resume_hint.empty() &&
                import_job.os_kind == "goldengate")
                import_job.resume_hint = lsm::runtime::install_resume_hint(
                    "goldengate", import_job.stage);
            import_job.dest_dir = restored.dest_dir;
            import_job.started = restored.started;
            import_job.stage_started = restored.stage_started;
        }
    }
    auto import_set = [&](int index, const std::string& stage,
                          const std::string& title, const std::string& detail) {
        {
            std::lock_guard<std::mutex> lk(import_job.mu);
            if (import_job.stage != stage)
                import_job.stage_started = static_cast<long long>(std::time(nullptr));
            import_job.stage_index = index;
            import_job.stage = stage;
            import_job.title = title;
            import_job.detail = detail;
            if (import_job.running && index >= 2) import_job.state = "installing";
        }
        persist_import_job();
    };
    auto import_fail = [&](const std::string& why) {
        {
            std::lock_guard<std::mutex> lk(import_job.mu);
            import_job.running = false;
            import_job.failed = true;
            import_job.resumable = true;
            import_job.input_locked = false;
            import_job.qemu_visible = false;
            import_job.state = "failed";
            import_job.title = "Import failed";
            import_job.detail = why;
            import_job.error = why;
            import_job.resume_hint =
                "Fix the cause and retry the import; the source is never modified.";
        }
        persist_import_job();
    };
    // Temporary csr (import/install/setup/VM Settings): once the VM
    // has been started and stops again, restore the original
    // csr/boot-args automatically, mirroring the Linux daemon's
    // csr_restore_tick. Queued changes apply once stopped (the
    // runtime host also applies them before the next start).
    // Setup/import jobs apply and restore csr themselves, so the
    // tick stays out of their way.
    auto csr_restore_tick = [&]() {
        if (provisioner.busy() || import_running()) return;
        std::vector<std::string> names = vm_names();
        lsm::runtime::TemporaryCsrState legacy;
        if (lsm::runtime::load_temporary_csr_state(lsm_root, legacy) &&
            std::find(names.begin(), names.end(), legacy.vm_name) == names.end())
            names.push_back(legacy.vm_name);
        for (const auto& name : names) {
            lsm::runtime::TemporaryCsrState st;
            if (!lsm::runtime::load_temporary_csr_state(lsm_root, name, st))
                continue;
            if (vm_running(name)) {
                if (st.temporary && !st.pending_apply && !st.boot_seen) {
                    st.boot_seen = true;
                    std::string e;
                    lsm::runtime::save_temporary_csr_state(lsm_root, st, e);
                }
                continue;
            }
            std::string e;
            bool applied = false;
            if (st.pending_apply || st.pending_restore) {
                lsm::runtime::apply_pending_csr(lsm_root, name, e, applied);
                continue;
            }
            if (st.temporary && st.boot_seen) {
                bool restored = false;
                lsm::runtime::restore_temporary_csr(lsm_root, name, e, restored);
            }
        }
    };
    auto import_progress_json = [&]() {
        std::lock_guard<std::mutex> lk(import_job.mu);
        const long long now = static_cast<long long>(std::time(nullptr));
        // Linux contract (parity item 96): the
        // shared setup-progress answer, including
        // stage_percent/indeterminate,
        // csr_pending_restore (the Manager's
        // temporary SIP relaxation notice),
        // job_vm_exists/runtime_vm_name and
        // vm_exists as any VM with a disk, instead
        // of omitting them and reporting the job
        // VM's vm.toml only. Windows ready/failed/
        // source_kind stay after the Linux fields.
        // Linux contract (parity item 182):
        // with no recorded bytes (the
        // VM-folder and disk-image imports
        // record none), bytes_done is the
        // allocated size under dest_dir,
        // measured at read time, instead of
        // a constant 0 for the whole import.
        const uint64_t bytes_done =
            lsm::runtime::setup_progress_import_bytes_done(
                import_job.bytes_done,
                import_job.dest_dir,
                import_job.bytes_total);
        const int pct = import_job.ready ? 100
            : lsm::runtime::measured_stage_percent(
                  import_job.stage_index,
                  bytes_done,
                  import_job.bytes_total);
        lsm::runtime::TemporaryCsrState cst;
        const bool pending =
            lsm::runtime::load_temporary_csr_state(
                lsm_root, cst) && cst.temporary;
        lsm::runtime::SetupProgressAnswer a;
        a.state = import_job.state;
        a.percent = pct;
        a.stage = import_job.stage;
        a.stage_index = import_job.stage_index;
        a.stage_count = 10;
        a.stage_total =
            lsm::runtime::kInstallStageTotal;
        a.stage_percent = pct;
        a.bytes_done = bytes_done;
        a.bytes_total = import_job.bytes_total;
        a.detail = import_job.detail;
        a.resume_hint = import_job.resume_hint;
        a.input_locked = import_job.input_locked;
        a.qemu_visible = import_job.qemu_visible;
        a.os_kind = import_job.os_kind;
        a.elapsed_sec = import_job.started
            ? std::max<long long>(
                  0, now - import_job.started) : 0;
        a.stage_elapsed_sec = import_job.stage_started
            ? std::max<long long>(
                  0, now - import_job.stage_started) : 0;
        a.started_epoch = import_job.started;
        a.stage_started_at = import_job.stage_started;
        a.resumable = import_job.resumable;
        a.title = import_job.title;
        a.error = import_job.error;
        a.busy = import_job.running;
        a.vm_exists = lsm::runtime::any_vm_installed(
            std::filesystem::path(lsm_root));
        a.job_vm_exists = std::filesystem::exists(
            vm_dir_for(import_job.vm_name) +
            "\\disk.qcow2");
        a.platform = "windows";
        a.vm_name = import_job.vm_name;
        a.runtime_vm_name = current_vm;
        a.csr_pending_restore = pending;
        a.import_mode = true;
        a.escape_cr = true;
        // Windows-only extra fields,
        // Linux escaping (parity item 128).
        a.extra = lsm::runtime::setup_progress_import_extra_json(
                import_job.ready,
                import_job.failed,
                import_job.source_kind);
        return lsm::runtime::setup_progress_json(a);
    };
    auto allocate_ssh_port = [&](const std::string& exclude_vm) {
        std::set<int> used;
        for (const std::string& name : vm_names()) {
            if (name == exclude_vm) continue;
            long long port = 0;
            if (parse_ll(toml_value(name, "ssh_port"), port) && port > 0)
                used.insert(static_cast<int>(port));
        }
        for (int port = 2222; port < 65536; ++port)
            if (!used.count(port)) return port;
        return 2222;
    };
    // ---- Golden Gate additional-VM install (parity item 35) ----------
    // Same contract as the Linux daemon's start_vm_install Golden
    // Gate route: catalog installable, license + user-chosen
    // account/locale required, offline payload (password only in
    // the payload, erased after assembly), the host installer
    // (goldengate-install.ps1, item 15) as a background job on the
    // shared import/install progress record, LSM_PROGRESS2 lines
    // mapped onto the 10 stages, then finish_goldengate_first_boot
    // verification before the job may report ready. Missing inputs
    // (installer image, python, tesseract, QEMU runtime, kit
    // freshness) are the ps1's explicit preflight exit 3, surfaced
    // as a failed job with the Linux resume hint -- never a silent
    // success. Real assembly on Windows hardware is unverified.
    auto env_first = [](std::vector<const char*> names) {
        for (const char* name : names)
            if (const char* v = std::getenv(name); v && *v)
                return std::string(v);
        return std::string();
    };
    auto goldengate_required = [&]() {
        uint64_t override_bytes = 0;
        const std::string text = env_first(
            {"WSM_GOLDENGATE_REQUIRED_BYTES", "LSM_GOLDENGATE_REQUIRED_BYTES"});
        if (!text.empty()) {
            try { override_bytes = std::stoull(text); } catch (...) {}
        }
        std::error_code ec;
        const std::string img = lsm::runtime::goldengate_windows_env_value(
            std::getenv("WSM_GG_INSTALLER_IMG"),
            std::getenv("LSM_GG_INSTALLER_IMG"));
        const bool installer_present =
            (!img.empty() && std::filesystem::is_regular_file(img, ec)) ||
            std::filesystem::is_regular_file(
                lsm_root + "\\goldengate\\installer.img", ec) ||
            std::filesystem::is_regular_file(
                lsm_root + "\\goldengate\\installer-fresh.img", ec);
        const bool work_offloaded =
            !lsm::runtime::goldengate_windows_env_value(
                 std::getenv("WSM_GG_WORK_DIR"),
                 std::getenv("LSM_GG_WORK_DIR"))
                 .empty();
        return lsm::runtime::goldengate_windows_required_bytes(
            installer_present, work_offloaded, override_bytes);
    };
    auto append_install_log = [&](const std::string& vm,
                                  const std::string& line) {
        std::error_code ec;
        std::filesystem::create_directories(lsm_root + "\\logs", ec);
        std::ofstream f(lsm_root + "\\logs\\install-" + vm + ".log",
                        std::ios::app);
        if (f) f << line << "\n";
    };
    // Runs the installer command through PowerShell, streaming each
    // output line to `on_line`; returns the exit code (-1 when the
    // process could not start). Extra environment (assembly sizing)
    // is set on this process first, like the Linux daemon prefixes
    // LSM_GG_CPUS/LSM_GG_MEMORY_MIB to the command.
    auto run_powershell_stream = [&](const std::string& command,
                                     std::string& output,
                                     const std::function<void(const std::string&)>& on_line) {
        // "; exit $LASTEXITCODE": a script invoked with & from
        // -Command reports its exit code only via $LASTEXITCODE
        // (the ps1's preflight exit 3 otherwise collapses to 1).
        const std::string cmd =
            "powershell.exe -NoProfile -ExecutionPolicy Bypass -Command \"" +
            [&] {
                std::string esc;
                for (char c : command) {
                    if (c == '"') esc += '\\';
                    esc += c;
                }
                return esc;
            }() + "; exit $LASTEXITCODE\"";
        SECURITY_ATTRIBUTES sa{sizeof(sa), nullptr, TRUE};
        HANDLE rd = nullptr, wr = nullptr;
        if (!CreatePipe(&rd, &wr, &sa, 0)) return -1;
        SetHandleInformation(rd, HANDLE_FLAG_INHERIT, 0);
        HANDLE nul = CreateFileA("NUL", GENERIC_READ,
                                 FILE_SHARE_READ | FILE_SHARE_WRITE, &sa,
                                 OPEN_EXISTING, 0, nullptr);
        STARTUPINFOA si{}; si.cb = sizeof(si);
        si.dwFlags = STARTF_USESTDHANDLES | STARTF_USESHOWWINDOW;
        si.wShowWindow = SW_HIDE;
        si.hStdOutput = wr; si.hStdError = wr; si.hStdInput = nul;
        PROCESS_INFORMATION pi{};
        std::vector<char> buf(cmd.begin(), cmd.end()); buf.push_back(0);
        const BOOL started = CreateProcessA(
            nullptr, buf.data(), nullptr, nullptr, TRUE, CREATE_NO_WINDOW,
            nullptr, nullptr, &si, &pi);
        if (nul != INVALID_HANDLE_VALUE) CloseHandle(nul);
        CloseHandle(wr);
        if (!started) { CloseHandle(rd); return -1; }
        std::string pending;
        char chunk[4096]; DWORD n = 0;
        while (ReadFile(rd, chunk, sizeof(chunk), &n, nullptr) && n) {
            output.append(chunk, n);
            pending.append(chunk, n);
            size_t pos;
            while ((pos = pending.find('\n')) != std::string::npos) {
                std::string line = pending.substr(0, pos);
                if (!line.empty() && line.back() == '\r') line.pop_back();
                pending.erase(0, pos + 1);
                on_line(line);
            }
        }
        if (!pending.empty()) {
            if (pending.back() == '\r') pending.pop_back();
            on_line(pending);
        }
        CloseHandle(rd);
        WaitForSingleObject(pi.hProcess, INFINITE);
        DWORD code = 1; GetExitCodeProcess(pi.hProcess, &code);
        CloseHandle(pi.hThread); CloseHandle(pi.hProcess);
        return static_cast<int>(code);
    };
    auto start_goldengate_install = [&](const std::string& body, bool accepted,
                                        std::string& error,
                                        std::string& vm_name_out) {
        std::lock_guard<std::mutex> start_lk(import_start_mu);
        if (provisioner.busy()) { error = "macOS setup is already running."; return false; }
        if (import_running()) { error = "An import or install is already running."; return false; }
        lsm::runtime::StorageInfo info; std::string serr;
        if (!lsm::runtime::inspect_storage_path(lsm_root, info, serr)) {
            error = "Storage location cannot be used: " + serr; return false;
        }
        const std::vector<std::string> existing = vm_names();
        // Resume: assembly finished but account creation (or a later
        // step) failed, leaving assembled disk + work disk and no
        // opencore.qcow2 yet (Linux rule, shared header).
        const std::string requested = lsm::runtime::daemon_json_string(body, "vm_name");
        const std::string want_dir = vm_dir_for(requested);
        const bool gg_resume = lsm::runtime::goldengate_resume_eligible(
            valid_vm_name(requested),
            std::filesystem::exists(want_dir + "\\disk.qcow2"),
            std::filesystem::exists(want_dir + "\\work.qcow2"),
            std::filesystem::exists(want_dir + "\\vm.toml"),
            std::filesystem::exists(want_dir + "\\opencore.qcow2"));
        const auto check = gg_resume
            ? lsm::runtime::VmInstallCheck{true, requested, 0, ""}
            : lsm::runtime::check_vm_install(
                  lsm::runtime::VmOsKind::GoldenGate, requested, existing,
                  info.free_bytes, goldengate_required());
        if (!check.ok) { error = check.error; return false; }
        if (!accepted) {
            error = "Apple's license must be accepted before macOS can be installed.";
            return false;
        }
        // Same user-chosen account/locale as a Tahoe fresh install;
        // required here exactly as on Linux (no fixed account).
        lsm::runtime::FreshInstallSettings fresh;
        if (!lsm::runtime::parse_fresh_install_settings_json(body, fresh, error))
            return false;
        std::string payload;
        if (!lsm::runtime::prepare_fresh_install_payload(lsm_root, fresh,
                                                         payload, error)) {
            fresh.wipe_password(); return false;
        }
        fresh.wipe_password();
        // The VM folder always lands under runtime\reims-ctl\vms on
        // Windows (the daemon's VM registry); WSM_GG_WORK_DIR /
        // LSM_GG_WORK_DIR still
        // offloads the work disk via the ps1. LSM_GG_VM_DIR and the
        // Linux secondary-mount placement do not exist here.
        const std::string vm_dir = vm_dir_for(check.vm_name);
        const std::string disk = vm_dir + "\\disk.qcow2";
        const std::string env_template = env_first(
            {"WSM_GOLDENGATE_INSTALL_CMD", "LSM_GOLDENGATE_INSTALL_CMD"});
        std::string script;
        if (env_template.empty()) {
            char exe_buf[MAX_PATH]{};
            GetModuleFileNameA(nullptr, exe_buf, MAX_PATH);
            const std::string exe_dir =
                std::filesystem::path(exe_buf).parent_path().string();
            for (const auto& candidate :
                 lsm::runtime::goldengate_windows_script_candidates(lsm_root,
                                                                    exe_dir)) {
                std::error_code cec;
                if (std::filesystem::is_regular_file(candidate, cec)) {
                    script = std::filesystem::weakly_canonical(candidate, cec)
                                 .string();
                    break;
                }
            }
        }
        const std::string command = lsm::runtime::goldengate_windows_command(
            env_template, script, check.vm_name, lsm_root, disk, payload,
            gg_resume && env_template.empty());
        if (command.empty()) {
            lsm::runtime::erase_fresh_install_payload(lsm_root);
            error = lsm::runtime::goldengate_not_configured_error(
                "WSM_GOLDENGATE_INSTALL_CMD (or LSM_GOLDENGATE_INSTALL_CMD)",
                "share\\lsm\\goldengate-install.ps1");
            return false;
        }
        {
            lsm::runtime::FreshInstallState st; st.origin = "fresh";
            st.phase = "installing"; st.settings = fresh;
            st.settings.password.clear();
            st.os_kind = "goldengate"; st.stage_index = 1;
            st.stage_name = "preflight";
            st.started_at = st.stage_started_at =
                static_cast<int64_t>(std::time(nullptr));
            std::string e;
            lsm::runtime::save_fresh_install_state(lsm_root, check.vm_name,
                                                   st, e);
        }
        if (import_thread.joinable()) import_thread.join();
        {
            std::lock_guard<std::mutex> lk(import_job.mu);
            import_job.active = true; import_job.running = true;
            import_job.ready = false; import_job.failed = false;
            import_job.resumable = true;
            import_job.state = "preparing"; import_job.stage = "preflight";
            import_job.stage_index = 1;
            import_job.os_kind = "goldengate";
            import_job.source_kind = "goldengate";
            import_job.resume_hint.clear();
            import_job.bytes_done = 0; import_job.bytes_total = 0;
            import_job.input_locked = true; import_job.qemu_visible = false;
            import_job.vm_name = check.vm_name;
            import_job.dest_dir = vm_dir;
            import_job.started = import_job.stage_started =
                static_cast<long long>(std::time(nullptr));
            import_job.title = "Installing macOS Golden Gate";
            import_job.detail =
                "Running the Golden Gate self-installer for '" +
                check.vm_name + "'";
            import_job.error.clear();
        }
        persist_import_job();
        append_install_log(check.vm_name,
                           "=== Golden Gate install started " +
                           std::to_string(static_cast<long long>(
                               std::time(nullptr))) + " ===");
        vm_name_out = check.vm_name;
        const std::string name = check.vm_name;
        import_thread = std::thread([&, command, name, disk, vm_dir, fresh] {
            import_set(5, "macos-install", "Installing macOS Golden Gate",
                       "Assembly runs in the background; existing VMs keep running");
            // Assembly sizing from host resources minus other
            // running VMs, like Linux (parity item 197; the
            // ps1 reads WSM_GG_CPUS/WSM_GG_MEMORY_MIB, LSM_ alias,
            // for vm.toml; set both spellings so a stale user value
            // in either cannot override the computed sizing).
            {
                MEMORYSTATUSEX memory{}; memory.dwLength = sizeof(memory);
                const uint64_t host_mib =
                    GlobalMemoryStatusEx(&memory)
                        ? memory.ullTotalPhys / (1024 * 1024) : 0;
                std::vector<lsm::runtime::OtherVmInstallResourcesInput>
                    other_vms;
                for (const std::string& other : vm_names())
                    other_vms.push_back(
                        {other, vm_running(other),
                         toml_value(other, "cpus"),
                         toml_value(other, "memory_mib")});
                const auto other_res =
                    lsm::runtime::other_vm_install_resources(name,
                                                             other_vms);
                const auto res = lsm::runtime::choose_install_resources(
                    std::thread::hardware_concurrency(), host_mib,
                    other_res.cpus, other_res.memory_mib);
                SetEnvironmentVariableA(
                    "WSM_GG_CPUS", std::to_string(res.cpus).c_str());
                SetEnvironmentVariableA(
                    "LSM_GG_CPUS", std::to_string(res.cpus).c_str());
                SetEnvironmentVariableA(
                    "WSM_GG_MEMORY_MIB",
                    std::to_string(res.memory_mib).c_str());
                SetEnvironmentVariableA(
                    "LSM_GG_MEMORY_MIB",
                    std::to_string(res.memory_mib).c_str());
                append_install_log(
                    name, "goldengate assembly resources: " +
                          std::to_string(res.cpus) + " vCPU, " +
                          std::to_string(res.memory_mib) +
                          " MiB (other VMs " +
                          std::to_string(other_res.cpus) + " vCPU/" +
                          std::to_string(other_res.memory_mib) + " MiB)");
            }
            std::string out;
            const int rc = run_powershell_stream(
                command, out, [&](const std::string& line) {
                    append_install_log(name, line);
                    const auto prog =
                        lsm::runtime::parse_install_progress_line(line);
                    if (!prog.valid) return;
                    {
                        std::lock_guard<std::mutex> lk(import_job.mu);
                        if (prog.stage.index > 0 &&
                            import_job.stage != prog.stage.name) {
                            import_job.stage_started =
                                static_cast<long long>(std::time(nullptr));
                            import_job.bytes_done = 0;
                            import_job.bytes_total = 0;
                        }
                        if (prog.stage.index > 0) {
                            import_job.stage = prog.stage.name;
                            import_job.stage_index = prog.stage.index;
                        }
                        if (prog.bytes_done) import_job.bytes_done = prog.bytes_done;
                        if (prog.bytes_total) import_job.bytes_total = prog.bytes_total;
                        if (prog.has_input_locked)
                            import_job.input_locked = prog.input_locked;
                        if (prog.has_qemu_visible)
                            import_job.qemu_visible = prog.qemu_visible;
                        if (!prog.current_activity.empty())
                            import_job.detail = prog.current_activity;
                        if (import_job.state == "preparing")
                            import_job.state = "installing";
                    }
                    persist_import_job();
                });
            // The offline payload (password) never outlives assembly.
            lsm::runtime::erase_fresh_install_payload(lsm_root);
            append_install_log(name, "=== installer exited rc=" +
                                     std::to_string(rc) + " ===");
            auto finish_job = [&](bool ok, std::string title,
                                  std::string detail) {
                if (!ok) {
                    // A verified-ready install stays ready (Linux rule).
                    lsm::runtime::FreshInstallState cur;
                    if (lsm::runtime::load_fresh_install_state(
                            lsm_root, name, cur) &&
                        cur.phase == "ready") {
                        ok = true;
                        title = "macOS Golden Gate is ready";
                        detail = "VM '" + name +
                                 "' installed and verified ready. Warning: " +
                                 detail;
                    }
                }
                std::string stage; int stage_index = 0;
                long long started = 0, stage_started = 0;
                {
                    std::lock_guard<std::mutex> lk(import_job.mu);
                    import_job.running = false;
                    import_job.input_locked = false;
                    import_job.qemu_visible = false;
                    import_job.title = title; import_job.detail = detail;
                    if (ok) {
                        import_job.ready = true; import_job.failed = false;
                        import_job.state = "ready"; import_job.stage = "done";
                        import_job.stage_index = 10;
                        import_job.error.clear();
                        import_job.resume_hint.clear();
                    } else {
                        import_job.failed = true; import_job.ready = false;
                        import_job.state = "failed";
                        import_job.error = detail;
                        import_job.resume_hint =
                            lsm::runtime::install_resume_hint(
                                "goldengate", import_job.stage);
                    }
                    stage = import_job.stage;
                    stage_index = import_job.stage_index;
                    started = import_job.started;
                    stage_started = import_job.stage_started;
                }
                persist_import_job();
                if (!ok) {
                    lsm::runtime::FreshInstallState st; st.origin = "fresh";
                    st.phase = "failed"; st.settings = fresh;
                    st.settings.password.clear();
                    st.last_error = detail; st.os_kind = "goldengate";
                    st.stage_index = stage_index; st.stage_name = stage;
                    st.current_activity = detail;
                    st.resume_hint = lsm::runtime::install_resume_hint(
                        "goldengate", stage);
                    st.started_at = started;
                    st.stage_started_at = stage_started;
                    std::string e;
                    lsm::runtime::save_fresh_install_state(lsm_root, name,
                                                           st, e);
                }
                append_install_log(name, std::string("=== job ") +
                                         (ok ? "ready" : "failed") + ": " +
                                         title + " ===");
            };
            if (rc == 0 && std::filesystem::exists(disk)) {
                long long ssh_port = 0;
                parse_ll(toml_value(name, "ssh_port"), ssh_port);
                if (ssh_port <= 0) ssh_port = allocate_ssh_port(name);
                std::string finish_error, grant_status;
                const bool finished = provisioner.finish_goldengate_first_boot(
                    name, vm_dir, static_cast<int>(ssh_port), fresh,
                    [&](int, const std::string& stage,
                        const std::string& detail) {
                        const auto norm =
                            lsm::runtime::normalize_install_stage(stage);
                        {
                            std::lock_guard<std::mutex> lk(import_job.mu);
                            if (norm.index > 0) {
                                if (import_job.stage != norm.name)
                                    import_job.stage_started =
                                        static_cast<long long>(
                                            std::time(nullptr));
                                import_job.stage = norm.name;
                                import_job.stage_index = norm.index;
                            }
                            import_job.title = "Finishing macOS Golden Gate";
                            import_job.detail = detail;
                            import_job.input_locked = true;
                            import_job.qemu_visible = true;
                        }
                        persist_import_job();
                    },
                    finish_error, grant_status);
                if (finished) {
                    finish_job(true, "macOS Golden Gate is ready",
                               lsm::runtime::goldengate_ready_detail(
                                   name, fresh.username, grant_status));
                } else {
                    finish_job(false,
                               "Golden Gate first-boot verification failed",
                               lsm::runtime::goldengate_first_boot_failed_detail(
                                   finish_error));
                }
            } else {
                const std::string tail =
                    out.size() > 2000 ? out.substr(out.size() - 2000) : out;
                finish_job(false, "Golden Gate install failed",
                           lsm::runtime::goldengate_installer_failed_detail(
                               rc, tail));
            }
        });
        return true;
    };
    auto run_agent_iso = [&](const std::string& name, const std::string& action,
                             std::string& output) {
        char exe_buf[MAX_PATH]{};
        GetModuleFileNameA(nullptr, exe_buf, MAX_PATH);
        const std::filesystem::path exe_dir =
            std::filesystem::path(exe_buf).parent_path();
        // Shared candidate walk with the CLI (parity item 235,
        // audit B-D2): ancestor walk + checkout scripts/ mapping.
        std::string script;
        {
            const auto found = lsm::runtime::find_agent_iso_ps1(
                lsm::runtime::guest_script_search_windows(lsm_root));
            if (!found.empty()) script = found.string();
        }
        (void)exe_dir;
        if (script.empty()) {
            output = "agent-iso.ps1 is not installed; mount it later from VM Settings.";
            return false;
        }
        std::string cmd = "powershell.exe -NoProfile -ExecutionPolicy Bypass -File \"" +
                          script + "\" " + action + " -Root \"" + lsm_root +
                          "\" -Vm \"" + name + "\"";
        SECURITY_ATTRIBUTES sa{sizeof(sa), nullptr, TRUE};
        HANDLE rd = nullptr, wr = nullptr;
        CreatePipe(&rd, &wr, &sa, 0);
        SetHandleInformation(rd, HANDLE_FLAG_INHERIT, 0);
        STARTUPINFOA si{}; si.cb = sizeof(si);
        si.dwFlags = STARTF_USESTDHANDLES | STARTF_USESHOWWINDOW;
        si.wShowWindow = SW_HIDE;
        si.hStdOutput = wr; si.hStdError = wr;
        PROCESS_INFORMATION pi{};
        std::vector<char> buf(cmd.begin(), cmd.end()); buf.push_back(0);
        if (!CreateProcessA(nullptr, buf.data(), nullptr, nullptr, TRUE,
                            CREATE_NO_WINDOW, nullptr, nullptr, &si, &pi)) {
            CloseHandle(rd); CloseHandle(wr);
            output = "Agent ISO " + action + " could not start (retry from VM Settings).";
            return false;
        }
        CloseHandle(wr);
        char chunk[4096]; DWORD n = 0;
        while (ReadFile(rd, chunk, sizeof(chunk), &n, nullptr) && n)
            output.append(chunk, n);
        CloseHandle(rd);
        WaitForSingleObject(pi.hProcess, 180000);
        DWORD code = 1; GetExitCodeProcess(pi.hProcess, &code);
        CloseHandle(pi.hThread); CloseHandle(pi.hProcess);
        return code == 0;
    };
    auto mount_agent_iso = [&](const std::string& name) {
        std::string output;
        return run_agent_iso(name, "mount", output)
                   ? std::string()
                   : std::string("Agent ISO mount failed (retry from VM Settings).");
    };
    auto finish_import = [&](const std::string& name, const std::string& display,
                             bool agent_iso, const std::string& detail_prefix,
                             bool csr_temporary = false) {
        save_selected_vm_logged(name);
        {
            // Parity item 253: the imported
            // VM's display_mode save was
            // discarded; log a failure
            // naming the VM.
            const std::string log =
                lsm::runtime::
                    imported_display_mode_persist_log(
                        name, display,
                        save_vm_setting(
                            name, "display_mode",
                            display));
            if (!log.empty())
                std::cerr << "[lsmd] " << log << "\n";
        }
        import_set(6, "agent-iso", "Preparing guest integration",
                   agent_iso ? "Building and mounting the guest-agent ISO for first boot"
                             : "Guest-agent ISO skipped by choice");
        const std::string iso_note = agent_iso ? mount_agent_iso(name) : "";
        import_set(7, "first-boot", "Preparing first boot",
                   "Registering the imported VM for its first start");
        import_set(8, "vm-check", "Checking the VM",
                   "Imported VM registered as '" + name + "'");
        // Parity item 79: record the imported origin for this VM,
        // as every Linux import route does.
        { std::string mark_err;
          // Parity item 253: log a failed
          // imported-origin record instead
          // of discarding it.
          const std::string log =
              lsm::runtime::imported_origin_mark_log(
                  name,
                  lsm::runtime::mark_imported_install(
                      lsm_root, name, mark_err),
                  mark_err);
          if (!log.empty())
              std::cerr << "[lsmd] " << log << "\n"; }
        import_set(9, "guest-sync", "Guest integration",
                   "Imported VM registered; guest integration runs on first boot");
        {
            std::lock_guard<std::mutex> lk(import_job.mu);
            import_job.running = false;
            import_job.ready = true;
            import_job.resumable = false;
            import_job.state = "ready";
            import_job.stage_index = 10;
            import_job.stage = "done";
            import_job.error.clear();
            import_job.resume_hint.clear();
            import_job.title = "Imported macOS is ready";
            import_job.detail = detail_prefix +
                " Restart WSM to switch to it, then boot it from Mac Apps or VM Settings. "
                "macOS does not auto-run the agent ISO: after login, double-click "
                "install.command on the LSM_AGENT volume, or use SSH. " +
                (csr_temporary
                     ? "Temporary csr/boot-args are restored automatically after the first boot ends. "
                     : "") +
                iso_note;
        }
        persist_import_job();
    };
    auto import_capacity_ok = [&](uint64_t required, std::string& error) {
        // Parity item 239: judged at the selected storage
        // (runtime_storage_path), as plan/inspect report it.
        const std::string storage_path = path_utf8(
            lsm::runtime::runtime_storage_path(lsm_root));
        lsm::runtime::StorageInfo info; std::string e;
        if (!lsm::runtime::inspect_storage_path(storage_path, info, e)) {
            error = "Storage location cannot be used: " + e;
            return false;
        }
        const uint64_t need = required + (64ull << 20);
        if (info.free_bytes < need) {
            auto gb = [](uint64_t b) {
                char buf[64];
                std::snprintf(buf, sizeof buf, "%.1f GB", b / 1e9);
                return std::string(buf);
            };
            error = "Not enough free space for this import: needs about " + gb(need) +
                    " but only " + gb(info.free_bytes) + " is free at " + storage_path +
                    ". Change the storage location to a folder on a disk with enough "
                    "space, then try again. The import was not started.";
            return false;
        }
        return true;
    };
    // Apply the csr/boot-args chosen for an import to the imported
    // VM's OpenCore, at the same stage and with the same failure text
    // as the Linux daemon. A default temporary "sip" choice (or no
    // csr fields) does not touch the ESP, preserving the historical
    // Windows behaviour; a permanent "sip" choice does apply (parity
    // item 192); see csr_options_non_default.
    auto apply_import_csr = [&](const std::string& name,
                                const lsm::runtime::CsrOptions& csr) {
        if (!lsm::runtime::csr_options_non_default(csr)) return true;
        import_set(5, "opencore", "Applying OpenCore options",
                   csr.temporary
                       ? "csr/boot-args apply temporarily and are restored after first boot"
                       : "csr/boot-args kept by explicit choice");
        lsm::runtime::TemporaryCsrState cst;
        std::string cerr;
        const std::string oc = vm_dir_for(name) + "\\opencore.qcow2";
        if (!lsm::runtime::apply_temporary_csr(lsm_root, name, oc, csr, cst,
                                               cerr)) {
            import_fail(lsm::runtime::csr_apply_error(cerr));
            return false;
        }
        return true;
    };
    auto start_import = [&](const std::string& body, std::string& error) {
        std::lock_guard<std::mutex> start_lk(import_start_mu);
        const std::string source_kind = lsm::runtime::daemon_json_string(body, "source_kind");
        std::string path = lsm::runtime::daemon_json_string(body, "path");
        {
            // Parity item 239: the shared ~ expansion, so a
            // typed ~/... source means the same here as at
            // inspect.
            std::string expanded, xerr;
            if (!path.empty() &&
                lsm::runtime::expand_home_path(path, expanded, xerr))
                path = expanded;
        }
        // Linux contract (parity item 158): the request is
        // validated before a busy setup/import refuses it, in
        // the Linux order (shared vm_import_gate below). The
        // csr options keep their Linux places too: parsed
        // first on the disk-image route, after the source
        // inspection on the VM-folder route. Linux dispatch:
        // an explicit VM-folder source is inspected as-is
        // (empty path answers "Not a folder: "), anything
        // else is the disk-image route and needs a path.
        lsm::runtime::CsrOptions csr;
        std::error_code ec;
        const bool vm_source = source_kind == "vm" ||
            std::filesystem::is_directory(std::filesystem::u8path(path), ec);
        std::string name = lsm::runtime::daemon_json_string(body, "vm_name");
        // Defaults resolve per source kind below, like Linux:
        // request value, then the source VM's recorded value, then
        // the daemon setting (disk route: request, then setting).
        const std::string requested_display =
            lsm::runtime::daemon_json_string(body, "display_mode");
        // The shared gate (parity item 158): name, CPU/memory
        // range and display mode are validated before a busy
        // setup/import refuses the request, and the busy
        // inputs are read only once validation passes, as on
        // Linux.
        auto import_gate = [&](const std::string& gate_name,
                               long long gate_cpus,
                               long long gate_memory,
                               const std::string& gate_display) {
            const bool valid_name = valid_vm_name(gate_name);
            const bool resources_ok = gate_cpus >= 1 &&
                gate_cpus <= 64 && gate_memory >= 1024 &&
                gate_memory <= 262144;
            const bool display_ok = gate_display == "window" ||
                                    gate_display == "desktop";
            const bool setup_busy = valid_name && resources_ok &&
                display_ok && provisioner.busy();
            const bool import_busy = valid_name && resources_ok &&
                display_ok && !setup_busy && import_running();
            return lsm::runtime::vm_import_gate(
                valid_name, resources_ok, display_ok, setup_busy,
                import_busy);
        };
        // The previous import thread is joined only once the
        // gate has passed (below, before each begin_job), as
        // on Linux: joining here would block on a running
        // import instead of refusing the request.
        auto begin_job = [&](const std::string& kind, const std::string& title,
                             uint64_t bytes_total = 0) {
            {
                std::lock_guard<std::mutex> lk(import_job.mu);
                import_job.active = true;
                import_job.running = true;
                import_job.ready = false;
                import_job.failed = false;
                import_job.resumable = false;
                import_job.state = "preparing";
                import_job.stage = "preflight";
                import_job.stage_index = 1;
                import_job.title = title;
                import_job.detail.clear();
                import_job.error.clear();
                import_job.resume_hint.clear();
                import_job.vm_name = name;
                import_job.os_kind = "import";
                import_job.input_locked = false;
                import_job.qemu_visible = false;
                import_job.bytes_done = 0;
                // Parity item 239: the import's total rides
                // progress from the start, so measured bytes
                // read as a percentage instead of a bare count.
                import_job.bytes_total = bytes_total;
                import_job.source_kind = kind;
                // Linux dest_dir (parity item
                // 182): the VM folder, or its
                // imported subfolder on the
                // disk-image route.
                import_job.dest_dir =
                    lsm::runtime::setup_progress_import_dest_dir(
                        kind, vm_dir_for(name));
                import_job.started = import_job.stage_started =
                    static_cast<long long>(std::time(nullptr));
            }
            persist_import_job();
        };
        if (vm_source) {
            std::vector<lsm::runtime::VmImportCandidate> candidates;
            if (!lsm::runtime::vm_import_inspect(path, candidates, error)) return false;
            const std::string source_name = lsm::runtime::daemon_json_string(body, "source_vm_name");
            const lsm::runtime::VmImportCandidate* chosen = nullptr;
            for (const auto& c : candidates)
                if (source_name.empty() || c.name == source_name) { chosen = &c; break; }
            if (!chosen) { error = "Choose which VM to import from that LSM root."; return false; }
            if (candidates.size() > 1 && source_name.empty()) {
                error = "That LSM root contains " + std::to_string(candidates.size()) +
                        " VMs; choose one to import.";
                return false;
            }
            const lsm::runtime::VmImportCandidate cand = *chosen;
            if (!cand.error.empty()) { error = cand.error; return false; }
            if (cand.running) {
                error = "Source VM '" + cand.name + "' appears to be running; stop it before importing.";
                return false;
            }
            if (name.empty()) name = cand.name;
            const long long cpus = lsm::runtime::daemon_json_ll(body, "cpus", cand.cpus > 0 ? cand.cpus : 4);
            const long long memory = lsm::runtime::daemon_json_ll(body, "memory_mib", cand.memory_mib > 0 ? cand.memory_mib : 8192);
            const std::string display = lsm::runtime::vm_import_display_mode(
                requested_display, cand.display_mode, display_mode_setting());
            // Linux contract (parity item 172):
            // an unrecognised agent_iso value
            // (absent, null, a number, four or
            // more spaces before false) keeps
            // the source VM's mounted state,
            // instead of the mere presence of
            // the field forcing a mount.
            const bool agent_iso =
                lsm::runtime::vm_import_agent_iso_from_body(
                    body, cand.agent_iso_mounted);
            if (!lsm::runtime::parse_csr_options_json(body, csr, error))
                return false;
            const auto gate = import_gate(name, cpus, memory, display);
            if (!gate.proceed) { error = gate.error; return false; }
            if (std::filesystem::exists(vm_dir_for(name) + "\\vm.toml")) {
                error = "VM '" + name + "' already exists and was not modified; choose another VM name.";
                return false;
            }
            if (vm_running(name)) { error = "Stop VM '" + name + "' before importing into it."; return false; }
            if (!import_capacity_ok(cand.total_bytes, error)) return false;
            if (import_thread.joinable()) import_thread.join();
            begin_job("vm", "Checking the LSM VM", cand.total_bytes);
            import_thread = std::thread([&, cand, name, cpus, memory, display, agent_iso, csr] {
                import_set(3, "copy", "Copying the VM",
                           "Copying disk, OpenCore/SMBIOS, OVMF/NVRAM and settings; the source VM stays unchanged");
                lsm::runtime::VmImportOptions opt;
                opt.dest_name = name;
                opt.cpus = static_cast<int>(cpus);
                opt.memory_mib = static_cast<int>(memory);
                opt.ssh_port = allocate_ssh_port(name);
                opt.display_mode = display;
                opt.progress = [&](const std::string& line) {
                    import_set(4, "vm-create", "Repairing WSM runtime components", line);
                };
                lsm::runtime::VmImportResult res; std::string err;
                if (!lsm::runtime::vm_import_copy(cand, lsm_root, opt, res, err)) {
                    import_fail(err);
                    return;
                }
                if (!apply_import_csr(name, csr)) return;
                finish_import(name, display, agent_iso, res.note,
                              lsm::runtime::csr_options_non_default(csr) &&
                                  csr.temporary);
            });
            return true;
        }
        // Disk image source.
        if (!lsm::runtime::parse_csr_options_json(body, csr, error))
            return false;
        if (path.empty()) {
            error = lsm::runtime::vm_import_no_path_error();
            return false;
        }
        if (name.empty()) name = current_vm;
        const long long cpus = lsm::runtime::daemon_json_ll(body, "cpus", 4);
        const long long memory = lsm::runtime::daemon_json_ll(body, "memory_mib", 8192);
        const std::string display = lsm::runtime::vm_import_display_mode(
            requested_display, "", display_mode_setting());
        const bool agent_iso =
            lsm::runtime::vm_import_agent_iso_from_body(body, true);
        const auto gate = import_gate(name, cpus, memory, display);
        if (!gate.proceed) { error = gate.error; return false; }
        lsm::runtime::DiskImageInfo info;
        if (!lsm::runtime::disk_inspect(path, info, error)) return false;
        const std::string vm_dir = vm_dir_for(name);
        const bool vm_exists = std::filesystem::exists(vm_dir + "\\vm.toml");
        const bool resume = std::filesystem::exists(vm_dir + "\\imported\\" + name + ".qcow2") ||
                            std::filesystem::exists(vm_dir + "\\lsm-import-state.conf");
        if (vm_exists && !resume) {
            error = "VM '" + name + "' already exists and was not created by this import. "
                    "It was not modified; choose another VM name.";
            return false;
        }
        if (vm_running(name)) { error = "Stop VM '" + name + "' before importing into it."; return false; }
        if (!resume) {
            uint64_t required = std::max(info.virtual_bytes, info.file_bytes);
            if (info.gzip_compressed) required = std::max(required, info.uncompressed_bytes);
            if (!import_capacity_ok(required, error)) return false;
        }
        if (import_thread.joinable()) import_thread.join();
        {
            uint64_t required = std::max(info.virtual_bytes, info.file_bytes);
            if (info.gzip_compressed)
                required = std::max(required, info.uncompressed_bytes);
            begin_job("disk", "Checking the disk image", required);
        }
        import_thread = std::thread([&, path, name, cpus, memory, display, agent_iso, csr, info] {
            const std::string vm_dir = vm_dir_for(name);
            const std::string dest = vm_dir + "\\imported";
            std::error_code ec2;
            std::filesystem::create_directories(dest, ec2);
            import_set(2, "inspect", "Inspecting the disk image",
                       info.format + " · " + info.classification + " · source image is never modified");
            lsm::runtime::DiskImportResult res; std::string err;
            const std::string converted = dest + "\\" + name + ".qcow2";
            if (std::filesystem::exists(converted)) {
                res.mode_used = "system";
                res.output_path = converted;
                res.note = "Reusing the previously converted disk (resume).";
            } else {
                import_set(3, "convert", "Converting the disk image",
                           "Copy-converting to qcow2; the source image stays unchanged");
                if (!lsm::runtime::disk_import(path, dest, name,
                        lsm::runtime::DiskImportMode::Auto, res, err)) {
                    import_fail(err);
                    return;
                }
                if (res.mode_used == "data") {
                    import_fail("This image was classified as a data disk, not a bootable "
                                "macOS system disk. " + res.note);
                    return;
                }
            }
            {
                // Parity item 274: this marker is what lets a
                // retry resume into the VM folder this import
                // created; write it to a .tmp sibling, rename
                // over the file and read it back, failing the
                // job by VM name instead of proceeding on a
                // marker that never landed.
                const std::string state_file =
                    vm_dir + "\\lsm-import-state.conf";
                const std::string expected =
                    lsm::runtime::import_state_content(
                        path, res.output_path);
                const std::string tmp = state_file + ".tmp";
                bool written = false;
                {
                    std::ofstream st(tmp, std::ios::trunc);
                    st << expected;
                    st.close();
                    written = static_cast<bool>(st);
                }
                std::error_code rec;
                if (written) {
                    std::filesystem::rename(tmp, state_file, rec);
                    if (rec) {  // rename-over-existing is not portable
                        rec.clear();
                        std::filesystem::remove(state_file, rec);
                        rec.clear();
                        std::filesystem::rename(tmp, state_file, rec);
                    }
                }
                const bool persisted =
                    written && !rec &&
                    lsm::runtime::import_state_persisted(
                        expected, read_file_text(state_file), true);
                if (!persisted) {
                    std::error_code cec;
                    std::filesystem::remove(tmp, cec);
                    import_fail(lsm::runtime::import_state_error(
                        name, persisted));
                    return;
                }
            }
            import_set(4, "vm-create", "Creating the VM",
                       "OpenCore, firmware and VM settings for '" + name + "'");
            const int ssh_port = allocate_ssh_port(name);
            if (!std::filesystem::exists(vm_dir + "\\vm.toml")) {
                std::string out;
                const int rc = provisioner.reims(
                    "create " + name + " --macos tahoe --offline --memory " +
                    std::to_string(memory / 1024) + "G --cpus " + std::to_string(cpus) +
                    " --ssh-port " + std::to_string(ssh_port) +
                    " --network true --audio true", &out);
                if (rc != 0) {
                    import_fail("WSM runtime create failed (code " + std::to_string(rc) + "): " + out);
                    return;
                }
            }
            const std::string disk = vm_dir + "\\disk.qcow2";
            if (std::filesystem::exists(disk) &&
                !std::filesystem::exists(vm_dir + "\\disk.qcow2.pre-import")) {
                std::filesystem::rename(disk, vm_dir + "\\disk.qcow2.pre-import", ec2);
                if (ec2) { import_fail("could not set aside the empty VM disk: " + ec2.message()); return; }
            }
            if (!std::filesystem::exists(disk)) {
                std::filesystem::rename(res.output_path, disk, ec2);
                if (ec2) {
                    ec2.clear();
                    std::filesystem::copy_file(res.output_path, disk, ec2);
                    if (ec2) { import_fail("could not install the imported disk: " + ec2.message()); return; }
                    std::filesystem::remove(res.output_path, ec2);
                }
            }
            { std::string out;
              provisioner.reims("set " + name + " --cpus " + std::to_string(cpus) +
                                " --memory " + std::to_string(memory) + "M" +
                                " --ssh-port " + std::to_string(ssh_port), &out); }
            if (!apply_import_csr(name, csr)) return;
            finish_import(name, display, agent_iso, res.note,
                          lsm::runtime::csr_options_non_default(csr) &&
                              csr.temporary);
        });
        return true;
    };

    {
        // A selected VM's saved display mode becomes the global mode at
        // daemon start, mirroring Linux select_vm.
        const std::string saved_mode = vm_setting(current_vm, "display_mode");
        if ((saved_mode == "window" || saved_mode == "desktop") &&
            saved_mode != display_mode_setting())
            apply_display_mode(saved_mode, true);
    }


    struct ExportJob {
        std::mutex mu;
        bool active = false, running = false, ready = false, failed = false;
        std::string vm_name, dest_dir, title, detail, error;
        long long started = 0;
    };
    ExportJob export_job;
    std::thread export_thread;

    // Shared clipboard: Windows <-> the Mac apps (text).
    // Parity item 298: name a monitor that dies
    // mid-run (it restarts itself throttled).
    clipboard.set_on_monitor_failure([] {
        std::cerr << "[lsmd] "
                  << lsm::runtime::
                         clipboard_monitor_died_warning()
                  << "\n";
    });
    // Parity item 294: name a monitor that never
    // started instead of discarding the result.
    if (const std::string warning =
            lsm::runtime::clipboard_monitor_start_warning(
                clipboard.start([&](const std::string& text) {
                    streamer.set_guest_clipboard(text);
                }));
        !warning.empty())
        std::cerr << "[lsmd] " << warning << "\n";
    streamer.set_on_guest_clipboard([&](const std::string& text) {
        // Parity item 287: name a guest copy that
        // never reached the host clipboard instead
        // of discarding set_host_text's result
        // (the text itself is never logged).
        // OpenClipboard contention is transient, so
        // retry once before naming it.
        if (clipboard.set_host_text(text)) return;
        Sleep(50);
        const std::string warning =
            lsm::runtime::bridge_clipboard_warning(
                clipboard.set_host_text(text));
        if (!warning.empty())
            std::ofstream(lsm_root +
                              "\\logs\\window-stream.log",
                          std::ios::app)
                << warning << "\n";
    });

    // (The old in-guest agent bridge isn't started: windows, input and launching go through the
    // streamer, and nothing listens on the agent port, so it only spun reconnecting.)
    streamer.start();

    // The Windows drives in macOS (~/Windows/C, ~/Windows/D ...), like WSL's /mnt/c. A random
    // token, made once per PC, is the only way in; off when runtime\config\share-off exists.
    const std::string share_token_file = lsm_root + "\\runtime\\config\\share-token";
    std::string share_token;
    {
        std::ifstream in(share_token_file);
        std::getline(in, share_token);
        bool good = share_token.size() == 32;
        for (char c : share_token) good = good && std::isxdigit(static_cast<unsigned char>(c));
        if (good) {
            // Parity item 260: re-tighten
            // an existing token too; it
            // used to rely on inherited
            // ACLs and was never re-checked.
            const std::string log =
                lsm::runtime::secret_permissions_log(
                    "Windows drives share token",
                    lsm::runtime::tighten_secret_path(
                        share_token_file, 0600));
            if (!log.empty())
                std::cerr << "[lsmd] " << log << "\n";
        }
        if (!good) {
            std::random_device rd;
            static const char* hex = "0123456789abcdef";
            share_token.clear();
            for (int i = 0; i < 32; ++i) share_token.push_back(hex[rd() % 16]);
            std::filesystem::create_directories(lsm_root + "\\runtime\\config");
            {
                std::ofstream out(share_token_file, std::ios::trunc);
                out << share_token << "\n";
                out.close();
            }
            // Parity item 255: a token that never landed is
            // regenerated at the next start, silently killing
            // the guest mount; log it (never the token).
            std::string saved;
            {
                std::ifstream in(share_token_file);
                std::getline(in, saved);
                while (!saved.empty() &&
                       (saved.back() == '\r' ||
                        saved.back() == '\n' ||
                        saved.back() == ' '))
                    saved.pop_back();
            }
            const std::string log =
                lsm::runtime::share_token_persist_log(
                    "Windows drives",
                    lsm::runtime::internal_save_readback_matches(
                        share_token, saved));
            if (!log.empty())
                std::cerr << "[lsmd] " << log << "\n";
            const std::string perm_log =
                lsm::runtime::secret_permissions_log(
                    "Windows drives share token",
                    lsm::runtime::tighten_secret_path(
                        share_token_file, 0600));
            if (!perm_log.empty())
                std::cerr << "[lsmd] " << perm_log << "\n";
        }
    }
    // Same port resolution as Linux (WSM_WEBDAV_PORT,
    // LSM_WEBDAV_PORT compatibility alias, default 17422); the
    // daemon used to hardcode 17422, so a second instance beside
    // the default one (or a host already using 17422) could not
    // move the share. guest_url()/guest_url_for() carry the
    // resolved port into the guest mount, like Linux.
    lsm::runtime::WebDavServer share(lsm::core::resolve_webdav_port(),
                                     share_token);
    const std::string share_off_file = lsm_root + "\\runtime\\config\\share-off";
    {
        std::string serr;
        bool on = !std::filesystem::exists(share_off_file);
        share.set_enabled(on);
        if (share.start(serr)) streamer.set_share(share.guest_url(), on);
        else std::fprintf(stderr, "[lsmd] Windows drives not shared: %s\n", serr.c_str());
    }

    const std::string auto_start_file = lsm_root + "\\runtime\\config\\auto-start";
    const auto configure_startup = [&](bool enabled) {
        wchar_t me[MAX_PATH]{}; GetModuleFileNameW(nullptr, me, MAX_PATH);
        const std::string launcher = lsm::runtime::shell_association_launcher_path(
            std::filesystem::path(me).string());
        const std::string expected = "\"" + launcher + "\" --background";
        HKEY run{};
        if (RegCreateKeyExA(HKEY_CURRENT_USER, "Software\\Microsoft\\Windows\\CurrentVersion\\Run", 0, nullptr, 0,
                            KEY_QUERY_VALUE | KEY_SET_VALUE, nullptr, &run, nullptr) != ERROR_SUCCESS) return false;
        LONG result = ERROR_SUCCESS;
        if (enabled) {
            result = RegSetValueExA(run, "LSM", 0, REG_SZ, reinterpret_cast<const BYTE*>(expected.c_str()),
                                    static_cast<DWORD>(expected.size() + 1));
        } else {
            char value[4096]{}; DWORD type = 0, size = sizeof(value);
            if (RegQueryValueExA(run, "LSM", nullptr, &type, reinterpret_cast<BYTE*>(value), &size) == ERROR_SUCCESS &&
                type == REG_SZ && size > 0 && size < sizeof(value) && _stricmp(value, expected.c_str()) == 0)
                result = RegDeleteValueA(run, "LSM");
        }
        if (result != ERROR_SUCCESS) { RegCloseKey(run); return false; }
        // Parity item 256: read the Run value back; enabled
        // means our value is there, disabled means our value
        // is gone (a foreign value is left alone, as before).
        char value[4096]{}; DWORD type = 0, size = sizeof(value);
        const bool present =
            RegQueryValueExA(run, "LSM", nullptr, &type,
                             reinterpret_cast<BYTE*>(value), &size) ==
                ERROR_SUCCESS &&
            type == REG_SZ && size > 0 && size < sizeof(value) &&
            _stricmp(value, expected.c_str()) == 0;
        RegCloseKey(run);
        return present == enabled;
    };
    // Register file associations; automatic startup is an explicit user preference.
    {
        wchar_t me[MAX_PATH]{};
        GetModuleFileNameW(nullptr, me, MAX_PATH);
        std::string launcher = lsm::runtime::shell_association_launcher_path(
            std::filesystem::path(me).string());
        std::string assoc_err;
        // Parity item 256: startup registration failures log
        // instead of being discarded.
        const std::string assoc_log =
            lsm::runtime::shell_association_persist_log(
                lsm::runtime::register_windows_shell_associations(
                    launcher, assoc_err),
                assoc_err);
        if (!assoc_log.empty())
            std::cerr << "[lsmd] " << assoc_log << "\n";
        const bool auto_start = std::filesystem::exists(auto_start_file);
        const std::string run_log =
            lsm::runtime::auto_start_registry_persist_log(
                auto_start, configure_startup(auto_start));
        if (!run_log.empty())
            std::cerr << "[lsmd] " << run_log << "\n";
    }

    std::atomic<bool> app_scan_busy{false};
    std::atomic<uint64_t> foreground_requests{0};

    // Keeps the runtime warm, like a phone keeps apps in memory: boot it in the background once
    // (so the first app opens in seconds, not minutes), and pause it (vCPUs stopped, no CPU use)
    // after a few minutes with no app window open. Opening an app resumes it instantly.
    std::thread([&] {
        Sleep(3000);
        std::string e;
        // Only the served runtime once it finished its own setup
        // (parity item 64); a half-set-up one belongs to setup, even
        // when another VM on this root is already ready. The idle
        // pause and app scan below gate on the same per-VM proof.
        if (std::filesystem::exists(auto_start_file) && runtime.status().state != lsm::runtime::RtState::NotInstalled &&
            lsm::core::runtime_ready_for_vm(lsm_root, current_vm))
            runtime.ensure_running(e);
        int64_t idle_since = 0;
        int64_t idle_paused_at = 0;   // when the idle rule below paused the runtime
        for (;;) {
            Sleep(5000);
            csr_restore_tick();
            auto st = runtime.status().state;
            // Settings > "Free memory when idle": a pause keeps macOS's memory reserved; on PCs
            // with little RAM the user can have LSM shut macOS down instead, 10 minutes after it
            // went idle (an app then opens with a cold start).
            if (st != lsm::runtime::RtState::Paused) idle_paused_at = 0;
            else if (idle_paused_at && std::filesystem::exists(lsm_root + "\\runtime\\config\\idle-shutdown")) {
                const int64_t tnow = static_cast<int64_t>(GetTickCount64());
                if (tnow - idle_paused_at > 7 * 60 * 1000 && !installer.busy() && !provisioner.busy() &&
                    !lsm::runtime::setup_lock_active(lsm_root)) {
                    idle_paused_at = 0;
                    runtime.resume(e);
                    if (streamer.watching()) streamer.quick("sudo shutdown -h now", nullptr, 5000);
                    runtime.shutdown(e);
                    continue;
                }
            }
            {
                // A runtime trying the virtio disk profile: keep it once macOS is up on it, or put
                // SATA back if it isn't up after 12 minutes (a hard disk boot can take 5).
                static int64_t trial_since = 0;
                int64_t tnow = static_cast<int64_t>(GetTickCount64());
                if (st == lsm::runtime::RtState::Running && runtime.profile_state() == "2-trial") {
                    if (trial_since == 0) trial_since = tnow;
                    if (streamer.watching()) { runtime.confirm_disk_profile(true); trial_since = 0; }
                    else if (tnow - trial_since > 12 * 60 * 1000) { runtime.confirm_disk_profile(false); trial_since = 0; }
                } else {
                    trial_since = 0;
                }
            }
            int64_t now = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
            // Idle = no app window, no install or setup, nothing sent to the runtime for a while
            // (a launch or install step in flight counts as activity). A file switches it off.
            bool idle = lsm::runtime::runtime_idle_ready(st == lsm::runtime::RtState::Running,
                        streamer.desktop_ready(), streamer.window_count(),
                        installer.busy() || provisioner.busy() || app_scan_busy.load() || streamer.launching(),
                        now - streamer.last_activity_ms()) &&
                        lsm::core::runtime_ready_for_vm(lsm_root, current_vm) &&
                        !lsm::runtime::setup_lock_active(lsm_root) &&
                        !std::filesystem::exists(lsm_root + "\\runtime\\config\\no-autopause") &&
                        ![&] { std::lock_guard<std::mutex> l(provision.mutex); return provision.running; }();
            if (!idle) { idle_since = 0; continue; }
            if (idle_since == 0) idle_since = now;
            if (now - idle_since > 3 * 60 * 1000) {
                idle_since = 0;
                // The served VM's own compact request (parity
                // item 60): a request asked for another VM waits
                // for that VM instead of shutting this one down.
                const std::string pending =
                    lsm::runtime::compact_pending_path(lsm_root,
                                                       current_vm);
                const bool requested = lsm::runtime::compact_requested(read_file_text(pending));
                static int compact_tries = 0;
                if (requested && ++compact_tries > 3) {
                    // didn't work 3 times: stop trying, keep the runtime as is
                    // Parity item 258: verify the
                    // request is gone; a leftover
                    // never gave up and shut macOS
                    // down again at the next idle
                    // stretch.
                    std::error_code rec;
                    std::filesystem::remove(pending, rec);
                    std::error_code xec;
                    const bool cleared =
                        !std::filesystem::exists(pending,
                                                 xec) &&
                        !xec;
                    const std::string clear_log =
                        lsm::runtime::
                            compact_pending_clear_log(
                                current_vm, cleared);
                    if (!clear_log.empty())
                        std::cerr << "[lsmd] "
                                  << clear_log << "\n";
                }
                if (requested && std::filesystem::exists(pending)) {
                    const auto activity = foreground_requests.load();
                    // Explicit Settings request: give the disk's free space back. Zero the
                    // free space only when QEMU stores zero writes as nothing (else the image would
                    // grow to its full size), then shut down, rewrite the image, start again.
                    std::string qb;
                    bool zeroes = runtime.qmp("{\"execute\":\"query-block\"}", qb, 5000) &&
                                  (qb.find("\"detect_zeroes\": \"on\"") != std::string::npos ||
                                   qb.find("\"detect_zeroes\":\"on\"") != std::string::npos);
                    const std::string shrink_script =
                        lsm::runtime::find_guest_agent_script_windows(lsm_root, "lsm-shrink.sh");
                    if (zeroes && !shrink_script.empty() &&
                        streamer.copy_to_guest(shrink_script,
                                               "Library/Caches/LSM/lsm-shrink.sh"))
                        streamer.guest_exec("zsh ~/Library/Caches/LSM/lsm-shrink.sh", nullptr, 40 * 60 * 1000);
                    if (lsm::runtime::maintenance_can_shutdown(activity, foreground_requests.load(),
                            streamer.desktop_ready(), streamer.window_count(), installer.busy() || provisioner.busy() || streamer.launching())) {
                        if (streamer.watching()) streamer.quick("sudo shutdown -h now", nullptr, 5000);
                        runtime.shutdown(e);
                        uint64_t b0 = 0, b1 = 0;
                        if (zeroes && runtime.compact(e, &b0, &b1)) {
                            // Parity item 258: verify
                            // the request cleared and
                            // the compact-last note
                            // persisted; a leftover
                            // request compacted again
                            // at the next idle stretch.
                            std::error_code rec;
                            std::filesystem::remove(pending, rec);
                            std::error_code xec;
                            const bool cleared =
                                !std::filesystem::exists(
                                    pending, xec) &&
                                !xec;
                            const std::string clear_log =
                                lsm::runtime::
                                    compact_pending_clear_log(
                                        current_vm,
                                        cleared);
                            if (!clear_log.empty())
                                std::cerr << "[lsmd] "
                                          << clear_log
                                          << "\n";
                            const std::string last_path =
                                lsm_root +
                                "\\runtime\\config\\compact-last";
                            const std::string last_content =
                                std::to_string(b0 >> 20) +
                                " MB -> " +
                                std::to_string(b1 >> 20) +
                                " MB\n";
                            bool persisted = false;
                            {
                                std::ofstream f(last_path,
                                                std::ios::binary);
                                f << last_content;
                                f.close();
                                persisted =
                                    static_cast<bool>(f);
                            }
                            if (persisted) {
                                std::ifstream back(
                                    last_path,
                                    std::ios::binary);
                                const std::string read_back(
                                    (std::istreambuf_iterator<
                                         char>(back)),
                                    std::istreambuf_iterator<
                                        char>());
                                persisted =
                                    back &&
                                    read_back ==
                                        last_content;
                            }
                            const std::string last_log =
                                lsm::runtime::
                                    compact_last_persist_log(
                                        persisted);
                            if (!last_log.empty())
                                std::cerr << "[lsmd] "
                                          << last_log
                                          << "\n";
                        }
                        runtime.ensure_running(e);   // also applies LSM's QEMU options first
                    }
                    continue;
                }
                if (runtime.pause(e)) idle_paused_at = static_cast<int64_t>(GetTickCount64());
            }
        }
    }).detach();

    // Apps that appear in macOS without LSM installing them (App Store downloads, an installer
    // run inside macOS) join the library by themselves (no shortcut; parity item 156). Apps the user
    // took off the library (hidden-apps-<vm>.txt) stay off.
    std::thread([&] {
        const std::string hidden_file = hidden_apps_file;
        int scan_round = 0;
        for (;;) {
            Sleep(20000);
            ++scan_round;
            if (!streamer.watching() || streamer.setup_active() || installer.busy() ||
                !lsm::core::runtime_ready_for_vm(lsm_root, current_vm))
                continue;
            struct ScanActivity {
                std::atomic<bool>& busy;
                explicit ScanActivity(std::atomic<bool>& b) : busy(b) { busy.store(true); }
                ~ScanActivity() { busy.store(false); }
            } scan_activity(app_scan_busy);
            std::string out;
            // System apps live in /System/Applications (Tahoe puts
            // almost everything there); scanning only /Applications
            // left Mac apps with the six seeded entries when the
            // fresh-install sync was missed (measured 2026-12-26).
            // The system scan reads ~60 Info.plists over SSH, so it
            // runs on the first rounds and then every 30th (~10 min);
            // /Applications (user installs) is scanned every round.
            const bool system_scan = scan_round <= 3 || scan_round % 30 == 0;
            const std::string scan_cmd =
                std::string("(setopt null_glob; for a in /Applications/*.app /Applications/*/*.app") +
                (system_scan ? " /System/Applications/*.app /System/Applications/Utilities/*.app" : "") +
                "; do [ -L \"$a\" ] && continue; "
                "i=$(defaults read \"$a/Contents/Info\" CFBundleIdentifier 2>/dev/null) && echo \"APP|$i|$a\"; "
                "done) 2>/dev/null; true";
            if (streamer.quick(scan_cmd, &out, 60000, false) != 0)
                continue;
            std::set<std::string> hidden;
            {
                std::ifstream in(hidden_file);
                for (std::string l; std::getline(in, l);) if (!l.empty()) hidden.insert(l);
            }
            {
                // Hidden entries of apps no longer in macOS (removal finished) are dropped, so a
                // later App Store download of the same app shows up again. Apple's stay hidden.
                // Parity item 273: an empty scan prunes nothing (the
                // scan command ends in "; true", so a guest hiccup
                // with no APP lines still answered success and every
                // non-Apple hidden entry was dropped), and the pruned
                // list is written to a .tmp sibling, renamed over the
                // file and read back before the in-memory list
                // follows it; a save that did not land is named in
                // the daemon log and the old list stays in force.
                std::set<std::string> present;
                std::istringstream ls(out);
                for (std::string l; std::getline(ls, l);) {
                    size_t bar = l.rfind("APP|", 0) == 0 ? l.find('|', 4) : std::string::npos;
                    if (bar != std::string::npos) present.insert(l.substr(4, bar - 4));
                }
                const std::set<std::string> keep =
                    lsm::runtime::hidden_apps_pruned(hidden, present);
                if (keep.size() != hidden.size()) {
                    const std::string tmp = hidden_file + ".tmp";
                    bool written = false;
                    {
                        std::ofstream o(tmp, std::ios::binary | std::ios::trunc);
                        for (auto& h : keep) o << h << "\n";
                        o.close();
                        written = static_cast<bool>(o);
                    }
                    std::error_code rec;
                    if (written)
                        std::filesystem::rename(tmp, hidden_file, rec);
                    std::set<std::string> read_back;
                    bool read_ok = false;
                    if (written && !rec) {
                        std::ifstream back(hidden_file, std::ios::binary);
                        read_ok = static_cast<bool>(back);
                        for (std::string l; std::getline(back, l);) {
                            while (!l.empty() &&
                                   (l.back() == '\r' || l.back() == ' '))
                                l.pop_back();
                            if (!l.empty()) read_back.insert(l);
                        }
                    }
                    const bool persisted =
                        lsm::runtime::hidden_apps_prune_persisted(
                            keep, read_back, read_ok);
                    if (persisted) {
                        hidden = keep;
                    } else {
                        std::error_code cec;
                        std::filesystem::remove(tmp, cec);
                        std::cerr << "[lsmd] "
                                  << lsm::runtime::hidden_apps_prune_log(
                                         current_vm, persisted)
                                  << "\n";
                    }
                }
            }
            // Seed built-in apps, including the manager's System Apps folder. Respect removals;
            // the regular installer imports their real icons (no shortcut; parity item 156).
            out = "APP|com.apple.Safari|/Applications/Safari.app\n"
                  "APP|com.apple.AppStore|/System/Applications/App Store.app\n" + out;
            out += "APP|com.apple.finder|/System/Library/CoreServices/Finder.app\n"
                   "APP|com.apple.systempreferences|/System/Applications/System Settings.app\n"
                   "APP|com.apple.Console|/System/Applications/Utilities/Console.app\n"
                   "APP|com.apple.DiskUtility|/System/Applications/Utilities/Disk Utility.app\n";
            std::istringstream lines(out);
            for (std::string l; std::getline(lines, l);) {
                if (!l.empty() && l.back() == '\r') l.pop_back();
                if (l.rfind("APP|", 0) != 0) continue;
                size_t bar = l.find('|', 4);
                if (bar == std::string::npos) continue;
                std::string id = l.substr(4, bar - 4), path = l.substr(bar + 1);
                if (id.empty() || hidden.count(id)) continue;
                lsm::runtime::AppBundleInfo known;
                bool have;
                // Reload first: the provisioner's apps-sync writes
                // the file through its own registry, and a stale
                // in-memory copy would report synced apps missing
                // and re-seed them over the synced library.
                { std::lock_guard<std::mutex> lk(apps_mu); apps.load(); have = apps.find(id, known); }
                if (have) continue;
                // One at a time; the rest next round. An invalid
                // seeded path is skipped, a busy installer retries
                // the remaining paths next round (parity item 212).
                if (installer.start_builtin(path, false).outcome ==
                    lsm::runtime::AppBuiltinStart::Started)
                    break;
            }
        }
    }).detach();

    // Keep the macOS runtime invisible: hide any window QEMU or the GPU library opens.
    // The moment a runtime window is created or shown (an event hook), so macOS's screen never
    // flashes up while it boots; the poll stays as a safety net.
    std::thread([] {
        auto proc = [](HWINEVENTHOOK, DWORD, HWND h, LONG obj, LONG, DWORD, DWORD) {
            if (obj != OBJID_WINDOW || !h || GetAncestor(h, GA_ROOT) != h) return;
            DWORD pid = 0;
            GetWindowThreadProcessId(h, &pid);
            HANDLE ph = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
            if (!ph) return;
            wchar_t img[MAX_PATH] = {};
            DWORD n = MAX_PATH;
            bool qemu = QueryFullProcessImageNameW(ph, 0, img, &n) && n > 22 &&
                        _wcsicmp(img + n - 22, L"qemu-system-x86_64.exe") == 0;
            CloseHandle(ph);
            if (qemu) hide_runtime_windows_once();
        };
        SetWinEventHook(EVENT_OBJECT_CREATE, EVENT_OBJECT_SHOW, nullptr, proc, 0, 0,
                        WINEVENT_OUTOFCONTEXT | WINEVENT_SKIPOWNPROCESS);
        MSG m;
        while (GetMessageW(&m, nullptr, 0, 0) > 0) DispatchMessageW(&m);
    }).detach();
    std::thread([] { for (;;) { hide_runtime_windows_once(); Sleep(400); } }).detach();

    // Windows shutting down or restarting: shut macOS down properly first. Killing it mid-flight
    // marks its disk dirty, and the next start then spends many minutes checking the disk.
    std::thread([&] {
        static WindowStreamerHook hook{&streamer, &runtime};
        g_end_hook = &hook;
        WNDCLASSEXW wc{};
        wc.cbSize = sizeof(wc);
        wc.lpfnWndProc = end_session_proc;
        wc.hInstance = GetModuleHandleW(nullptr);
        wc.lpszClassName = L"LsmSessionWatcher";
        RegisterClassExW(&wc);
        // A hidden top-level window: only those receive WM_QUERYENDSESSION.
        HWND h = CreateWindowExW(WS_EX_TOOLWINDOW, wc.lpszClassName, L"LSM", WS_POPUP, 0, 0, 0, 0,
                                 nullptr, nullptr, wc.hInstance, nullptr);
        // Parity item 294: name a watcher window
        // that never appeared instead of discarding
        // it; without it Windows shutdown goes
        // unobserved and macOS is killed mid-flight.
        if (const std::string warning =
                lsm::runtime::session_watcher_warning(h != nullptr);
            !warning.empty())
            std::cerr << "[lsmd] " << warning << "\n";
        SetProcessShutdownParameters(0x3FF, 0);   // be asked early, while the network is still up
        MSG m;
        while (GetMessageW(&m, nullptr, 0, 0) > 0) { TranslateMessage(&m); DispatchMessageW(&m); }
    }).detach();

    if (audio.initialize(48000, 2)) {
        std::cout << "[lsmd] WASAPI audio bridge ready on " << audio.device_name() << "\n";
    } else if (const std::string warning =
                   lsm::runtime::audio_bridge_start_warning(false);
               !warning.empty()) {
        // Parity item 294: name a failed audio
        // bridge start; only the success was logged.
        std::cerr << "[lsmd] " << warning << "\n";
    }

    {
        std::string sf_err;
        shared_folders.add_mapping({"default", lsm::core::resolve_lsm_root() + "\\runtime\\shared", "/Volumes/LSM-Shared", false}, sf_err);
    }

    SOCKET listen_sock = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (listen_sock == INVALID_SOCKET) {
        std::cerr << "[lsmd] Failed to create listen socket\n";
        return 1;
    }

    // Prevent child processes (QEMU, reims-ctl, 7z) from inheriting the HTTP listen socket!
    SetHandleInformation(reinterpret_cast<HANDLE>(listen_sock), HANDLE_FLAG_INHERIT, 0);
    int excl = 1;
    setsockopt(listen_sock, SOL_SOCKET, SO_EXCLUSIVEADDRUSE, reinterpret_cast<const char*>(&excl), sizeof(excl));

    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    // The port resolved at startup: --port when given (parity
    // item 110), else the CLI/Manager resolution
    // (WSM_MANAGER_PORT, LSM_MANAGER_PORT alias, 17421).
    const uint16_t manager_port = daemon_port;
    addr.sin_port = htons(manager_port);
    inet_pton(AF_INET, "127.0.0.1", &addr.sin_addr);

    if (bind(listen_sock, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) != 0 ||
        listen(listen_sock, 16) != 0) {
        std::cerr << "[lsmd] Failed to bind 127.0.0.1:" << manager_port << "\n";
        closesocket(listen_sock);
        return 1;
    }

    std::cout << "[lsmd] LSM Runtime Daemon listening on http://127.0.0.1:" << manager_port << "\n";

    std::atomic<int> tray_request{-1};
    lsm::runtime::TrayIcon tray;
    // Parity item 294: name a tray icon that
    // never appears instead of discarding it.
    tray.start([&](lsm::runtime::TrayAction action) { tray_request.store(static_cast<int>(action)); },
               [] {
                   const std::string warning =
                       lsm::runtime::tray_icon_warning(false);
                   if (!warning.empty())
                       std::cerr << "[lsmd] " << warning << "\n";
               });

    // Remembered USB selection (parity with the Linux daemon): attach
    // persists the device in runtime\config\usb-passthrough.txt (same
    // file/format as Linux) and a tick re-attaches it when macOS
    // starts or the device is replugged; detach forgets it. Identity
    // is the Linux serial/ECID key when the PnP instance id carries
    // an assignable serial (parity item 34), else vendor:product
    // ("vvvv:pppp:vp", see lsm/usb_selection.hpp); an ambiguous
    // duplicate is never auto-attached. Attached state is per-QEMU:
    // a new qemu.pid means a new VM with no usb-host devices yet.
    std::mutex usb_mu;
    const std::string usb_selection_file =
        lsm_root + "\\runtime\\config\\usb-passthrough.txt";
    std::map<std::string, std::string> usb_selected =
        lsm::runtime::usb_selection_parse(read_file_text(usb_selection_file));
    std::set<std::string> usb_attached;  // selection keys in current QEMU
    // Last attach failure per selection key, reported as the
    // device "error" field like the Linux daemon (parity item 82).
    std::map<std::string, std::string> usb_errors;
    std::string usb_vm_pid;
    std::map<std::string, std::chrono::steady_clock::time_point> usb_retry_after;
    // Parity item 254: the save verifies
    // itself -- the selection file read back
    // raw after the rename must be the
    // serialized selection (shared
    // usb_selection_persisted), instead of
    // discarding open/write/rename failure
    // and answering attach/detach success
    // for a change the next daemon start
    // silently reversed. Caller holds usb_mu.
    auto usb_save_selection = [&] {
        std::error_code ec;
        std::filesystem::create_directories(lsm_root + "\\runtime\\config", ec);
        const std::string expected =
            lsm::runtime::usb_selection_serialize(usb_selected);
        const std::string tmp = usb_selection_file + ".tmp-wsm";
        {
            // Binary: text mode would write the
            // serialized LF lines as CRLF and
            // the raw read-back would never
            // match the expected bytes.
            std::ofstream f(tmp, std::ios::binary | std::ios::trunc);
            if (!f)
                return lsm::runtime::usb_selection_persisted(
                    expected, read_file_text(usb_selection_file));
            f << expected;
            f.close();
            if (!f) {
                std::filesystem::remove(tmp, ec);
                return lsm::runtime::usb_selection_persisted(
                    expected, read_file_text(usb_selection_file));
            }
        }
        if (!MoveFileExA(tmp.c_str(), usb_selection_file.c_str(),
                         MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH))
            std::filesystem::remove(tmp, ec);
        return lsm::runtime::usb_selection_persisted(
            expected, read_file_text(usb_selection_file));
    };
    auto usb_sync_vm_pid = [&] {  // caller holds usb_mu
        // The daemon's current VM, not a hardcoded lsm-default:
        // USB attach must follow the served VM like Linux.
        std::string pid = read_file_text(
            lsm_root + "\\runtime\\reims-ctl\\vms\\" + current_vm +
            "\\qemu.pid");
        if (pid != usb_vm_pid) {
            usb_attached.clear();
            usb_retry_after.clear();
            usb_errors.clear();
            usb_vm_pid = pid;
        }
        return pid;
    };
    auto usb_qmp = [&](const std::string& command, std::string& result) {
        lsm::core::QmpUnixClient qmp(
            lsm_root + "\\runtime\\reims-ctl\\vms\\" + current_vm +
            "\\qmp.sock");
        return qmp.execute(command, result, 10000) &&
               result.find("\"return\"") != std::string::npos;
    };
    // device_add one present device under its selection key's stable
    // QEMU id. Caller holds usb_mu and has checked the VM is running.
    auto usb_attach_one = [&](const lsm::runtime::UsbWindowsDevice& d,
                              const std::vector<lsm::runtime::UsbWindowsDevice>& devices,
                              const std::string& key) {
        const std::string qid = lsm::runtime::usb_qid_for_key(key);
        const std::string command =
            "{\"execute\":\"device_add\",\"arguments\":{\"driver\":\"usb-host\","
            "\"bus\":\"xhci.0\",\"id\":\"" + qid +
            "\",\"hostbus\":" + std::to_string(d.bus) +
            ",\"hostaddr\":" + std::to_string(d.address) +
            ",\"vendorid\":" + std::to_string(d.vendor) +
            ",\"productid\":" + std::to_string(d.product) + "}}";
        std::string result;
        bool ok = usb_qmp(command, result);
        if (!ok) {
            // Bus/address as QEMU's libusb backend sees them may still
            // differ (a re-plugged phone): the one matching device by
            // vendor and product id.
            unsigned same = 0;
            for (const auto& other : devices)
                if (other.vendor == d.vendor && other.product == d.product) ++same;
            if (same == 1) {
                const std::string by_id =
                    "{\"execute\":\"device_add\",\"arguments\":{\"driver\":\"usb-host\","
                    "\"bus\":\"xhci.0\",\"id\":\"" + qid +
                    "\",\"vendorid\":" + std::to_string(d.vendor) +
                    ",\"productid\":" + std::to_string(d.product) + "}}";
                result.clear();
                ok = usb_qmp(by_id, result);
            }
        }
        if (!ok) {
            std::cerr << "[lsmd] USB attach failed: " << result << "\n";
            usb_errors[key] =
                lsm::runtime::usb_cli_windows_attach_error();
        }
        if (ok) { usb_attached.insert(key); usb_errors.erase(key); }
        return ok;
    };
    auto usb_detach_key = [&](const std::string& key) {  // caller holds usb_mu
        const std::string command =
            "{\"execute\":\"device_del\",\"arguments\":{\"id\":\"" +
            lsm::runtime::usb_qid_for_key(key) + "\"}}";
        std::string result;
        // Already gone from QEMU (unplugged, VM restarted) is the
        // desired end state, not an error.
        return usb_qmp(command, result) ||
               result.find("not found") != std::string::npos;
    };
    // Re-attach remembered devices on VM start / replug, and drop the
    // QEMU device when a remembered device is unplugged so a replug
    // can re-attach under the same id. Never touches unselected
    // devices, and never during setup.
    std::thread([&] {
        for (;;) {
            Sleep(5000);
            std::lock_guard<std::mutex> usb_lock(usb_mu);
            if (usb_selected.empty()) { usb_sync_vm_pid(); continue; }
            if (usb_sync_vm_pid().empty() ||
                lsm::runtime::setup_lock_active(lsm_root))
                continue;
            std::vector<lsm::runtime::UsbWindowsDevice> devices;
            if (!lsm::runtime::enumerate_usb_windows(lsm_root, devices)) continue;
            std::vector<lsm::runtime::UsbPresentDevice> present;
            for (const auto& d : devices)
                present.push_back({d.bus, d.address, d.vendor, d.product, d.key});
            const auto plan =
                lsm::runtime::usb_reattach_plan(usb_selected, present, usb_attached);
            for (const auto& key : plan.detach_gone)
                if (usb_detach_key(key)) usb_attached.erase(key);
            const auto now = std::chrono::steady_clock::now();
            for (const auto& [key, index] : plan.attach) {
                auto retry = usb_retry_after.find(key);
                if (retry != usb_retry_after.end() && now < retry->second) continue;
                if (usb_attach_one(devices[index], devices, key))
                    usb_retry_after.erase(key);
                else
                    usb_retry_after[key] = now + std::chrono::seconds(30);
            }
        }
    }).detach();

    // Per-VM shared folders (parity with the Linux daemon): the
    // config layer (runtime\config\shared-folders-<vm>.conf, same
    // file/format as Linux, `lsm share list|add|remove`) is served
    // by the WebDAV server under this VM's own token at ~/Linux in
    // the guest (mount name retained for guest LaunchAgent
    // compatibility), next to the Windows home share. A tick
    // refreshes the mappings and re-applies the guest mount script
    // over the streamer's shell session when the config changes or
    // the guest comes up, with the Linux daemon's retry backoff.
    // This daemon serves/mounts one VM; another VM's shared-folder
    // config is saved-only via the API below (item 22).
    const std::string shared_vm = current_vm;  // pinned served VM (parity item 52)
    const std::string shared_token_file =
        lsm::runtime::webdav_token_path(lsm_root, shared_vm);
    std::string shared_token;
    {
        std::ifstream in(shared_token_file);
        std::getline(in, shared_token);
        while (!shared_token.empty() &&
               (shared_token.back() == '\r' || shared_token.back() == ' '))
            shared_token.pop_back();
        bool good = shared_token.size() >= 16;
        for (char c : shared_token)
            good = good && (std::isalnum(static_cast<unsigned char>(c)) ||
                            c == '-' || c == '_');
        if (good) {
            // Parity item 260: as the
            // Windows-drives token above.
            const std::string log =
                lsm::runtime::secret_permissions_log(
                    "shared folders of " + shared_vm +
                        " share token",
                    lsm::runtime::tighten_secret_path(
                        shared_token_file, 0600));
            if (!log.empty())
                std::cerr << "[lsmd] " << log << "\n";
        }
        if (!good) {
            std::random_device rd;
            static const char* hex = "0123456789abcdef";
            shared_token.clear();
            for (int i = 0; i < 32; ++i) shared_token.push_back(hex[rd() % 16]);
            std::error_code ec;
            std::filesystem::create_directories(
                lsm_root + "\\runtime\\config", ec);
            {
                std::ofstream out(shared_token_file,
                                  std::ios::trunc);
                out << shared_token << "\n";
                out.close();
            }
            // Parity item 255: as the Windows-drives token
            // above; the label names the VM, never the token.
            std::string saved;
            {
                std::ifstream in(shared_token_file);
                std::getline(in, saved);
                while (!saved.empty() &&
                       (saved.back() == '\r' ||
                        saved.back() == '\n' ||
                        saved.back() == ' '))
                    saved.pop_back();
            }
            const std::string log =
                lsm::runtime::share_token_persist_log(
                    "shared folders of " + shared_vm,
                    lsm::runtime::internal_save_readback_matches(
                        shared_token, saved));
            if (!log.empty())
                std::cerr << "[lsmd] " << log << "\n";
            const std::string perm_log =
                lsm::runtime::secret_permissions_log(
                    "shared folders of " + shared_vm +
                        " share token",
                    lsm::runtime::tighten_secret_path(
                        shared_token_file, 0600));
            if (!perm_log.empty())
                std::cerr << "[lsmd] " << perm_log << "\n";
        }
    }
    std::mutex shared_mu;
    std::string shared_applied_hash;  // config hash mounted in guest
    bool shared_applying = false;
    // Parity item 65: set when the served VM is deleted; the tick
    // must not re-serve its folders/home under the old token.
    std::atomic<bool> shared_vm_deleted{false};
    int shared_failures = 0;
    std::chrono::steady_clock::time_point shared_retry_after{};
    auto shared_refresh = [&] {
        if (shared_vm_deleted.load()) return;  // parity item 65
        std::vector<lsm::runtime::WebDavServer::Share> shares;
        char profile[MAX_PATH] = {};
        if (GetEnvironmentVariableA("USERPROFILE", profile, MAX_PATH) > 0 &&
            profile[0])
            shares.push_back({"home", profile, false});
        for (auto& f : lsm::runtime::load_shared_folders(lsm_root, shared_vm))
            shares.push_back({f.name, f.host_path, f.read_only});
        share.set_shares(shared_token, shares);
    };
    std::function<void(bool)> shared_apply_async = [&](bool force) {
        if (shared_vm_deleted.load()) return;  // parity item 65
        shared_refresh();
        const std::string hash = lsm::runtime::shared_folders_serialize(
            lsm::runtime::load_shared_folders(lsm_root, shared_vm));
        {
            std::lock_guard<std::mutex> lock(shared_mu);
            if (!force && shared_applied_hash == hash) return;
            if (shared_applying) return;
            if (!force &&
                shared_retry_after > std::chrono::steady_clock::now())
                return;
            if (!streamer.watching() ||
                lsm::runtime::setup_lock_active(lsm_root))
                return;
            shared_applying = true;
        }
        const std::string script = lsm::runtime::shared_folder_guest_script(
            share.guest_url_for(shared_token));
        if (script.empty()) {
            std::lock_guard<std::mutex> lock(shared_mu);
            shared_applying = false;
            return;
        }
        std::thread([&, hash, script] {
            std::string out;
            // Not user activity: mounting must not keep macOS awake.
            const int rc = streamer.quick(script, &out, 25000, false);
            std::lock_guard<std::mutex> lock(shared_mu);
            shared_applying = false;
            if (rc == 0) {
                shared_applied_hash = hash;
                shared_failures = 0;
                std::cerr << "[lsmd] shared folders mounted in " << shared_vm
                          << " at ~/Linux\n";
            } else {
                // Same backoff as Linux (30 s -> 300 s cap, log the
                // first failure plus every 10th).
                const int fails = ++shared_failures;
                const int delay = std::min(300, 30 << std::min(4, fails - 1));
                shared_retry_after = std::chrono::steady_clock::now() +
                                     std::chrono::seconds(delay);
                if (fails == 1 || fails % 10 == 0)
                    std::cerr << "[lsmd] shared folders mount failed for "
                              << shared_vm << " (attempt " << fails
                              << ", retry in " << delay << "s): " << out
                              << "\n";
            }
        }).detach();
    };
    shared_refresh();
    std::thread([&] {
        for (;;) {
            Sleep(5000);
            shared_apply_async(false);
        }
    }).detach();

    // Parity item 165: restart the served VM into
    // the desktop after the Manager confirmed the
    // needs_restart prompt (a VM started without
    // a desktop window has none to raise). The
    // stop/start sequence is the vm/action
    // restart one; the answers are the Linux
    // desktop/open ones (stop failure names the
    // VM, success is action "restarted").
    // Returns {http code, json body}.
    auto restart_current_desktop = [&]() {
        ++foreground_requests;
        if (streamer.watching())
            streamer.quick("sudo shutdown -h now",
                           nullptr, 5000);
        std::string stop_err;
        if (!runtime.shutdown(stop_err))
            return std::pair<int, std::string>(
                409,
                err_json(lsm::runtime::
                             desktop_open_stop_error(
                                 current_vm, stop_err)));
        apply_display_mode("desktop", true);
        std::string start_err;
        uint64_t ms = 0;
        if (!runtime.ensure_running(start_err, &ms))
            return std::pair<int, std::string>(
                409,
                err_json(lsm::runtime::
                             desktop_open_start_error(
                                 current_vm, start_err)));
        show_runtime_windows_once();
        return std::pair<int, std::string>(
            200,
            lsm::runtime::desktop_open_success_json(
                "restarted"));
    };

    std::mutex api_mutex;
    while (g_running.load()) {
        const auto tray_action = tray_request.exchange(-1);
        if (tray_action == static_cast<int>(lsm::runtime::TrayAction::Open)) {
            wchar_t executable[32768]{}; GetModuleFileNameW(nullptr, executable, 32768);
            const auto manager = std::filesystem::path(executable).parent_path() / "LsmManager.exe";
            ShellExecuteW(nullptr, L"open", manager.c_str(), nullptr, manager.parent_path().c_str(), SW_SHOWNORMAL);
        } else if (tray_action == static_cast<int>(lsm::runtime::TrayAction::StopRuntime)) {
            if (!provisioner.busy()) {
                if (streamer.watching()) streamer.quick("sudo shutdown -h now", nullptr, 5000);
                std::string stop_error; runtime.shutdown(stop_error);
            }
        } else if (tray_action == static_cast<int>(lsm::runtime::TrayAction::Quit)) {
            // Finish normal guest shutdown when possible. During setup stop only our
            // supervised children; the image, partial downloads and disk stay on disk.
            if (!provisioner.busy()) {
                if (streamer.watching()) streamer.quick("sudo shutdown -h now", nullptr, 5000);
                std::string stop_error; runtime.shutdown(stop_error);
            }
            lsm::runtime::stop_child_processes();
            // A VM can predate this daemon (hot-swap). Its verified QMP endpoint is
            // installation-local; never terminate QEMU processes by their name.
            if (runtime.status().pid) {
                std::string reply;
                lsm::core::QmpUnixClient(runtime.qmp_socket()).execute("{\"execute\":\"quit\"}", reply, 3000);
            }
            HANDLE snapshot = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
            PROCESSENTRY32W entry{}; entry.dwSize = sizeof(entry);
            wchar_t self[32768]{}; GetModuleFileNameW(nullptr, self, 32768);
            const auto manager = std::filesystem::path(self).parent_path() / "LsmManager.exe";
            if (snapshot != INVALID_HANDLE_VALUE && Process32FirstW(snapshot, &entry)) do {
                if (_wcsicmp(entry.szExeFile, L"LsmManager.exe") != 0 ||
                    !lsm::runtime::process_runs_executable(entry.th32ProcessID, manager)) continue;
                HANDLE process = OpenProcess(SYNCHRONIZE | PROCESS_TERMINATE, FALSE, entry.th32ProcessID);
                if (!process) continue;
                EnumWindows([](HWND window, LPARAM pid) -> BOOL {
                    DWORD owner = 0; GetWindowThreadProcessId(window, &owner);
                    if (owner == static_cast<DWORD>(pid)) PostMessageW(window, WM_CLOSE, 0, 0);
                    return TRUE;
                }, entry.th32ProcessID);
                if (WaitForSingleObject(process, 3000) == WAIT_TIMEOUT &&
                    lsm::runtime::process_runs_executable(entry.th32ProcessID, manager)) TerminateProcess(process, 0);
                CloseHandle(process);
            } while (Process32NextW(snapshot, &entry));
            if (snapshot != INVALID_HANDLE_VALUE) CloseHandle(snapshot);
            tray.stop(); closesocket(listen_sock);
            // Setup workers may be unwinding after their child process exits. Exit as
            // one process rather than destroy objects still captured by those workers.
            ExitProcess(0);
        }
        fd_set fds;
        FD_ZERO(&fds);
        FD_SET(listen_sock, &fds);
        timeval tv{0, 250000};
        if (select(0, &fds, nullptr, nullptr, &tv) <= 0) continue;

        SOCKET client = accept(listen_sock, nullptr, nullptr);
        if (client == INVALID_SOCKET) continue;

        bool headers_too_large = false;
        std::string req = read_full_http_request(client, headers_too_large);
        if (headers_too_large) {
            const std::string resp = http_response(
                lsm::runtime::kDaemonHttpHeadersTooLargeCode,
                lsm::runtime::daemon_http_headers_too_large_json());
            send_all_response(client, resp);
            closesocket(client);
            continue;
        }
        if (req.empty()) {
            closesocket(client);
            continue;
        }
        const auto head = lsm::runtime::daemon_http_parse_head(
            req.substr(0, lsm::runtime::daemon_http_header_end(req)));
        const std::string method = head.method;
        const std::string path = head.path;
        const std::string query = head.query;
        std::unique_lock<std::mutex> apps_lock(apps_mu);

        std::string resp;
        std::lock_guard<std::mutex> lock(api_mutex);

        if (method == "OPTIONS") {
            resp = http_response(204, "");
        } else if (method == "GET" && (path == "/" || path == "/index.html")) {
            std::string html = read_file_text(ui_dir + "\\index.html");
            resp = html.empty() ? http_response(404, ui_not_found_page("Manager", ui_dir), "text/html; charset=utf-8")
                                : http_response(200, wsm_branding(html), "text/html; charset=utf-8");
        } else if (method == "GET" && (path == "/setup" || path == "/setup.html")) {
            std::string html = read_file_text(ui_dir + "\\setup.html");
            resp = html.empty() ? http_response(404, ui_not_found_page("setup", ui_dir), "text/html; charset=utf-8")
                                : http_response(200, wsm_branding(html), "text/html; charset=utf-8");
        } else if (method == "POST" && path == "/api/usb/grant-permission") {
            // Linux udev step; Windows has no permission the daemon can
            // grant. The Manager button stays hidden because
            // /api/usb/devices reports permission_needed:false here.
            resp = http_response(409,
                "{\"ok\":false,\"error\":\"USB permission granting is a Linux udev step. "
                "On Windows, attach needs a compatible WinUSB/UsbDk driver for the device.\"}");
        } else if (lsm::runtime::usb_route_action(path, method) !=
                   lsm::runtime::UsbRouteAction::None) {
            // Linux contract (parity item 142):
            // /api/usb/devices reads the list with
            // any method; only POST attach/detach
            // take the selector handling below.
            const auto usb_action =
                lsm::runtime::usb_route_action(path, method);
            std::lock_guard<std::mutex> usb_lock(usb_mu);
            const std::string pid = usb_sync_vm_pid();
            std::vector<lsm::runtime::UsbWindowsDevice> devices;
            const auto present_of = [](const lsm::runtime::UsbWindowsDevice& d) {
                return lsm::runtime::UsbPresentDevice{
                    d.bus, d.address, d.vendor, d.product, d.key};
            };
            // The remembered key naming a present device, if any
            // (legacy vp and ECID forms included, like Linux's
            // usb_selection_key_for), else the device's own key.
            const auto selection_key_for =
                [&](const lsm::runtime::UsbWindowsDevice& d) {
                    for (const auto& [key, name] : usb_selected) {
                        (void)name;
                        if (lsm::runtime::usb_selection_matches_present(
                                key, present_of(d)))
                            return key;
                    }
                    return d.key;
                };
            if (!lsm::runtime::enumerate_usb_windows(lsm_root, devices)) {
                // Forgetting a remembered selection needs no
                // enumeration: a runtime without libusb must still
                // let the user remove it (Linux detach of an absent
                // device works the same way).
                // Linux contract (parity item 141):
                // trailing space/tab/CR/LF drop,
                // only leading space/tab -- a
                // leading newline names no device.
                const std::string body =
                    lsm::runtime::usb_body_selector(
                        extract_http_body(req));
                if (usb_action ==
                        lsm::runtime::UsbRouteAction::Detach &&
                    usb_selected.count(body)) {
                    const std::string label = usb_selected[body];
                    usb_selected.erase(body);
                    if (!usb_save_selection()) {
                        // Parity item 254: roll the
                        // session back to the
                        // persisted selection so the
                        // absent device stays
                        // resolvable for a retry.
                        usb_selected[body] = label;
                        resp = http_response(
                            lsm::runtime::
                                kUsbSelectionPersistFailureHttpCode,
                            lsm::runtime::usb_error_json(
                                lsm::runtime::
                                    kUsbSelectionPersistError));
                    } else {
                        usb_retry_after.erase(body);
                        usb_errors.erase(body);
                        usb_attached.erase(body);
                        resp = http_response(200,
                            lsm::runtime::usb_detach_success_json());
                    }
                } else {
                    resp = http_response(503, "{\"ok\":false,\"error\":\"USB support is unavailable in this runtime.\"}");
                }
            } else if (usb_action ==
                       lsm::runtime::UsbRouteAction::List) {
                // Same fields the shared Manager UI / CLI read from the
                // Linux daemon: kind is classified from descriptors, as
                // on Linux, name/manufacturer come from the PnP
                // properties Windows knows the device by (empty when
                // only a generic class description exists), and the
                // serial/key carry the Linux serial identity when the
                // PnP instance id provides one (parity item 34).
                // Writability is a driver question, not a permission
                // the daemon can grant, so permission_needed stays off.
                std::vector<lsm::runtime::UsbDeviceAnswer> rows;
                for (const auto& d : devices) {
                    const std::string key = selection_key_for(d);
                    bool attached = false;
                    for (const auto& attached_key : usb_attached)
                        if (lsm::runtime::usb_selection_matches_present(
                                attached_key, present_of(d)))
                            attached = true;
                    lsm::runtime::UsbDeviceAnswer row;
                    row.bus = d.bus;
                    row.address = d.address;
                    row.vendor = d.vendor;
                    row.product = d.product;
                    row.kind = d.kind;
                    row.name = d.name;
                    row.manufacturer = d.manufacturer;
                    row.serial = d.serial;
                    // No sysfs on Windows: speed/port stay
                    // empty, as on an absent Linux device.
                    row.key = d.key;
                    row.writable = true;
                    row.selected = usb_selected.count(key) != 0;
                    row.attached = attached;
                    const auto usb_err = usb_errors.find(key);
                    if (usb_err != usb_errors.end()) {
                        row.has_error = true;
                        row.error = usb_err->second;
                    }
                    rows.push_back(std::move(row));
                }
                // Selected devices that are not plugged in right now
                // stay visible so the user can see (and remove) the
                // remembered selection, as on Linux -- serial/ECID
                // keys included, not only the legacy vp form.
                for (const auto& [key, name] : usb_selected) {
                    bool present = false;
                    for (const auto& d : devices)
                        if (lsm::runtime::usb_selection_matches_present(
                                key, present_of(d)))
                            present = true;
                    if (present) continue;
                    lsm::runtime::UsbDeviceAnswer row;
                    row.vendor =
                        lsm::runtime::usb_selection_vendor(key);
                    row.product =
                        lsm::runtime::usb_selection_product(key);
                    row.kind = "other";
                    row.name = name;
                    row.key = key;
                    row.selected = true;
                    row.present = false;
                    rows.push_back(std::move(row));
                }
                resp = http_response(200,
                    lsm::runtime::usb_devices_json(
                        !pid.empty(), rows, false));
            } else {
                // Body: the selection key (Manager / CLI: serial, ECID
                // or legacy vp form) or the legacy
                // "<bus> <address> <product> [vendor]" form (CLI).
                // Linux contract (parity item 141):
                // trailing space/tab/CR/LF drop,
                // only leading space/tab -- a
                // leading newline names no device.
                const std::string body =
                    lsm::runtime::usb_body_selector(
                        extract_http_body(req));
                const bool attach =
                    usb_action ==
                    lsm::runtime::UsbRouteAction::Attach;
                std::vector<size_t> matches;
                for (size_t i = 0; i < devices.size(); ++i)
                    if (lsm::runtime::usb_selection_matches_present(
                            body, present_of(devices[i])) ||
                        body == std::to_string(devices[i].bus) + ":" +
                                    std::to_string(devices[i].address))
                        matches.push_back(i);
                // An exact persistent key names one device
                // even beside a twin the vp form would also
                // match (Linux usb_resolve checks the key
                // first).
                {
                    std::vector<size_t> exact;
                    for (size_t i : matches)
                        if (devices[i].key == body) exact.push_back(i);
                    if (!exact.empty()) matches = exact;
                }
                bool valid = !matches.empty() || usb_selected.count(body);
                if (matches.empty() && !usb_selected.count(body)) {
                    // Linux contract (parity item 170):
                    // the legacy numeric reading ignores
                    // tokens after the vendor and defaults
                    // a missing/non-numeric vendor to
                    // Apple; the exact bus/address/
                    // product/vendor match below and the
                    // range checks stay.
                    lsm::runtime::UsbLegacySelector legacy;
                    valid = lsm::runtime::usb_legacy_selector_parse(
                                body, legacy) &&
                            legacy.bus <= 255 && legacy.address <= 255 &&
                            legacy.product <= 65535 && legacy.vendor <= 65535;
                    if (valid)
                        for (size_t i = 0; i < devices.size(); ++i)
                            if (devices[i].bus == legacy.bus &&
                                devices[i].address == legacy.address &&
                                devices[i].product == legacy.product &&
                                devices[i].vendor == legacy.vendor)
                                matches.push_back(i);
                }
                if (attach) {
                    if (matches.size() > 1) {
                        // Linux contract (parity item 90):
                        // an ambiguous selector is a 404
                        // naming the full-key remedy, not a
                        // generic 400.
                        resp = http_response(
                            lsm::runtime::kUsbResolveFailureHttpCode,
                            lsm::runtime::usb_error_json(
                                lsm::runtime::usb_ambiguous_error(body)));
                    } else if (matches.empty() &&
                               usb_selected.count(body)) {
                        resp = http_response(
                            lsm::runtime::kUsbNotPluggedInHttpCode,
                            lsm::runtime::usb_error_json(
                                lsm::runtime::kUsbNotPluggedInError));
                    } else if (!valid || matches.size() != 1) {
                        resp = http_response(
                            lsm::runtime::kUsbResolveFailureHttpCode,
                            lsm::runtime::usb_error_json(
                                lsm::runtime::usb_not_found_error(body)));
                    } else {
                        const auto& d = devices[matches[0]];
                        const std::string key = selection_key_for(d);
                        const auto prior = usb_selected.find(key);
                        const bool had_prior =
                            prior != usb_selected.end();
                        const std::string prior_label =
                            had_prior ? prior->second : "";
                        usb_selected[key] = lsm::runtime::usb_selection_label(
                            {d.name, d.manufacturer}, d.kind);
                        if (!usb_save_selection()) {
                            // Parity item 254: not
                            // persisted, not selected --
                            // roll back and name the
                            // failure instead of the
                            // pending/attached success
                            // the next start would undo.
                            if (had_prior)
                                usb_selected[key] = prior_label;
                            else
                                usb_selected.erase(key);
                            resp = http_response(
                                lsm::runtime::
                                    kUsbSelectionPersistFailureHttpCode,
                                lsm::runtime::usb_error_json(
                                    lsm::runtime::
                                        kUsbSelectionPersistError));
                        } else {
                        usb_retry_after.erase(key);
                        if (pid.empty() ||
                            lsm::runtime::setup_lock_active(lsm_root)) {
                            resp = http_response(200,
                                lsm::runtime::usb_attach_pending_json());
                        } else if (usb_attached.count(key) || usb_attach_one(d, devices, key)) {
                            resp = http_response(200,
                                lsm::runtime::usb_attach_attached_json());
                        } else {
                            usb_retry_after[key] =
                                std::chrono::steady_clock::now() + std::chrono::seconds(30);
                            resp = http_response(409,
                                lsm::runtime::usb_error_json(
                                    lsm::runtime::usb_attach_failure_error(
                                        lsm::runtime::usb_cli_windows_attach_error())));
                        }
                        }
                    }
                } else if (matches.size() > 1 &&
                           !usb_selected.count(body)) {
                    resp = http_response(
                        lsm::runtime::kUsbResolveFailureHttpCode,
                        lsm::runtime::usb_error_json(
                            lsm::runtime::usb_ambiguous_error(body)));
                } else if (!valid ||
                           (!usb_selected.count(body) && matches.size() != 1)) {
                    resp = http_response(
                        lsm::runtime::kUsbResolveFailureHttpCode,
                        lsm::runtime::usb_error_json(
                            lsm::runtime::usb_not_found_error(body)));
                } else {
                    const std::string key = usb_selected.count(body)
                        ? body : selection_key_for(devices[matches[0]]);
                    const auto prior = usb_selected.find(key);
                    const bool had_prior =
                        prior != usb_selected.end();
                    const std::string prior_label =
                        had_prior ? prior->second : "";
                    usb_selected.erase(key);
                    if (!usb_save_selection()) {
                        // Parity item 254: the forget
                        // did not persist; keep the
                        // selection (and the device)
                        // as persisted and name the
                        // failure, instead of a
                        // detached success the next
                        // start resurrects.
                        if (had_prior)
                            usb_selected[key] = prior_label;
                        resp = http_response(
                            lsm::runtime::
                                kUsbSelectionPersistFailureHttpCode,
                            lsm::runtime::usb_error_json(
                                lsm::runtime::
                                    kUsbSelectionPersistError));
                    } else {
                    usb_retry_after.erase(key);
                    usb_errors.erase(key);
                    if (!usb_attached.count(key) || pid.empty() || usb_detach_key(key)) {
                        usb_attached.erase(key);
                        resp = http_response(200,
                            lsm::runtime::usb_detach_success_json());
                    } else {
                        resp = http_response(409,
                            lsm::runtime::usb_error_json(
                                lsm::runtime::usb_detach_failure_error(
                                    "the device is still connected "
                                    "to macOS.")));
                    }
                    }
                }
            }
        } else if (path == "/api/smbios/models" &&
                   lsm::runtime::daemon_route_reads_with_method(path, method)) {
            resp = http_response(200, lsm::runtime::smbios_models_json());
        } else if (path == "/api/smbios/generate" &&
                   lsm::runtime::daemon_route_reads_with_method(path, method)) {
            std::string model = query_get(query, "model");
            if (model.empty()) model = "iMac20,1";
            const std::string seed_s = query_get(query, "seed");
            uint64_t seed = 0;
            try { seed = seed_s.empty() ? 0 : std::stoull(seed_s); } catch (...) {}
            lsm::runtime::SmbiosIdentity id; std::string err;
            if (!lsm::runtime::smbios_generate(model, seed, id, err)) {
                resp = http_response(400, err_json(err));
            } else {
                resp = http_response(200, lsm::runtime::smbios_to_json(id));
            }
        } else if (path == "/api/smbios/show" &&
                   lsm::runtime::daemon_route_reads_with_method(path, method)) {
            std::string cfg = query_get(query, "path");
            if (cfg.empty()) cfg = vm_dir_for(current_vm) + "\\EFI\\OC\\config.plist";
            lsm::runtime::SmbiosIdentity id; std::string err;
            if (!lsm::runtime::smbios_read_config(cfg, id, err)) {
                resp = http_response(404, err_json(err));
            } else {
                resp = http_response(200, lsm::runtime::smbios_to_json(id));
            }
        } else if (method == "POST" &&
                   (path == "/api/smbios/apply" || path == "/api/smbios/esp-apply")) {
            const bool esp = path == "/api/smbios/esp-apply";
            const auto kv = lsm::runtime::daemon_parse_kv_raw(extract_http_body(req));
            auto get = [&](const char* key) {
                auto it = kv.find(key);
                return it == kv.end() ? std::string() : it->second;
            };
            // Linux contract (parity item 137):
            // esp-apply selects its target by
            // presence -- a present vm= wins
            // over path= (an empty vm= is the
            // 400), a present-but-empty path=
            // is the literal empty image. The
            // non-ESP apply route keeps the
            // item 105 vm= targeting.
            const auto esp_target =
                lsm::runtime::smbios_esp_apply_target(
                    kv, vm_dir_for(current_vm) +
                            "\\opencore.qcow2");
            // Linux contract (parity item 173):
            // the non-ESP apply target is also
            // read by presence -- a present
            // path= (empty included) is the
            // config and vm= is not read; the
            // item 105 vm=/current targeting
            // answers only an absent path=.
            const auto apply_target =
                lsm::runtime::smbios_apply_target(
                    kv,
                    vm_dir_for(get("vm").empty()
                                   ? current_vm
                                   : get("vm")) +
                        "\\EFI\\OC\\config.plist");
            if (esp && get("confirm") != "apply") {
                resp = http_response(400, err_json(
                    "confirm=apply is required; this changes the SMBIOS identity at next boot"));
            } else if (esp ? esp_target.invalid_vm
                           : (!apply_target.path_present &&
                              !get("vm").empty() &&
                              !valid_vm_name(get("vm")))) {
                resp = http_response(400, err_json("invalid VM name"));
            } else {
                std::string target;
                if (esp) {
                    target = esp_target.vm.empty()
                                 ? esp_target.img
                                 : vm_dir_for(esp_target.vm) +
                                       "\\opencore.qcow2";
                } else {
                    target = apply_target.path;
                }
                // Linux contract (parity item 105):
                // the body is read by presence, so
                // an empty override clears the
                // generated field, and a model
                // that cannot generate (empty or
                // unknown) is a 400, not the
                // apply-failure 409.
                lsm::runtime::SmbiosIdentity id; std::string err;
                std::string backup;
                if (!lsm::runtime::smbios_apply_identity(kv, id, err)) {
                    resp = http_response(400, err_json(err));
                } else if (!(esp
                        ? lsm::runtime::smbios_apply_opencore_qcow2(
                              target, id, backup, err,
                              get("allow_running_replace") == "true")
                        : lsm::runtime::smbios_apply_config(target, id, backup, err))) {
                    resp = http_response(409, err_json(err));
                } else {
                    lsm::runtime::SmbiosIdentity back;
                    const bool read_back = esp
                        ? lsm::runtime::smbios_read_opencore_qcow2(target, back, err)
                        : lsm::runtime::smbios_read_config(target, back, err);
                    // Linux contract (parity
                    // item 164): only the ESP
                    // route answers a failed
                    // read-back 500; the
                    // non-ESP apply answers
                    // its 200 success JSON
                    // either way.
                    if (lsm::runtime::
                            smbios_apply_read_back_answers_500(
                                esp, read_back)) {
                        resp = http_response(500, err_json(err));
                    } else {
                        resp = http_response(200,
                            lsm::runtime::smbios_apply_success_json(
                                backup,
                                lsm::runtime::smbios_to_json(back)));
                    }
                }
            }
        } else if (path == "/api/smbios/esp-show" &&
                   lsm::runtime::daemon_route_reads_with_method(path, method)) {
            std::string img = query_get(query, "path");
            const std::string vm_name = query_get(query, "vm");
            if (!vm_name.empty() && !valid_vm_name(vm_name)) {
                resp = http_response(400, err_json("invalid VM name"));
            } else {
                if (!vm_name.empty()) img = vm_dir_for(vm_name) + "\\opencore.qcow2";
                if (img.empty()) img = vm_dir_for(current_vm) + "\\opencore.qcow2";
                lsm::runtime::SmbiosIdentity id; std::string err;
                if (!lsm::runtime::smbios_read_opencore_qcow2(img, id, err)) {
                    resp = http_response(409, err_json(err));
                } else {
                    resp = http_response(200, lsm::runtime::smbios_to_json(id));
                }
            }
        } else if (method == "GET" && path == "/api/vm/install/catalog") {
            const std::vector<std::string> existing = vm_names();
            lsm::runtime::StorageInfo info; std::string serr;
            lsm::runtime::inspect_storage_path(lsm_root, info, serr);
            // Linux contract (parity item 115): same
            // fields and Linux escaping, keeping the
            // Windows env-aware Golden Gate
            // required-bytes figure.
            resp = http_response(200,
                lsm::runtime::vm_install_catalog_json(
                    info.free_bytes, lsm_root, existing,
                    goldengate_required()));
        } else if (method == "POST" && path == "/api/vm/install") {
            std::string body = extract_http_body(req);
            const std::string os_text = lsm::runtime::daemon_json_string(body, "os");
            const std::string requested = lsm::runtime::daemon_json_string(body, "vm_name");
            // Linux contract (parity item 135):
            // both license spellings count.
            const bool accepted =
                lsm::runtime::daemon_license_accepted(body);
            // Account/locale fields, when present, are applied exactly
            // as Linux; absent fields keep the fixed-account install.
            // Presence, not a non-empty value, decides (parity item
            // 205): present-but-empty fields parse and refuse as on
            // Linux instead of installing the fixed account.
            const bool has_account =
                lsm::runtime::fresh_install_account_fields_present(body);
            // Body may hold a transient password; destroy this copy on
            // every path out of the handler (the parsed settings copy
            // is owned by the provisioner and wiped after payload use).
            struct BodyWipe {
                std::string& body;
                ~BodyWipe() {
                    std::fill(body.begin(), body.end(), '\0');
                    body.clear(); body.shrink_to_fit();
                }
            } body_wipe{body};
            lsm::runtime::VmOsKind kind;
            if (!lsm::runtime::parse_vm_os_kind(os_text, kind)) {
                resp = http_response(400, err_json(
                    "Choose an OS: tahoe, goldengate, or a catalog id from /api/vm/install/catalog."));
            } else {
                // Linux contract (parity item 154):
                // for every OS kind alike, setup
                // running, then an import/install
                // running, then an unusable storage
                // location refuse the request, in
                // that order and wording; a planned
                // (legacy) kind is refused only by
                // the shared install check below,
                // as on Linux. Storage is inspected
                // only when nothing is running.
                const bool setup_busy = provisioner.busy();
                const bool import_busy =
                    !setup_busy && import_running();
                lsm::runtime::StorageInfo info; std::string serr;
                const bool storage_ok =
                    setup_busy || import_busy ||
                    lsm::runtime::inspect_storage_path(
                        lsm_root, info, serr);
                const auto gate = lsm::runtime::vm_install_gate(
                    setup_busy, import_busy, storage_ok, serr);
                if (!gate.proceed) {
                    resp = http_response(400, err_json(gate.error));
                } else if (kind == lsm::runtime::VmOsKind::GoldenGate) {
                    std::string gg_error, gg_vm;
                    if (!start_goldengate_install(body, accepted, gg_error, gg_vm)) {
                        resp = http_response(400, err_json(gg_error));
                    } else {
                        save_selected_vm_logged(gg_vm);
                        // Linux contract (parity item 126):
                        // ok/vm_name/progress with the
                        // Linux escaping.
                        resp = http_response(200,
                            lsm::runtime::vm_install_json(gg_vm));
                    }
                } else {
                    // Tahoe, and planned kinds reaching
                    // the shared check's refusal.
                    const std::vector<std::string> existing =
                        vm_names();
                    const auto check = lsm::runtime::check_vm_install(
                        kind, requested, existing, info.free_bytes);
                    if (!check.ok) {
                        resp = http_response(400, err_json(check.error));
                    } else {
                        lsm::runtime::FreshInstallSettings settings;
                        lsm::runtime::CsrOptions csr;
                        std::string err;
                        if (has_account &&
                            !lsm::runtime::parse_fresh_install_settings_json(body, settings, err)) {
                            resp = http_response(400, err_json(err));
                        } else if (!lsm::runtime::parse_csr_options_json(body, csr, err)) {
                            settings.wipe_password();
                            resp = http_response(400, err_json(err));
                        } else if (!provisioner.begin_additional(check.vm_name, accepted, std::move(settings),
                                                          csr, allocate_ssh_port(check.vm_name), err)) {
                            resp = http_response(400, err_json(err));
                        } else {
                            save_selected_vm_logged(check.vm_name);
                            // Linux contract (parity item 126):
                            // ok/vm_name/progress with the
                            // Linux escaping.
                            resp = http_response(200,
                                lsm::runtime::vm_install_json(check.vm_name));
                        }
                    }
                }
            }
        } else if (path == "/api/guest/permissions" &&
                   lsm::runtime::daemon_route_reads_with_method(path, method)) {
            // Windows WindowMode pixels/input go over QMP, not the guest
            // agent's TCC grants, so these permissions are not required
            // for rootless windows here and the streamer cannot read
            // them. Report unknown + required:false instead of faking
            // granted/denied; the Manager banner stays hidden.
            const bool connected = streamer.watching();
            resp = http_response(200,
                std::string("{\"agent_connected\":") + (connected ? "true" : "false") +
                ",\"screen_recording\":\"unknown\""
                ",\"accessibility\":\"unknown\""
                ",\"post_event\":\"unknown\""
                ",\"required\":false,\"platform\":\"windows\""
                ",\"provisioning\":\"\""
                ",\"agent_name\":\"lsm-guest-agent\",\"agent_version\":\"\""
                ",\"guidance\":\"On Windows, WindowMode pixels and input use QMP, "
                "so Screen Recording/Accessibility grants are not required for "
                "rootless windows and their state is not read here. Guest-agent "
                "features still need the agent installed (lsm guest-agent install, "
                "then install.command on the LSM_AGENT volume).\"}");
        } else if (method == "POST" && path == "/api/guest/offline-repair") {
            // Linux contract (parity item 181):
            // the `user` field is validated
            // before the busy refusal, as
            // the Linux provisioner does;
            // consuming the hint in the
            // Windows repair is separate.
            // Linux contract (parity item 157):
            // a setup/repair already running
            // is refused in the Linux
            // provisioner's wording; the
            // Windows-only import refusal
            // (kept, not loosened) names the
            // import instead of one combined
            // wording for both.
            const auto user_gate =
                lsm::runtime::offline_repair_user_gate(
                    lsm::runtime::daemon_json_string(
                        extract_http_body(req),
                        "user"));
            const auto gate = !user_gate.proceed
                ? user_gate
                : lsm::runtime::offline_repair_gate(
                      provisioner.busy(),
                      import_running());
            if (!gate.proceed) {
                resp = http_response(400,
                    err_json(gate.error));
            } else {
                long long ssh_port = 2222;
                parse_ll(toml_value(current_vm, "ssh_port"), ssh_port);
                std::string err;
                if (!provisioner.repair_first_boot(current_vm,
                                                   static_cast<int>(ssh_port), err)) {
                    resp = http_response(400, err_json(err));
                } else {
                    // Linux contract (parity item 126):
                    // ok/repair/progress, the Linux
                    // bytes verbatim.
                    resp = http_response(200,
                        lsm::runtime::offline_repair_started_json());
                }
            }
        } else if (method == "POST" && path == "/api/vm/action") {
            std::string name = query_get(query, "name");
            if (name.empty()) name = current_vm;
            const auto kv = parse_kv(extract_http_body(req));
            const std::string action = kv.count("action") ? kv.at("action") : "";
            // Linux contract (parity item 139):
            // the gate is the VM name, then the
            // action -- never the VM folder's
            // existence, so an action naming a
            // VM that is not there answers by
            // state (stop is already_stopped,
            // start/restart/desktop fail in the
            // runtime as 409) instead of a 404
            // Linux never gives here.
            const auto gate = lsm::runtime::vm_action_gate(
                valid_vm_name(name), action);
            if (!gate.proceed) {
                resp = http_response(gate.code,
                                     err_json(gate.error));
            } else if (name == current_vm) {
                const bool running = runtime.status().pid != 0;
                if (action == "start") {
                    if (running) {
                        resp = http_response(200,
                            "{\"ok\":true,\"action\":\"already_running\"}");
                    } else {
                        ++foreground_requests;
                        std::string err; uint64_t ms = 0;
                        resp = runtime.ensure_running(err, &ms)
                            ? http_response(200, "{\"ok\":true,\"action\":\"start\"}")
                            : http_response(409,
                                  err_json(lsm::runtime::vm_action_failure_error("start", name, err)));
                    }
                } else if (action == "stop" || action == "restart") {
                    if (!running && action == "stop") {
                        resp = http_response(200,
                            "{\"ok\":true,\"action\":\"already_stopped\"}");
                    } else {
                        if (running && streamer.watching())
                            streamer.quick("sudo shutdown -h now", nullptr, 5000);
                        std::string e;
                        const bool stopped = !running || runtime.shutdown(e);
                        if (!stopped) {
                            // Linux contract (parity
                            // item 207): a stop is the
                            // bare "could not stop
                            // macOS", a restart whose
                            // stop fails is "VM restart
                            // failed for <name>: ...".
                            resp = http_response(409,
                                err_json(lsm::runtime::
                                    vm_action_current_stop_error(
                                        action, name, e)));
                        } else if (action == "stop") {
                            resp = http_response(200,
                                "{\"ok\":true,\"action\":\"stop\"}");
                        } else {
                            ++foreground_requests;
                            std::string err; uint64_t ms = 0;
                            resp = runtime.ensure_running(err, &ms)
                                ? http_response(200, "{\"ok\":true,\"action\":\"restart\"}")
                                : http_response(409,
                                      err_json(lsm::runtime::vm_action_failure_error("restart", name, err)));
                        }
                    }
                } else {  // desktop, current VM
                    auto rt = runtime.status();
                    // Parity item 221: refuse before
                    // the display_mode rewrite below
                    // when the disks are not both
                    // there, as on Linux.
                    if (rt.state == lsm::runtime::RtState::NotInstalled ||
                        lsm::runtime::
                            desktop_open_refuses_not_installed(
                                vm_disks_installed_for(
                                    current_vm))) {
                        resp = http_response(409, err_json(
                            lsm::runtime::kDesktopOpenNotInstalledError));
                    } else if (rt.pid) {
                        const bool raised = apply_display_mode("desktop", true);
                        save_desktop_mode_for_current_vm();
                        // Parity item 165: started without
                        // a desktop window
                        // (REIMS_VGPU_WINDOW=0) is honest
                        // needs_restart instead of ok with
                        // nothing on screen -- and the
                        // Manager's confirmed resend
                        // (restart_if_headless=true)
                        // restarts into the desktop, as
                        // on Linux, instead of answering
                        // the same 409 forever.
                        const auto decision =
                            lsm::runtime::
                                desktop_open_running_decision(
                                    raised,
                                    lsm::runtime::
                                        desktop_open_restart_kv_requested(
                                            kv.count("restart_if_headless")
                                                ? kv.at("restart_if_headless")
                                                : ""));
                        if (decision ==
                            lsm::runtime::
                                DesktopOpenRunningDecision::
                                    AlreadyOpen) {
                            resp = http_response(200,
                                lsm::runtime::desktop_open_already_open_json(true));
                        } else if (decision ==
                                   lsm::runtime::
                                       DesktopOpenRunningDecision::
                                           NeedsRestart) {
                            resp = http_response(409,
                                lsm::runtime::desktop_open_needs_restart_json());
                        } else {
                            const auto restarted =
                                restart_current_desktop();
                            resp = http_response(
                                restarted.first,
                                restarted.second);
                        }
                    } else {
                        ++foreground_requests;
                        apply_display_mode("desktop", true);
                        save_desktop_mode_for_current_vm();
                        std::string err; uint64_t ms = 0;
                        if (runtime.ensure_running(err, &ms)) {
                            show_runtime_windows_once();
                            resp = http_response(200,
                                lsm::runtime::desktop_open_success_json("started"));
                        } else {
                            resp = http_response(409,
                                err_json(lsm::runtime::desktop_open_start_error(name, err)));
                        }
                    }
                }
            } else {
                // Other VM: reims-ctl start/stop; desktop window raising
                // is current-VM only on Windows (one VM served at a time).
                const bool running = vm_running(name);
                // Parity item 178: a queued SIP change
                // lands before this VM starts, as on
                // Linux (and as RuntimeHost already
                // does for the current VM); a failure
                // refuses the start with the Linux 409
                // instead of booting with the old
                // settings ahead of the periodic tick.
                std::string sip_err;
                bool sip_applied = false;
                if (lsm::runtime::
                        vm_action_applies_queued_sip(
                            running, action) &&
                    !lsm::runtime::apply_pending_csr(
                        lsm_root, name, sip_err,
                        sip_applied)) {
                    resp = http_response(409,
                        err_json(lsm::runtime::
                            vm_action_queued_sip_error(
                                name, sip_err)));
                } else if (action == "desktop" && running) {
                    resp = http_response(409,
                        "{\"ok\":false,\"restart_required\":true,\"error\":\"Select "
                        "this VM and restart WSM to open its desktop; the Windows "
                        "daemon serves one VM at a time.\"}");
                } else if (action == "start" && running) {
                    resp = http_response(200,
                        "{\"ok\":true,\"action\":\"already_running\"}");
                } else if (action == "stop" && !running) {
                    resp = http_response(200,
                        "{\"ok\":true,\"action\":\"already_stopped\"}");
                } else {
                    std::string out; int rc = 0;
                    if (action == "stop" || (action == "restart" && running))
                        rc = provisioner.reims("stop " + name, &out);
                    // Parity item 196: a restart
                    // waits the Linux 100 s for
                    // the stop to complete and
                    // never starts a VM that is
                    // still running (the 409
                    // below), instead of waiting
                    // 30 s and starting anyway.
                    bool restart_stop_timeout = false;
                    if (rc == 0 && action != "stop") {
                        if (action == "restart" && running) {
                            for (int i = 0;
                                 i < lsm::runtime::
                                         kVmActionRestartStopWaitSeconds &&
                                 vm_running(name);
                                 ++i)
                                Sleep(1000);
                            restart_stop_timeout =
                                lsm::runtime::
                                    vm_action_restart_stop_timeout(
                                        rc == 0, running,
                                        !vm_running(name));
                        }
                        if (!restart_stop_timeout)
                            rc = provisioner.reims(
                                "start " + name, &out);
                    }
                    resp = restart_stop_timeout
                        ? http_response(
                              lsm::runtime::
                                  kVmPowerFailureHttpCode,
                              err_json(lsm::runtime::
                                           kVmActionRestartStopTimeoutError))
                        : rc == 0
                        ? http_response(200,
                              "{\"ok\":true,\"action\":\"" + action + "\"}")
                        : http_response(409,
                              err_json(lsm::runtime::vm_action_failure_error(action, name, out)));
                }
            }
        } else if (method == "GET" && path == "/api/vm/export-info") {
            std::string name = query_get(query, "name");
            if (name.empty()) name = current_vm;
            const std::string dest = query_get(query, "dest");
            const bool include_runtime = query_get(query, "include_runtime") != "0";
            lsm::runtime::VmExportInfo info; std::string err;
            if (!lsm::runtime::vm_export_inspect(lsm_root, name, dest,
                                                 include_runtime, info, err)) {
                resp = http_response(409, err_json(err));
            } else {
                // Shared with Linux (parity item 118).
                resp = http_response(200, lsm::runtime::vm_export_info_json(
                    info.name, info.source_dir, info.dest_dir,
                    info.required_bytes, info.free_bytes,
                    info.include_runtime,
                    info.running || vm_running(name), info.warnings));
            }
        } else if (method == "POST" && path == "/api/vm/export") {
            std::string name = query_get(query, "name");
            if (name.empty()) name = current_vm;
            const std::string body = extract_http_body(req);
            const std::string dest = lsm::runtime::daemon_json_string(body, "dest");
            const bool include_runtime = lsm::runtime::daemon_json_bool(body, "include_runtime", true);
            bool export_busy = false;
            { std::lock_guard<std::mutex> lk(export_job.mu);
              export_busy = export_job.running; }
            lsm::runtime::VmExportInfo info; std::string err;
            if (export_busy) {
                resp = http_response(409,
                    err_json("An export is already running."));
            } else if (!lsm::runtime::vm_export_inspect(lsm_root, name, dest,
                                                        include_runtime, info, err)) {
                resp = http_response(409, err_json(err));
            } else if (info.running || vm_running(name)) {
                resp = http_response(409, err_json(
                    "VM '" + name + "' is running; stop it before exporting so the disk copy is consistent."));
            } else {
                if (export_thread.joinable()) export_thread.join();
                { std::lock_guard<std::mutex> lk(export_job.mu);
                  export_job.active = true; export_job.running = true;
                  export_job.failed = false; export_job.ready = false;
                  export_job.error.clear(); export_job.vm_name = name;
                  export_job.dest_dir = info.dest_dir;
                  export_job.title = "Exporting VM";
                  export_job.detail = "Copying '" + name + "' to " + info.dest_dir;
                  export_job.started = static_cast<long long>(std::time(nullptr)); }
                export_thread = std::thread([&, name, dest, include_runtime] {
                    lsm::runtime::VmExportOptions opt;
                    opt.include_runtime = include_runtime;
                    lsm::runtime::VmExportResult res; std::string e;
                    const bool ok = lsm::runtime::vm_export_copy(
                        lsm_root, name, dest, opt,
                        [&](const std::string& line) {
                            std::lock_guard<std::mutex> lk(export_job.mu);
                            export_job.detail = line;
                        }, res, e);
                    std::lock_guard<std::mutex> lk(export_job.mu);
                    export_job.running = false;
                    export_job.ready = ok;
                    export_job.failed = !ok;
                    export_job.title = ok ? "Export complete" : "Export failed";
                    export_job.detail = ok
                        ? "Exported to " + res.dest_dir +
                              ". Import it later with LSM VM folder import."
                        : e;
                    export_job.error = ok ? "" : e;
                    if (ok) export_job.dest_dir = res.dest_dir;
                });
                resp = http_response(200, lsm::runtime::vm_export_started_json(
                    info.dest_dir, info.required_bytes, info.free_bytes));
            }
        } else if (method == "GET" && path == "/api/vm/export/progress") {
            std::lock_guard<std::mutex> lk(export_job.mu);
            const long long now = static_cast<long long>(std::time(nullptr));
            resp = http_response(200, lsm::runtime::vm_export_progress_json(
                export_job.active, export_job.running, export_job.ready,
                export_job.failed, export_job.vm_name, export_job.dest_dir,
                export_job.title, export_job.detail, export_job.error,
                export_job.started ? std::max<long long>(0, now - export_job.started) : 0));
        } else if (method == "GET" && path == "/api/vm/delete-info") {
            std::string name = query_get(query, "name");
            if (name.empty()) name = current_vm;
            lsm::runtime::VmDeleteInfo info; std::string err;
            if (!lsm::runtime::vm_delete_inspect(lsm_root, name, info, err)) {
                resp = http_response(err.rfind("VM not found", 0) == 0 ? 404 : 409,
                                     err_json(err));
            } else {
                resp = http_response(200, lsm::runtime::vm_delete_info_json(
                    info.name, info.path, info.total_bytes,
                    info.running || vm_running(name),
                    name == current_vm, info.warnings));
            }
        } else if (method == "POST" && path == "/api/vm/delete") {
            // Linux delete_vm contract (parity item 32): same
            // decision order, status codes and error text via the
            // shared vm_delete_gate; only the stop/cleanup mechanics
            // are Windows-specific.
            std::string name = query_get(query, "name");
            if (name.empty()) name = current_vm;
            const auto kv = parse_kv(extract_http_body(req));
            const std::string confirm = kv.count("confirm_name") ? kv.at("confirm_name") : "";
            const bool stop_if_running =
                kv.count("stop_if_running") && kv.at("stop_if_running") == "true";
            bool importing_this_vm = false;
            { std::lock_guard<std::mutex> lk(import_job.mu);
              importing_this_vm =
                  import_job.running && import_job.vm_name == name; }
            const bool setup_busy = provisioner.busy();
            lsm::runtime::VmDeleteInfo gate_info; std::string gate_err;
            bool inspect_ok = false;
            if (valid_vm_name(name) && confirm == name &&
                !importing_this_vm && !setup_busy)
                inspect_ok = lsm::runtime::vm_delete_inspect(
                    lsm_root, name, gate_info, gate_err);
            const bool running =
                inspect_ok && (gate_info.running || vm_running(name));
            const auto gate = lsm::runtime::vm_delete_gate(
                name, valid_vm_name(name), confirm == name,
                importing_this_vm, setup_busy, inspect_ok, gate_err,
                running, stop_if_running);
            if (!gate.proceed) {
                resp = http_response(gate.code,
                    gate.needs_stop
                        ? lsm::runtime::vm_delete_needs_stop_json(name)
                        : err_json(gate.error));
            } else {
                bool stopped = true;
                int delete_stop_rc = 0;
                std::string delete_stop_detail;
                if (running) {
                    if (name == current_vm) {
                        if (streamer.watching())
                            streamer.quick("sudo shutdown -h now", nullptr, 5000);
                        std::string e;
                        stopped = runtime.shutdown(e);
                    } else {
                        // Parity item 198: an other-VM
                        // delete stops the Linux way --
                        // graceful stop, up to 100 s
                        // wait when the stop command
                        // succeeded, then a force stop
                        // and up to 30 s more -- instead
                        // of a single 30 s wait with the
                        // stop result discarded.
                        std::string out;
                        delete_stop_rc =
                            provisioner.reims("stop " + name, &out);
                        stopped = false;
                        if (lsm::runtime::
                                vm_delete_waits_for_graceful_stop(
                                    delete_stop_rc)) {
                            for (int i = 0;
                                 i < lsm::runtime::
                                         kVmDeleteStopWaitSeconds &&
                                 vm_running(name);
                                 ++i)
                                Sleep(1000);
                            stopped = !vm_running(name);
                        }
                        if (lsm::runtime::
                                vm_delete_force_stop_needed(
                                    stopped)) {
                            provisioner.reims(
                                "stop " + name + " --force", &out);
                            for (int i = 0;
                                 i < lsm::runtime::
                                         kVmDeleteForceStopWaitSeconds &&
                                 vm_running(name);
                                 ++i)
                                Sleep(1000);
                            stopped = !vm_running(name);
                        }
                        delete_stop_detail = out;
                        while (!delete_stop_detail.empty() &&
                               (delete_stop_detail.back() == '\n' ||
                                delete_stop_detail.back() == '\r' ||
                                delete_stop_detail.back() == ' '))
                            delete_stop_detail.pop_back();
                        if (delete_stop_detail.empty())
                            delete_stop_detail =
                                "WSM runtime stop exited with code " +
                                std::to_string(delete_stop_rc) +
                                " and produced no output. Check "
                                "that the WSM/QEMU runtime assets "
                                "are installed in the current WSM "
                                "root, then try again.";
                    }
                    if (!stopped)
                        resp = http_response(409, err_json(
                            lsm::runtime::
                                vm_delete_stop_failure_error(
                                    name, delete_stop_rc,
                                    delete_stop_detail)));
                }
                if (stopped) {
                    lsm::runtime::VmDeleteInfo info; std::string err;
                    if (!lsm::runtime::vm_delete(lsm_root, name, confirm, info, err)) {
                        resp = http_response(409, err_json(err));
                    } else {
                        const std::vector<std::string> remaining =
                            vm_names();
                        // Parity item 65: deleting the served VM
                        // stops serving its shared folders now
                        // instead of at the next restart (the
                        // config/token removal itself is in the
                        // shared cleanup below).
                        if (lsm::runtime::shared_folder_serving_stops(
                                name, shared_vm)) {
                            shared_vm_deleted.store(true);
                            share.clear_shares(shared_token);
                            std::lock_guard<std::mutex> lock(shared_mu);
                            shared_applied_hash.clear();
                        }
                        // Parity item 78: the full per-VM state
                        // cleanup (items 58-69) is shared with
                        // the offline `lsm vm delete` CLI, which
                        // previously removed only part of it.
                        {
                            // Parity item 257: a
                            // cleanup record that
                            // stayed is inherited
                            // by a same-name VM;
                            // log it naming the
                            // records (the deleted
                            // answer is unchanged).
                            const std::string log =
                                lsm::runtime::
                                    vm_delete_cleanup_leftover_log(
                                        name,
                                        lsm::runtime::
                                            vm_delete_state_cleanup(
                                                lsm_root, name,
                                                remaining));
                            if (!log.empty())
                                std::cerr << "[lsmd] "
                                          << log << "\n";
                        }
                        if (name == current_vm) apps.load();
                        const bool was_current = name == current_vm;
                        std::string current = current_vm;
                        if (was_current) {
                            current = remaining.empty() ? "" : remaining.front();
                            if (!current.empty()) save_selected_vm_logged(current);
                        }
                        // Parity item 78: a persisted selection
                        // naming the deleted VM (selected for the
                        // next start, not served) moves to the
                        // first remaining VM or is removed, so
                        // recreating the name cannot resurrect
                        // the old selection. The was_current save
                        // above already covers that case when a
                        // VM remains.
                        if (!(was_current && !current.empty())) {
                            std::string selected;
                            {
                                std::ifstream f(lsm_root +
                                    "\\runtime\\config\\selected-vm");
                                std::getline(f, selected);
                                while (!selected.empty() &&
                                       (selected.back() == '\r' ||
                                        selected.back() == '\n' ||
                                        selected.back() == ' ' ||
                                        selected.back() == '\t'))
                                    selected.pop_back();
                            }
                            if (const auto fixup =
                                    lsm::runtime::vm_delete_selected_fixup(
                                        selected, name, remaining)) {
                                if (fixup->empty()) {
                                    std::error_code sec;
                                    std::filesystem::remove(
                                        lsm_root +
                                            "\\runtime\\config\\selected-vm",
                                        sec);
                                    // Parity item 253:
                                    // a selection that
                                    // could not be
                                    // cleared can
                                    // resurrect the
                                    // deleted VM's
                                    // selection.
                                    const std::string log =
                                        lsm::runtime::
                                            selected_vm_clear_log(
                                                name, !sec);
                                    if (!log.empty())
                                        std::cerr << "[lsmd] "
                                                  << log
                                                  << "\n";
                                } else {
                                    save_selected_vm_logged(*fixup);
                                }
                            }
                        }
                        resp = http_response(200,
                            lsm::runtime::vm_delete_deleted_json(
                                name, info.total_bytes, was_current,
                                current, &was_current, remaining,
                                info.warnings));
                    }
                }
            }
        } else if (method == "POST" && path == "/api/vm/agent-iso") {
            std::string name = query_get(query, "name");
            if (name.empty()) name = current_vm;
            const auto kv = parse_kv(extract_http_body(req));
            const std::string action = kv.count("action") ? kv.at("action") : "";
            if (!valid_vm_name(name)) {
                resp = http_response(400, err_json("invalid VM name"));
            } else if (action != "build" && action != "mount" &&
                       action != "unmount" && action != "status") {
                resp = http_response(400,
                    err_json("action must be build, mount, unmount, or status"));
            } else {
                // Linux contract (parity item 183): repair the
                // reims runtime assets before the script lookup,
                // status included; a repair failure is 409 with
                // the error verbatim, so a root missing
                // components self-repairs from a complete
                // sibling root instead of failing inside
                // agent-iso.ps1.
                std::string repair_error;
                bool repaired = true;
                if (lsm::runtime::
                        agent_iso_daemon_repairs_runtime_assets(
                            action)) {
                    lsm::runtime::RuntimeAssetsStatus status;
                    repaired = lsm::runtime::
                        ensure_reims_runtime_assets(
                            lsm_root, "",
                            [](const std::string&) {}, status,
                            repair_error);
                }
                if (!repaired) {
                    resp = http_response(
                        lsm::runtime::
                            kAgentIsoDaemonRepairFailureHttpCode,
                        err_json(repair_error));
                } else {
                    std::string output;
                    if (!run_agent_iso(name, action, output)) {
                        resp = http_response(409, err_json(
                            "Agent ISO " + action + " failed for " +
                            name + ": " + output));
                    } else {
                        resp = http_response(200,
                            lsm::runtime::agent_iso_answer_json(
                                action, output,
                                "WSM_GUEST_SSH_TARGET"));
                    }
                }
            }
        } else if (path == "/api/disk/inspect" &&
                   lsm::runtime::daemon_route_reads_with_method(path, method)) {
            lsm::runtime::DiskImageInfo info; std::string err;
            if (!lsm::runtime::disk_inspect(query_get(query, "path"), info, err)) {
                resp = http_response(404, err_json(err));
            } else {
                resp = http_response(200, lsm::runtime::disk_info_json(info));
            }
        } else if (method == "POST" && path == "/api/disk/import") {
            const auto kv = lsm::runtime::daemon_parse_kv_raw(extract_http_body(req));
            auto get = [&](const char* key) {
                auto it = kv.find(key);
                return it == kv.end() ? std::string() : it->second;
            };
            // Linux contract (parity item 138):
            // dest/name are read by presence,
            // so a present-but-empty dest= or
            // name= is the literal empty
            // target, not the served VM's
            // imported folder / "imported".
            const auto import_target =
                lsm::runtime::disk_import_target(
                    kv, vm_dir_for(current_vm) +
                            "\\imported");
            const std::string& dest = import_target.dest;
            const std::string& name = import_target.name;
            auto mode = lsm::runtime::DiskImportMode::Auto;
            if (get("mode") == "system") mode = lsm::runtime::DiskImportMode::System;
            else if (get("mode") == "data") mode = lsm::runtime::DiskImportMode::Data;
            else if (get("mode") == "wrap-gpt") mode = lsm::runtime::DiskImportMode::WrapGpt;
            lsm::runtime::DiskImportResult res; std::string err;
            if (!lsm::runtime::disk_import(get("path"), dest, name, mode, res, err)) {
                resp = http_response(409, err_json(err));
            } else {
                // Parity item 79: record the imported origin for
                // the served VM (the import target, as the agent
                // ISO mount below) and report it like Linux.
                std::string mark_err;
                const bool marked = lsm::runtime::mark_imported_install(
                    lsm_root, current_vm, mark_err);
                bool iso_attempted = false, iso_ok = false;
                std::string iso_out;
                if (res.mode_used != "data" && get("no_agent_iso") != "1") {
                    iso_attempted = true;
                    iso_ok = run_agent_iso(current_vm, "mount", iso_out);
                }
                resp = http_response(200,
                    lsm::runtime::disk_import_answer_json(
                        res.mode_used, res.output_path,
                        res.wrapped_path, res.note, marked,
                        iso_attempted, iso_ok, iso_out,
                        lsm::runtime::disk_info_json(res.info),
                        "WSM_GUEST_SSH_TARGET"));
            }
        } else if (method == "POST" && path == "/api/disk/resize") {
            const auto kv = lsm::runtime::daemon_parse_kv_raw(extract_http_body(req));
            auto get = [&](const char* key) {
                auto it = kv.find(key);
                return it == kv.end() ? std::string() : it->second;
            };
            const uint64_t gib = std::strtoull(get("size_gib").c_str(), nullptr, 10);
            std::string note, err;
            if (!lsm::runtime::disk_resize(get("path"), gib * (1ull << 30),
                                           get("allow_shrink") == "1", note, err)) {
                resp = http_response(409, err_json(err));
            } else {
                resp = http_response(200,
                    lsm::runtime::disk_resize_answer_json(note));
            }
        } else if (method == "GET" && path == "/api/vm/sip") {
            std::string name = query_get(query, "name");
            if (name.empty()) name = current_vm;
            if (!valid_vm_name(name)) {
                resp = http_response(400, err_json("invalid VM name"));
            } else if (!std::filesystem::is_directory(vm_dir_for(name))) {
                resp = http_response(404, err_json("VM not found: " + name));
            } else {
                resp = http_response(200,
                    lsm::runtime::vm_sip_get_json(
                        name,
                        sip_status_json(name, vm_running(name))));
            }
        } else if (method == "POST" && path == "/api/vm/sip") {
            std::string name = query_get(query, "name");
            if (name.empty()) name = current_vm;
            const std::string body = extract_http_body(req);
            const std::string oc = vm_dir_for(name) + "\\opencore.qcow2";
            lsm::runtime::CsrOptions csr; std::string err;
            std::string apply_when = lsm::runtime::daemon_json_string(body, "apply_when");
            if (apply_when.empty()) apply_when = "next_start";
            if (!valid_vm_name(name)) {
                resp = http_response(400, err_json("invalid VM name"));
            } else if (!std::filesystem::is_directory(vm_dir_for(name))) {
                resp = http_response(404, err_json("VM not found: " + name));
            } else if (!std::filesystem::exists(oc)) {
                resp = http_response(409, err_json(
                    "VM '" + name + "' has no opencore.qcow2; SIP settings cannot be changed."));
            } else if (!lsm::runtime::parse_csr_options_json(body, csr, err)) {
                resp = http_response(400, err_json(err));
            } else if (apply_when != "now" && apply_when != "next_start") {
                resp = http_response(400,
                    err_json("apply_when must be now or next_start"));
            } else if (vm_running(name)) {
                if (apply_when == "now") {
                    resp = http_response(409,
                        lsm::runtime::vm_sip_needs_stop_json(name, false));
                } else {
                    lsm::runtime::TemporaryCsrState st;
                    resp = lsm::runtime::queue_temporary_csr(lsm_root, name, oc, csr, st, err)
                        ? http_response(200,
                              lsm::runtime::vm_sip_queued_json(
                                  sip_status_json(name, true)))
                        : http_response(409, err_json(
                              "Could not queue SIP settings for " + name + ": " + err));
                }
            } else {
                lsm::runtime::TemporaryCsrState st;
                resp = lsm::runtime::apply_temporary_csr(lsm_root, name, oc, csr, st, err)
                    ? http_response(200,
                          lsm::runtime::vm_sip_applied_json(
                              st.backup_path,
                              sip_status_json(name, false)))
                    : http_response(409, err_json(
                          "Could not apply SIP settings to " + name + ": " + err));
            }
        } else if (method == "POST" && path == "/api/vm/sip/restore") {
            std::string name = query_get(query, "name");
            if (name.empty()) name = current_vm;
            const std::string body = extract_http_body(req);
            std::string apply_when = lsm::runtime::daemon_json_string(body, "apply_when");
            if (apply_when.empty()) apply_when = "next_start";
            const std::string oc = vm_dir_for(name) + "\\opencore.qcow2";
            std::string err;
            if (!valid_vm_name(name)) {
                resp = http_response(400, err_json("invalid VM name"));
            } else if (!std::filesystem::is_directory(vm_dir_for(name))) {
                resp = http_response(404, err_json("VM not found: " + name));
            } else if (vm_running(name)) {
                if (apply_when == "now") {
                    resp = http_response(409,
                        lsm::runtime::vm_sip_needs_stop_json(name, true));
                } else {
                    lsm::runtime::TemporaryCsrState st;
                    resp = lsm::runtime::queue_csr_restore(lsm_root, name, oc, st, err)
                        ? http_response(200,
                              lsm::runtime::vm_sip_queued_json(
                                  sip_status_json(name, true)))
                        : http_response(409, err_json(
                              "Could not queue SIP restore for " + name + ": " + err));
                }
            } else {
                bool restored = false;
                lsm::runtime::TemporaryCsrState st;
                bool ok = true;
                if (lsm::runtime::load_temporary_csr_state(lsm_root, name, st)) {
                    ok = lsm::runtime::restore_recorded_csr(lsm_root, name, err, restored);
                } else {
                    uint32_t target_csr = 0; std::string target_boot;
                    bool have_target = false;
                    std::error_code ec; std::string newest;
                    std::filesystem::file_time_type newest_time{};
                    for (auto& e : std::filesystem::directory_iterator(vm_dir_for(name), ec)) {
                        const std::string fn = e.path().filename().string();
                        if (fn.rfind("opencore.qcow2.bak", 0) != 0) continue;
                        auto t = e.last_write_time(ec);
                        if (ec) continue;
                        if (newest.empty() || t > newest_time) {
                            newest = e.path().string(); newest_time = t;
                        }
                    }
                    if (!newest.empty()) {
                        bool present = false;
                        if (lsm::runtime::opencore_read_csr_qcow2(newest, target_csr, present, err) &&
                            lsm::runtime::opencore_read_boot_args_qcow2(newest, target_boot, present, err))
                            have_target = true;
                    }
                    lsm::runtime::CsrOptions csr;
                    csr.profile = csr_profile_for(target_csr); csr.value = target_csr;
                    csr.temporary = false; csr.boot_args = target_boot;
                    csr.boot_args_set = have_target; csr.boot_args_confirmed = true;
                    ok = lsm::runtime::apply_temporary_csr(lsm_root, name, oc, csr, st, err);
                    if (ok) {
                        lsm::runtime::clear_temporary_csr_state(lsm_root, name);
                        restored = true;
                    }
                }
                resp = ok
                    ? http_response(200,
                          lsm::runtime::vm_sip_restored_json(
                              restored,
                              sip_status_json(name, false)))
                    : http_response(409, err_json(
                          "Could not restore SIP settings for " + name + ": " + err));
            }
        } else if (method == "POST" && path == "/api/setup/csr/restore") {
            lsm::runtime::TemporaryCsrState st;
            if (!lsm::runtime::load_temporary_csr_state(lsm_root, st)) {
                resp = http_response(200,
                    "{\"ok\":true,\"restored\":false,\"detail\":\"No temporary csr "
                    "options are pending.\"}");
            } else if (vm_running(st.vm_name)) {
                resp = http_response(409, err_json(
                    "Stop the VM before restoring csr-active-config; temporary "
                    "options are also restored automatically after the first boot ends."));
            } else {
                std::string err; bool restored = false;
                resp = lsm::runtime::restore_temporary_csr(lsm_root, err, restored)
                    ? http_response(200,
                          std::string("{\"ok\":true,\"restored\":") +
                          (restored ? "true" : "false") + "}")
                    : http_response(409, err_json(err));
            }
        } else if (path == "/api/setup/plan" &&
                   lsm::runtime::daemon_route_reads_with_method(path, method)) {
            auto p = provisioner.plan();
            const auto storage_utf8 = lsm::runtime::runtime_storage_path(lsm_root).u8string();
            lsm::runtime::StorageInfo sinfo; std::string serr;
            // Parity item 239: free space is judged at the
            // selected storage (runtime_storage_path), the
            // same place plan.free_bytes measures -- not at
            // the daemon root, whose drive may differ.
            lsm::runtime::inspect_storage_path(
                path_utf8(lsm::runtime::runtime_storage_path(lsm_root)),
                sinfo, serr);
            // Review resources match what creation actually
            // makes (parity item 239): the Linux
            // recommendation for a new VM, corrected upward
            // only for an existing definition -- not the old
            // fixed 4 CPU / 8192 MiB defaults.
            uint32_t want_cpus = 6, want_memory = 8192;
            lsm::core::compute_recommended_guest_resources(
                want_cpus, want_memory);
            long long plan_cpus = want_cpus, plan_memory = want_memory;
            long long have_cpus = 0, have_memory = 0;
            if (parse_ll(toml_value(current_vm, "cpus"), have_cpus) &&
                have_cpus > plan_cpus)
                plan_cpus = have_cpus;
            if (parse_ll(toml_value(current_vm, "memory_mib"),
                         have_memory) &&
                have_memory > plan_memory)
                plan_memory = have_memory;
            // Linux contract (parity item 113):
            // both readiness spellings
            // (whpx_ready and kvm_ready) and the
            // Linux escaping; the real
            // drive_kind/fast_drive values stay.
            lsm::runtime::SetupPlanAnswer plan;
            // Parity item 239: missing required assets block
            // at review with a retry, not after begin.
            plan.ok = p.assets_error.empty();
            plan.error = p.assets_error;
            plan.assets_error = p.assets_error;
            plan.platform = "windows";
            {
                // Resume seed: the non-secret settings an
                // earlier attempt recorded (never the
                // password, which is not persisted).
                lsm::runtime::FreshInstallState recorded;
                if (lsm::runtime::load_fresh_install_state(
                        lsm_root, current_vm, recorded) &&
                    !recorded.settings.username.empty()) {
                    plan.has_recorded_settings = true;
                    plan.recorded_username =
                        recorded.settings.username;
                    plan.recorded_display_name =
                        recorded.settings.display_name;
                    plan.recorded_language =
                        recorded.settings.language;
                    plan.recorded_region = recorded.settings.region;
                    plan.recorded_keyboard =
                        recorded.settings.keyboard;
                    plan.recorded_timezone =
                        recorded.settings.timezone;
                }
            }
            plan.reuse_installer = p.reuse_installer;
            plan.hypervisor_ready = p.whpx_ready;
            plan.vulkan_ready = p.vulkan_ready;
            plan.vulkan_api = p.vulkan_api;
            plan.gpu_name = p.gpu_name;
            plan.macos_name = p.macos_name;
            plan.download_bytes = p.download_bytes;
            plan.disk_needed_bytes = p.disk_needed_bytes;
            plan.free_bytes = p.free_bytes;
            plan.drive = p.drive;
            plan.drive_kind = p.drive_kind;
            plan.fast_drive = p.fast_drive;
            plan.fast_drive_kind = p.fast_drive_kind;
            plan.fast_drive_free = p.fast_drive_free;
            plan.storage_path = std::string(
                reinterpret_cast<const char*>(storage_utf8.data()),
                storage_utf8.size());
            plan.minutes = p.minutes;
            plan.vm_name = current_vm;
            plan.cpus = plan_cpus;
            plan.memory_mib = plan_memory;
            plan.display_mode = display_mode_setting();
            plan.storage_json =
                lsm::runtime::storage_info_json(sinfo);
            resp = http_response(
                200, lsm::runtime::setup_plan_json(plan));
        } else if (method == "POST" && path == "/api/setup/storage/validate") {
            const std::string body = extract_http_body(req);
            const std::string selected = lsm::runtime::daemon_json_string(body, "path");
            if (selected.empty()) {
                resp = http_response(400,
                    lsm::runtime::setup_storage_validate_empty_json());
            } else {
                // Parity item 239: validate judges the very
                // destination apply would switch to, by the
                // same conditions (writable, empty, local,
                // mode-specific free-space floor), with the
                // shared ~ expansion -- a location validate
                // calls usable must not fail at apply.
                std::string expanded, err;
                lsm::runtime::StorageInfo info;
                const bool expanded_ok =
                    lsm::runtime::expand_home_path(selected, expanded, err);
                const std::filesystem::path dest =
                    expanded_ok ? storage_dest_for(expanded)
                                : std::filesystem::path();
                const bool current =
                    expanded_ok &&
                    (lsm::runtime::runtime_storage_is_current(
                         lsm_root, std::filesystem::u8path(expanded)) ||
                     lsm::runtime::runtime_storage_is_current(
                         lsm_root, dest) ||
                     dest == std::filesystem::u8path(lsm_root));
                bool ok = expanded_ok &&
                    lsm::runtime::inspect_storage_path(
                        path_utf8(dest), info, err);
                if (ok && !current && (!info.writable || !info.error.empty())) {
                    ok = false;
                    err = info.error.empty()
                        ? "This storage location is not writable."
                        : info.error;
                }
                if (ok && !current &&
                    !lsm::runtime::check_runtime_storage(
                        lsm_root, dest,
                        storage_min_free_bytes(body), err))
                    ok = false;
                resp = ok
                    ? http_response(200,
                        lsm::runtime::setup_storage_validate_ok_json(
                            lsm::runtime::storage_info_json(info)))
                    : http_response(400,
                        lsm::runtime::setup_storage_validate_failed_json(
                            err, lsm::runtime::storage_info_json(info)));
            }
        } else if (method == "POST" &&
                   (path == "/api/setup/import/inspect" || path == "/api/vm/import/inspect")) {
            std::string img = lsm::runtime::daemon_json_string(extract_http_body(req), "path");
            {
                std::string expanded, xerr;
                if (!img.empty() &&
                    lsm::runtime::expand_home_path(img, expanded, xerr))
                    img = expanded;
            }
            if (img.empty()) {
                resp = http_response(400,
                    lsm::runtime::setup_import_inspect_empty_json());
            } else {
                // Parity item 239: the capacity facts name the
                // selected storage, not the daemon root.
                const std::string storage_path = path_utf8(
                    lsm::runtime::runtime_storage_path(lsm_root));
                lsm::runtime::StorageInfo sinfo; std::string serr;
                lsm::runtime::inspect_storage_path(storage_path, sinfo, serr);
                std::error_code iec;
                if (std::filesystem::is_directory(std::filesystem::u8path(img), iec)) {
                    std::vector<lsm::runtime::VmImportCandidate> candidates;
                    std::string err;
                    if (!lsm::runtime::vm_import_inspect(img, candidates, err)) {
                        resp = http_response(400,
                            lsm::runtime::setup_storage_error_json(err));
                    } else {
                        resp = http_response(200,
                            lsm::runtime::setup_import_inspect_vm_folder_json(
                                lsm::runtime::vm_import_candidates_json(candidates),
                                lsm::runtime::storage_info_json(sinfo), storage_path));
                    }
                } else {
                    lsm::runtime::DiskImageInfo info; std::string err;
                    if (!lsm::runtime::disk_inspect(img, info, err)) {
                        resp = http_response(400,
                            lsm::runtime::setup_storage_error_json(err));
                    } else {
                        uint64_t required = std::max(info.virtual_bytes, info.file_bytes);
                        if (info.gzip_compressed)
                            required = std::max(required, info.uncompressed_bytes);
                        resp = http_response(200,
                            lsm::runtime::setup_import_inspect_disk_image_json(
                                lsm::runtime::disk_info_json(info), required,
                                lsm::runtime::storage_info_json(sinfo), storage_path));
                    }
                }
            }
        } else if (method == "POST" &&
                   (path == "/api/setup/import" || path == "/api/vm/import")) {
            std::string err;
            if (!start_import(extract_http_body(req), err)) {
                resp = http_response(400, err_json(err));
            } else {
                resp = http_response(200, "{\"ok\":true,\"mode\":\"import\"}");
            }
        } else if (method == "POST" && path == "/api/setup/storage") {
            std::string error;
            {
                // Linux contract (parity item 153):
                // the path comes first -- the picker
                // opens when no path is given and a
                // cancel answers cancelled -- and
                // only then does the shared gate
                // refuse, naming setup, the import
                // or macOS in that order. The
                // Windows setup lock stays folded
                // into the setup input.
                const std::string body = extract_http_body(req);
                std::string selected = lsm::runtime::daemon_json_string(body, "path");
                if (selected.empty()) selected = pick_storage_folder();
                {
                    // Parity item 239: the shared ~ expansion,
                    // as validate/import already apply.
                    std::string expanded, xerr;
                    if (!selected.empty() &&
                        !lsm::runtime::expand_home_path(
                            selected, expanded, xerr))
                        error = xerr;
                    else if (!expanded.empty())
                        selected = expanded;
                }
                const auto gate = lsm::runtime::setup_storage_gate(
                    provisioner.busy() ||
                        lsm::runtime::setup_lock_active(lsm_root),
                    import_running(),
                    runtime.status().pid != 0);
                if (!error.empty()) {
                    // ~ expansion refused above; answer it.
                } else if (!selected.empty() && !gate.proceed) {
                    error = gate.error;
                } else if (selected.empty()) {
                    // Linux contract (parity item 102):
                    // the cancelled answer carries its
                    // error, with Windows picker wording.
                    resp = http_response(200,
                        lsm::runtime::picker_cancelled_json(
                            lsm::runtime::kStoragePickerCancelledErrorWindows));
                } else {
                    std::filesystem::path dest = storage_dest_for(selected);
                    // Parity item 239: re-applying the current
                    // storage (typed as-is or as its parent
                    // folder) is a no-op success; a real switch
                    // uses the mode-specific free-space floor.
                    const bool current =
                        lsm::runtime::runtime_storage_is_current(
                            lsm_root, std::filesystem::u8path(selected)) ||
                        lsm::runtime::runtime_storage_is_current(
                            lsm_root, dest) ||
                        dest == std::filesystem::u8path(lsm_root);
                    if (current)
                        dest = lsm::runtime::runtime_storage_path(lsm_root);
                    if (current ||
                        lsm::runtime::select_runtime_storage(
                            lsm_root, dest, error,
                            storage_min_free_bytes(body))) {
                        // Linux contract (parity item 177):
                        // the storage object describes
                        // the new location answered as
                        // storage_path, not the old root.
                        const auto dest_utf8 = dest.u8string();
                        const std::string dest_path(
                            reinterpret_cast<const char*>(dest_utf8.data()),
                            dest_utf8.size());
                        lsm::runtime::StorageInfo info; std::string serr;
                        lsm::runtime::inspect_storage_path(
                            lsm::runtime::setup_storage_changed_inspect_path(
                                dest_path),
                            info, serr);
                        resp = http_response(200,
                            lsm::runtime::setup_storage_changed_json(
                                dest_path,
                                lsm::runtime::storage_info_json(info)));
                    }
                }
            }
            if (!error.empty()) resp = http_response(409,
                lsm::runtime::setup_storage_error_json(error));
        } else if (lsm::runtime::setup_progress_endpoint(path) &&
                   lsm::runtime::daemon_route_reads_with_method(path, method)) {
            // Linux contract (parity item 133):
            // setup progress (and its
            // /api/provision/status alias)
            // matches on the path alone;
            // any method reads it.
            // Parity item 97: /api/provision/status is
            // the Linux alias of /api/setup/progress
            // (the Manager status pill reads the
            // installing stage from it); the legacy
            // provision fields ride after the Linux
            // fields. Same routing as Linux: a
            // finished job stays visible
            // until the next job starts, and the newer of the
            // import record and the provisioner record wins, so a
            // persisted import result never masks a newer setup
            // result (or the reverse) after a daemon restart.
            bool import_active = false;
            bool goldengate_job = false;
            long long import_started = 0;
            { std::lock_guard<std::mutex> lk(import_job.mu);
              import_active = import_job.active;
              goldengate_job = import_job.os_kind == "goldengate";
              import_started = import_job.started; }
            const auto snap = provisioner.snapshot();
            const bool prov_job = snap.started_epoch > 0 &&
                (snap.state == lsm::runtime::ProvState::Ready ||
                 snap.state == lsm::runtime::ProvState::Failed);
            // A Golden Gate job's record is authoritative for that
            // job: finish_goldengate_first_boot runs inside it, so
            // its provisioner snapshot (started later) must not
            // mask the job's stage/error/resume_hint.
            resp = http_response(200,
                lsm::runtime::provision_status_with_legacy(
                    !provisioner.busy() && import_active &&
                            (goldengate_job || !prov_job ||
                             import_started >= snap.started_epoch)
                        ? import_progress_json()
                        : provisioner.to_json(),
                    provision.legacy_status()));
        } else if (method == "POST" && (path == "/api/setup/begin" || path == "/api/provision/start")) {
            std::string body = extract_http_body(req);
            bool accepted =
                lsm::runtime::daemon_license_accepted(body);
            std::string err;
            lsm::runtime::FreshInstallSettings settings;
            lsm::runtime::CsrOptions csr;
            // Any account/locale field means the user chose an account:
            // parse and apply it exactly as Linux (the password is held
            // in memory by the provisioner until the offline payload is
            // written, then wiped; the body copy is destroyed below).
            // No account fields keeps the historical fixed-account setup.
            // Presence, not a non-empty value, decides (parity item
            // 205): present-but-empty fields parse and refuse as on
            // Linux instead of installing the fixed account.
            const bool has_account =
                lsm::runtime::fresh_install_account_fields_present(body);
            if (has_account &&
                !lsm::runtime::parse_fresh_install_settings_json(body, settings, err)) {
                // err set by parser
            } else if (!lsm::runtime::parse_csr_options_json(body, csr, err)) {
                settings.wipe_password();
            } else {
                // Linux contract (parity item 159): the request
                // parses first and the provisioner then refuses
                // an unaccepted license before a setup already
                // running, so the Windows-only import refusal
                // (kept, not loosened) is evaluated only here --
                // after parsing, and only once the license is
                // accepted, letting begin() answer the license
                // refusal itself otherwise. The setup-busy
                // wording is the provisioner's, through the
                // same shared gate.
                const auto gate = lsm::runtime::setup_begin_gate(
                    false, accepted && import_running());
                if (!gate.proceed) {
                    err = gate.error;
                    settings.wipe_password();
                } else {
                    const bool ok = has_account
                        ? provisioner.begin(accepted, std::move(settings), csr, err)
                        : provisioner.begin(accepted, csr, err);
                    resp = ok ? http_response(200, "{\"ok\":true}")
                              : http_response(400, err_json(err));
                }
            }
            if (resp.empty())
                resp = http_response(400, err_json(err));
            std::fill(body.begin(), body.end(), '\0');
            body.clear(); body.shrink_to_fit();
        } else if (method == "POST" && path == "/api/setup/repair") {
            // Re-runs macOS's first-boot setup for LSM (account, key, auto-login, sudo) on an
            // installed runtime. Body: "<vm> <ssh port>" (default: the
            // served VM and its vm.toml ssh_port; parity item 43 fixed
            // the VM, item 45 the port -- it used to hardcode 2222
            // even after the forward moved to a free port); another
            // VM is for testing the step on a copy. Progress: GET /api/setup/progress.
            const auto repair_req = lsm::runtime::parse_setup_repair_body(
                extract_http_body(req), current_vm);
            const std::string& vm_name = repair_req.vm;
            const int port = lsm::runtime::resolve_setup_repair_port(
                repair_req,
                repair_req.valid
                    ? read_file_text(lsm::runtime::diagnostic_vm_paths(
                                         std::filesystem::path(lsm_root),
                                         vm_name)
                                         .vm_toml.string())
                    : std::string());
            const bool safe = repair_req.valid;
            std::string err = safe ? "" : "Bad runtime name.";
            if (safe && provisioner.repair_first_boot(vm_name, port, err)) resp = http_response(200, "{\"ok\":true}");
            else resp = http_response(400, err_json(err));
        } else if (method == "GET" &&
                   lsm::runtime::daemon_ui_is_file_path(path)) {
            // Linux contract (parity item 112): one flat file of
            // the UI folder, typed by the shared extension rule;
            // ".." or "/" in the name is the Linux 400, and a
            // missing or empty file is the Linux 404 instead of
            // the unknown-route JSON or a 200 empty body. A
            // backslash or colon (separator / alternate-stream
            // syntax here, a plain filename character on Linux)
            // and a trailing dot or space (stripped by Win32)
            // name no flat file, so they take the same 404.
            const auto ui = lsm::runtime::daemon_ui_file(path);
            if (ui.bad) {
                resp = http_response(
                    lsm::runtime::kDaemonUiBadPathCode,
                    lsm::runtime::daemon_ui_bad_path_json());
            } else {
                const bool plain_name =
                    ui.name.find('\\') == std::string::npos &&
                    ui.name.find(':') == std::string::npos &&
                    (ui.name.empty() ||
                     (ui.name.back() != '.' &&
                      ui.name.back() != ' '));
                std::string data = plain_name
                    ? read_file_text(ui_dir + "\\" + ui.name)
                    : std::string();
                if (data.empty()) {
                    resp = http_response(
                        lsm::runtime::kDaemonUiNotFoundCode,
                        lsm::runtime::daemon_ui_not_found_body(
                            ui.name),
                        lsm::runtime::kDaemonUiNotFoundType);
                } else {
                    if (ui.extension == ".js" ||
                        ui.extension == ".html")
                        data = wsm_branding(data);
                    resp = http_response(200, data,
                                         ui.content_type);
                }
            }
        } else if (method == "GET" && path == "/api/apps/icon") {
            const std::string id = query_get(query, "id");
            std::string vm_name = query_get(query, "vm");
            if (vm_name.empty()) vm_name = query_get(query, "name");
            if (vm_name.empty()) vm_name = current_vm;
            // Linux contract (parity item 102): an
            // invalid VM name is the same 400 every
            // other per-VM apps route gives, not an
            // empty 404 like a missing icon.
            if (!valid_vm_name(vm_name)) {
                resp = http_response(400,
                    lsm::runtime::invalid_vm_name_json());
            } else {
                lsm::runtime::AppBundleInfo info;
                std::string png;
                if (!id.empty()) {
                    lsm::runtime::AppRegistry reg(
                        lsm::runtime::app_registry_path(lsm_root, vm_name));
                    reg.load();
                    if (reg.find(id, info)) png = icon_png_cached(lsm_root, info);
                }
                // Linux contract (parity item 174): the
                // cached <id>.png answers whenever the
                // registry route yields no PNG, an
                // unregistered id included; only a
                // missing/empty cache file (or an
                // empty/invalid id, whose fallback path
                // is empty) stays the 404.
                const std::string fallback =
                    lsm::runtime::app_icon_cache_fallback_path(
                        lsm_root, id, png.empty());
                if (!fallback.empty()) png = read_file_text(fallback);
                resp = png.empty() ? http_response(404, "", "text/plain")
                                   : http_response(200, png, "image/png");
            }
        } else if (method == "POST" && path == "/api/diagnostics/export") {
            std::string out;
            bool ok = export_diagnostics(lsm_root, current_vm, out);
            // Linux contract (parity item 125):
            // ok/path with the Linux escaping;
            // the Windows ok false is kept.
            resp = http_response(200,
                lsm::runtime::diagnostics_export_json(ok, out));
        } else if (path == "/api/health" &&
                   lsm::runtime::daemon_route_reads_with_method(path, method)) {
            // Linux contract (parity item 88): real build
            // version and platform, not hardcoded 0.1.0.
            resp = http_response(200,
                lsm::runtime::daemon_health_json(
                    lsm::kLsmVersion, "windows"));
        } else if (method == "GET" && path == "/api/guest-session/status") {
            // SSH port follows the served VM vm.toml (parity item 46).
            // Same status JSON as the Linux daemon (guest_session_policy
            // is compiled on Windows); this is what unhides the Manager
            // auto-login row. Host-only: the guest is not contacted and
            // no password path exists.
            auto rt = runtime.status();
            auto hs = lsm::runtime::guest_session_host_status(
                lsm_root,
                lsm::runtime::resolve_guest_ssh_port(
                    std::getenv("WSM_SSH_PORT"),
                    std::getenv("LSM_SSH_PORT"),
                    read_file_text(vm_dir_for(current_vm) + "\\vm.toml")));
            resp = http_response(200,
                lsm::runtime::guest_session_status_json(
                    hs,
                    // Parity item 218: the bridge is
                    // never started on Windows; the
                    // streamer watching its SSH
                    // reporter is the live signal.
                    lsm::runtime::guest_connected_answer(
                        guest_bridge.is_connected(),
                        streamer.watching()),
                    rt.pid,
                    lsm::runtime::rt_state_name(rt.state)));
        } else if (method == "POST" &&
                   (path == "/api/guest-session/enable" ||
                    path == "/api/guest-session/disable")) {
            // Deliberately no password/body handling here, as on Linux:
            // enable/disable must run interactively so sudo/account
            // prompts stay inside macOS.
            resp = http_response(409,
                err_json(lsm::runtime::guest_session_api_refusal(
                    path.find("enable") != std::string::npos)));
        } else if (method == "POST" && path == "/api/guest-session/verify") {
            // Same check as the Linux daemon: a connected guest agent
            // verifies by itself, otherwise the guest is asked over
            // non-interactive SSH (Windows OpenSSH client, BatchMode).
            // No body/password handling: nothing is read from the
            // request beyond the path.
            auto hs = lsm::runtime::guest_session_host_status(
                lsm_root,
                lsm::runtime::resolve_guest_ssh_port(
                    std::getenv("WSM_SSH_PORT"),
                    std::getenv("LSM_SSH_PORT"),
                    read_file_text(vm_dir_for(current_vm) + "\\vm.toml")));
            std::string err;
            if (lsm::runtime::guest_session_verify(
                    // Parity item 218: a watching
                    // streamer means the reporter
                    // runs in the logged-in console
                    // session, as a connected bridge
                    // does on Linux.
                    lsm::runtime::guest_connected_answer(
                        guest_bridge.is_connected(),
                        streamer.watching()),
                    hs,
                    lsm::runtime::guest_session_user_from_env(),
                    lsm::runtime::guest_session_run_capture, err)) {
                resp = http_response(200,
                                     "{\"ok\":true,\"session_ready\":true}");
            } else {
                resp = http_response(409, err_json(err));
            }
        } else if (path == "/api/share" &&
                   lsm::runtime::daemon_route_reads_with_method(path, method)) {
            // Linux contract (parity item 129):
            // enabled/mac_path/guest_url with
            // the Linux escaping; the
            // guest_url field was missing.
            resp = http_response(200,
                lsm::runtime::share_status_json(
                    share.enabled(), "~/Windows",
                    share.guest_url()));
        } else if (method == "POST" && path == "/api/share") {
            // Body "on" / "off": the Windows drives in Mac apps.
            // Parity item 244: the share-off marker is the
            // persisted setting (present = off at the next
            // daemon start), so its state is read back after
            // the remove/write and only a verified marker
            // earns the {"ok":true,...} answer; a toggle that
            // did not persist is a 500 carrying the error
            // instead of a success the next start silently
            // reverses. The config folder is created first,
            // like the Linux handler. The current session
            // still follows the request either way, so "off"
            // stops sharing now even when it cannot persist.
            bool on = extract_http_body(req).find("on") != std::string::npos;
            std::error_code rec;
            if (on) {
                std::filesystem::remove(share_off_file, rec);
            } else {
                std::filesystem::create_directories(
                    std::filesystem::path(share_off_file)
                        .parent_path(),
                    rec);
                std::ofstream f(share_off_file,
                                std::ios::trunc);
                f << "off\n";
                f.close();
            }
            std::error_code vec;
            const bool marker_present =
                std::filesystem::exists(share_off_file, vec);
            const bool persisted =
                lsm::runtime::share_toggle_persisted(
                    on, marker_present, !vec);
            share.set_enabled(on);
            streamer.set_share(share.guest_url(), on);
            resp = http_response(
                lsm::runtime::share_toggle_http_code(
                    persisted),
                lsm::runtime::share_toggle_answer_json(
                    on, persisted));
        } else if (path == "/api/vm/shared-folders" ||
                   path == "/api/vm/shared-folders/add" ||
                   path == "/api/vm/shared-folders/remove" ||
                   path == "/api/vm/shared-folders/pick") {
            // Same endpoints and JSON as the Linux daemon (shared
            // helper in shared_folders_linux.cpp). A ?name= naming
            // another VM reads/writes that VM's saved config only
            // (running/mounted false; it mounts when that VM becomes
            // this daemon's VM) -- never served into the current
            // guest. Add/remove/pick carry only a folder path or id;
            // no password is read. Saving the current VM refreshes
            // the WebDAV mappings and re-applies the ~/Linux mount.
            lsm::runtime::SharedFoldersApiContext ctx;
            ctx.root = lsm_root;
            ctx.default_vm = shared_vm;
            ctx.single_vm = true;
            ctx.vm_exists = [&](const std::string& n) {
                return std::filesystem::is_directory(
                    lsm_root + "\\runtime\\reims-ctl\\vms\\" + n);
            };
            ctx.running = [&](const std::string& n) {
                return n == shared_vm && runtime.status().pid != 0;
            };
            ctx.mounted = [&](const std::string& n) {
                if (n != shared_vm) return false;
                std::lock_guard<std::mutex> lock(shared_mu);
                return shared_applied_hash ==
                       lsm::runtime::shared_folders_serialize(
                           lsm::runtime::load_shared_folders(lsm_root, n));
            };
            ctx.pick_folder = [] {
                return pick_storage_folder(
                    L"Choose a folder to share with macOS");
            };
            ctx.on_change = [&](const std::string& n, bool running) {
                if (n != shared_vm) return;  // saved-only, not served
                {
                    std::lock_guard<std::mutex> lock(shared_mu);
                    shared_applied_hash.clear();
                }
                shared_refresh();
                if (running) shared_apply_async(true);
            };
            int code = 200;
            std::string body = lsm::runtime::shared_folders_api_response(
                ctx, method, path, query, extract_http_body(req), code);
            resp = http_response(
                code,
                body);
        } else if (path == "/api/system/storage" &&
                   lsm::runtime::daemon_route_reads_with_method(path, method)) {
            // Follow links: the runtime's disk may live on another drive than LSM itself.
            std::string where = lsm_root;
            const auto served_disk = lsm::runtime::diagnostic_vm_paths(
                std::filesystem::path(lsm_root), current_vm).disk;
            HANDLE fh = CreateFileA(served_disk.string().c_str(), 0,
                                    FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, FILE_FLAG_BACKUP_SEMANTICS, nullptr);
            if (fh != INVALID_HANDLE_VALUE) {
                char fin[MAX_PATH * 2] = {};
                DWORD fl = GetFinalPathNameByHandleA(fh, fin, sizeof(fin), FILE_NAME_NORMALIZED);
                if (fl > 6 && fl < sizeof(fin)) where = std::string(fin).substr(std::string(fin).rfind("\\?\\", 0) == 0 ? 4 : 0);
                CloseHandle(fh);
            }
            auto st = probe_storage(where);
            bool slow = st.spinning;   // a USB SSD is fine; a spinning disk is what hurts
            // Shared with Linux (parity item 128);
            // Windows keeps its drive letter and
            // real bus/spinning values.
            resp = http_response(200, lsm::runtime::system_storage_json(
                where.substr(0, 2), st.bus, st.spinning, slow));
        } else if (path == "/api/system" &&
                   lsm::runtime::daemon_route_reads_with_method(path, method)) {
            auto rep = lsm::core::probe_host_system(lsm_root);
            resp = http_response(200, lsm::core::host_report_to_json(rep));
        } else if (path == "/api/vm/status" &&
                   lsm::runtime::daemon_route_reads_with_method(path, method)) {
            // Linux contract (parity item 94): ?name=/?vm=
            // names the VM whose own status is answered
            // (the Manager asks for the selected VM);
            // no name is the served VM. An invalid name
            // is a 400, as on Linux.
            std::string name = query_get(query, "name");
            if (name.empty()) name = query_get(query, "vm");
            if (name.empty()) name = current_vm;
            if (!valid_vm_name(name)) {
                resp = http_response(400,
                                     err_json("invalid VM name"));
            } else {
                const bool current = name == current_vm;
                const bool installed =
                    vm_disks_installed_for(name);
                lsm::runtime::VmStatus vs;
                vs.vm_name = name;
                vs.current = current;
                vs.installed = installed;
                vs.vcpus = runtime_size(name).first;
                vs.ram_mb = runtime_size(name).second;
                vs.platform = "windows";
                std::string extra;
                if (current) {
                    auto st = vm.status(
                        lsm::runtime::guest_connected_answer(
                            guest_bridge.is_connected(),
                            streamer.watching()));
                    auto rt = runtime.status();
                    // Runtime state comes from the single runtime owner (reims-ctl); "ready" additionally
                    // requires the in-guest helper to be connected.
                    std::string state = lsm::runtime::rt_state_name(rt.state);
                    if (rt.state == lsm::runtime::RtState::Running && !streamer.desktop_ready()) state = "waiting_for_guest";
                    if (rt.state == lsm::runtime::RtState::Running && streamer.setup_active() && streamer.setup_needs_attention()) state = "setup_attention";
                    // Parity item 221: a served VM that
                    // is not running answers the Linux
                    // state (not_installed when its
                    // disks are not both there), not
                    // RuntimeHost's vm.toml-only
                    // "stopped".
                    state = lsm::runtime::
                        vm_status_served_state(
                            installed, rt.pid != 0,
                            state);
                    vs.state = state;
                    vs.pid = rt.pid;
                    vs.exit_code = st.last_exit_code;
                    vs.uptime_ms = st.uptime_ms;
                    vs.qmp_reachable = rt.qmp_reachable;
                    vs.guest_connected = streamer.watching();
                    vs.open_windows = streamer.window_count();
                    vs.last_error = st.last_error;
                    vs.qemu_log_tail = vm.read_qemu_log_tail(25);
                    vs.working_set_mb = rt.working_set_mb;
                    // Windows diagnostics after the Linux
                    // fields, served VM only.
                    // Windows-only fields, Linux
                    // escaping (parity item 128).
                    extra = lsm::runtime::vm_status_windows_extra_json(
                            vm_state_to_string(st.state),
                            vm_cfg.headless,
                            vm_cfg.enable_reims_vgpu,
                            compositor.gpu_adapter_name(),
                            audio.device_name());
                } else {
                    // Another VM: its own installed/running
                    // state and size, with the served-VM
                    // counters zeroed, as on Linux.
                    const bool running = vm_running(name);
                    vs.state = lsm::runtime::vm_status_state(
                        installed, running, false);
                    if (running) {
                        std::ifstream pf(vm_dir_for(name) +
                                         "\\qemu.pid");
                        long long pid = 0;
                        if (pf >> pid) vs.pid = pid;
                    }
                }
                resp = http_response(
                    200,
                    lsm::runtime::vm_status_json(vs, extra));
            }
        } else if (path == "/api/vm/log" &&
                   lsm::runtime::daemon_route_reads_with_method(path, method)) {
            // Linux contract (parity item 88): plain text,
            // last 200 lines, not a JSON wrapper.
            resp = http_response(200,
                vm.read_qemu_log_tail(
                    lsm::runtime::kDaemonVmLogTailLines),
                lsm::runtime::kDaemonPlainTextContentType);
        } else if (method == "POST" && path == "/api/vm/start") {
            ++foreground_requests;
            std::string start_err;
            uint64_t ms = 0;
            if (runtime.ensure_running(start_err, &ms)) {
                // Linux contract (parity item 89): the
                // success answer is {"ok":true} with the
                // Windows state/ms diagnostics after it.
                resp = http_response(200,
                    lsm::runtime::vm_power_success_json(
                        ",\"state\":\"" +
                        std::string(lsm::runtime::rt_state_name(
                            runtime.status().state)) +
                        "\",\"ms\":" + std::to_string(ms)));
            } else {
                // Linux contract (parity item 89): a
                // failed start is a 409 carrying the
                // error, not a 500.
                resp = http_response(
                    lsm::runtime::kVmPowerFailureHttpCode,
                    lsm::runtime::vm_power_error_json(
                        start_err,
                        "The macOS runtime didn't start."));
            }
        } else if (method == "POST" && path == "/api/vm/sleep") {
            // Pause: no CPU use, apps open again in seconds.
            // Linux contract (parity item 89): a failed
            // sleep is a 409 carrying the error, not a
            // 200 {"ok":false} with the error discarded.
            std::string e; bool ok = runtime.pause(e);
            resp = ok ? http_response(
                            200,
                            lsm::runtime::vm_power_success_json())
                      : http_response(
                            lsm::runtime::kVmPowerFailureHttpCode,
                            lsm::runtime::vm_power_error_json(
                                e, "The runtime isn't running."));
        } else if (method == "POST" && path == "/api/vm/stop") {
            // A real OS shutdown first: macOS's normal "quit apps" shutdown waits forever on an
            // unsaved-document dialog nobody can see, and then the runtime gets powered off.
            if (streamer.watching()) streamer.quick("sudo shutdown -h now", nullptr, 5000);
            std::string e; bool ok = runtime.shutdown(e);
            // Linux contract (parity item 89): success is
            // {"ok":true} (Windows state after it) and a
            // failed stop is a 409 carrying the error,
            // not a 500.
            resp = ok ? http_response(
                            200,
                            lsm::runtime::vm_power_success_json(
                                ",\"state\":\"stopped\""))
                      : http_response(
                            lsm::runtime::kVmPowerFailureHttpCode,
                            lsm::runtime::vm_power_error_json(
                                e,
                                lsm::runtime::kVmStopFailureError));
        } else if (path == "/api/settings/auto-start" &&
                   lsm::runtime::daemon_route_reads_with_method(path, method)) {
            resp = http_response(200,
                lsm::runtime::daemon_toggle_enabled_json(
                    std::filesystem::exists(auto_start_file)));
        } else if (method == "POST" && path == "/api/settings/auto-start") {
            // Linux contract (parity item 100):
            // a body containing "on" switches
            // the setting on, anything else
            // off, answered {"ok":true} --
            // "on\n" from a script is no longer
            // a bare 400 {"ok":false}. An apply
            // failure stays a 500, now carrying
            // the error.
            const bool enabled = lsm::runtime::daemon_toggle_on(
                extract_http_body(req));
            std::error_code ec;
            if (enabled) { std::filesystem::create_directories(std::filesystem::path(auto_start_file).parent_path(), ec); }
            bool ok = !ec && configure_startup(enabled);
            if (ok && enabled) {
                // Parity item 256: close and read the marker
                // back (present = on, as the GET reads it).
                std::ofstream f(auto_start_file);
                f.close();
                ok = static_cast<bool>(f) &&
                     std::filesystem::exists(auto_start_file);
            }
            else if (ok) { std::filesystem::remove(auto_start_file, ec); ok = !ec; }
            if (!ok && enabled) configure_startup(false);
            resp = ok
                ? http_response(200,
                      lsm::runtime::daemon_toggle_success_json())
                : http_response(500,
                      lsm::runtime::daemon_toggle_error_json(
                          "Could not change startup settings."));
        } else if (path == "/api/settings/ui-scale" &&
                   lsm::runtime::daemon_route_reads_with_method(path, method)) {
            // Linux contract (parity item 101):
            // {"setting":...,"scale":N} with the
            // setting escaped; the real scale
            // and the Windows DPI field stay
            // after the Linux fields.
            resp = http_response(200,
                lsm::runtime::ui_scale_setting_json(
                    ui_scale_setting(),
                    static_cast<int>(std::lround(compositor.ui_scale() * 100)),
                    ",\"windows\":" + std::to_string(static_cast<int>(std::lround(GetDpiForSystem() * 100.0 / 96)))));
        } else if (method == "POST" && path == "/api/settings/ui-scale") {
            // Linux contract (parity item 101):
            // an empty body is "auto" and a
            // script's "auto\n" is the Manager's
            // "auto", answered {"ok":true} --
            // no longer a bare 400 {"ok":false}.
            // A percent outside 50-300 stays a
            // 400, now carrying the error.
            const auto post =
                lsm::runtime::parse_ui_scale_post(
                    extract_http_body(req));
            if (post.ok) {
                if (!save_display_scale(post.is_auto
                        ? "auto"
                        : lsm::runtime::ui_scale_ratio_string(post.percent))) {
                    resp = http_response(
                        lsm::runtime::
                            display_scale_persist_http_code(false),
                        lsm::runtime::
                            display_scale_persist_error_json());
                } else {
                    apply_ui_scale();
                    resp = http_response(200,
                        lsm::runtime::ui_scale_success_json());
                }
            } else {
                resp = http_response(400,
                    lsm::runtime::ui_scale_error_json(
                        lsm::runtime::kUiScaleInvalidError));
            }
        } else if (path == "/api/settings/display-scale" &&
                   lsm::runtime::daemon_route_reads_with_method(path, method)) {
            resp = http_response(200,
                "{\"rootless_scale\":\"" + display_scale_setting() +
                "\",\"host_scale\":" + format_scale(host_dpi_scale()) +
                ",\"effective_scale\":" + format_scale(compositor.effective_scale()) +
                ",\"guest_density\":" + format_scale(compositor.guest_density()) + "}");
        } else if (method == "POST" && path == "/api/settings/display-scale") {
            // The Linux body reading (parity item 147): the
            // bare scale only. The per-VM settings form's
            // "rootless_scale=1.5" spelling belongs to
            // /api/vm/settings and is refused here, like Linux.
            const std::string scale =
                lsm::runtime::display_scale_from_body(
                    extract_http_body(req));
            if (!lsm::runtime::display_scale_valid(scale)) {
                resp = http_response(400,
                    err_json("rootless scale must be auto or 0.5-3"));
            } else if (!save_display_scale(scale)) {
                resp = http_response(
                    lsm::runtime::
                        display_scale_persist_http_code(false),
                    lsm::runtime::
                        display_scale_persist_error_json());
            } else {
                apply_ui_scale();
                resp = http_response(200,
                    "{\"ok\":true,\"rootless_scale\":\"" + scale +
                    "\",\"host_scale\":" + format_scale(host_dpi_scale()) +
                    ",\"effective_scale\":" + format_scale(compositor.effective_scale()) +
                    ",\"guest_density\":" + format_scale(compositor.guest_density()) +
                    ",\"applies\":\"immediately\"}");
            }
        } else if (path == "/api/settings/display-mode" &&
                   lsm::runtime::daemon_route_reads_with_method(path, method)) {
            resp = http_response(200, "{\"display_mode\":\"" + display_mode_setting() +
                                 "\",\"modes\":[\"window\",\"desktop\"]}");
        } else if (method == "POST" && path == "/api/settings/display-mode") {
            // The Linux body reading (parity item 146): the
            // bare mode only. The per-VM settings form's
            // "display_mode=window" spelling belongs to
            // /api/vm/settings and is refused here, like Linux.
            const std::string mode =
                lsm::runtime::display_mode_from_body(
                    extract_http_body(req));
            const std::string previous_mode =
                display_mode_setting();
            if (!lsm::runtime::display_mode_valid(mode)) {
                resp = http_response(400,
                    "{\"ok\":false,\"error\":\"display mode must be window or desktop\"}");
            } else if (std::filesystem::is_directory(
                           vm_dir_for(current_vm)) &&
                       !save_vm_setting(current_vm,
                                        "display_mode", mode)) {
                // Item 248: per-VM first,
                // checked; nothing else
                // has changed yet.
                resp = http_response(
                    lsm::runtime::
                        display_mode_persist_http_code(false),
                    lsm::runtime::
                        display_mode_persist_error_json());
            } else if (!persist_display_mode(mode)) {
                // Roll the per-VM save
                // back to the still-
                // persisted global mode so
                // the two never disagree;
                // the session was not
                // applied either.
                if (std::filesystem::is_directory(
                        vm_dir_for(current_vm))) {
                    // Parity item 253: log a
                    // failed rollback naming
                    // the VM (see vm/settings).
                    const std::string log =
                        lsm::runtime::display_mode_rollback_log(
                            current_vm, previous_mode,
                            save_vm_setting(
                                current_vm,
                                "display_mode",
                                previous_mode));
                    if (!log.empty())
                        std::cerr << "[lsmd] " << log
                                  << "\n";
                }
                resp = http_response(
                    lsm::runtime::
                        display_mode_persist_http_code(false),
                    lsm::runtime::
                        display_mode_persist_error_json());
            } else {
                const bool raised = apply_display_mode(mode, false);
                const bool running = runtime.status().pid != 0;
                // Desktop with no QEMU window to raise (started with
                // REIMS_VGPU_WINDOW=0) only takes effect at next start.
                const char* applies = !running ? "immediately"
                    : (mode == "desktop" && !raised) ? "next-start"
                    : "immediately-seamless";
                resp = http_response(200, "{\"ok\":true,\"display_mode\":\"" + mode +
                                     "\",\"rootless_visible\":" + (mode == "window" ? "true" : "false") +
                                     ",\"applies\":\"" + applies + "\"}");
            }
        } else if (path == "/api/settings/display-backend" &&
                   lsm::runtime::daemon_route_reads_with_method(path, method)) {
            // Same shape as Linux (parity item 77): the selectable
            // value is "auto", which is DirectComposition here.
            resp = http_response(200,
                std::string("{\"rootless_backend\":\"auto\""
                            ",\"active\":\"directcomposition\""
                            ",\"note\":\"") +
                lsm::runtime::display_backend_windows_note() +
                "\",\"backends\":[\"auto\",\"x11\",\"wayland\"]}");
        } else if (method == "POST" && path == "/api/settings/display-backend") {
            const auto decision =
                lsm::runtime::display_backend_windows_decision(
                    extract_http_body(req));
            if (decision.code != 200) {
                resp = http_response(
                    decision.code,
                    err_json(decision.error));
            } else {
                resp = http_response(200,
                    std::string("{\"ok\":true"
                                ",\"rootless_backend\":\"auto\""
                                ",\"active\":\"directcomposition\""
                                ",\"note\":\"") +
                    lsm::runtime::display_backend_windows_note() +
                    "\",\"applies\":\"immediately\"}");
            }
        } else if (method == "POST" && path == "/api/desktop/open") {
            // Explicit macOS Desktop press (Manager button): switch to
            // desktop mode and show/start the full desktop window.
            // Same response shape as Linux.
            auto rt = runtime.status();
            // Parity item 221: refuse before the
            // display_mode rewrite below when the
            // disks are not both there, as on Linux.
            if (rt.state == lsm::runtime::RtState::NotInstalled ||
                lsm::runtime::
                    desktop_open_refuses_not_installed(
                        vm_disks_installed_for(
                            current_vm))) {
                resp = http_response(409,
                    err_json(lsm::runtime::kDesktopOpenNotInstalledError));
            } else if (rt.pid) {
                const bool raised = apply_display_mode("desktop", true);
                save_desktop_mode_for_current_vm();
                // Parity item 165: the Manager's
                // confirmed restart_if_headless resend
                // restarts a windowless VM into the
                // desktop, as on Linux, instead of
                // answering the same 409 forever.
                const auto decision =
                    lsm::runtime::
                        desktop_open_running_decision(
                            raised,
                            lsm::runtime::
                                desktop_open_restart_requested(
                                    extract_http_body(req)));
                if (decision ==
                    lsm::runtime::
                        DesktopOpenRunningDecision::
                            AlreadyOpen) {
                    resp = http_response(200,
                        lsm::runtime::desktop_open_already_open_json(true));
                } else if (decision ==
                           lsm::runtime::
                               DesktopOpenRunningDecision::
                                   NeedsRestart) {
                    resp = http_response(409,
                        lsm::runtime::desktop_open_needs_restart_json());
                } else {
                    const auto restarted =
                        restart_current_desktop();
                    resp = http_response(restarted.first,
                                         restarted.second);
                }
            } else {
                ++foreground_requests;
                apply_display_mode("desktop", true);
                save_desktop_mode_for_current_vm();
                std::string start_err;
                uint64_t ms = 0;
                if (runtime.ensure_running(start_err, &ms)) {
                    show_runtime_windows_once();
                    resp = http_response(200,
                        lsm::runtime::desktop_open_success_json("started"));
                } else {
                    resp = http_response(409, err_json(
                        lsm::runtime::desktop_open_start_error(current_vm, start_err)));
                }
            }
        } else if (path == "/api/vms" &&
                   lsm::runtime::daemon_route_reads_with_method(path, method)) {
            resp = http_response(200, vm_list_json());
        } else if (method == "POST" && path == "/api/vm/select") {
            std::string name = query_get(query, "name");
            const std::string body = extract_http_body(req);
            if (name.empty()) name = lsm::runtime::daemon_json_string(body, "name");
            if (name.empty()) {
                auto kv = parse_kv(body);
                auto it = kv.find("name");
                if (it != kv.end()) name = it->second;
            }
            int code = 200;
            const std::string out = vm_select_json(name, code);
            resp = http_response(code,
                                 out);
        } else if (method == "GET" && path == "/api/vm/settings") {
            // Linux contract (parity item 171):
            // ?name= alone names the VM; a
            // ?vm= is not read, so it cannot
            // retarget the settings read/write
            // to another VM.
            const std::string name =
                lsm::runtime::vm_settings_query_name(
                    query, current_vm);
            int code = 200;
            const std::string out = vm_settings_json(name, code);
            resp = http_response(code, out);
        } else if (method == "POST" && path == "/api/vm/settings") {
            // Linux contract (parity item 171):
            // ?name= alone names the VM; a
            // ?vm= is not read, so it cannot
            // retarget the settings read/write
            // to another VM.
            const std::string name =
                lsm::runtime::vm_settings_query_name(
                    query, current_vm);
            int code = 200;
            const std::string out = vm_settings_post(name, extract_http_body(req), code);
            resp = http_response(code,
                                 out);
        } else if (path == "/api/settings/idle-shutdown" &&
                   lsm::runtime::daemon_route_reads_with_method(path, method)) {
            MEMORYSTATUSEX ms{}; ms.dwLength = sizeof(ms);
            GlobalMemoryStatusEx(&ms);
            resp = http_response(200,
                                 lsm::runtime::daemon_toggle_enabled_json(
                                     std::filesystem::exists(lsm_root + "\\runtime\\config\\idle-shutdown"),
                                     ",\"host_mib\":" + std::to_string(ms.ullTotalPhys >> 20)));
        } else if (method == "POST" && path == "/api/settings/idle-shutdown") {
            // Linux contract (parity item 100):
            // body containing "on" is on,
            // anything else off, {"ok":true}.
            // Parity item 246: the idle-shutdown
            // marker is the persisted setting
            // (present = on; the GET above and
            // the idle loop read it that way),
            // so its state is read back after
            // the write/remove and only a
            // verified marker earns the
            // {"ok":true} answer; a toggle that
            // did not persist is a 500 carrying
            // the error instead of a success the
            // setting silently never took. The
            // idle loop reads the marker itself,
            // so there is no in-memory state to
            // diverge from the persisted one.
            const bool enabled = lsm::runtime::daemon_toggle_on(
                extract_http_body(req));
            std::error_code iec;
            const std::string marker = lsm_root + "\\runtime\\config\\idle-shutdown";
            if (enabled) {
                std::filesystem::create_directories(lsm_root + "\\runtime\\config", iec);
                std::ofstream f(marker, std::ios::trunc);
                f << "on\n";
                f.close();
            } else std::filesystem::remove(marker, iec);
            std::error_code vec;
            const bool marker_present =
                std::filesystem::exists(marker, vec);
            const bool persisted =
                lsm::runtime::idle_shutdown_toggle_persisted(
                    enabled, marker_present, !vec);
            resp = http_response(
                lsm::runtime::idle_shutdown_toggle_http_code(
                    persisted),
                lsm::runtime::idle_shutdown_toggle_answer_json(
                    persisted));
        } else if (path == "/api/settings/resources" &&
                   lsm::runtime::daemon_route_reads_with_method(path, method)) {
            int cpus = 4; uint64_t mib = 5120;
            runtime.resources(cpus, mib);
            MEMORYSTATUSEX ms{}; ms.dwLength = sizeof(ms);
            GlobalMemoryStatusEx(&ms);
            const uint64_t host_mib = ms.ullTotalPhys >> 20;
            const int host_cpus = static_cast<int>(GetActiveProcessorCount(ALL_PROCESSOR_GROUPS));
            // Leave Windows at least 4 GB (or a third of a small PC's memory); macOS needs 4 GB.
            const uint64_t max_mib = std::max<uint64_t>(4096, std::min<uint64_t>(host_mib - std::max<uint64_t>(4096, host_mib / 3), 65536)) / 1024 * 1024;
            const int max_cpus = std::max(2, std::min(host_cpus, 16));
            resp = http_response(200, "{\"cpus\":" + std::to_string(cpus) + ",\"memory_mib\":" + std::to_string(mib) +
                                 ",\"host_cpus\":" + std::to_string(host_cpus) + ",\"host_mib\":" + std::to_string(host_mib) +
                                 ",\"max_cpus\":" + std::to_string(max_cpus) + ",\"max_mib\":" + std::to_string(max_mib) +
                                 ",\"running\":" + (runtime.status().pid ? "true" : "false") + "}");
        } else if (method == "POST" && path == "/api/settings/resources") {
            // Body: "<cpus> <memory MiB>". Checked against this PC; applied at the next start.
            std::istringstream in(extract_http_body(req));
            long long cpus = 0, mib = 0;
            in >> cpus >> mib;
            MEMORYSTATUSEX ms{}; ms.dwLength = sizeof(ms);
            GlobalMemoryStatusEx(&ms);
            const uint64_t host_mib = ms.ullTotalPhys >> 20;
            const long long host_cpus = GetActiveProcessorCount(ALL_PROCESSOR_GROUPS);
            const long long max_mib = static_cast<long long>(std::max<uint64_t>(4096, std::min<uint64_t>(host_mib - std::max<uint64_t>(4096, host_mib / 3), 65536)));
            std::string res_err;
            if (cpus < 2 || cpus > std::min<long long>(16, std::max<long long>(2, host_cpus))) res_err = "Choose between 2 and " + std::to_string(std::min<long long>(16, std::max<long long>(2, host_cpus))) + " CPU cores.";
            else if (mib < 4096 || mib > max_mib) res_err = "Choose between 4 GB and " + std::to_string(max_mib / 1024) + " GB of memory.";
            if (res_err.empty() && runtime.set_resources(static_cast<int>(cpus), static_cast<uint64_t>(mib / 256 * 256), res_err)) {
                const bool running = runtime.status().pid != 0;
                resp = http_response(200, std::string("{\"ok\":true,\"restart_needed\":") + (running ? "true" : "false") + "}");
            } else {
                resp = http_response(400, err_json(res_err));
            }
        } else if (path == "/api/update/status" &&
                   lsm::runtime::daemon_route_reads_with_method(path, method)) {
            resp = http_response(200, updater.state_json());
        } else if (method == "POST" && path == "/api/update/check") {
            updater.check_async();
            resp = http_response(200, "{\"ok\":true}");
        } else if (method == "POST" && path == "/api/update/auto") {
            // Linux contract (parity item 100):
            // body containing "on" is on,
            // anything else off, {"ok":true}.
            // Parity item 277: only a toggle
            // verified persisted earns that
            // answer; an unpersisted one is a
            // 500 carrying the error, like
            // idle-shutdown (parity item 246).
            const bool persisted = updater.set_automatic(
                lsm::runtime::daemon_toggle_on(
                    extract_http_body(req)));
            resp = http_response(
                lsm::runtime::update_auto_toggle_http_code(
                    persisted),
                lsm::runtime::update_auto_toggle_answer_json(
                    persisted));
        } else if (method == "POST" && path == "/api/update/install") {
            // The installer replaces LSM's programs only while macOS is stopped: shut it down
            // the same way Settings > Shut down does, then hand over to the installer.
            std::string upd_err;
            if (provisioner.busy() || installer.busy()) upd_err = "Wait until setup or the app installation has finished.";
            // Parity item 194: decide the refusal
            // before stopping macOS, like Linux
            // (which refuses at once and never
            // touches it). No update available or
            // an install already running is the
            // same 409, without the shutdown.
            if (upd_err.empty()) {
                const auto upd_state = updater.state();
                const auto gate = lsm::runtime::update_install_gate(
                    true, upd_state.available, upd_state.installing);
                if (!gate.proceed) upd_err = gate.error;
            }
            if (upd_err.empty() && runtime.status().pid) {
                if (streamer.watching()) streamer.quick("sudo shutdown -h now", nullptr, 5000);
                if (!runtime.shutdown(upd_err) && upd_err.empty()) upd_err = "macOS didn't shut down.";
            }
            if (upd_err.empty() && updater.install(upd_err)) resp = http_response(200, "{\"ok\":true}");
            else resp = http_response(409, err_json(upd_err));
        } else if (method == "POST" && path == "/api/vm/compact") {
            // Settings > Free up space: done the next time no Mac app is open for a few minutes.
            // The request is the served VM's own (parity item 60),
            // so selecting another VM cannot retarget it.
            // Linux contract (parity item 206,
            // shared gate): the reservation
            // still schedules a running macOS,
            // but a busy setup/import/app
            // install or a missing
            // qemu-img/disk refuses 409 instead
            // of a marker that outlives the job
            // or can never compact, and a
            // marker that cannot be written is
            // a 500, not a scheduled 200.
            const auto gate =
                lsm::runtime::vm_compact_schedule_gate(
                    provisioner.busy() ||
                        installer.busy() ||
                        import_running(),
                    std::filesystem::exists(
                        lsm_root +
                        "\\runtime\\reims-ctl\\qemu"
                        "\\current\\bin\\qemu-img.exe"),
                    std::filesystem::exists(
                        vm_dir_for(current_vm) +
                        "\\disk.qcow2"));
            if (!gate.proceed) {
                resp = http_response(gate.code,
                                     err_json(gate.error));
            } else if (!lsm::runtime::
                           vm_compact_write_marker(
                               lsm::runtime::
                                   compact_pending_path(
                                       lsm_root,
                                       current_vm))) {
                resp = http_response(
                    lsm::runtime::
                        kVmCompactWriteFailureHttpCode,
                    err_json(lsm::runtime::
                                 kVmCompactWriteError));
            } else {
                resp = http_response(
                    200,
                    "{\"ok\":true,\"scheduled\":true}");
            }
        } else if (path == "/api/vm/cmdline" &&
                   lsm::runtime::daemon_route_reads_with_method(path, method)) {
            // Linux contract (parity item 88): the raw
            // command line as plain text, not JSON.
            resp = http_response(200,
                vm.build_qemu_command(vm_cfg),
                lsm::runtime::kDaemonPlainTextContentType);
        } else if (method == "POST" && path == "/api/compositor/test-window") {
            lsm::proto::WindowDescriptor desc{};
            desc.window_id = 9001;
            desc.pid = GetCurrentProcessId();
            desc.bounds = {160, 140, 560, 340};
            desc.visible = 1;
            // Linux contract (parity item 132):
            // a test-window failure is a 409
            // carrying the error, not a 200
            // {"ok":false} with the create
            // result ignored.
            // Parity item 242: the create only
            // queues a message to the compositor
            // pump thread (Linux creates
            // synchronously, so the window exists
            // before the present). Poll the
            // actual window list for the test
            // window with the item 231 wait
            // budget instead of guessing with a
            // fixed 120 ms sleep that the pump
            // thread had created it -- that
            // answered a healthy compositor with
            // 409 "could not present test frame"
            // on a slow pump thread and
            // misreported a window that never
            // appeared as that same present
            // failure.
            const bool create_queued =
                compositor.create_or_update_window(
                    desc, "LSM Hardware Surface (RTX 3060 Ti)");
            bool window_appeared = false;
            if (create_queued) {
                for (int attempt = 0;
                     attempt < lsm::runtime::
                                   kCompositorVerifyWindowWaitAttempts;
                     ++attempt) {
                    for (const auto& win :
                         compositor.list_windows())
                        if (win.window_id == desc.window_id)
                            window_appeared = true;
                    if (window_appeared) break;
                    Sleep(lsm::runtime::
                              kCompositorVerifyWindowWaitIntervalMs);
                }
            }
            if (!create_queued || !window_appeared) {
                const auto outcome =
                    lsm::runtime::compositor_verify_outcome(
                        create_queued, window_appeared, false);
                // A create that lands after the wait
                // must not outlive the verdict; the
                // destroy queues behind it on the
                // pump thread.
                if (create_queued &&
                    !compositor.destroy_window(9001))
                    // Parity item 287: retry the
                    // cleanup destroy once; the
                    // answer is already the 409.
                    compositor.destroy_window(9001);
                resp = http_response(
                    lsm::runtime::kCompositorTestFailureHttpCode,
                    lsm::runtime::compositor_test_error_json(
                        lsm::runtime::
                            compositor_test_error_text(outcome)));
            } else {
            std::vector<uint8_t> px(560u * 340u * 4u, 255);
            for (uint32_t y = 0; y < 340; ++y) {
                for (uint32_t x = 0; x < 560; ++x) {
                    size_t i = (y * 560u + x) * 4u;
                    px[i + 0] = static_cast<uint8_t>(40 + (x * 160) / 560);
                    px[i + 1] = static_cast<uint8_t>(32 + (y * 140) / 340);
                    px[i + 2] = 28;
                    px[i + 3] = 255;
                }
            }
            bool ok = compositor.present_bgra_frame(9001, 560, 340, 560 * 4, px.data());
            const auto outcome =
                lsm::runtime::compositor_verify_outcome(
                    create_queued, window_appeared, ok);
            resp = ok ? http_response(
                            200,
                            lsm::runtime::compositor_test_success_json())
                      : http_response(
                            lsm::runtime::kCompositorTestFailureHttpCode,
                            lsm::runtime::compositor_test_error_json(
                                lsm::runtime::
                                    compositor_test_error_text(
                                        outcome)));
            }
        } else if (method == "POST" && path == "/api/compositor/close-test") {
            // Parity item 287: the destroy result
            // used to be discarded behind the
            // success bytes. Retry it once, then
            // judge it: a destroy that never
            // landed while the compositor runs is
            // the 409 failure shape, as on
            // test-window. Success bytes are
            // unchanged.
            bool destroyed =
                compositor.destroy_window(9001);
            if (!destroyed)
                destroyed =
                    compositor.destroy_window(9001);
            resp =
                lsm::runtime::
                        compositor_close_test_succeeded(
                            destroyed,
                            compositor.is_running())
                    ? http_response(
                          200,
                          lsm::runtime::
                              compositor_test_success_json())
                    : http_response(
                          lsm::runtime::
                              kCompositorTestFailureHttpCode,
                          lsm::runtime::
                              compositor_test_error_json(
                                  lsm::runtime::
                                      compositor_close_test_error_text()));
        // GET /api/provision/status is answered by
        // the setup-progress handler above (parity
        // item 97), and POST /api/provision/start by
        // the setup/begin handler, as on Linux.
        } else if (method == "POST" && path == "/api/provision/delete") {
            // Retired (parity item 44): it force-killed every QEMU
            // process on the host and deleted a hardcoded
            // lsm-default, whatever VM was selected. Linux has no
            // such endpoint; VM deletion is POST /api/vm/delete
            // (item 32 contract: named VM, confirmation, gates).
            resp = http_response(410, "{\"ok\":false,\"error\":\"Use /api/vm/delete.\"}");
        } else if (method == "GET" && path == "/api/setup/frame") {
            lsm::core::QmpUnixClient qmp(provisioner.vm_dir() + "\\qmp.sock");
            std::string ppm_path = lsm::core::resolve_lsm_root() + "\\cache\\tmp\\lsm_setup_frame.ppm";
            std::string qerr;
            std::vector<uint8_t> bmp;
            if (qmp.capture_screendump_ppm(ppm_path, qerr) && lsm::core::ppm_file_to_bmp_bytes(ppm_path, bmp)) {
                std::string body(reinterpret_cast<const char*>(bmp.data()), bmp.size());
                resp = http_response(200, body, "image/bmp");
            } else {
                resp = http_response(503, lsm::runtime::setup_frame_error_json(qerr));
            }
        } else if (method == "POST" && path == "/api/setup/click") {
            // Validated before QMP is touched (parity item 211,
            // shared parser): a malformed body used to fall
            // through atoi to a real click at 0,0, and a failed
            // click still answered 200 {"ok":false}.
            const auto click = lsm::runtime::parse_setup_click_body(
                extract_http_body(req));
            if (!click.valid) {
                resp = http_response(
                    lsm::runtime::kSetupInputInvalidHttpCode,
                    err_json(lsm::runtime::kSetupClickInvalidError));
            } else {
                lsm::core::QmpUnixClient qmp(provisioner.vm_dir() + "\\qmp.sock");
                resp = qmp.send_mouse_click(click.x, click.y, "left")
                    ? http_response(200, "{\"ok\":true}")
                    : http_response(
                          lsm::runtime::kSetupInputFailureHttpCode,
                          err_json(lsm::runtime::kSetupClickFailureError));
            }
        } else if (method == "POST" && path == "/api/setup/key") {
            // Same gate (parity item 211): the body is one QEMU
            // qcode; anything else -- including a quote or brace
            // that would break out of the QMP JSON string -- is
            // refused before QMP, and a failed key is a 409 with
            // the error instead of 200 {"ok":false}.
            const std::string qcode = lsm::runtime::parse_setup_key_body(
                extract_http_body(req));
            if (qcode.empty()) {
                resp = http_response(
                    lsm::runtime::kSetupInputInvalidHttpCode,
                    err_json(lsm::runtime::kSetupKeyInvalidError));
            } else {
                lsm::core::QmpUnixClient qmp(provisioner.vm_dir() + "\\qmp.sock");
                resp = qmp.send_key_qcode(qcode)
                    ? http_response(200, "{\"ok\":true}")
                    : http_response(
                          lsm::runtime::kSetupInputFailureHttpCode,
                          err_json(lsm::runtime::kSetupKeyFailureError));
            }
        } else if (method == "GET" && path == "/api/setup/telemetry") {
            uint64_t disk_bytes = 0;
            std::error_code ec;
            auto disk_p = lsm::runtime::diagnostic_vm_paths(
                std::filesystem::path(lsm::core::resolve_lsm_root()), current_vm).disk;
            if (std::filesystem::exists(disk_p, ec)) disk_bytes = std::filesystem::file_size(disk_p, ec);
            bool has_template = std::filesystem::exists(lsm::core::resolve_lsm_root() + "\\runtime\\templates\\macos-base.qcow2", ec);
            MEMORYSTATUSEX ms{}; ms.dwLength = sizeof(ms); GlobalMemoryStatusEx(&ms);
            std::ostringstream oss;
            oss << "{\"disk_mb\":" << (disk_bytes / (1024ULL * 1024ULL))
                << ",\"host_free_ram_mb\":" << (ms.ullAvailPhys / (1024ULL * 1024ULL))
                << ",\"has_template\":" << (has_template ? "true" : "false") << "}";
            resp = http_response(200, oss.str());
        } else if (method == "POST" && path == "/api/template/save") {
            // Template source is the served VM (parity item 44), not
            // a hardcoded lsm-default disk/NVRAM. The copy is gated
            // (parity item 209, shared gate): a running macOS, a busy
            // setup/import/app-install, a missing disk/NVRAM or a
            // legacy job already running refuses 409 before anything
            // is overwritten, and a copy that cannot start is a 409
            // with the error instead of 200 {"ok":false}. The copy
            // command itself verifies both files landed before it
            // claims the template saved (parity item 263): a failed
            // copy exits 1 naming the failure instead of printing
            // the saved line at exit 0 over a stale template.
            const auto served = lsm::runtime::diagnostic_vm_paths(
                std::filesystem::path(lsm::core::resolve_lsm_root()), current_vm);
            const auto gate = lsm::runtime::template_save_gate(
                current_vm, vm_running(current_vm),
                provisioner.busy() || installer.busy() ||
                    import_running(),
                std::filesystem::exists(served.disk),
                std::filesystem::exists(served.ovmf_vars),
                provision.legacy_status().running);
            if (!gate.proceed) {
                resp = http_response(gate.code, err_json(gate.error));
            } else {
                const std::string template_dir =
                    lsm::core::resolve_lsm_root() + "\\runtime\\templates";
                std::error_code ec;
                std::filesystem::create_directories(template_dir, ec);
                const std::string cmd = lsm::runtime::template_save_command(
                    served.disk.string(), served.ovmf_vars.string(),
                    template_dir);
                const bool ok = !ec && provision.start_command(
                    cmd, "Saving reusable macOS runtime template from " +
                             current_vm + " to " + template_dir + "...");
                resp = ok ? http_response(200, "{\"ok\":true}")
                          : http_response(
                                lsm::runtime::kTemplateSaveRefusalHttpCode,
                                err_json(lsm::runtime::kTemplateSaveStartError));
            }
        } else if (method == "POST" && path == "/api/provision/stop") {
            // Only the legacy job can be
            // stopped here (parity item
            // 213, shared decision): a real
            // setup/import/app-install
            // still running is a 409 naming
            // it instead of a 200 claiming
            // everything stopped, and a
            // cancel that fails is a 409
            // with the error. Nothing
            // running stays the idempotent
            // 200 {"ok":true}.
            const auto decision =
                lsm::runtime::provision_stop_decision(
                    provision.legacy_status().running,
                    provisioner.busy(), import_running(),
                    installer.busy());
            if (decision.cancel_legacy &&
                !provision.cancel()) {
                resp = http_response(
                    lsm::runtime::
                        kProvisionStopRefusalHttpCode,
                    err_json(lsm::runtime::
                                 kProvisionStopCancelError));
            } else if (decision.code != 200) {
                resp = http_response(
                    decision.code,
                    err_json(decision.error));
            } else {
                resp = http_response(200, "{\"ok\":true}");
            }
        } else if (method == "POST" && path == "/api/provision/deploy-agent") {
            // Retired (parity item 45): unused legacy route with no
            // Linux counterpart and no Manager caller. It built a
            // PowerShell command line from the raw request body,
            // defaulted the guest user to "user" at fixed port
            // 2222, and its payload path existed only in a source
            // checkout. Guest-agent deployment is the item 30
            // `lsm guest-agent install` route (SSH or agent ISO).
            resp = http_response(
                410,
                std::string("{\"ok\":false,\"error\":\"") +
                    lsm::runtime::kDeployAgentRetiredError + "\"}");
        } else if (method == "POST" && path == "/api/fs/open") {
            // Finder at the Windows drives inside macOS (~/Windows/C, ~/Windows/D ...).
            // The outcome is decided before the answer (parity item 224,
            // shared fs_open_answer): the guest-watcher wait and the reveal
            // run in this request, so a watcher that never comes up and a
            // failed reveal are 409s naming the reason instead of a 200
            // {"ok":true} whose detached thread silently discarded the
            // request after 60 s. The share gate, the start refusal and
            // the success answer are unchanged.
            std::string start_err;
            lsm::runtime::FsOpenOutcome outcome;
            if (!share.enabled()) {
                outcome = lsm::runtime::FsOpenOutcome::ShareOff;
            } else if (!runtime.ensure_running(start_err)) {
                outcome = lsm::runtime::FsOpenOutcome::StartFailed;
            } else {
                for (int i = 0;
                     i < lsm::runtime::kFsOpenGuestWaitSeconds &&
                     !streamer.watching();
                     ++i)
                    Sleep(1000);
                if (!streamer.watching())
                    outcome =
                        lsm::runtime::FsOpenOutcome::GuestNotReady;
                else
                    outcome = streamer.reveal_windows_drives()
                        ? lsm::runtime::FsOpenOutcome::Opened
                        : lsm::runtime::FsOpenOutcome::RevealFailed;
            }
            const auto answer = lsm::runtime::fs_open_answer(outcome);
            resp = answer.code == 200
                ? http_response(200, "{\"ok\":true}")
                : http_response(answer.code,
                                err_json(answer.error ? answer.error
                                                      : start_err));
        } else if (method == "POST" && path == "/api/dialog/pick-app") {
            std::string picked = pick_macos_file_dialog();
            if (picked.empty()) {
                // Linux contract (parity item 102):
                // the cancelled answer carries its
                // error, with Windows picker wording.
                resp = http_response(200,
                    lsm::runtime::picker_cancelled_json(
                        lsm::runtime::kAppPickerCancelledErrorWindows));
            } else {
                // Linux contract (parity item 125):
                // ok/path with the Linux escaping.
                resp = http_response(200,
                    lsm::runtime::pick_app_json(picked));
            }
        } else if (method == "GET" && path == "/api/apps") {
            // Per-VM library, like Linux: ?vm= names the library;
            // the Manager's VM picker relies on this to show that
            // VM's cached apps, not the current VM's.
            std::string vm_name = query_get(query, "vm");
            if (vm_name.empty()) vm_name = query_get(query, "name");
            if (vm_name.empty()) vm_name = current_vm;
            if (!valid_vm_name(vm_name)) {
                resp = http_response(400,
                    "{\"ok\":false,\"error\":\"invalid VM name\"}");
            } else if (vm_name == current_vm) {
                apps.load();
                resp = http_response(200, apps.to_json());
            } else {
                lsm::runtime::AppRegistry reg(
                    lsm::runtime::app_registry_path(lsm_root, vm_name));
                reg.load();
                resp = http_response(200, reg.to_json());
            }
        } else if (method == "GET" && path == "/api/apps/status") {
            // Same status JSON as the Linux daemon; this is what the
            // Manager Refresh row reads, over the ?vm= per-VM
            // library (current:false for another VM).
            int code = 200;
            std::string body = lsm::runtime::apps_library_status_response(
                lsm_root, query, current_vm,
                streamer.watching(), code);
            resp = http_response(code, body);
        } else if (method == "POST" && path == "/api/apps/sync-guest") {
            // Manager Refresh apps: same endpoint and JSON as Linux,
            // driving the sync core the Windows `lsm apps-sync` CLI
            // already uses (ssh.exe/scp.exe, tar.exe icons, no
            // shortcuts). SSH route: per-VM guest-ssh-<vm>.conf first
            // (backfilled from fresh-install-<vm>.state like Linux,
            // parity item 68), then WSM_GUEST_SSH_TARGET/
            // WSM_GUEST_SSH_KEY (LSM_* aliases). No request body is
            // read, so no password can be
            // accepted here. apps_mu/api_mutex are already held for
            // this request, as the Linux daemon holds its lock across
            // the sync.
            int code = 200;
            std::string body = lsm::runtime::apps_sync_guest_response(
                lsm_root, query, current_vm,
                streamer.watching(),
                [](lsm::runtime::AppRegistry& reg, int port,
                   const std::string& target, const std::string& key,
                   int& synced, std::string& err) {
                    return lsm::runtime::sync_guest_apps(reg, port, target,
                                                         key, synced, err);
                },
                code);
            apps.load();  // a current-VM sync rewrote its library file
            resp = http_response(code, body);
        } else if (method == "POST" && path == "/api/apps/shortcut") {
            // Explicit per-app request from the Manager context menu:
            // the only route that places a macOS app shortcut on the
            // Windows Start menu + Desktop (same contract as Linux).
            std::string vm_name = query_get(query, "vm");
            if (vm_name.empty()) vm_name = query_get(query, "name");
            if (vm_name.empty()) vm_name = current_vm;
            // Linux contract (parity item 140): the
            // body is the app id literally, nothing
            // trimmed, as on the remove/launch routes.
            std::string app_id = lsm::runtime::apps_body_app_id(
                extract_http_body(req));
            if (!valid_vm_name(vm_name)) {
                resp = http_response(400,
                    lsm::runtime::apps_invalid_vm_name_json());
            } else if (vm_name != current_vm) {
                resp = http_response(409,
                    "{\"ok\":false,\"error\":\"Windows app shortcuts launch through the "
                    "current VM; select this VM, restart WSM, then create the "
                    "shortcut.\"}");
            } else {
                // VM-scoped naming (item 20): "App (VM).lnk" launching
                // via lsmlaunch --vm, like Linux's per-VM .desktop
                // file, so the same app in two VMs never collides.
                // Clicking it while another VM is served answers the
                // explicit restart_required 409 (launch endpoint).
                apps.load();
                lsm::runtime::AppBundleInfo info;
                if (!apps.find(app_id, info)) {
                    resp = http_response(404,
                        lsm::runtime::apps_shortcut_not_registered_json(
                            vm_name));
                } else {
                    std::string ico = lsm::runtime::app_icon_cache_path(lsm_root, info.id, ".ico");
                    // Parity item 201: as the CLI -- a stale
                    // .ico is rebuilt from the current
                    // icon_path.
                    // Parity item 233: a conversion that
                    // fails with no usable .ico left is a
                    // named 500 before any shortcut is
                    // created, instead of a 200 over an
                    // iconless shortcut; no source icon
                    // keeps the Linux iconless shortcut.
                    const bool refresh =
                        lsm::runtime::app_icon_cache_refresh_needed(ico, info.icon_path);
                    const bool converted = !refresh ||
                        lsm::runtime::convert_icns_to_ico(info.icon_path, ico);
                    if (!std::filesystem::exists(ico)) ico.clear();
                    std::string lnk;
                    if (lsm::runtime::app_icon_shortcut_icon(
                            refresh, converted,
                            lsm::runtime::app_icon_cache_usable(ico)) ==
                        lsm::runtime::AppIconShortcutIcon::ConversionFailed) {
                        resp = http_response(500,
                            lsm::runtime::apps_shortcut_icon_failed_json());
                    } else if (!lsm::runtime::create_app_desktop_shortcut(
                            info.name, info.id, ico, lnk, vm_name)) {
                        resp = http_response(500,
                            lsm::runtime::apps_shortcut_create_failed_json());
                    } else {
                        resp = http_response(200,
                            lsm::runtime::apps_shortcut_created_json(
                                lnk, vm_name));
                    }
                }
            }
        } else if (method == "POST" && path == "/api/apps/launch") {
            {
                std::string vm_name = query_get(query, "vm");
                if (vm_name.empty()) vm_name = query_get(query, "name");
                // Linux contract (parity item 130): an
                // invalid VM name is the 400 every per-VM
                // apps route gives, decided before the
                // other-VM restart_required 409 below --
                // not a restart into a VM that cannot
                // exist. An unnamed launch is the served
                // VM, as on Linux.
                const auto gate = lsm::runtime::app_launch_vm_gate(
                    vm_name.empty() || valid_vm_name(vm_name),
                    vm_name.empty() || vm_name == current_vm);
                if (gate ==
                    lsm::runtime::AppLaunchVmGate::InvalidVmName) {
                    resp = http_response(
                        lsm::runtime::kAppLaunchInvalidVmHttpCode,
                        lsm::runtime::app_launch_invalid_vm_json());
                    send_all_response(client, resp);
                    closesocket(client);
                    continue;
                }
                if (gate ==
                    lsm::runtime::AppLaunchVmGate::RestartRequired) {
                    resp = http_response(409,
                        "{\"ok\":false,\"restart_required\":true,\"error\":\"Select "
                        "this VM and restart WSM first; the Windows daemon serves "
                        "one VM at a time for launch/install.\"}");
                    send_all_response(client, resp);
                    closesocket(client);
                    continue;
                }
            }
            ++foreground_requests;
            std::string app_id = extract_http_body(req);
            lsm::runtime::AppBundleInfo info;
            if (!apps.find(app_id, info)) {
                // Linux contract (parity item 87): an
                // unregistered app is a 409 naming the VM
                // and the Refresh-apps remedy.
                resp = http_response(409,
                    lsm::runtime::app_launch_error_json(
                        lsm::runtime::app_launch_not_registered_error(
                            current_vm, app_id)));
            } else if (runtime.status().state ==
                           lsm::runtime::RtState::NotInstalled ||
                       lsm::runtime::
                           app_launch_refuses_not_installed(
                               runtime.status().pid != 0,
                               vm_disks_installed_for(
                                   current_vm))) {
                // Linux contract (parity item 195): a
                // launch before macOS is installed is
                // the 409 naming the app, not a queued
                // 200 behind a macOS that cannot start.
                resp = http_response(
                    lsm::runtime::kAppLaunchStartFailureHttpCode,
                    lsm::runtime::app_launch_error_json(
                        lsm::runtime::app_launch_not_installed_error(
                            info.name)));
            } else {
                std::string start_err;
                // Opens the app inside the runtime; its windows then appear on the Windows desktop.
                // A paused runtime resumes instantly; a cold one boots, and the open is retried
                // in the background so this request returns at once.
                auto t0 = GetTickCount64();
                const bool was_running = runtime.status().state == lsm::runtime::RtState::Running;
                if (!runtime.ensure_running(start_err)) {
                    // Linux contract (parity item 195):
                    // a macOS that could not start is
                    // the 409 naming the app and the
                    // start failure; the streamer is
                    // not kicked and no launch is
                    // queued behind it.
                    resp = http_response(
                        lsm::runtime::kAppLaunchStartFailureHttpCode,
                        lsm::runtime::app_launch_error_json(
                            lsm::runtime::app_launch_start_error(
                                info.name,
                                start_err.empty()
                                    ? "The macOS runtime didn't start."
                                    : start_err)));
                } else {
                    // Reconnect the window watcher only after a resume/boot. Doing it on every launch
                    // dropped and re-created every open window (flicker) and slowed the launch.
                    if (!was_running || !streamer.watching()) streamer.kick();
                    std::string launch_err;
                    bool sent = streamer.launch_app(info.id, launch_err);
                    if (!sent) {
                        std::string id = info.id;
                        std::thread([&streamer, id] {
                            std::string e;
                            for (int i = 0; i < 60 && !streamer.launch_app(id, e); ++i) Sleep(3000);
                        }).detach();
                    }
                    // Linux contract (parity item 87): the answer
                    // names its VM, and a launch queued behind a
                    // starting macOS carries the starting hint
                    // the Manager toasts. Xcode with the default
                    // 5 GB: macOS runs out of memory while it
                    // indexes or builds and Xcode quits, so a
                    // dispatched Xcode launch keeps pointing at
                    // Settings > Resources.
                    int cpus = 4; uint64_t mib = 5120;
                    runtime.resources(cpus, mib);
                    const std::string hint = lsm::runtime::app_launch_hint(
                        sent, info.id, info.name, mib);
                    resp = http_response(200,
                        lsm::runtime::app_launch_success_json(
                            current_vm, hint,
                            std::string(",\"dispatched\":") +
                                (sent ? "true" : "false") +
                                ",\"ms\":" +
                                std::to_string(GetTickCount64() - t0) +
                                ",\"runtime_state\":\"" +
                                std::string(lsm::runtime::rt_state_name(
                                    runtime.status().state)) +
                                "\""));
                }
            }
        } else if (method == "POST" && path == "/api/apps/remove") {
            std::string vm_name = query_get(query, "vm");
            if (vm_name.empty()) vm_name = query_get(query, "name");
            if (vm_name.empty()) vm_name = current_vm;
            // Shared with Linux (parity item 140);
            // the body is the app id literally.
            std::string app_id = lsm::runtime::apps_body_app_id(
                extract_http_body(req));
            if (!valid_vm_name(vm_name)) {
                resp = http_response(400,
                    lsm::runtime::apps_invalid_vm_name_json());
            } else {
                const bool is_current = vm_name == current_vm;
                lsm::runtime::AppRegistry other_reg(
                    lsm::runtime::app_registry_path(lsm_root, vm_name));
                lsm::runtime::AppRegistry& reg = is_current ? apps : other_reg;
                if (is_current) apps.load(); else other_reg.load();
                lsm::runtime::AppBundleInfo gone;
                const bool found = reg.find(app_id, gone);
                const bool listed_in_other_vm =
                    found &&
                    app_listed_in_other_vm(lsm_root, vm_name, gone.id);
                // Linux order (parity item 220): the registry
                // entry goes first, and the shortcuts, guest
                // bundle and cached icon only follow a
                // successful removal. A failed registry save
                // leaves the app exactly as it was instead of
                // answering ok:false over a destroyed bundle.
                const bool removed = reg.remove_app(app_id);
                const auto cleanup =
                    lsm::runtime::apps_remove_cleanup(
                        removed, found, is_current,
                        found &&
                            lsm::runtime::
                                apps_remove_guest_bundle_removable(
                                    gone.id, gone.bundle_path),
                        // Shared by bundle id across VMs
                        // (parity item 58): another VM's
                        // shortcut keeps its icon.
                        lsm::runtime::app_icon_cache_removable(
                            listed_in_other_vm));
                if (cleanup.shortcuts) {
                    lsm::runtime::remove_app_shortcuts(
                        gone.name, gone.id, vm_name,
                        !listed_in_other_vm);
                }
                // Remove the app from the runtime too (only
                // bundles WSM installed in /Applications).
                // Apps that ship with macOS (Safari, …) are
                // only taken off the library.
                if (cleanup.guest_bundle) {
                    std::string b = gone.bundle_path;
                    std::thread([&streamer, b] {
                        streamer.quick("pkill -f '" + b + "/Contents/MacOS/'; sudo rm -rf '" + b + "'", nullptr, 60000);
                    }).detach();
                }
                if (cleanup.icon_cache) {
                    // Parity item 258: verify the
                    // cached icons are gone; a
                    // leftover stale icon could
                    // outlive the removed app.
                    bool cleared = true;
                    for (const char* ext :
                         {".ico", ".png"}) {
                        const std::string icon =
                            lsm::runtime::
                                app_icon_cache_path(
                                    lsm_root, gone.id,
                                    ext);
                        std::error_code rec;
                        std::filesystem::remove(icon,
                                                rec);
                        std::error_code xec;
                        cleared =
                            cleared &&
                            !std::filesystem::exists(
                                icon, xec) &&
                            !xec;
                    }
                    const std::string icon_log =
                        lsm::runtime::
                            app_icon_cache_clear_log(
                                cleared);
                    if (!icon_log.empty())
                        std::cerr << "[lsmd] "
                                  << icon_log << "\n";
                }
                // Taken off on purpose: the app scan/sync mustn't bring
                // it back in that VM (Apple's apps stay in macOS;
                // others until their removal there has finished).
                if (cleanup.record_hidden) {
                    // Parity item 258: the append
                    // closes and reads back; a
                    // record that never landed
                    // let the app scan bring the
                    // removed app back.
                    const std::string hidden =
                        lsm::runtime::hidden_apps_path(
                            lsm_root, vm_name);
                    bool persisted = false;
                    {
                        std::ofstream f(
                            hidden,
                            std::ios::binary |
                                std::ios::app);
                        f << app_id << "\n";
                        f.close();
                        persisted =
                            static_cast<bool>(f);
                    }
                    if (persisted) {
                        std::ifstream back(
                            hidden, std::ios::binary);
                        std::string line;
                        persisted = false;
                        while (std::getline(back, line)) {
                            while (!line.empty() &&
                                   (line.back() == '\r' ||
                                    line.back() == ' '))
                                line.pop_back();
                            if (line == app_id)
                                persisted = true;
                        }
                    }
                    const std::string hidden_log =
                        lsm::runtime::
                            hidden_apps_record_log(
                                vm_name, persisted);
                    if (!hidden_log.empty())
                        std::cerr << "[lsmd] "
                                  << hidden_log
                                  << "\n";
                }
                resp = http_response(200,
                    lsm::runtime::apps_remove_json(removed, vm_name));
            }
        } else if (method == "POST" &&
                   lsm::runtime::app_install_endpoint(path) &&
                   !lsm::runtime::app_install_endpoint_builtin(path)) {
            // install and import are the same job, as on
            // Linux (parity item 91): the start answer
            // carries the job and vm_name, progress is on
            // /api/apps/install/status, and an invalid VM
            // name is a 400 before the empty-body 400.
            {
                std::string vm_name = query_get(query, "vm");
                if (vm_name.empty()) vm_name = query_get(query, "name");
                if (!vm_name.empty() && !valid_vm_name(vm_name)) {
                    resp = http_response(400,
                        lsm::runtime::app_install_invalid_vm_json());
                    send_all_response(client, resp);
                    closesocket(client);
                    continue;
                }
                if (!vm_name.empty() && vm_name != current_vm) {
                    resp = http_response(409,
                        "{\"ok\":false,\"restart_required\":true,\"error\":\"Select "
                        "this VM and restart WSM first; the Windows daemon serves "
                        "one VM at a time for launch/install.\"}");
                    send_all_response(client, resp);
                    closesocket(client);
                    continue;
                }
            }
            // Linux contract (parity item 163):
            // the body is the path literally,
            // trailing newline/spaces/quotes
            // included, not trimmed into a
            // different file.
            const std::string file =
                lsm::runtime::app_install_body_path(
                    extract_http_body(req));
            if (lsm::runtime::app_install_body_missing(file)) {
                // Linux contract (parity item 86): an empty
                // body is a 400, not a job that then fails.
                resp = http_response(400,
                    lsm::runtime::app_install_path_required_json());
                send_all_response(client, resp);
                closesocket(client);
                continue;
            }
            uint64_t job = installer.start(file, true);
            resp = http_response(job ? 200 : 409,
                                 job ? lsm::runtime::app_install_start_json(job, current_vm)
                                     : std::string("{\"ok\":false,\"error\":\"Another app is being installed. Try again when it finishes.\"}"));
        } else if (method == "POST" && path == "/api/apps/add-builtin") {
            {
                std::string vm_name = query_get(query, "vm");
                if (vm_name.empty()) vm_name = query_get(query, "name");
                if (!vm_name.empty() && !valid_vm_name(vm_name)) {
                    resp = http_response(400,
                        lsm::runtime::app_install_invalid_vm_json());
                    send_all_response(client, resp);
                    closesocket(client);
                    continue;
                }
                if (!vm_name.empty() && vm_name != current_vm) {
                    resp = http_response(409,
                        "{\"ok\":false,\"restart_required\":true,\"error\":\"Select "
                        "this VM and restart WSM first; the Windows daemon serves "
                        "one VM at a time for launch/install.\"}");
                    send_all_response(client, resp);
                    closesocket(client);
                    continue;
                }
            }
            // Body: path of an app that ships with macOS, e.g. /Applications/Safari.app.
            // Linux contract (parity item 163):
            // the body is the guest path
            // literally; a trailing newline
            // names no vetted guest path
            // instead of being trimmed off.
            const std::string app =
                lsm::runtime::app_install_body_path(
                    extract_http_body(req));
            if (lsm::runtime::app_install_body_missing(app)) {
                resp = http_response(400,
                    lsm::runtime::app_install_path_required_json());
                send_all_response(client, resp);
                closesocket(client);
                continue;
            }
            // Parity item 212: an invalid guest path is a 400
            // naming the path problem, not the busy 409; only a
            // vetted path refused by a running job is busy.
            const lsm::runtime::AppBuiltinStartResult started =
                installer.start_builtin(app, true);
            resp = http_response(
                lsm::runtime::app_builtin_start_http_code(started.outcome),
                started.outcome == lsm::runtime::AppBuiltinStart::Started
                    ? lsm::runtime::app_install_start_json(started.job, current_vm)
                    : std::string(started.outcome ==
                                          lsm::runtime::AppBuiltinStart::InvalidPath
                                      ? lsm::runtime::app_builtin_invalid_path_json()
                                      : lsm::runtime::app_builtin_busy_json()));
        } else if (path == "/api/apps/install/status" &&
                   lsm::runtime::daemon_route_reads_with_method(path, method)) {
            resp = http_response(200, installer.status_json());
        } else if (method == "GET" &&
                   lsm::runtime::runtime_command_endpoint(path)) {
            // Linux contract (parity item 114):
            // the same endpoint spellings,
            // arguments and answer bytes,
            // including the Linux escaping, so
            // CRLF/tabbed runtime output reads
            // back as printed; the GET
            // requirement, VM-name validation
            // and WSM remedy stay.
            const std::string sub =
                lsm::runtime::runtime_command_sub(path);
            std::string vm = query_get(query, "vm");
            if (vm.empty()) vm = current_vm;
            if (!valid_vm_name(vm)) {
                resp = http_response(400, err_json("invalid VM name"));
            } else {
                const std::string args =
                    lsm::runtime::runtime_command_args(sub, vm);
                std::string out;
                const int rc = provisioner.reims(args, &out);
                if (rc == 127) {
                    resp = http_response(409, err_json(
                        lsm::runtime::
                            kRuntimeCommandNotInstalledErrorWindows));
                } else {
                    resp = http_response(200,
                        lsm::runtime::runtime_command_json(rc, out));
                }
            }
        } else if (method == "POST" && path == "/api/stream/input-test") {
            const std::string body = extract_http_body(req);
            auto geti = [&](const char* k) -> long long {
                const std::string pat = std::string("\"") + k + "\":";
                auto pos = body.find(pat);
                if (pos == std::string::npos) return 0;
                return std::strtoll(body.c_str() + pos + pat.size(), nullptr, 10);
            };
            // Linux contract (parity item 136):
            // the action is read literally
            // (first "\"action\":\"", up to
            // the next quote), not with the
            // general JSON string reader.
            const std::string action =
                lsm::runtime::stream_input_test_action(body);
            if (action == "text") {
                const std::string text = lsm::runtime::daemon_json_string(body, "text");
                if (text.empty()) {
                    resp = http_response(400,
                        err_json("text action needs a text field"));
                } else if (!streamer.watching()) {
                    resp = http_response(409, err_json(
                        "input-test failed: guest not connected"));
                } else if (lsm::runtime::
                               clipboard_text_too_large(
                                   text.size())) {
                    // Parity item 293: oversized text
                    // never reaches the guest clipboard
                    // (set_guest_clipboard drops it), so
                    // answer 409 instead of claiming
                    // success for a text that was not
                    // delivered. Success bytes unchanged.
                    resp = http_response(409, err_json(
                        "input-test failed: text too large "
                        "for the guest clipboard"));
                } else {
                    streamer.set_guest_clipboard(text);
                    resp = http_response(200,
                        "{\"ok\":true,\"action\":\"text\",\"via\":\"clipboard\"}");
                }
            } else {
                const bool ok = compositor.inject_input_for_test(
                    static_cast<uint64_t>(geti("window_id")), action,
                    static_cast<int>(geti("x")), static_cast<int>(geti("y")),
                    static_cast<int>(geti("arg")));
                resp = ok
                    ? http_response(200,
                          lsm::runtime::stream_input_test_json(action))
                    : http_response(409, err_json(
                          "input-test failed: unknown window or action '" + action + "'"));
            }
        } else if (path == "/api/stream/status" &&
                   lsm::runtime::daemon_route_reads_with_method(path, method)) {
            // Linux contract (parity item 93): the
            // same stream-status fields as Linux
            // (guest_connected, display_mode,
            // rootless_visible, backend/scale,
            // agent_version, presented totals/fps,
            // guest-bridge and guest-agent counters,
            // physical_input, monitors) instead of
            // only the Windows streamer shape, which
            // stays after the Linux fields. The
            // presented total is the streamer's (the
            // Windows compositor does not count
            // presents itself).
            static uint64_t prev_presented = 0;
            static double prev_at_secs = 0;
            const uint64_t presented =
                streamer.frames_presented();
            const double now_secs =
                std::chrono::duration<double>(
                    std::chrono::steady_clock::now()
                        .time_since_epoch())
                    .count();
            lsm::runtime::StreamStatus st;
            // Parity item 218: guest_connected
            // follows the live streamer, not the
            // never-started bridge (agent_version
            // and the bridge counters below stay
            // the bridge's: empty/0 on Windows).
            st.guest_connected =
                lsm::runtime::guest_connected_answer(
                    guest_bridge.is_connected(),
                    streamer.watching());
            st.compositor_running =
                compositor.is_running();
            st.display_mode = display_mode_setting();
            st.rootless_visible =
                compositor.windows_visible();
            st.rootless_backend = "auto";
            st.rootless_backend_active =
                "directcomposition";
            st.rootless_backend_note =
                "Windows WindowMode uses "
                "DirectComposition; x11/wayland "
                "backends are Linux-only.";
            st.rootless_scale = rootless_scale_string();
            st.host_scale = host_dpi_scale();
            st.effective_scale =
                compositor.effective_scale();
            st.guest_density =
                compositor.guest_density();
            st.agent_version =
                guest_bridge.agent_version();
            st.presented_total = presented;
            st.present_rejected_total =
                compositor.present_rejected_total();
            st.presented_fps =
                lsm::runtime::stream_presented_fps(
                    prev_presented, prev_at_secs,
                    presented, now_secs);
            st.ime_active = compositor.ime_active();
            st.frames_received =
                guest_bridge.frames_received();
            st.events_sent = guest_bridge.events_sent();
            st.wl_buffer_busy_drops_total =
                compositor.wl_buffer_busy_drops_total();
            st.guest_stream_complete =
                guest_bridge.guest_stream_complete();
            st.guest_win_complete =
                guest_bridge.guest_win_complete();
            st.guest_coalesced =
                guest_bridge.guest_coalesced();
            st.guest_frames_sent =
                guest_bridge.guest_frames_sent();
            st.guest_dirty_rect_seen =
                guest_bridge.guest_dirty_rect_seen();
            st.guest_dirty_rect_full =
                guest_bridge.guest_dirty_rect_full();
            st.guest_dirty_rect_used =
                guest_bridge.guest_dirty_rect_used();
            st.guest_dirty_rect_rows =
                guest_bridge.guest_dirty_rect_rows();
            st.guest_dirty_rect_frame_rows =
                guest_bridge
                    .guest_dirty_rect_frame_rows();
            {
                const auto in =
                    compositor.physical_input_stats();
                auto& pi = st.physical_input;
                pi.wl_pointer_enter =
                    in.wl_pointer_enter;
                pi.wl_pointer_leave =
                    in.wl_pointer_leave;
                pi.wl_pointer_motion =
                    in.wl_pointer_motion;
                pi.wl_pointer_button =
                    in.wl_pointer_button;
                pi.wl_pointer_axis = in.wl_pointer_axis;
                pi.wl_keyboard_enter =
                    in.wl_keyboard_enter;
                pi.wl_keyboard_leave =
                    in.wl_keyboard_leave;
                pi.wl_keyboard_key = in.wl_keyboard_key;
                pi.wl_keyboard_modifiers =
                    in.wl_keyboard_modifiers;
                pi.wl_seat_capabilities_events =
                    in.wl_seat_capabilities_events;
                pi.wl_seat_capabilities =
                    in.wl_seat_capabilities;
                pi.wl_pointer_bound =
                    in.wl_pointer_bound;
                pi.wl_keyboard_bound =
                    in.wl_keyboard_bound;
                pi.wl_button_forwarded =
                    in.wl_button_forwarded;
                pi.wl_button_consumed_traffic_light =
                    in.wl_button_consumed_traffic_light;
                pi.wl_button_consumed_move_resize =
                    in.wl_button_consumed_move_resize;
                pi.wl_button_dropped_no_window =
                    in.wl_button_dropped_no_window;
                pi.wl_button_release_swallowed =
                    in.wl_button_release_swallowed;
                pi.wl_key_forwarded =
                    in.wl_key_forwarded;
                pi.wl_key_dropped_no_window =
                    in.wl_key_dropped_no_window;
                pi.wl_key_dropped_preedit =
                    in.wl_key_dropped_preedit;
                pi.wl_key_dropped_unmapped =
                    in.wl_key_dropped_unmapped;
                pi.wl_key_release_swallowed =
                    in.wl_key_release_swallowed;
                pi.wl_text_commit_forwarded =
                    in.wl_text_commit_forwarded;
                pi.wl_leave_stale_ignored =
                    in.wl_leave_stale_ignored;
                pi.x11_button = in.x11_button;
                pi.x11_key = in.x11_key;
                pi.x11_motion = in.x11_motion;
                pi.x11_focus_in = in.x11_focus_in;
                pi.x11_focus_out = in.x11_focus_out;
                pi.x11_button_forwarded =
                    in.x11_button_forwarded;
                pi.x11_key_forwarded =
                    in.x11_key_forwarded;
                pi.x11_button_consumed_traffic_light =
                    in.x11_button_consumed_traffic_light;
                pi.x11_button_release_swallowed =
                    in.x11_button_release_swallowed;
                pi.x11_key_dropped_unmapped =
                    in.x11_key_dropped_unmapped;
                pi.x11_text_commit_forwarded =
                    in.x11_text_commit_forwarded;
                pi.wl_pointer_window =
                    in.wl_pointer_window;
                pi.wl_keyboard_window =
                    in.wl_keyboard_window;
                pi.ime_preedit_active =
                    in.ime_preedit_active;
                pi.last_unix_ms = in.last_unix_ms;
                pi.last_kind = in.last_kind;
                pi.last_window_id = in.last_window_id;
            }
            {
                const int screen_w =
                    GetSystemMetrics(SM_CXSCREEN);
                const int screen_h =
                    GetSystemMetrics(SM_CYSCREEN);
                if (screen_w > 0 && screen_h > 0) {
                    lsm::runtime::StreamMonitor m;
                    m.name = "primary";
                    m.width = screen_w;
                    m.height = screen_h;
                    m.scale = host_dpi_scale();
                    m.dpi = GetDpiForSystem();
                    m.primary = true;
                    st.monitors.push_back(m);
                }
            }
            st.extra_json =
                std::string(",\"watching\":") +
                (streamer.watching() ? "true" : "false") +
                ",\"launching\":" +
                (streamer.launching() ? "true" : "false") +
                ",\"setup_active\":" +
                (streamer.setup_active() ? "true"
                                          : "false") +
                ",\"setup_needs_attention\":" +
                (streamer.setup_needs_attention()
                     ? "true"
                     : "false") +
                ",\"windows\":" +
                std::to_string(streamer.window_count()) +
                ",\"frames\":" +
                std::to_string(
                    streamer.frames_presented()) +
                ",\"transport\":\"" +
                (streamer.vnc_live() ? "vnc"
                                      : "screendump") +
                "\"";
            resp = http_response(
                200,
                lsm::runtime::stream_status_json(st));
        } else if (method == "GET" && path == "/api/stream/latency") {
            resp = http_response(200, streamer.latency_json());
        } else if (method == "POST" && path == "/api/stream/key") {
            // Diagnostics: body = QEMU qcode ("a", "ret"); pressed through the same path as a real key.
            // Validated before anything is queued (parity item 214,
            // shared item 211 qcode parser): debug_key silently did
            // nothing for a malformed body, an empty body queued an
            // empty qcode, and both still answered 200 {"ok":true}.
            const std::string qcode = lsm::runtime::parse_stream_key_body(
                extract_http_body(req));
            if (qcode.empty()) {
                resp = http_response(
                    lsm::runtime::kStreamKeyInvalidHttpCode,
                    err_json(lsm::runtime::kStreamKeyInvalidError));
            } else {
                streamer.debug_key(qcode);
                resp = http_response(200, "{\"ok\":true}");
            }
        } else if (lsm::runtime::window_list_endpoint(path) &&
                   lsm::runtime::daemon_route_reads_with_method(path, method)) {
            // Linux contract (parity item 133):
            // the window list (and its
            // /api/stream/windows alias)
            // matches on the path alone;
            // any method reads it.
            // Linux contract (parity item 92):
            // /api/windows and its /api/stream/windows
            // alias answer the same window-summary
            // array, empty outside window mode, while
            // the rootless windows are hidden, or
            // while the guest bridge is not connected
            // for the named VM (?vm= / ?name=, else
            // the served VM) -- so the Manager never
            // reports the served VM's windows as the
            // selected VM's running apps, and a quote
            // in a title cannot break the JSON.
            std::string vm_name = query_get(query, "vm");
            if (vm_name.empty()) vm_name = query_get(query, "name");
            if (vm_name.empty()) vm_name = current_vm;
            std::vector<lsm::runtime::WindowListEntry> entries;
            if (lsm::runtime::window_list_shown(
                    display_mode_setting(),
                    compositor.windows_visible(),
                    // Parity item 218: gate on the
                    // live streamer for the served
                    // VM, not the never-started
                    // bridge, or the list is always
                    // empty.
                    lsm::runtime::guest_connected_for_vm(
                        vm_name == current_vm,
                        guest_bridge.is_connected(),
                        streamer.watching()))) {
                for (const auto& w : compositor.list_windows()) {
                    lsm::runtime::WindowListEntry e;
                    e.window_id = w.window_id;
                    e.pid = w.pid;
                    e.title = w.title;
                    e.x = w.x;
                    e.y = w.y;
                    e.width = w.width;
                    e.height = w.height;
                    e.visible = w.visible;
                    e.focused = w.focused;
                    e.frames_presented = w.frames_presented;
                    e.monitor = w.monitor;
                    e.host_scale = w.host_scale;
                    e.zoom = w.zoom;
                    e.minimized = w.minimized;
                    e.frame_width = w.frame_width;
                    e.frame_height = w.frame_height;
                    entries.push_back(e);
                }
            }
            resp = http_response(
                200, lsm::runtime::window_list_json(entries));
        } else if (method == "POST" && path == "/api/stream/dump") {
            // Body: runtime window id. Saves the frame last presented for it (diagnostics).
            // Validated before any lookup (parity item 215): the body
            // went through strtoul unchecked, so empty/non-numeric
            // became id 0 (404, no error text) and "123abc" truncated
            // to a different window than the one named.
            const lsm::runtime::StreamDumpRequest dump =
                lsm::runtime::parse_stream_dump_body(
                    extract_http_body(req));
            if (!dump.valid) {
                resp = http_response(
                    lsm::runtime::kStreamDumpInvalidHttpCode,
                    err_json(lsm::runtime::kStreamDumpInvalidError));
            } else {
                std::string out = lsm_root + "\\cache\\tmp\\frame-" + std::to_string(dump.window_id) + ".bmp";
                bool ok = streamer.debug_dump_frame(dump.window_id, out);
                resp = http_response(ok ? 200 : lsm::runtime::kStreamDumpNotFoundHttpCode, std::string("{\"ok\":") + (ok ? "true" : "false") + "}");
            }
        } else {
            // Linux contract (parity item 99): an
            // unmatched route (unknown path, or a
            // known path with the wrong method)
            // names the method and path it missed,
            // with the ok:false error shape every
            // other daemon answer uses, instead of
            // a bare {"error":"not_found"}.
            resp = http_response(
                lsm::runtime::kDaemonUnknownRouteHttpCode,
                lsm::runtime::daemon_unknown_route_json(
                    method, path));
        }

        send_all_response(client, resp);
        closesocket(client);
    }

    closesocket(listen_sock);
    guest_bridge.stop();
    audio.shutdown();
    clipboard.stop();
    compositor.stop();
    WSACleanup();
    return 0;
}
