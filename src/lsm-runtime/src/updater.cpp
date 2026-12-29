#include "lsm/updater.hpp"
#include "lsm/daemon_toggle_answers.hpp"
#include "lsm/update_install_answers.hpp"
#include "lsm/update_status_answers.hpp"
#include "lsm/updater_release.hpp"
#include "lsm/version.hpp"

#include <windows.h>
#include <winhttp.h>
#include <bcrypt.h>

#include <chrono>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <vector>

namespace fs = std::filesystem;

namespace lsm::runtime {
namespace {

constexpr const wchar_t* kHost = L"api.github.com";

int64_t unix_now() {
    return std::chrono::duration_cast<std::chrono::seconds>(std::chrono::system_clock::now().time_since_epoch()).count();
}

std::wstring widen(const std::string& s) {
    if (s.empty()) return {};
    int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), nullptr, 0);
    std::wstring w(static_cast<size_t>(n > 0 ? n : 0), L'\0');
    if (n > 0) MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), w.data(), n);
    return w;
}

// HTTPS GET with redirects (release assets redirect to GitHub's object storage). Writes the
// body to `file` when given, else returns it in `body`. Only https URLs are followed.
bool https_get(const std::wstring& url, std::string* body, const std::wstring& file, uint64_t max_bytes, std::string& error) {
    URL_COMPONENTS uc{}; uc.dwStructSize = sizeof(uc);
    wchar_t host[256] = {}, path[4096] = {};
    uc.lpszHostName = host; uc.dwHostNameLength = 255;
    uc.lpszUrlPath = path; uc.dwUrlPathLength = 4095;
    wchar_t extra[2048] = {};
    uc.lpszExtraInfo = extra; uc.dwExtraInfoLength = 2047;
    if (!WinHttpCrackUrl(url.c_str(), 0, 0, &uc) || uc.nScheme != INTERNET_SCHEME_HTTPS) { error = "Bad update address."; return false; }
    HINTERNET session = WinHttpOpen(L"WSM-Updater", WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY, WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    if (!session) { error = "Windows' HTTP client isn't available."; return false; }
    WinHttpSetTimeouts(session, 10000, 15000, 30000, 60000);
    HINTERNET connect = WinHttpConnect(session, host, uc.nPort, 0);
    std::wstring object = std::wstring(path) + extra;
    HINTERNET request = connect ? WinHttpOpenRequest(connect, L"GET", object.c_str(), nullptr, WINHTTP_NO_REFERER,
                                                     WINHTTP_DEFAULT_ACCEPT_TYPES, WINHTTP_FLAG_SECURE) : nullptr;
    bool ok = false;
    if (request) {
        DWORD policy = WINHTTP_OPTION_REDIRECT_POLICY_DISALLOW_HTTPS_TO_HTTP;
        WinHttpSetOption(request, WINHTTP_OPTION_REDIRECT_POLICY, &policy, sizeof(policy));
        const wchar_t* headers = L"Accept: application/vnd.github+json, application/octet-stream\r\n";
        if (WinHttpSendRequest(request, headers, static_cast<DWORD>(-1L), WINHTTP_NO_REQUEST_DATA, 0, 0, 0) &&
            WinHttpReceiveResponse(request, nullptr)) {
            DWORD status = 0, len = sizeof(status);
            WinHttpQueryHeaders(request, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, WINHTTP_HEADER_NAME_BY_INDEX,
                                &status, &len, WINHTTP_NO_HEADER_INDEX);
            if (status == 200) {
                std::ofstream out;
                if (!file.empty()) out.open(fs::path(file), std::ios::binary | std::ios::trunc);
                uint64_t total = 0;
                ok = file.empty() || static_cast<bool>(out);
                for (DWORD avail = 0; ok && WinHttpQueryDataAvailable(request, &avail) && avail;) {
                    std::vector<char> buf(avail);
                    DWORD got = 0;
                    if (!WinHttpReadData(request, buf.data(), avail, &got)) { ok = false; break; }
                    total += got;
                    if (total > max_bytes) { ok = false; error = "The update is larger than expected."; break; }
                    if (file.empty()) body->append(buf.data(), got);
                    else out.write(buf.data(), got);
                }
                if (!file.empty()) { out.close(); ok = ok && static_cast<bool>(out); }
                if (!ok && error.empty()) error = "The download was interrupted.";
            } else {
                error = status == 404 ? "No WSM release was found." : "GitHub answered with HTTP " + std::to_string(status) + ".";
            }
        } else {
            error = "WSM couldn't reach GitHub. Check the internet connection.";
        }
    } else {
        error = "WSM couldn't reach GitHub.";
    }
    if (request) WinHttpCloseHandle(request);
    if (connect) WinHttpCloseHandle(connect);
    WinHttpCloseHandle(session);
    return ok;
}

bool sha256_file(const fs::path& file, std::string& hex) {
    BCRYPT_ALG_HANDLE alg = nullptr;
    BCRYPT_HASH_HANDLE hash = nullptr;
    if (BCryptOpenAlgorithmProvider(&alg, BCRYPT_SHA256_ALGORITHM, nullptr, 0) != 0) return false;
    bool ok = BCryptCreateHash(alg, &hash, nullptr, 0, nullptr, 0, 0) == 0;
    std::ifstream in(file, std::ios::binary);
    std::vector<char> buf(1 << 20);
    while (ok && in) {
        in.read(buf.data(), static_cast<std::streamsize>(buf.size()));
        const auto n = in.gcount();
        if (n > 0) ok = BCryptHashData(hash, reinterpret_cast<PUCHAR>(buf.data()), static_cast<ULONG>(n), 0) == 0;
    }
    unsigned char digest[32] = {};
    ok = ok && BCryptFinishHash(hash, digest, sizeof(digest), 0) == 0;
    if (hash) BCryptDestroyHash(hash);
    BCryptCloseAlgorithmProvider(alg, 0);
    if (!ok) return false;
    char h[65] = {};
    for (int i = 0; i < 32; ++i) snprintf(h + i * 2, 3, "%02x", digest[i]);
    hex = h;
    return true;
}

// A process that outlives lsmd: no handle inheritance, outside lsmd's job, no console window.
bool launch_detached(const std::wstring& cmdline) {
    STARTUPINFOW si{}; si.cb = sizeof(si);
    si.dwFlags = STARTF_USESHOWWINDOW; si.wShowWindow = SW_HIDE;
    PROCESS_INFORMATION pi{};
    std::wstring cl = cmdline;
    BOOL ok = CreateProcessW(nullptr, cl.data(), nullptr, nullptr, FALSE,
                             CREATE_NO_WINDOW | CREATE_BREAKAWAY_FROM_JOB | CREATE_NEW_PROCESS_GROUP, nullptr, nullptr, &si, &pi);
    if (!ok) ok = CreateProcessW(nullptr, cl.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW | CREATE_NEW_PROCESS_GROUP,
                                 nullptr, nullptr, &si, &pi);
    if (!ok) return false;
    CloseHandle(pi.hThread); CloseHandle(pi.hProcess);
    return true;
}

std::wstring system_cmd() {
    wchar_t dir[MAX_PATH] = {};
    GetSystemDirectoryW(dir, MAX_PATH);
    return std::wstring(dir) + L"\\cmd.exe";
}

} // namespace

int compare_versions(const std::string& a, const std::string& b) {
    auto parts = [](const std::string& v) {
        std::vector<long> out;
        long cur = -1;
        for (char c : v) {
            if (c >= '0' && c <= '9') cur = (cur < 0 ? 0 : cur) * 10 + (c - '0');
            else if (c == '.' || c == '-' || c == '+') { if (cur >= 0) out.push_back(cur); cur = -1; if (c != '.') break; }
        }
        if (cur >= 0) out.push_back(cur);
        return out;
    };
    auto x = parts(a), y = parts(b);
    for (size_t i = 0; i < std::max(x.size(), y.size()); ++i) {
        const long p = i < x.size() ? x[i] : 0, q = i < y.size() ? y[i] : 0;
        if (p != q) return p < q ? -1 : 1;
    }
    return 0;
}

Updater::Updater(std::string lsm_root) : root_(std::move(lsm_root)) {
    st_.current = kLsmVersion;
    std::error_code ec;
    st_.automatic = fs::exists(root_ + "\\runtime\\config\\auto-update", ec);
    std::ifstream last(root_ + "\\runtime\\config\\update-checked");
    last >> st_.checked_at;
}

Updater::~Updater() {
    if (worker_.joinable()) worker_.join();
}

UpdateState Updater::state() const {
    std::lock_guard<std::mutex> l(mu_);
    return st_;
}

std::string Updater::state_json() const {
    // Linux contract (parity item 104):
    // platform before error, error
    // before checked_at, Linux escaping.
    const UpdateState s = state();
    return update_status_json(
        s.current, s.latest, s.available, s.checking,
        s.installing, s.automatic, s.winget, "windows",
        s.error, s.checked_at);
}

bool Updater::set_automatic(bool on) {
    // Parity item 277: the marker
    // (present = on, as the
    // constructor reads it) is read
    // back after the write/remove;
    // only a verified marker is a
    // persisted toggle, and the
    // in-memory state follows the
    // marker, not the request.
    std::error_code ec;
    const std::string marker = root_ + "\\runtime\\config\\auto-update";
    if (on) {
        fs::create_directories(root_ + "\\runtime\\config", ec);
        std::ofstream out(marker, std::ios::trunc);
        out << "on\n";
        out.close();
    } else fs::remove(marker, ec);
    std::error_code vec;
    const bool marker_present = fs::exists(marker, vec);
    const bool persisted = update_auto_toggle_persisted(
        on, marker_present, !vec);
    if (!vec) {
        std::lock_guard<std::mutex> l(mu_);
        st_.automatic = marker_present;
    }
    return persisted;
}

bool Updater::detect_winget() const { return false; }  // no winget package; the release installer is the delivery vehicle

void Updater::check_async() {
    if (busy_.exchange(true)) return;
    if (worker_.joinable()) worker_.join();
    { std::lock_guard<std::mutex> l(mu_); st_.checking = true; st_.error.clear(); }
    worker_ = std::thread([this] { check_now(); busy_ = false; });
}

void Updater::check_now() {
    std::string body, error;
    const bool got = https_get(std::wstring(L"https://") + kHost + widen(updater_release::kLatestReleasePath), &body, L"", 4u << 20, error);
    UpdateState next;
    {
        std::lock_guard<std::mutex> l(mu_);
        next = st_;
    }
    next.checking = false;
    next.checked_at = unix_now();
    std::ofstream(root_ + "\\runtime\\config\\update-checked") << next.checked_at << "\n";
    if (!got) {
        next.error = error;
    } else {
        const updater_release::Release rel = updater_release::parse_latest_release(body);
        next.latest = rel.version;
        next.error.clear();
        next.installer_url = rel.installer_url;
        next.installer_size = rel.installer_size;
        next.installer_sha256 = rel.installer_sha256;
        next.winget = false;
        next.available = !rel.version.empty() && compare_versions(rel.version, next.current) > 0 && !next.installer_url.empty();
    }
    std::lock_guard<std::mutex> l(mu_);
    st_ = next;
}

void Updater::tick(bool runtime_stopped) {
    UpdateState s = state();
    if (s.checking || s.installing) return;
    if (unix_now() - s.checked_at > 24 * 3600) { check_async(); return; }
    if (s.available && s.automatic && runtime_stopped) {
        std::string error;
        install(error);
    }
}

bool Updater::install(std::string& error) {
    UpdateState s = state();
    // Shared gate (parity item 194); the
    // daemon already decided it before the
    // shutdown, this re-check covers an
    // install started in between.
    const auto gate = update_install_gate(true, s.available, s.installing);
    if (!gate.proceed) { error = gate.error; return false; }
    { std::lock_guard<std::mutex> l(mu_); st_.installing = true; st_.error.clear(); }
    wchar_t exe[MAX_PATH] = {};
    GetModuleFileNameW(nullptr, exe, MAX_PATH);
    const fs::path bin = fs::path(exe).parent_path();
    const std::wstring manager = (bin / L"LsmManager.exe").wstring();
    std::wstring cmd;
    {
        wchar_t tmp[MAX_PATH] = {};
        GetTempPathW(MAX_PATH, tmp);
        const fs::path dir = fs::path(tmp) / L"WSM-Update";
        std::error_code ec;
        fs::create_directories(dir, ec);
        const fs::path setup = dir / widen(updater_release::installer_asset_name(s.latest));
        std::string dl_error;
        bool ok = https_get(widen(s.installer_url), nullptr, setup.wstring(), 1ull << 31, dl_error);
        if (ok && s.installer_size && fs::file_size(setup, ec) != s.installer_size) { ok = false; dl_error = "The downloaded update is incomplete."; }
        if (ok && !s.installer_sha256.empty()) {
            std::string hex;
            if (!sha256_file(setup, hex) || hex != s.installer_sha256) { ok = false; dl_error = "The downloaded update didn't match its published checksum."; }
        }
        if (!ok) {
            fs::remove(setup, ec);
            std::lock_guard<std::mutex> l(mu_);
            st_.installing = false; st_.error = dl_error; error = dl_error;
            return false;
        }
        const fs::path app = bin.parent_path();
        cmd = L"\"" + system_cmd() + L"\" /c \"\"" + setup.wstring() + L"\" /VERYSILENT /SUPPRESSMSGBOXES /NORESTART /UPGRADE=1 /DIR=\"" +
              app.wstring() + L"\" & start \"\" \"" + manager + L"\"\"";
    }
    if (!launch_detached(cmd)) {
        std::lock_guard<std::mutex> l(mu_);
        st_.installing = false; st_.error = "The update couldn't be started."; error = st_.error;
        return false;
    }
    return true;
}

} // namespace lsm::runtime
