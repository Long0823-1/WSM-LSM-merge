// WSM Manager (LsmManager.exe; the file name is kept for compatibility
// with existing shortcuts and installers) — True Native Win32 + Windows 11 DWM Dark/Mica + Embedded WebView2 Desktop Application
// No external Edge browser window, no --app= flag, no browser chrome.
// Automatically starts lsmd.exe in the background and hosts the WSM Manager interface inside a native HWND.

#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <dwmapi.h>
#include <shlobj.h>
#include <wrl.h>
#include <WebView2.h>

#include "lsm/manager_window_size.hpp"
#include "lsm/paths.hpp"
#include "lsm/runtime_ready.hpp"
#include "lsm/runtime_password.hpp"
#include "lsm/served_vm.hpp"

#include <atomic>
#include <filesystem>
#include <string>
#include <thread>

#pragma comment(lib, "ws2_32.lib")
#pragma comment(lib, "dwmapi.lib")
#pragma comment(lib, "ole32.lib")
#pragma comment(lib, "user32.lib")

using Microsoft::WRL::Callback;
using Microsoft::WRL::ComPtr;

namespace {

ComPtr<ICoreWebView2Controller> g_controller;
ComPtr<ICoreWebView2> g_webview;
std::atomic<bool> g_password_busy{false};
constexpr UINT kPasswordResult = WM_APP + 42;
struct PasswordResult { bool ok; std::string error; bool get = false; };

std::wstring utf8_to_wide(const std::string& s) {
    if (s.empty()) return {};
    int len = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), static_cast<int>(s.size()), nullptr, 0);
    if (len <= 0) return {};
    std::wstring out(static_cast<size_t>(len), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.c_str(), static_cast<int>(s.size()), out.data(), len);
    return out;
}

std::wstring json_string(const std::wstring& value) {
    std::wstring out = L"\"";
    for (wchar_t c : value) {
        if (c == L'\\' || c == L'\"') { out += L'\\'; out += c; }
        else if (c == L'\n') out += L"\\n";
        else if (c == L'\r') out += L"\\r";
        else if (c == L'\t') out += L"\\t";
        else if (c >= 32) out += c;
    }
    return out + L"\"";
}

void send_password_result(const wchar_t* action, bool ok, const std::string& value) {
    if (!g_webview) return;
    std::wstring json = L"{\"type\":\"runtimePassword\",\"action\":" + json_string(action) +
        L",\"ok\":" + (ok ? L"true" : L"false") + (ok && wcscmp(action, L"get") == 0 ? L",\"password\":" : L",\"message\":") +
        json_string(utf8_to_wide(value)) + L"}";
    g_webview->PostWebMessageAsJson(json.c_str());
}

bool is_lsmd_listening() {
    WSADATA wsa{};
    if (WSAStartup(MAKEWORD(2, 2), &wsa) != 0) return false;
    SOCKET s = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    bool ok = false;
    if (s != INVALID_SOCKET) {
        sockaddr_in addr{};
        addr.sin_family = AF_INET;
        addr.sin_port = htons(lsm::core::resolve_manager_port());
        inet_pton(AF_INET, "127.0.0.1", &addr.sin_addr);
        ok = (connect(s, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) == 0);
        closesocket(s);
    }
    WSACleanup();
    return ok;
}

// Wakes (resumes or boots) the macOS runtime through lsmd, so a password change never fails only
// because the runtime was paused while idle. Waits for lsmd's answer, at most ~3 minutes.
void wake_runtime() {
    WSADATA wsa{};
    if (WSAStartup(MAKEWORD(2, 2), &wsa) != 0) return;
    SOCKET s = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (s != INVALID_SOCKET) {
        DWORD timeout = 180000;
        setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, reinterpret_cast<const char*>(&timeout), sizeof(timeout));
        sockaddr_in addr{};
        addr.sin_family = AF_INET;
        addr.sin_port = htons(lsm::core::resolve_manager_port());
        inet_pton(AF_INET, "127.0.0.1", &addr.sin_addr);
        if (connect(s, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) == 0) {
            const char req[] = "POST /api/vm/start HTTP/1.1\r\nHost: 127.0.0.1\r\nContent-Length: 0\r\nConnection: close\r\n\r\n";
            send(s, req, static_cast<int>(sizeof(req) - 1), 0);
            char buf[512];
            while (recv(s, buf, sizeof(buf), 0) > 0) {}
        }
        closesocket(s);
    }
    WSACleanup();
}

// The VM the running daemon serves (its pinned current_vm), from
// GET /api/vms. Empty when the daemon does not answer; the caller
// then falls back to the persisted selection, which is what the
// next daemon start will serve (parity item 56).
std::string daemon_served_vm() {
    WSADATA wsa{};
    if (WSAStartup(MAKEWORD(2, 2), &wsa) != 0) return {};
    std::string body;
    SOCKET s = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (s != INVALID_SOCKET) {
        DWORD timeout = 3000;
        setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, reinterpret_cast<const char*>(&timeout), sizeof(timeout));
        sockaddr_in addr{};
        addr.sin_family = AF_INET;
        addr.sin_port = htons(lsm::core::resolve_manager_port());
        inet_pton(AF_INET, "127.0.0.1", &addr.sin_addr);
        if (connect(s, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) == 0) {
            const char req[] = "GET /api/vms HTTP/1.1\r\nHost: 127.0.0.1\r\nConnection: close\r\n\r\n";
            send(s, req, static_cast<int>(sizeof(req) - 1), 0);
            char buf[4096];
            int n;
            while ((n = recv(s, buf, sizeof(buf), 0)) > 0)
                body.append(buf, static_cast<size_t>(n));
        }
        closesocket(s);
    }
    WSACleanup();
    return lsm::runtime::served_vm_from_vms_json(body);
}

std::wstring exe_dir() {
    wchar_t buf[MAX_PATH] = {};
    GetModuleFileNameW(nullptr, buf, MAX_PATH);
    return std::filesystem::path(buf).parent_path().wstring();
}

void ensure_lsmd_running() {
    if (is_lsmd_listening()) return;
    std::wstring lsmd_path = exe_dir() + L"\\lsmd.exe";
    STARTUPINFOW si{};
    si.cb = sizeof(si);
    PROCESS_INFORMATION pi{};
    if (CreateProcessW(lsmd_path.c_str(), nullptr, nullptr, nullptr, FALSE,
                       CREATE_NO_WINDOW, nullptr, exe_dir().c_str(), &si, &pi)) {
        CloseHandle(pi.hThread);
        CloseHandle(pi.hProcess);
        for (int i = 0; i < 40; ++i) {
            Sleep(80);
            if (is_lsmd_listening()) break;
        }
    }
}

LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
        case kPasswordResult: {
            auto* result = reinterpret_cast<PasswordResult*>(lParam);
            g_password_busy = false;
            if (result) { send_password_result(result->get ? L"get" : L"set", result->ok, result->error); delete result; }
            return 0;
        }
        case WM_SIZE:
            if (g_controller) {
                RECT bounds{};
                GetClientRect(hwnd, &bounds);
                g_controller->put_Bounds(bounds);
            }
            return 0;
        case WM_GETMINMAXINFO: {
            auto* mmi = reinterpret_cast<MINMAXINFO*>(lParam);
            mmi->ptMinTrackSize.x = 960;
            mmi->ptMinTrackSize.y = 640;
            return 0;
        }
        case WM_DESTROY:
            PostQuitMessage(0);
            return 0;
        default:
            return DefWindowProcW(hwnd, msg, wParam, lParam);
    }
}

} // namespace

// A failed WebView2 creation used to leave an empty black window with
// no explanation; surface the failure instead.
void report_webview_failure(HWND hwnd, const wchar_t* stage, HRESULT hr) {
    wchar_t text[512] = {};
    swprintf_s(text,
               L"The WSM Manager could not start its web view (%s failed, "
               L"HRESULT 0x%08lX).\n\n"
               L"Install or repair the Microsoft Edge WebView2 Runtime, "
               L"then start WSM again.",
               stage, static_cast<unsigned long>(hr));
    MessageBoxW(hwnd, text, L"WSM", MB_OK | MB_ICONERROR);
}

int WINAPI wWinMain(HINSTANCE hInstance, HINSTANCE, PWSTR, int nCmdShow) {
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);

    ensure_lsmd_running();

    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = WndProc;
    wc.hInstance = hInstance;
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.hbrBackground = static_cast<HBRUSH>(GetStockObject(BLACK_BRUSH));
    wc.lpszClassName = L"WsmNativeManagerWindow";
    wc.hIcon = LoadIconW(hInstance, MAKEINTRESOURCEW(1));
    wc.hIconSm = static_cast<HICON>(LoadImageW(hInstance, MAKEINTRESOURCEW(1), IMAGE_ICON, 16, 16, 0));
    RegisterClassExW(&wc);

    int sw = GetSystemMetrics(SM_CXSCREEN);
    int sh = GetSystemMetrics(SM_CYSCREEN);
    // Parity item 70: WSM_MANAGER_WIDTH / WSM_MANAGER_HEIGHT size
    // the initial window like LSM_MANAGER_WIDTH /
    // LSM_MANAGER_HEIGHT do on Linux (the LSM_* spellings stay as
    // aliases); unset or below the Linux minimums keeps the
    // Windows default.
    char width_primary[32] = {}, width_alias[32] = {};
    char height_primary[32] = {}, height_alias[32] = {};
    auto read_env = [](const char* name, char* buf, DWORD size) {
        const DWORD n = GetEnvironmentVariableA(name, buf, size);
        if (n == 0 || n >= size) buf[0] = '\0';
    };
    read_env("WSM_MANAGER_WIDTH", width_primary, sizeof(width_primary));
    read_env("LSM_MANAGER_WIDTH", width_alias, sizeof(width_alias));
    read_env("WSM_MANAGER_HEIGHT", height_primary,
             sizeof(height_primary));
    read_env("LSM_MANAGER_HEIGHT", height_alias, sizeof(height_alias));
    const auto window_size = lsm::runtime::manager_window_size(
        width_primary, width_alias, height_primary, height_alias,
        1280, 820);
    int w = window_size.width, h = window_size.height;
    int x = (sw - w) / 2, y = (sh - h) / 2;

    HWND hwnd = CreateWindowExW(
        0, L"WsmNativeManagerWindow", L"WSM",
        WS_OVERLAPPEDWINDOW, x, y, w, h,
        nullptr, nullptr, hInstance, nullptr
    );
    if (!hwnd) {
        CoUninitialize();
        return 1;
    }

    // Enable Windows 11 Immersive Dark Titlebar & Mica Backdrop
    BOOL dark = TRUE;
    DwmSetWindowAttribute(hwnd, 20 /* DWMWA_USE_IMMERSIVE_DARK_MODE */, &dark, sizeof(dark));
    const COLORREF caption = RGB(16, 18, 26), caption_text = RGB(243, 245, 251);
    DwmSetWindowAttribute(hwnd, 35 /* DWMWA_CAPTION_COLOR */, &caption, sizeof(caption));
    DwmSetWindowAttribute(hwnd, 36 /* DWMWA_TEXT_COLOR */, &caption_text, sizeof(caption_text));
    DWORD backdrop = 2; /* DWMSBT_MAINWINDOW (Mica) */
    DwmSetWindowAttribute(hwnd, 38 /* DWMWA_SYSTEMBACKDROP_TYPE */, &backdrop, sizeof(backdrop));

    ShowWindow(hwnd, nCmdShow);
    UpdateWindow(hwnd);

    std::wstring user_data_dir = utf8_to_wide(lsm::core::resolve_lsm_root() + "\\cache\\webview2");
    std::error_code ec;
    std::filesystem::create_directories(user_data_dir, ec);

    HRESULT env_hr = CreateCoreWebView2EnvironmentWithOptions(
        nullptr, user_data_dir.c_str(), nullptr,
        Callback<ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandler>(
            [hwnd](HRESULT result, ICoreWebView2Environment* env) -> HRESULT {
                if (FAILED(result) || !env) {
                    report_webview_failure(hwnd, L"environment creation",
                                           FAILED(result) ? result : E_POINTER);
                    return result;
                }
                env->CreateCoreWebView2Controller(
                    hwnd,
                    Callback<ICoreWebView2CreateCoreWebView2ControllerCompletedHandler>(
                        [hwnd](HRESULT res, ICoreWebView2Controller* ctrl) -> HRESULT {
                            if (FAILED(res) || !ctrl) {
                                report_webview_failure(hwnd, L"controller creation",
                                                       FAILED(res) ? res : E_POINTER);
                                return res;
                            }
                            g_controller = ctrl;
                            g_controller->get_CoreWebView2(&g_webview);

                            ComPtr<ICoreWebView2Settings> settings;
                            if (SUCCEEDED(g_webview->get_Settings(&settings))) {
                                settings->put_AreDefaultContextMenusEnabled(FALSE);
                                settings->put_AreDevToolsEnabled(FALSE);
                                settings->put_IsStatusBarEnabled(FALSE);
                                settings->put_IsZoomControlEnabled(FALSE);
                            }

                            RECT bounds{};
                            GetClientRect(hwnd, &bounds);
                            g_controller->put_Bounds(bounds);
                            // Transparent WebView so the window's Mica backdrop shows through.
                            ComPtr<ICoreWebView2Controller2> c2;
                            if (SUCCEEDED(g_controller.As(&c2))) c2->put_DefaultBackgroundColor({0, 0, 0, 0});
                            // An existing non-default VM counts as ready too (see
                            // runtime_ready.hpp); otherwise its root would show
                            // the setup wizard forever.
                            const bool ready = lsm::core::runtime_ready(lsm::core::resolve_lsm_root());
                            const std::wstring origin = L"http://127.0.0.1:" +
                                std::to_wstring(lsm::core::resolve_manager_port()) + L"/";
                            std::wstring url = ready ? origin : origin + L"setup";
                            if (ready && wcsstr(GetCommandLineW(), L"--settings")) url += L"#settings";
                            // Drag and drop: the page posts dropped files ("install"); a web page
                            // can't see file paths, so the host reads them and hands them back.
                            g_webview->add_WebMessageReceived(
                                Callback<ICoreWebView2WebMessageReceivedEventHandler>(
                                    [hwnd](ICoreWebView2*, ICoreWebView2WebMessageReceivedEventArgs* args) -> HRESULT {
                                        LPWSTR raw_source = nullptr;
                                        std::wstring source;
                                        if (SUCCEEDED(args->get_Source(&raw_source)) && raw_source) source = raw_source;
                                        CoTaskMemFree(raw_source);
                                        const std::wstring allowed = L"http://127.0.0.1:" +
                                            std::to_wstring(lsm::core::resolve_manager_port()) + L"/";
                                        const bool trusted = source == allowed || source.rfind(allowed + L"#", 0) == 0;
                                        LPWSTR raw_message = nullptr;
                                        if (trusted && SUCCEEDED(args->TryGetWebMessageAsString(&raw_message)) && raw_message) {
                                            std::wstring message(raw_message); CoTaskMemFree(raw_message);
                                            if (message == L"runtime-password:capabilities") {
                                                send_password_result(L"capabilities", true, "");
                                                return S_OK;
                                            }
                                            if (message == L"runtime-password:get") {
                                                // The saved password is per-VM (parity item 62), so
                                                // resolve the served VM first (off the UI thread;
                                                // daemon_served_vm does HTTP). An earlier change
                                                // interrupted for that VM is reconciled -- asking
                                                // macOS which password it accepts -- before
                                                // showing one (needs SSH).
                                                if (g_password_busy.exchange(true)) { send_password_result(L"get", false, "A password change is in progress."); return S_OK; }
                                                const std::string root = lsm::core::resolve_lsm_root();
                                                std::thread([hwnd, root] {
                                                    auto* result = new PasswordResult{};
                                                    result->get = true;
                                                    const std::string vm = lsm::runtime::password_target_vm(
                                                        daemon_served_vm(), lsm::core::resolve_vm_name());
                                                    std::string error, password;
                                                    bool ok = true;
                                                    if (lsm::runtime::runtime_password_pending(root, vm)) {
                                                        wake_runtime();
                                                        ok = lsm::runtime::reconcile_runtime_password(root, vm, error);
                                                    }
                                                    if (ok)
                                                        ok = lsm::runtime::read_runtime_password(root, vm, password, error);
                                                    result->ok = ok;
                                                    result->error = ok ? password : error;
                                                    if (!PostMessageW(hwnd, kPasswordResult, 0, reinterpret_cast<LPARAM>(result))) {
                                                        delete result;
                                                        g_password_busy = false;
                                                    }
                                                }).detach();
                                                return S_OK;
                                            }
                                            const std::wstring prefix = L"runtime-password:set:";
                                            if (message.rfind(prefix, 0) == 0) {
                                                std::wstring proposed = message.substr(prefix.size());
                                                std::string password;
                                                for (wchar_t c : proposed) {
                                                    if (c < 32 || c > 126) { send_password_result(L"set", false, "Use standard printable characters without line breaks."); return S_OK; }
                                                    password.push_back(static_cast<char>(c));
                                                }
                                                if (g_password_busy.exchange(true)) { send_password_result(L"set", false, "A password change is already in progress."); return S_OK; }
                                                const std::string root = lsm::core::resolve_lsm_root();
                                                std::thread([hwnd, root, password] {
                                                    auto* result = new PasswordResult{};
                                                    try {
                                                        wake_runtime();
                                                        const std::string vm = lsm::runtime::password_target_vm(
                                                            daemon_served_vm(), lsm::core::resolve_vm_name());
                                                        result->ok = lsm::runtime::change_runtime_password(root, vm, password, result->error);
                                                    } catch (...) {
                                                        result->ok = false;
                                                        result->error = "The password change stopped unexpectedly. Check the runtime and any pending password file before retrying.";
                                                    }
                                                    if (!PostMessageW(hwnd, kPasswordResult, 0, reinterpret_cast<LPARAM>(result))) delete result;
                                                }).detach();
                                                return S_OK;
                                            }
                                        } else if (raw_message) CoTaskMemFree(raw_message);
                                        ComPtr<ICoreWebView2WebMessageReceivedEventArgs2> a2;
                                        ComPtr<ICoreWebView2ObjectCollectionView> objs;
                                        if (FAILED(ComPtr<ICoreWebView2WebMessageReceivedEventArgs>(args).As(&a2)) ||
                                            FAILED(a2->get_AdditionalObjects(&objs)) || !objs) return S_OK;
                                        UINT32 n = 0;
                                        objs->get_Count(&n);
                                        for (UINT32 i = 0; i < n; ++i) {
                                            ComPtr<IUnknown> o;
                                            ComPtr<ICoreWebView2File> file;
                                            LPWSTR path = nullptr;
                                            if (FAILED(objs->GetValueAtIndex(i, &o)) || FAILED(o.As(&file)) ||
                                                FAILED(file->get_Path(&path)) || !path) continue;
                                            std::wstring json = L"{\"installPath\":\"";
                                            for (const wchar_t* c = path; *c; ++c) {
                                                if (*c == L'\\' || *c == L'"') json += L'\\';
                                                json += *c;
                                            }
                                            json += L"\"}";
                                            CoTaskMemFree(path);
                                            if (g_webview) g_webview->PostWebMessageAsJson(json.c_str());
                                        }
                                        return S_OK;
                                    }).Get(),
                                nullptr);
                            g_webview->Navigate(url.c_str());
                            return S_OK;
                        }
                    ).Get()
                );
                return S_OK;
            }
        ).Get()
    );
    if (FAILED(env_hr))
        report_webview_failure(hwnd, L"environment creation", env_hr);

    MSG msg{};
    while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }

    g_webview.Reset();
    g_controller.Reset();
    CoUninitialize();
    return 0;
}
