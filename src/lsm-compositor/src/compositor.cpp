#include "lsm/compositor.hpp"
#include "lsm/bench_metrics.hpp"
#include "lsm/window_viewport.hpp"

#include <windows.h>
#include <windowsx.h>
#include <shellapi.h>
#include <d3d11.h>
#include <dxgi1_3.h>
#include <dcomp.h>
#include <dwmapi.h>
#include <shobjidl.h>
#include <imm.h>
#include <propkey.h>
#include <propvarutil.h>
#include <wrl/client.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstring>
#include <fstream>
#include <thread>
#include <unordered_set>

#pragma comment(lib, "d3d11.lib")
#pragma comment(lib, "dxgi.lib")
#pragma comment(lib, "dcomp.lib")
#pragma comment(lib, "user32.lib")
#pragma comment(lib, "shell32.lib")
#pragma comment(lib, "dwmapi.lib")
#pragma comment(lib, "propsys.lib")
#pragma comment(lib, "ole32.lib")
#pragma comment(lib, "imm32.lib")

namespace lsm::compositor {

using Microsoft::WRL::ComPtr;

namespace {

constexpr UINT WM_LSM_CREATE_OR_UPDATE = WM_APP + 1;
constexpr UINT WM_LSM_DESTROY          = WM_APP + 2;
constexpr UINT WM_LSM_QUIT             = WM_APP + 3;
constexpr UINT WM_LSM_RESCALE          = WM_APP + 4;   // UI scale changed: re-place every window
constexpr UINT WM_LSM_SET_VISIBLE      = WM_APP + 5;   // display mode: show/hide rootless windows

std::wstring utf8_to_wide(const std::string& s) {
    if (s.empty()) return {};
    int len = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), static_cast<int>(s.size()), nullptr, 0);
    if (len <= 0) return {};
    std::wstring out(static_cast<size_t>(len), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.c_str(), static_cast<int>(s.size()), out.data(), len);
    return out;
}

uint32_t current_modifiers() {
    uint32_t m = 0;
    if (GetKeyState(VK_SHIFT) & 0x8000)   m |= 1u << 0;
    if (GetKeyState(VK_CONTROL) & 0x8000) m |= 1u << 1;
    if (GetKeyState(VK_MENU) & 0x8000)    m |= 1u << 2;
    if ((GetKeyState(VK_LWIN) & 0x8000) || (GetKeyState(VK_RWIN) & 0x8000)) m |= 1u << 3;
    return m;
}

struct WindowEntry {
    uint64_t window_id = 0;
    uint32_t pid = 0;
    std::string title;
    proto::WindowRect bounds{};
    bool visible = true;
    bool focused = false;
    bool in_move = false;        // the user is dragging/sizing it (Windows modal move loop)
    int sizing_edge = 0;         // WMSZ_* while the user drags an edge, else 0
    bool anchor_right = false;   // left-edge drag: content stays aligned to the right edge
    bool fullscreen = false;
    bool suppress_escape_release = false;
    bool menu = false;
    // Parity item 303: measured Windows frame
    // insets (caption + sizing borders); zero
    // for popup windows. display_rect expands
    // the client rectangle by these so the
    // client area is bounds x scale and no
    // strip of the frame is clipped.
    WindowFrameInsets frame_insets{};
    // Parity item 310: maximized/restore
    // Move/Size echo gate (see
    // lsm/compositor.hpp).
    WindowRestoreEchoGate restore_gate{};
    // Parity item 311: guest resized to the
    // host aspect while maximized/fullscreen
    // (shared decision in lsm/compositor.hpp).
    HostFsGuestState fs_guest{};
    // Parity item 315: guest-minimized state
    // (shared decision in lsm/compositor.hpp)
    // plus the last descriptor style, which
    // the Window/Desktop mode return needs to
    // re-apply that decision.
    GuestMinimizeState guest_min{};
    uint32_t style_flags = 0;
    RECT restored_rect{};
    LONG_PTR restored_style = 0;
    uint64_t frames_presented = 0;

    HWND hwnd = nullptr;
    ComPtr<IDXGISwapChain1> swap_chain;
    ComPtr<IDCompositionTarget> dcomp_target;
    ComPtr<IDCompositionVisual> dcomp_visual;
    ComPtr<IDCompositionVisual> root_visual;
    ComPtr<IDCompositionVisual> background_visual;
    ComPtr<IDCompositionSurface> background_surface;
    uint32_t surface_w = 0;
    uint32_t surface_h = 0;
    // Parity item 290: this window's swapchain
    // failure was already named (mutex-guarded;
    // cleared on success, entry dies on destroy).
    bool swapchain_warned = false;
    // Parity item 291: this window's present
    // failure was already named (mutex-guarded;
    // cleared on success, entry dies on destroy).
    bool present_warned = false;
};

struct CreateUpdatePayload {
    proto::WindowDescriptor desc;
    std::string title;
};

} // namespace

struct RootlessCompositor::Impl {
    InputCallbacks callbacks;
    std::atomic<bool> running{false};
    std::atomic<bool> windows_visible{true};
    // Parity item 288: a control post to the pump
    // that failed stays pending, so the next call
    // with the same value retries it instead of
    // reading as already applied.
    std::atomic<bool> visible_post_pending{false};
    std::atomic<bool> rescale_post_pending{false};
    // Parity item 300: our own ReleaseCapture
    // after a normal button-up also raises
    // WM_CAPTURECHANGED; that one must not read
    // as focus/capture lost (a key still held
    // would be released in the guest). Set only
    // while we actually hold capture, consumed
    // by the capture-changed it raises.
    std::atomic<bool> suppress_capture_changed{false};
    std::thread pump_thread;
    DWORD pump_thread_id = 0;
    HWND control_hwnd = nullptr;

    ComPtr<ID3D11Device> d3d_device;
    ComPtr<ID3D11DeviceContext> d3d_context;
    ComPtr<IDXGIFactory2> dxgi_factory;
    ComPtr<IDCompositionDevice> dcomp_device;
    std::string adapter_name;

    mutable std::recursive_mutex mutex;
    std::atomic<float> ui_scale{1.0f};     // runtime points -> Windows pixels (requested)
    std::atomic<float> drawn_scale{1.0f};  // the scale the open windows are laid out with
    std::atomic<float> frame_density{1.0f}; // frame pixels per runtime point
    std::atomic<bool> scale_auto{true};    // display-scale pref is auto (follow monitor DPI)
    std::unordered_map<uint64_t, std::unique_ptr<WindowEntry>> windows;
    std::unordered_map<HWND, uint64_t> hwnd_to_id;
    // Parity item 289: where a failed pump-side
    // CreateWindowExW is named, and the window
    // ids already named (mutex-guarded; cleared
    // on success, destroy and pump exit).
    std::string create_failure_log_path;
    std::unordered_set<uint64_t> create_warned;

    bool init_d3d_and_dcomp(std::string& err) {
        UINT flags = D3D11_CREATE_DEVICE_BGRA_SUPPORT;
        D3D_FEATURE_LEVEL levels[] = { D3D_FEATURE_LEVEL_11_1, D3D_FEATURE_LEVEL_11_0 };
        D3D_FEATURE_LEVEL achieved{};

        HRESULT hr = D3D11CreateDevice(
            nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, flags,
            levels, 2, D3D11_SDK_VERSION,
            &d3d_device, &achieved, &d3d_context
        );
        if (FAILED(hr)) {
            err = "D3D11CreateDevice failed";
            return false;
        }

        ComPtr<ID3D10Multithread> mt;
        if (SUCCEEDED(d3d_device.As(&mt))) {
            mt->SetMultithreadProtected(TRUE);
        }

        ComPtr<IDXGIDevice> dxgi_device;
        hr = d3d_device.As(&dxgi_device);
        if (FAILED(hr)) {
            err = "QueryInterface(IDXGIDevice) failed";
            return false;
        }

        ComPtr<IDXGIAdapter> adapter;
        if (SUCCEEDED(dxgi_device->GetAdapter(&adapter))) {
            DXGI_ADAPTER_DESC desc{};
            if (SUCCEEDED(adapter->GetDesc(&desc))) {
                int len = WideCharToMultiByte(CP_UTF8, 0, desc.Description, -1, nullptr, 0, nullptr, nullptr);
                if (len > 1) {
                    adapter_name.resize(static_cast<size_t>(len - 1));
                    WideCharToMultiByte(CP_UTF8, 0, desc.Description, -1, adapter_name.data(), len, nullptr, nullptr);
                }
            }
            adapter->GetParent(IID_PPV_ARGS(&dxgi_factory));
        }

        if (!dxgi_factory) {
            hr = CreateDXGIFactory2(0, IID_PPV_ARGS(&dxgi_factory));
            if (FAILED(hr)) {
                err = "CreateDXGIFactory2 failed";
                return false;
            }
        }

        hr = DCompositionCreateDevice(dxgi_device.Get(), IID_PPV_ARGS(&dcomp_device));
        if (FAILED(hr)) {
            err = "DCompositionCreateDevice failed";
            return false;
        }
        return true;
    }

    // Where the frame is drawn in the client area. Fullscreen: fitted and centred. Otherwise at
    // its runtime size x UI scale, never stretched: while an edge is dragged the Windows window
    // runs ahead of the runtime's, and stretching showed squashed content (or, cut from a
    // stale rectangle, a strip of the macOS desktop). Left-edge drags align it to the right.
    WindowViewport frame_view(const WindowEntry& entry, int client_w, int client_h) {
        const int sw = entry.surface_w ? static_cast<int>(entry.surface_w) : entry.bounds.width;
        const int sh = entry.surface_h ? static_cast<int>(entry.surface_h) : entry.bounds.height;
        if (entry.fullscreen || entry.bounds.width <= 0 || entry.bounds.height <= 0)
            return window_viewport(client_w, client_h, sw, sh, entry.fullscreen);
        // Parity item 309: a maximized host
        // window aspect-fits and centres the
        // frame in the work-area client, as
        // Linux host-scales it, instead of
        // drawing at the tracked bounds in
        // the top-left over dead space.
        if (maximized_fit_drawing(
                entry.fullscreen,
                IsZoomed(entry.hwnd) != FALSE,
                entry.menu)) {
            const auto fit = host_maximized_fit_rect(
                client_w, client_h, sw, sh);
            return {fit.x, fit.y, fit.width, fit.height};
        }
        const float k = drawn_scale.load();
        const float d = std::max(0.25f, frame_density.load());
        // The frame at its true size (pixels / density x UI scale), top-left aligned; parts of
        // the window outside the runtime's screen stay empty instead of stretching the rest.
        WindowViewport v{0, 0, entry.bounds.width * k, entry.bounds.height * k};
        if (entry.surface_w && entry.surface_h) {
            v.width = std::min(v.width, entry.surface_w / d * k);
            v.height = std::min(v.height, entry.surface_h / d * k);
        }
        if (entry.anchor_right) v.x = client_w - v.width;
        return v;
    }

    void layout(WindowEntry& entry) {
        if (!entry.dcomp_visual || !entry.surface_w || !entry.surface_h) return;
        RECT client{}; GetClientRect(entry.hwnd, &client);
        const auto view = frame_view(entry, client.right, client.bottom);
        D2D_MATRIX_3X2_F transform{view.width / entry.surface_w, 0, 0, view.height / entry.surface_h, view.x, view.y};
        entry.dcomp_visual->SetTransform(transform);
        // Parity item 309: the black
        // letterbox backs the maximized fit
        // as well as fullscreen.
        const bool fitted = entry.fullscreen ||
            maximized_fit_drawing(
                entry.fullscreen,
                IsZoomed(entry.hwnd) != FALSE,
                entry.menu);
        if (fitted && !entry.background_visual) {
            if (SUCCEEDED(dcomp_device->CreateSurface(1, 1, DXGI_FORMAT_B8G8R8A8_UNORM,
                    DXGI_ALPHA_MODE_PREMULTIPLIED, &entry.background_surface))) {
                ComPtr<ID3D11Texture2D> texture; POINT offset{};
                if (SUCCEEDED(entry.background_surface->BeginDraw(nullptr, IID_PPV_ARGS(&texture), &offset))) {
                    const uint32_t black = 0xff000000;
                    D3D11_BOX box{static_cast<UINT>(offset.x), static_cast<UINT>(offset.y), 0,
                        static_cast<UINT>(offset.x + 1), static_cast<UINT>(offset.y + 1), 1};
                    d3d_context->UpdateSubresource(texture.Get(), 0, &box, &black, 4, 0);
                    entry.background_surface->EndDraw();
                    if (SUCCEEDED(dcomp_device->CreateVisual(&entry.background_visual))) {
                        entry.background_visual->SetContent(entry.background_surface.Get());
                        entry.root_visual->AddVisual(entry.background_visual.Get(), FALSE, entry.dcomp_visual.Get());
                    }
                }
            }
        }
        if (entry.background_visual) {
            D2D_MATRIX_3X2_F background{static_cast<float>(client.right), 0, 0, static_cast<float>(client.bottom), 0, 0};
            entry.background_visual->SetTransform(background);
            entry.background_visual->SetContent(fitted ? entry.background_surface.Get() : nullptr);
        }
        dcomp_device->Commit();
    }

    template<typename T> bool map_point(uint64_t wid, T& x, T& y) {
        std::lock_guard<std::recursive_mutex> lock(mutex);
        auto it = windows.find(wid); if (it == windows.end()) return false;
        auto& entry = *it->second;
        RECT client{}; GetClientRect(entry.hwnd, &client);
        const auto view = frame_view(entry, client.right, client.bottom);
        int mx = static_cast<int>(x), my = static_cast<int>(y);
        // Drawn-frame runtime points: the view covers the drawn part of the window.
        // Parity item 306: fullscreen mapped onto the full bounds while the
        // drawn surface is the screen-clipped crop, stretching coordinates
        // over the clipped strip; the source extent is the drawn crop in
        // points in every state (unclipped / no surface: the old bounds).
        int src_w, src_h;
        // Parity item 309: while maximized
        // the view is the fitted rectangle,
        // so the source extent is the drawn
        // crop (as in fullscreen), not
        // view / UI scale -- that would
        // inflate guest points by the fit.
        const bool fitted = entry.fullscreen ||
            maximized_fit_drawing(
                entry.fullscreen,
                IsZoomed(entry.hwnd) != FALSE,
                entry.menu);
        if (!fitted) {
            const float k = drawn_scale.load();
            src_w = std::max(1, static_cast<int>(std::lround(view.width / k)));
            src_h = std::max(1, static_cast<int>(std::lround(view.height / k)));
        } else {
            const float d = std::max(0.25f, frame_density.load());
            src_w = drawn_source_extent(entry.bounds.width,
                                        static_cast<int32_t>(entry.surface_w), d);
            src_h = drawn_source_extent(entry.bounds.height,
                                        static_cast<int32_t>(entry.surface_h), d);
        }
        const bool inside = viewport_point(view, src_w, src_h, mx, my);
        x = static_cast<T>(mx); y = static_cast<T>(my);
        return inside;
    }

    // Parity item 303: measure the actual frame
    // insets from the live window (exact at any
    // DPI/style); fullscreen, minimized and
    // maximized host states have no meaningful
    // frame to measure, so the last framed
    // measurement stands.
    void refresh_frame_insets(WindowEntry& entry) {
        if (!entry.hwnd || entry.fullscreen || IsIconic(entry.hwnd) ||
            IsZoomed(entry.hwnd))
            return;
        RECT window{}, client{};
        if (!GetWindowRect(entry.hwnd, &window) ||
            !GetClientRect(entry.hwnd, &client))
            return;
        POINT origin{client.left, client.top};
        if (!ClientToScreen(entry.hwnd, &origin)) return;
        if (client.right <= client.left ||
            client.bottom <= client.top)
            return;
        entry.frame_insets = frame_insets_from_rects(
            {window.left, window.top, window.right, window.bottom},
            {origin.x, origin.y, origin.x + (client.right - client.left),
             origin.y + (client.bottom - client.top)});
    }

    RECT display_rect(const WindowEntry& entry) {
        const float k = drawn_scale.load();
        RECT result{std::lround(entry.bounds.x * k), std::lround(entry.bounds.y * k), 0, 0};
        result.right = result.left + std::lround(entry.bounds.width * k);
        result.bottom = result.top + std::lround(entry.bounds.height * k);
        if (!entry.menu) {
            // Parity item 303: `result` is the
            // client rectangle; the window
            // rectangle expands by the frame.
            const auto host = window_rect_for_client(
                {result.left, result.top, result.right, result.bottom},
                entry.frame_insets);
            return {host.left, host.top, host.right, host.bottom};
        }
        for (const auto& [id, parent] : windows) {
            if (!parent->fullscreen || parent->pid != entry.pid) continue;
            RECT client{}, screen{}; GetClientRect(parent->hwnd, &client); GetWindowRect(parent->hwnd, &screen);
            const auto view = window_viewport(client.right, client.bottom, parent->bounds.width, parent->bounds.height, true);
            const float scale = view.width / parent->bounds.width;
            result.left = screen.left + static_cast<LONG>(view.x + (entry.bounds.x - parent->bounds.x) * scale);
            result.top = screen.top + static_cast<LONG>(view.y + (entry.bounds.y - parent->bounds.y) * scale);
            result.right = result.left + static_cast<LONG>(entry.bounds.width * scale);
            result.bottom = result.top + static_cast<LONG>(entry.bounds.height * scale);
            break;
        }
        // Parity item 303: menu windows are
        // popups (zero insets), expanded the
        // same way for uniformity.
        const auto host = window_rect_for_client(
            {result.left, result.top, result.right, result.bottom},
            entry.frame_insets);
        return {host.left, host.top, host.right, host.bottom};
    }

    // Parity item 311: fill a Maximize
    // window-action (mode 1 = resize the
    // guest to the host aspect, mode 2 =
    // restore its pre-maximize bounds) when
    // the shared host-fs decision says one
    // is due. Menu windows never resize the
    // guest. The caller sends the event
    // after releasing the mutex, like the
    // Move/Resize path. Bridge windows
    // forward it to the guest agent (which
    // already implements both modes for
    // Linux); streamer windows drag the
    // guest window to the aspect rectangle
    // over QMP (item 312).
    bool host_fs_event(WindowEntry& entry, uint64_t wid,
                       bool active, int client_w, int client_h,
                       proto::WindowActionEvent& ev) {
        if (entry.menu) return false;
        const int32_t mode = host_fs_guest_mode(
            entry.fs_guest, active, client_w, client_h);
        if (!mode) return false;
        ev = {};
        ev.window_id = wid;
        ev.action = static_cast<uint32_t>(
            proto::WindowActionKind::Maximize);
        ev.arg1 = client_w;
        ev.arg2 = client_h;
        ev.arg3 = mode;
        return true;
    }

    // Parity item 315: apply the shared
    // guest-minimize decision to the host
    // window. Minimize keeps the taskbar
    // icon (SW_MINIMIZE when shown,
    // SW_SHOWMINNOACTIVE when hidden, e.g.
    // created guest-minimized or returning
    // from Desktop mode); the old code
    // SW_HIDE'd a guest-minimized window
    // and its icon vanished. Returns the
    // action taken.
    int32_t apply_guest_minimize(WindowEntry& entry) {
        if (!entry.hwnd) return 0;
        const int32_t action =
            guest_minimize_sync_action(
                entry.guest_min, entry.visible,
                entry.style_flags,
                windows_visible.load(),
                IsIconic(entry.hwnd) != FALSE,
                IsWindowVisible(entry.hwnd) != FALSE);
        if (action == 1)
            ShowWindow(entry.hwnd,
                       IsWindowVisible(entry.hwnd)
                           ? SW_MINIMIZE
                           : SW_SHOWMINNOACTIVE);
        else if (action == 2)
            ShowWindow(entry.hwnd, SW_HIDE);
        else if (action == 3)
            ShowWindow(entry.hwnd, SW_SHOWNOACTIVATE);
        return action;
    }

    void toggle_fullscreen(uint64_t wid) {
        proto::WindowActionEvent fs_ev{};
        bool fs_due = false;
        {
        std::lock_guard<std::recursive_mutex> lock(mutex);
        auto it = windows.find(wid); if (it == windows.end() || it->second->menu) return;
        auto& entry = *it->second;
        if (!entry.fullscreen) {
            GetWindowRect(entry.hwnd, &entry.restored_rect);
            entry.restored_style = GetWindowLongPtrW(entry.hwnd, GWL_STYLE);
            MONITORINFO monitor{sizeof(monitor)};
            if (!GetMonitorInfoW(MonitorFromWindow(entry.hwnd, MONITOR_DEFAULTTONEAREST), &monitor)) return;
            entry.fullscreen = true;
            SetWindowLongPtrW(entry.hwnd, GWL_STYLE, (entry.restored_style & ~(WS_CAPTION | WS_THICKFRAME | WS_BORDER)) | WS_POPUP);
            SetWindowPos(entry.hwnd, HWND_TOP, monitor.rcMonitor.left, monitor.rcMonitor.top,
                monitor.rcMonitor.right - monitor.rcMonitor.left, monitor.rcMonitor.bottom - monitor.rcMonitor.top,
                SWP_FRAMECHANGED | SWP_NOOWNERZORDER);
            // Parity item 311: entering fullscreen
            // resizes the guest to the monitor
            // aspect (Linux green button), so the
            // fitted frame fills the monitor with
            // no letterbox.
            fs_due = host_fs_event(
                entry, wid, true,
                monitor.rcMonitor.right - monitor.rcMonitor.left,
                monitor.rcMonitor.bottom - monitor.rcMonitor.top,
                fs_ev);
        } else {
            entry.fullscreen = false;
            SetWindowLongPtrW(entry.hwnd, GWL_STYLE, entry.restored_style);
            const auto display = display_rect(entry);
            SetWindowPos(entry.hwnd, nullptr, entry.restored_rect.left, entry.restored_rect.top,
                display.right - display.left, display.bottom - display.top, SWP_FRAMECHANGED | SWP_NOZORDER | SWP_NOOWNERZORDER);
            // Parity item 311: leaving fullscreen
            // restores the guest bounds, unless
            // the window is still maximized, in
            // which case the maximized client
            // aspect applies instead (Linux
            // re-applies it from the configure;
            // the nested WM_SIZE or the next sync
            // may already have sent it, and the
            // shared decision dedupes).
            RECT client{};
            GetClientRect(entry.hwnd, &client);
            fs_due = host_fs_event(
                entry, wid, IsZoomed(entry.hwnd) != FALSE,
                client.right - client.left,
                client.bottom - client.top, fs_ev);
        }
        layout(entry);
        SetForegroundWindow(entry.hwnd);
        for (auto& [id, child] : windows) if (child->menu && child->pid == entry.pid) {
            const auto rect = display_rect(*child);
            SetWindowPos(child->hwnd, nullptr, rect.left, rect.top, rect.right - rect.left, rect.bottom - rect.top,
                SWP_NOZORDER | SWP_NOACTIVATE);
            layout(*child);
        }
        }
        if (fs_due && callbacks.on_window_action)
            callbacks.on_window_action(fs_ev);
    }

    // Parity item 290: name a swapchain /
    // DirectComposition wiring failure once per
    // window instead of leaving a blank window
    // whose every present fails silently.
    bool swapchain_failed(WindowEntry& entry) {
        const std::string warning =
            compositor_swapchain_warning(
                false, entry.swapchain_warned);
        if (!warning.empty() &&
            !create_failure_log_path.empty())
            std::ofstream(create_failure_log_path,
                          std::ios::app)
                << warning << "\n";
        entry.swapchain_warned = true;
        return false;
    }

    bool ensure_swapchain(WindowEntry& entry, uint32_t w, uint32_t h) {
        if (w == 0) w = 1;
        if (h == 0) h = 1;
        if (entry.swap_chain && entry.surface_w == w && entry.surface_h == h) {
            { entry.swapchain_warned = false; return true; }
        }
        if (entry.swap_chain) {
            HRESULT hr = entry.swap_chain->ResizeBuffers(2, w, h, DXGI_FORMAT_B8G8R8A8_UNORM, 0);
            if (SUCCEEDED(hr)) {
                entry.surface_w = w;
                entry.surface_h = h;
                layout(entry);
                { entry.swapchain_warned = false; return true; }
            }
            entry.swap_chain.Reset();
        }

        DXGI_SWAP_CHAIN_DESC1 scd{};
        scd.Width = w;
        scd.Height = h;
        scd.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
        scd.SampleDesc.Count = 1;
        scd.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
        scd.BufferCount = 2;
        scd.SwapEffect = DXGI_SWAP_EFFECT_FLIP_SEQUENTIAL;
        scd.AlphaMode = DXGI_ALPHA_MODE_PREMULTIPLIED;

        HRESULT hr = dxgi_factory->CreateSwapChainForComposition(
            d3d_device.Get(), &scd, nullptr, &entry.swap_chain
        );
        if (FAILED(hr)) return swapchain_failed(entry);

        if (!entry.dcomp_target) {
            hr = dcomp_device->CreateTargetForHwnd(entry.hwnd, TRUE, &entry.dcomp_target);
            if (FAILED(hr)) {
                entry.swap_chain.Reset();
                return swapchain_failed(entry);
            }
        }
        if (!entry.dcomp_visual) {
            hr = dcomp_device->CreateVisual(&entry.dcomp_visual);
            if (FAILED(hr)) {
                entry.swap_chain.Reset();
                return swapchain_failed(entry);
            }
        }
        entry.dcomp_visual->SetContent(entry.swap_chain.Get());
        // Scaled windows (Settings > Mac app size, fullscreen): bilinear, not blocky pixels.
        entry.dcomp_visual->SetBitmapInterpolationMode(DCOMPOSITION_BITMAP_INTERPOLATION_MODE_LINEAR);
        if (!entry.root_visual) {
            if (FAILED(dcomp_device->CreateVisual(&entry.root_visual))) {
                entry.swap_chain.Reset();
                return swapchain_failed(entry);
            }
            entry.root_visual->AddVisual(entry.dcomp_visual.Get(), TRUE, nullptr);
        }
        entry.dcomp_target->SetRoot(entry.root_visual.Get());
        dcomp_device->Commit();

        entry.surface_w = w;
        entry.surface_h = h;
        layout(entry);
        { entry.swapchain_warned = false; return true; }
    }

    static LRESULT CALLBACK WindowProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
        auto* self = reinterpret_cast<Impl*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
        if (!self) return DefWindowProcW(hwnd, msg, wParam, lParam);

        if (hwnd == self->control_hwnd) {
            if (msg == WM_LSM_CREATE_OR_UPDATE) {
                std::unique_ptr<CreateUpdatePayload> p(reinterpret_cast<CreateUpdatePayload*>(lParam));
                self->handle_create_or_update(p->desc, p->title);
                return 0;
            } else if (msg == WM_LSM_DESTROY) {
                uint64_t wid = static_cast<uint64_t>(wParam);
                self->handle_destroy(wid);
                return 0;
            } else if (msg == WM_LSM_SET_VISIBLE) {
                // On the pump thread, which owns the rootless
                // windows: ShowWindow from another thread sends
                // WM_SHOWWINDOW synchronously and waits for this
                // thread, whose WindowProc takes the same mutex
                // the caller held -- a deadlock that wedged the
                // daemon's HTTP loop on a display-mode toggle
                // (2026-12-26, G83).
                const bool visible = wParam != 0;
                std::lock_guard<std::recursive_mutex> lock(self->mutex);
                for (auto& [id, entry] : self->windows) {
                    if (!entry->hwnd) continue;
                    if (!visible) {
                        ShowWindow(entry->hwnd, SW_HIDE);
                        continue;
                    }
                    // Parity item 316: returning to
                    // Window mode restores the state
                    // the user left each window in
                    // (shared window_mode_return_action):
                    // a host/guest-minimized window
                    // comes back as a taskbar icon
                    // (SW_SHOWMINNOACTIVE) instead of
                    // being un-minimized by a SW_SHOWNA
                    // fallback or staying hidden with
                    // no icon, a normal or
                    // restore-pending window shows
                    // without activation, and a
                    // transient invisible window stays
                    // hidden.
                    const int32_t action =
                        window_mode_return_action(
                            entry->visible,
                            entry->style_flags,
                            IsIconic(entry->hwnd) != FALSE,
                            entry->guest_min.restore_pending);
                    if (guest_minimized_descriptor(
                            entry->visible,
                            entry->style_flags))
                        entry->guest_min.guest_minimized =
                            true;
                    else
                        entry->guest_min = {};
                    if (!IsWindowVisible(entry->hwnd)) {
                        if (action == 1)
                            ShowWindow(entry->hwnd,
                                       SW_SHOWNA);
                        else if (action == 2)
                            ShowWindow(entry->hwnd,
                                       SW_SHOWMINNOACTIVE);
                    }
                }
                return 0;
            } else if (msg == WM_LSM_QUIT) {
                PostQuitMessage(0);
                return 0;
            } else if (msg == WM_LSM_RESCALE) {
                // Geometry only arrives when a window changes in the runtime: apply the new
                // scale to the open windows now (size, drawing and input mapping together).
                std::lock_guard<std::recursive_mutex> lock(self->mutex);
                self->drawn_scale.store(self->ui_scale.load());
                for (auto& [id, entry] : self->windows) {
                    if (!entry->hwnd) continue;
                    // Parity item 310: expire
                    // leftover restore echoes
                    // (and arm the gate for a
                    // maximized window) before
                    // placement, whose nested
                    // Move/Size then reads as a
                    // sync echo, not a restore.
                    window_restore_echo_expire(
                        entry->restore_gate,
                        IsZoomed(entry->hwnd) != FALSE);
                    // Parity item 308: a maximized
                    // window keeps its work-area
                    // rectangle; placing it at the
                    // guest bounds undid the
                    // maximize (layout below still
                    // redraws at the new scale).
                    if (window_sync_placement_due(
                            entry->in_move,
                            entry->fullscreen,
                            IsZoomed(entry->hwnd) != FALSE)) {
                        self->refresh_frame_insets(*entry);
                        const auto display = self->display_rect(*entry);
                        SetWindowPos(entry->hwnd, nullptr, display.left, display.top, display.right - display.left,
                                     display.bottom - display.top, SWP_NOZORDER | SWP_NOACTIVATE | SWP_NOOWNERZORDER);
                    }
                    self->layout(*entry);
                }
                return 0;
            }
            return DefWindowProcW(hwnd, msg, wParam, lParam);
        }

        uint64_t wid = 0;
        {
            std::lock_guard<std::recursive_mutex> lock(self->mutex);
            auto it = self->hwnd_to_id.find(hwnd);
            if (it != self->hwnd_to_id.end()) wid = it->second;
        }
        if (wid == 0) return DefWindowProcW(hwnd, msg, wParam, lParam);

        switch (msg) {
            case WM_DROPFILES: {
                HDROP drop = reinterpret_cast<HDROP>(wParam);
                std::vector<std::wstring> paths;
                const UINT count = DragQueryFileW(drop, 0xFFFFFFFF, nullptr, 0);
                for (UINT i = 0; i < count && i < 64; ++i) {
                    const UINT len = DragQueryFileW(drop, i, nullptr, 0);
                    std::wstring path(len, L'\0');
                    if (len && DragQueryFileW(drop, i, path.data(), len + 1)) paths.push_back(path);
                }
                DragFinish(drop);
                if (!paths.empty() && self->callbacks.on_files_dropped) self->callbacks.on_files_dropped(wid, paths);
                return 0;
            }
            case WM_CLOSE:
                if (self->callbacks.on_window_action) {
                    proto::WindowActionEvent ev{};
                    ev.window_id = wid;
                    ev.action = static_cast<uint32_t>(proto::WindowActionKind::Close);
                    self->callbacks.on_window_action(ev);
                }
                return 0;
            case WM_SETFOCUS:
            case WM_KILLFOCUS: {
                bool focused = (msg == WM_SETFOCUS);
                {
                    std::lock_guard<std::recursive_mutex> lock(self->mutex);
                    if (auto it = self->windows.find(wid); it != self->windows.end()) {
                        it->second->focused = focused;
                    }
                }
                if (focused && self->callbacks.on_window_action) {
                    proto::WindowActionEvent ev{};
                    ev.window_id = wid;
                    ev.action = static_cast<uint32_t>(proto::WindowActionKind::Focus);
                    self->callbacks.on_window_action(ev);
                }
                if (!focused && self->callbacks.on_focus_lost) {
                    bool to_own = false;   // focus moving to another app window keeps keys held
                    { std::lock_guard<std::recursive_mutex> lock(self->mutex);
                      to_own = wParam && self->hwnd_to_id.count(reinterpret_cast<HWND>(wParam)) != 0; }
                    if (!to_own) self->callbacks.on_focus_lost(wid);
                }
                break;
            }
            case WM_CAPTURECHANGED:
            case WM_CANCELMODE: {
                // Parity item 300: capture stolen
                // (Alt-Tab, UAC, lock) or a cancelled
                // modal loop means the button-up (and
                // possibly key-up) will never arrive
                // here, so held input must be
                // released in the guest exactly as on
                // focus lost. Capture moving to one
                // of our own windows keeps input held
                // (as with WM_KILLFOCUS above), and
                // our own ReleaseCapture after a
                // normal button-up is suppressed --
                // otherwise a key still physically
                // held would be released in the guest
                // by an ordinary click. A second call
                // (WM_CANCELMODE, then the capture
                // change it causes) finds nothing
                // held and is harmless.
                if (msg == WM_CAPTURECHANGED &&
                    self->suppress_capture_changed.exchange(false))
                    break;
                bool to_own = false;
                if (msg == WM_CAPTURECHANGED && lParam) {
                    std::lock_guard<std::recursive_mutex> lock(self->mutex);
                    to_own = self->hwnd_to_id.count(
                                 reinterpret_cast<HWND>(lParam)) != 0;
                }
                if (!to_own && self->callbacks.on_focus_lost)
                    self->callbacks.on_focus_lost(wid);
                break;
            }
            case WM_NCHITTEST:
                if (self->callbacks.hit_caption && (GetWindowLongW(hwnd, GWL_STYLE) & WS_POPUP) &&
                    !(GetWindowLongW(hwnd, GWL_EXSTYLE) & WS_EX_NOACTIVATE)) {
                    POINT pt{GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam)};
                    ScreenToClient(hwnd, &pt);
                    if (self->callbacks.on_resize) {
                        // Resize band along the left, right and bottom edges (the top is the
                        // title bar: a press there in macOS moves the window).
                        std::lock_guard<std::recursive_mutex> lock(self->mutex);
                        auto it = self->windows.find(wid);
                        if (it != self->windows.end() && !it->second->menu && !it->second->fullscreen &&
                            !IsZoomed(hwnd)) {
                            RECT client{}; GetClientRect(hwnd, &client);
                            // Parity item 305: pt is in
                            // host client pixels, so the
                            // 52-point caption band the
                            // resize band must stay below
                            // scales with the UI scale
                            // (as the band width already
                            // did); a bare 52 stole the
                            // title bar's edges at scale
                            // 2 and left a dead strip
                            // below it at scale 0.5.
                            const float scale = self->drawn_scale.load();
                            const int band = resize_band_host_px(scale);
                            const bool below_caption =
                                resize_band_below_caption(pt.y, scale);
                            const bool l = pt.x < band, r = pt.x >= client.right - band;
                            const bool b = pt.y >= client.bottom - band && below_caption;
                            if (b && l) return HTBOTTOMLEFT;
                            if (b && r) return HTBOTTOMRIGHT;
                            if (b) return HTBOTTOM;
                            if (below_caption && l) return HTLEFT;
                            if (below_caption && r) return HTRIGHT;
                        }
                    }
                    if (!self->map_point(wid, pt.x, pt.y)) return HTCLIENT;
                    int ht = self->callbacks.hit_caption(wid, pt.x, pt.y);
                    { std::lock_guard<std::recursive_mutex> lock(self->mutex);
                      if (self->windows.at(wid)->fullscreen && ht == HTCAPTION) return HTCLIENT; }
                    return ht ? ht : HTCLIENT;
                }
                break;
            case WM_NCLBUTTONDOWN:
                if (wParam == HTMINBUTTON) { ShowWindow(hwnd, SW_MINIMIZE); return 0; }
                if (wParam == HTMAXBUTTON) { self->toggle_fullscreen(wid); return 0; }
                if (wParam == HTCLOSE) return 0;
                if (wParam == HTLEFT || wParam == HTRIGHT || wParam == HTBOTTOM ||
                    wParam == HTBOTTOMLEFT || wParam == HTBOTTOMRIGHT) {
                    // A borderless popup has no sizing frame: start Windows' size loop for that
                    // edge (SC_SIZE + WMSZ_*, which is the hit-test code minus 9).
                    SendMessageW(hwnd, WM_SYSCOMMAND, SC_SIZE + (wParam - 9), lParam);
                    return 0;
                }
                if (wParam == HTCAPTION && self->callbacks.on_mouse_button) {
                    // The press goes to the app at once (a toolbar button reacts on press, not
                    // after the release). Windows' drag detection then decides: the mouse moved
                    // past the drag threshold -> release in the app, native Windows move
                    // (instant); released in place -> the release goes to the app (a click).
                    POINT pt{GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam)};
                    POINT cpt = pt;
                    ScreenToClient(hwnd, &cpt);
                    self->map_point(wid, cpt.x, cpt.y);
                    proto::InputMouseButtonEvent ev{};
                    ev.window_id = wid;
                    ev.x = cpt.x;
                    ev.y = cpt.y;
                    ev.button = 0;
                    ev.modifiers = current_modifiers();
                    ev.pressed = 1;
                    self->callbacks.on_mouse_button(ev);
                    bool drag = DragDetect(hwnd, pt) != FALSE;
                    ev.pressed = 0;
                    self->callbacks.on_mouse_button(ev);
                    if (drag && (GetAsyncKeyState(VK_LBUTTON) & 0x8000))
                        return DefWindowProcW(hwnd, msg, wParam, lParam);   // still held: move the window
                    return 0;
                }
                break;
            case WM_NCRBUTTONDOWN: case WM_NCRBUTTONUP: case WM_NCRBUTTONDBLCLK:
            case WM_NCMBUTTONDOWN: case WM_NCMBUTTONUP: case WM_NCMBUTTONDBLCLK:
            // Parity item 318: side buttons over
            // the caption arrive as WM_NCXBUTTON*
            // (the hit-test answers HTCAPTION),
            // not the client WM_XBUTTON* of item
            // 313, and fell to DefWindowProc.
            case WM_NCXBUTTONDOWN: case WM_NCXBUTTONUP:
            case WM_NCXBUTTONDBLCLK: {
                const bool xbutton = msg == WM_NCXBUTTONDOWN ||
                    msg == WM_NCXBUTTONUP || msg == WM_NCXBUTTONDBLCLK;
                if (self->callbacks.on_mouse_button) {
                    const auto nc = windows_nonclient_mouse_button(
                        msg, GET_XBUTTON_WPARAM(wParam));
                    // An undefined X id is dropped,
                    // like the client path (item 313).
                    if (nc.button < 0) return TRUE;
                    POINT pt{GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam)};
                    ScreenToClient(hwnd, &pt);
                    if (!self->map_point(wid, pt.x, pt.y))
                        return xbutton ? TRUE : 0;
                    proto::InputMouseButtonEvent ev{};
                    ev.window_id = wid; ev.x = pt.x; ev.y = pt.y;
                    ev.button = static_cast<uint8_t>(nc.button);
                    ev.pressed = nc.pressed ? 1 : 0;
                    ev.clicks = static_cast<uint16_t>(nc.clicks);
                    ev.modifiers = current_modifiers();
                    self->callbacks.on_mouse_button(ev);
                }
                // WM_NCXBUTTON* asks for TRUE when handled.
                return xbutton ? TRUE : 0;
            }
            case WM_NCLBUTTONUP:
                if (wParam == HTMINBUTTON || wParam == HTMAXBUTTON || wParam == HTCLOSE) return 0;
                break;
            case WM_NCLBUTTONDBLCLK:
                // No Windows maximize (the guest owns the window's size). The second click of a
                // double-click on the bar goes to the app, which then sees a double-click.
                if (wParam == HTCAPTION && self->callbacks.on_mouse_button) {
                    POINT pt{GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam)};
                    ScreenToClient(hwnd, &pt);
                    self->map_point(wid, pt.x, pt.y);
                    proto::InputMouseButtonEvent ev{};
                    ev.window_id = wid;
                    ev.x = pt.x;
                    ev.y = pt.y;
                    ev.modifiers = current_modifiers();
                    ev.pressed = 1;
                    self->callbacks.on_mouse_button(ev);
                    ev.pressed = 0;
                    self->callbacks.on_mouse_button(ev);
                }
                return 0;
            case WM_ENTERSIZEMOVE:
            case WM_EXITSIZEMOVE: {
                // While the user drags, Windows owns the position: runtime updates must not
                // move the window back under the mouse (that made drags stutter).
                int ended_edge = 0; RECT last{};
                WindowFrameInsets insets{};
                {
                    std::lock_guard<std::recursive_mutex> lock(self->mutex);
                    if (auto it = self->windows.find(wid); it != self->windows.end()) {
                        auto& e = *it->second;
                        e.in_move = (msg == WM_ENTERSIZEMOVE);
                        insets = e.frame_insets;
                        if (msg == WM_EXITSIZEMOVE && e.sizing_edge) {
                            ended_edge = e.sizing_edge;
                            e.sizing_edge = 0;
                            GetWindowRect(hwnd, &last);
                            // The next geometry update from the runtime (~100 ms) sets the final
                            // size and place: the runtime may have refused the size (fixed-size
                            // windows, minimum sizes). Snapping now would flash the old size.
                        }
                    }
                }
                if (ended_edge && self->callbacks.on_resize) {
                    const float k = self->drawn_scale.load();
                    // Parity item 303: the drag
                    // geometry is the client
                    // rectangle (guest origin/size),
                    // not the framed window rect.
                    const auto client = client_rect_for_window(
                        {last.left, last.top, last.right, last.bottom}, insets);
                    self->callbacks.on_resize(wid, 2, ended_edge, std::lround(client.left / k), std::lround(client.top / k),
                                              std::lround((client.right - client.left) / k), std::lround((client.bottom - client.top) / k));
                }
                break;
            }
            case WM_SIZING: {
                if (!self->callbacks.on_resize) break;
                const RECT* r = reinterpret_cast<const RECT*>(lParam);
                const int edge = static_cast<int>(wParam);
                int phase = 1;
                WindowFrameInsets insets{};
                {
                    std::lock_guard<std::recursive_mutex> lock(self->mutex);
                    auto it = self->windows.find(wid);
                    if (it == self->windows.end() || it->second->menu || it->second->fullscreen) break;
                    auto& e = *it->second;
                    if (!e.sizing_edge) { e.sizing_edge = edge; phase = 0; }
                    e.anchor_right = edge == WMSZ_LEFT || edge == WMSZ_BOTTOMLEFT;
                    insets = e.frame_insets;
                }
                const float k = self->drawn_scale.load();
                // Parity item 303: as above, report
                // the proposed client rectangle.
                const auto client = client_rect_for_window(
                    {r->left, r->top, r->right, r->bottom}, insets);
                self->callbacks.on_resize(wid, phase, edge, std::lround(client.left / k), std::lround(client.top / k),
                                          std::lround((client.right - client.left) / k), std::lround((client.bottom - client.top) / k));
                break;
            }
            case WM_MOVE:
            case WM_SIZE: {
                // Parity item 301: a geometry
                // matching the tracked bounds is a
                // sync echo, not a user drag, so
                // it is not sent. Fullscreen/
                // minimized are host states, not
                // guest geometry. Parity item 303:
                // the args are the client
                // rectangle in runtime points
                // (guest origin/size; display_rect
                // places the client there and
                // expands the window by the
                // frame), which for a popup is
                // the window rectangle as before.
                proto::WindowRect tracked{};
                bool have_tracked = false;
                bool fullscreen = false;
                bool restore_echo = false;
                bool guest_restore_due = false;
                proto::WindowActionEvent fs_ev{};
                bool fs_due = false;
                {
                    std::lock_guard<std::recursive_mutex> lock(self->mutex);
                    auto it = self->windows.find(wid);
                    if (it != self->windows.end()) {
                        tracked = it->second->bounds;
                        have_tracked = true;
                        fullscreen = it->second->fullscreen;
                        if (msg == WM_SIZE) self->layout(*it->second);
                        // Parity item 310: the
                        // maximized work-area
                        // Move/Size (item 304) and
                        // the first Move/Size of
                        // the restore that follows
                        // it are host-state echoes:
                        // the restore rectangle is
                        // the pre-maximize one, so
                        // sending it would roll the
                        // guest back over bounds /
                        // scale changes made while
                        // maximized. The next sync
                        // places the window at the
                        // tracked bounds instead.
                        if (!fullscreen)
                            restore_echo =
                                window_restore_echo_suppress(
                                    it->second->restore_gate,
                                    msg == WM_MOVE,
                                    IsZoomed(hwnd) != FALSE);
                        // Parity item 311: host
                        // maximize/restore drives the
                        // guest aspect resize (Linux
                        // apply_host_fs_state from
                        // the configure), even though
                        // the Move/Size itself is a
                        // suppressed host-state echo
                        // above. Minimized keeps the
                        // applied state: un-minimizing
                        // back to maximized must not
                        // restore the guest first.
                        // Fullscreen is owned by
                        // toggle_fullscreen.
                        if (!fullscreen && !IsIconic(hwnd)) {
                            RECT client{};
                            if (GetClientRect(hwnd, &client))
                                fs_due = self->host_fs_event(
                                    *it->second, wid,
                                    IsZoomed(hwnd) != FALSE,
                                    client.right - client.left,
                                    client.bottom - client.top,
                                    fs_ev);
                        }
                        // Parity item 315: the user
                        // restored the host window
                        // (taskbar click; SIZE_RESTORED,
                        // or SIZE_MAXIMIZED when it
                        // comes back maximized) of a
                        // guest-minimized window:
                        // Restore reaches the guest
                        // like Linux
                        // note_host_restored_locked.
                        // Minimizing again clears the
                        // pending flag so the next
                        // restore retries. A host-only
                        // minimize sends nothing.
                        if (msg == WM_SIZE &&
                            wParam == SIZE_MINIMIZED)
                            guest_minimize_host_minimized(
                                it->second->guest_min);
                        else if (msg == WM_SIZE &&
                                 (wParam == SIZE_RESTORED ||
                                  wParam == SIZE_MAXIMIZED) &&
                                 !IsIconic(hwnd))
                            guest_restore_due =
                                guest_minimize_host_restored(
                                    it->second->guest_min);
                    }
                }
                if (guest_restore_due &&
                    self->callbacks.on_window_action) {
                    proto::WindowActionEvent ev{};
                    ev.window_id = wid;
                    ev.action = static_cast<uint32_t>(
                        proto::WindowActionKind::Restore);
                    self->callbacks.on_window_action(ev);
                }
                if (fs_due && self->callbacks.on_window_action)
                    self->callbacks.on_window_action(fs_ev);
                if (fullscreen) return 0;
                if (restore_echo) break;
                // Parity item 304: minimized is
                // a host state like fullscreen
                // (item 301): its size is not
                // guest geometry.
                if (msg == WM_SIZE &&
                    !window_size_action_due(
                        static_cast<int32_t>(wParam)))
                    break;
                if (!self->callbacks.on_window_action) break;
                RECT client{};
                if (!GetClientRect(hwnd, &client)) break;
                POINT origin{client.left, client.top};
                if (!ClientToScreen(hwnd, &origin)) break;
                RECT rect{origin.x, origin.y,
                          origin.x + (client.right - client.left),
                          origin.y + (client.bottom - client.top)};
                const float k = self->drawn_scale.load();
                proto::WindowActionEvent ev{};
                ev.window_id = wid;
                if (msg == WM_MOVE) {
                    ev.action = static_cast<uint32_t>(proto::WindowActionKind::Move);
                    ev.arg1 = window_geometry_points(rect.left, k);
                    ev.arg2 = window_geometry_points(rect.top, k);
                    if (have_tracked &&
                        !window_geometry_action_due(
                            tracked.x, tracked.y, ev.arg1, ev.arg2))
                        break;
                } else {
                    ev.action = static_cast<uint32_t>(proto::WindowActionKind::Resize);
                    ev.arg1 = window_geometry_points(
                        rect.right - rect.left, k);
                    ev.arg2 = window_geometry_points(
                        rect.bottom - rect.top, k);
                    if (have_tracked &&
                        !window_geometry_action_due(
                            tracked.width, tracked.height,
                            ev.arg1, ev.arg2))
                        break;
                }
                self->callbacks.on_window_action(ev);
                break;
            }
            case WM_MOUSEMOVE:
                if (self->callbacks.on_mouse_move) {
                    proto::InputMouseMoveEvent ev{};
                    ev.window_id = wid;
                    ev.x = GET_X_LPARAM(lParam);
                    ev.y = GET_Y_LPARAM(lParam);
                    self->map_point(wid, ev.x, ev.y);
                    ev.modifiers = current_modifiers();
                    self->callbacks.on_mouse_move(ev);
                }
                return 0;
            case WM_LBUTTONDOWN: case WM_LBUTTONUP:
            case WM_RBUTTONDOWN: case WM_RBUTTONUP:
            case WM_MBUTTONDOWN: case WM_MBUTTONUP:
            case WM_LBUTTONDBLCLK: case WM_RBUTTONDBLCLK: case WM_MBUTTONDBLCLK:
            // Parity item 313: side buttons
            // (back/forward) were not handled
            // at all and fell to DefWindowProc.
            case WM_XBUTTONDOWN: case WM_XBUTTONUP:
            case WM_XBUTTONDBLCLK: {
                const bool xbutton = msg == WM_XBUTTONDOWN ||
                    msg == WM_XBUTTONUP || msg == WM_XBUTTONDBLCLK;
                const bool pressed = msg != WM_LBUTTONUP && msg != WM_RBUTTONUP &&
                    msg != WM_MBUTTONUP && msg != WM_XBUTTONUP;
                // Keep receiving moves while a button is held (drags that leave the window).
                if (pressed) SetCapture(hwnd);
                else if (!(wParam & (MK_LBUTTON | MK_RBUTTON | MK_MBUTTON |
                                     MK_XBUTTON1 | MK_XBUTTON2))) {
                    // Item 300: this release is ours,
                    // not a capture steal. The flag is
                    // consumed by the WM_CAPTURECHANGED
                    // this raises (only set while we
                    // hold capture, so one is raised).
                    if (GetCapture() == hwnd)
                        self->suppress_capture_changed.store(true);
                    ReleaseCapture();
                }
                if (self->callbacks.on_mouse_button) {
                    proto::InputMouseButtonEvent ev{};
                    ev.window_id = wid;
                    ev.x = GET_X_LPARAM(lParam);
                    ev.y = GET_Y_LPARAM(lParam);
                    if (!self->map_point(wid, ev.x, ev.y) && pressed)
                        return xbutton ? TRUE : 0;
                    if (xbutton) {
                        const int32_t button =
                            mouse_button_from_windows_xbutton(
                                GET_XBUTTON_WPARAM(wParam));
                        if (button < 0) return TRUE;
                        ev.button = static_cast<uint8_t>(button);
                    } else {
                        ev.button = (msg == WM_LBUTTONDOWN || msg == WM_LBUTTONUP || msg == WM_LBUTTONDBLCLK) ? 0
                                  : (msg == WM_RBUTTONDOWN || msg == WM_RBUTTONUP || msg == WM_RBUTTONDBLCLK) ? 1 : 2;
                    }
                    ev.pressed = pressed ? 1 : 0;
                    ev.clicks = (msg == WM_LBUTTONDBLCLK || msg == WM_RBUTTONDBLCLK ||
                                 msg == WM_MBUTTONDBLCLK || msg == WM_XBUTTONDBLCLK) ? 2 : 1;
                    ev.modifiers = current_modifiers();
                    self->callbacks.on_mouse_button(ev);
                }
                // WM_XBUTTON* asks for TRUE when handled.
                return xbutton ? TRUE : 0;
            }
            case WM_MOUSEWHEEL:
            case WM_MOUSEHWHEEL:
                // Parity item 302: the horizontal
                // wheel (tilt / sideways touchpad
                // scroll) was not handled at all, so
                // it never reached the guest. Its
                // delta is positive to the right;
                // horizontal_wheel_delta_x converts
                // it to the shared delta_x sign.
                if (self->callbacks.on_scroll) {
                    proto::InputScrollEvent ev{};
                    ev.window_id = wid;
                    POINT point{GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam)};
                    ScreenToClient(hwnd, &point);
                    ev.x = point.x; ev.y = point.y;
                    if (!self->map_point(wid, ev.x, ev.y)) return 0;
                    if (msg == WM_MOUSEHWHEEL)
                        ev.delta_x = horizontal_wheel_delta_x(
                            GET_WHEEL_DELTA_WPARAM(wParam),
                            WHEEL_DELTA);
                    else
                        ev.delta_y = static_cast<float>(GET_WHEEL_DELTA_WPARAM(wParam)) / static_cast<float>(WHEEL_DELTA);
                    ev.modifiers = current_modifiers();
                    self->callbacks.on_scroll(ev);
                }
                return 0;
            case WM_DPICHANGED: {
                // Mixed-DPI move: in auto, adopt the new monitor's DPI as
                // the display scale and re-place every window; a manual
                // scale is left alone. Suggested rect is not applied:
                // guest geometry owns size/position.
                if (self->scale_auto.load()) {
                    const float k = static_cast<float>(LOWORD(wParam)) / 96.0f;
                    if (k >= 0.5f && k <= 3.0f && k != self->ui_scale.load()) {
                        self->ui_scale.store(k);
                        // Parity item 288: a failed
                        // rescale post stays pending;
                        // the next set_ui_scale with
                        // this value retries it (the
                        // k check above would
                        // otherwise never re-post).
                        if (self->control_hwnd)
                            self->rescale_post_pending.store(
                                PostMessageW(self->control_hwnd,
                                             WM_LSM_RESCALE, 0, 0) == 0);
                    }
                }
                return 0;
            }
            case WM_KEYDOWN:
            case WM_KEYUP:
            case WM_SYSKEYDOWN:
            case WM_SYSKEYUP:
                // AltGr (Croatian, German ... layouts: @ [ ] { } \ | €) arrives as a fake Left
                // Ctrl immediately followed by Right Alt with the same timestamp. Ctrl is Command
                // in the runtime, so AltGr+V reached macOS as Command+Option+V, a shortcut, and
                // nothing was typed. Drop the fake Ctrl: macOS gets Option, its own AltGr.
                if (wParam == VK_CONTROL && !(lParam & (1 << 24))) {
                    MSG next{};
                    if (PeekMessageW(&next, hwnd, WM_KEYFIRST, WM_KEYLAST, PM_NOREMOVE) &&
                        (next.message == msg || next.message == (msg == WM_KEYDOWN ? WM_SYSKEYDOWN : msg == WM_KEYUP ? WM_SYSKEYUP : msg)) &&
                        next.wParam == VK_MENU && (next.lParam & (1 << 24)) &&
                        next.time == static_cast<DWORD>(GetMessageTime()))
                        return 0;
                }
                if (wParam == VK_PROCESSKEY) return 0;  // Windows IME remnant; guest IME owns composition
                if (wParam == VK_F11 || (wParam == VK_RETURN && (lParam & (1u << 29)))) {
                    if ((msg == WM_KEYDOWN || msg == WM_SYSKEYDOWN) && !(lParam & (1u << 30))) self->toggle_fullscreen(wid);
                    return 0;
                }
                if (wParam == VK_ESCAPE) {
                    bool consume = false, exit = false;
                    { std::lock_guard<std::recursive_mutex> lock(self->mutex);
                      auto it = self->windows.find(wid);
                      if (it != self->windows.end()) {
                          auto& entry = *it->second;
                          consume = entry.fullscreen || entry.suppress_escape_release;
                          exit = entry.fullscreen && (msg == WM_KEYDOWN || msg == WM_SYSKEYDOWN);
                          if (exit) entry.suppress_escape_release = true;
                          if (msg == WM_KEYUP || msg == WM_SYSKEYUP) entry.suppress_escape_release = false;
                      } }
                    if (exit) self->toggle_fullscreen(wid);
                    if (consume) return 0;
                }
                if (self->callbacks.on_key) {
                    proto::InputKeyEvent ev{};
                    ev.window_id = wid;
                    // Parity item 320: the JIS yen / ro keys share
                    // their VK with the US backslash / ISO less
                    // keys; the scancode (lParam bits 16-23) tells
                    // them apart.
                    ev.vk_code = windows_key_vk(
                        static_cast<uint32_t>(wParam),
                        static_cast<uint32_t>((lParam >> 16) & 0xFF));
                    ev.mac_keycode = vk_to_mac_keycode(ev.vk_code);
                    ev.modifiers = current_modifiers();
                    ev.pressed = (msg == WM_KEYDOWN || msg == WM_SYSKEYDOWN) ? 1 : 0;
                    ev.repeat = (ev.pressed && ((lParam & (1 << 30)) != 0)) ? 1 : 0;
                    self->callbacks.on_key(ev);
                }
                return 0;
            default:
                break;
        }
        return DefWindowProcW(hwnd, msg, wParam, lParam);
    }

    void handle_create_or_update(const proto::WindowDescriptor& desc, const std::string& title) {
        std::unique_lock<std::recursive_mutex> lock(mutex);
        auto it = windows.find(desc.window_id);
        if (it == windows.end()) {
            auto entry = std::make_unique<WindowEntry>();
            entry->window_id = desc.window_id;
            entry->pid = desc.pid;
            entry->title = title;
            entry->bounds = desc.bounds;
            entry->visible = desc.visible != 0;
            entry->style_flags = desc.style_flags;

            // Popup = the guest draws its own window chrome (macOS title bar, traffic lights);
            // Windows adds rounded corners and a shadow. Menu = transient, never takes focus.
            const bool popup = (desc.style_flags & (1u << 3)) != 0;
            const bool menu = (desc.style_flags & (1u << 6)) != 0;
            entry->menu = menu;
            DWORD style = popup ? (WS_POPUP | WS_SYSMENU | WS_MINIMIZEBOX) : WS_OVERLAPPEDWINDOW;
            DWORD ex_style = WS_EX_NOREDIRECTIONBITMAP;
            if (menu) ex_style |= WS_EX_TOOLWINDOW | WS_EX_TOPMOST | WS_EX_NOACTIVATE;
            else if (popup) ex_style |= WS_EX_APPWINDOW;

            // Parity item 303: seed the frame
            // insets from the style so the first
            // placement already sizes the client
            // to the bounds; the live measurement
            // after creation corrects any DPI
            // difference before the window shows.
            {
                RECT probe{0, 0, 100, 100};
                if (AdjustWindowRectEx(&probe, style, FALSE, ex_style))
                    entry->frame_insets = frame_insets_from_rects(
                        {probe.left, probe.top, probe.right, probe.bottom},
                        {0, 0, 100, 100});
            }
            const auto display = display_rect(*entry);
            int w = display.right - display.left -
                    entry->frame_insets.left - entry->frame_insets.right;
            int h = display.bottom - display.top -
                    entry->frame_insets.top - entry->frame_insets.bottom;
            if (w <= 0) w = 800;
            if (h <= 0) h = 600;
            std::wstring wtitle = utf8_to_wide(title.empty() ? "macOS Application (LSM)" : title);

            HWND hwnd = CreateWindowExW(
                ex_style, L"LsmRootlessWindowClass", wtitle.c_str(), style,
                display.left, display.top, w, h,
                nullptr, nullptr, GetModuleHandleW(nullptr), nullptr
            );
            // Parity item 289: retry once, then name
            // a still-failed creation once per window
            // instead of discarding it (the queued
            // create already read as synced to the
            // caller; the heartbeat / next sync
            // retries it). No title is logged.
            if (!hwnd)
                hwnd = CreateWindowExW(
                    ex_style, L"LsmRootlessWindowClass", wtitle.c_str(), style,
                    display.left, display.top, w, h,
                    nullptr, nullptr, GetModuleHandleW(nullptr), nullptr
                );
            if (!hwnd) {
                const bool warned =
                    create_warned.count(desc.window_id) != 0;
                const std::string warning =
                    compositor_window_create_warning(false, warned);
                if (!warning.empty() &&
                    !create_failure_log_path.empty())
                    std::ofstream(create_failure_log_path,
                                  std::ios::app)
                        << warning << "\n";
                create_warned.insert(desc.window_id);
                return;
            }
            create_warned.erase(desc.window_id);
            SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(this));
            if (popup) {
                // The window's shape comes from its own pixels (transparent corners cut by the
                // streamer to macOS's radius), so Windows must not round or frame it.
                DWORD corner = 1 /*DWMWCP_DONOTROUND*/;
                DwmSetWindowAttribute(hwnd, 33 /*DWMWA_WINDOW_CORNER_PREFERENCE*/, &corner, sizeof(corner));
                DWORD border = 0xFFFFFFFE /*DWMWA_COLOR_NONE*/;
                DwmSetWindowAttribute(hwnd, 34 /*DWMWA_BORDER_COLOR*/, &border, sizeof(border));
            }
            DragAcceptFiles(hwnd, TRUE);
            // Composition belongs to the guest macOS IME (LSM standard):
            // detach the Windows IME so half/full-width and kana keys
            // reach macOS instead of opening a Windows composition.
            ImmAssociateContext(hwnd, nullptr);
            entry->hwnd = hwnd;
            // Parity item 303: correct the seeded
            // insets with the live frame and
            // re-place once if they differed, so
            // the client area is bounds x scale
            // from the first show.
            refresh_frame_insets(*entry);
            {
                const auto corrected = display_rect(*entry);
                RECT cur{};
                if (GetWindowRect(hwnd, &cur) &&
                    (cur.left != corrected.left || cur.top != corrected.top ||
                     cur.right != corrected.right || cur.bottom != corrected.bottom))
                    SetWindowPos(hwnd, nullptr, corrected.left, corrected.top,
                                 corrected.right - corrected.left,
                                 corrected.bottom - corrected.top,
                                 SWP_NOZORDER | SWP_NOACTIVATE | SWP_NOOWNERZORDER);
            }
            ensure_swapchain(*entry, static_cast<uint32_t>(w), static_cast<uint32_t>(h));

            hwnd_to_id[hwnd] = desc.window_id;
            // Desktop mode (windows_visible=false) must also gate
            // windows created after the switch: a menu opened from
            // the macOS desktop otherwise reappears as a rootless
            // overlay on top of the Manager (measured 2026-12-26).
            if (entry->visible && windows_visible.load()) {
                ShowWindow(hwnd, menu ? SW_SHOWNOACTIVATE : SW_SHOW);
                if (!menu) SetForegroundWindow(hwnd);
            } else {
                // Parity item 315: created while
                // guest-minimized (agent
                // re-announce after a daemon
                // restart): show it minimized so
                // the taskbar icon exists, like
                // Linux, instead of not showing
                // it at all. Desktop mode and
                // transient windows stay hidden.
                apply_guest_minimize(*entry);
            }
            windows[desc.window_id] = std::move(entry);
        } else {
            auto& entry = *it->second;
            // The window list arrives ~10x a second, mostly unchanged: touch the HWND only for
            // real changes, and never reposition it while the user is dragging it.
            if (entry.title != title) {
                entry.title = title;
                SetWindowTextW(entry.hwnd, utf8_to_wide(title).c_str());
            }
            entry.visible = desc.visible != 0;
            entry.style_flags = desc.style_flags;
            RECT cur{};
            GetWindowRect(entry.hwnd, &cur);
            entry.bounds = desc.bounds;
            // Parity item 303: a DPI/style change
            // since creation changes the frame;
            // re-measure so the sync below keeps
            // the client at bounds x scale.
            refresh_frame_insets(entry);
            const auto display = display_rect(entry);
            bool same = cur.left == display.left && cur.top == display.top &&
                        cur.right == display.right && cur.bottom == display.bottom;
            // Parity item 310: expire leftover
            // restore echoes before placement
            // (see the rescale handler); a
            // maximized window arms the gate.
            window_restore_echo_expire(
                entry.restore_gate,
                IsZoomed(entry.hwnd) != FALSE);
            // Parity item 308: while maximized
            // the host rectangle is the work
            // area, not the tracked bounds, so
            // `same` is false on every sync;
            // placing it there undid the
            // maximize within one heartbeat.
            if (!same && window_sync_placement_due(
                             entry.in_move, entry.fullscreen,
                             IsZoomed(entry.hwnd) != FALSE))
                SetWindowPos(entry.hwnd, nullptr, display.left, display.top,
                             display.right - display.left, display.bottom - display.top,
                             SWP_NOZORDER | SWP_NOACTIVATE | SWP_NOOWNERZORDER | SWP_NOSENDCHANGING);
            if (!entry.in_move) entry.anchor_right = false;   // an edge drag has settled
            layout(entry);
            // Parity item 315: guest-minimized
            // minimizes the host window (icon
            // stays) instead of SW_HIDE; a
            // pending restore is not
            // re-minimized by the heartbeat.
            apply_guest_minimize(entry);
            // Parity item 311: re-apply the host
            // aspect on sync, like Linux
            // re-applies it when the configure
            // lands after the state change: a
            // missed maximize/restore message or
            // an aspect change with no WM_SIZE
            // (work-area change, leaving
            // fullscreen back to maximized) still
            // reaches the guest, and the shared
            // decision dedupes the heartbeat.
            // Minimized keeps the applied state.
            proto::WindowActionEvent fs_ev{};
            bool fs_due = false;
            if (entry.hwnd && !IsIconic(entry.hwnd)) {
                RECT client{};
                if (GetClientRect(entry.hwnd, &client))
                    fs_due = host_fs_event(
                        entry, desc.window_id,
                        entry.fullscreen ||
                            IsZoomed(entry.hwnd) != FALSE,
                        client.right - client.left,
                        client.bottom - client.top, fs_ev);
            }
            lock.unlock();
            if (fs_due && callbacks.on_window_action)
                callbacks.on_window_action(fs_ev);
        }
    }

    void handle_destroy(uint64_t wid) {
        std::lock_guard<std::recursive_mutex> lock(mutex);
        // Parity item 289: a destroyed window's
        // create failure is over; a recreated id
        // may be named again.
        create_warned.erase(wid);
        auto it = windows.find(wid);
        if (it == windows.end()) return;
        HWND hwnd = it->second->hwnd;
        hwnd_to_id.erase(hwnd);
        if (hwnd) DestroyWindow(hwnd);
        windows.erase(it);
    }
};

RootlessCompositor::RootlessCompositor() : impl_(std::make_unique<Impl>()) {}

bool RootlessCompositor::set_ui_scale(float scale) {
    const float k = std::clamp(scale, 0.5f, 3.0f);  // LSM display-scale range
    const bool changed = impl_->ui_scale.exchange(k) != k;
    if (!impl_->control_hwnd) {
        impl_->drawn_scale.store(k);   // before start(): no windows yet
        impl_->rescale_post_pending.store(false);
        return true;
    }
    // Parity item 288: an unchanged scale still
    // re-posts while a previous rescale post is
    // pending; the handler reads ui_scale when it
    // runs, so a queued rescale covers this value.
    if (!changed && !impl_->rescale_post_pending.load())
        return true;
    bool posted = PostMessageW(impl_->control_hwnd,
                               WM_LSM_RESCALE, 0, 0) != 0;
    if (!posted)
        posted = PostMessageW(impl_->control_hwnd,
                              WM_LSM_RESCALE, 0, 0) != 0;
    impl_->rescale_post_pending.store(!posted);
    return posted;
}
float RootlessCompositor::ui_scale() const { return impl_->drawn_scale.load(); }

// Backend/scale API (Linux Wayland/X11 concepts mapped to Win32):
// there is a single backend, and the effective scale is ui_scale.
void RootlessCompositor::set_backend_pref(const std::string& /*pref*/) {}
std::string RootlessCompositor::backend_pref() const { return "win32"; }
std::string RootlessCompositor::active_backend() const {
    return impl_->running.load() ? "win32" : "";
}
std::string RootlessCompositor::started_pref() const { return "win32"; }
std::string RootlessCompositor::backend_note() const { return ""; }
void RootlessCompositor::set_scale_pref(const std::string& pref) {
    impl_->scale_auto.store(pref.empty() || pref == "auto");
    if (pref.empty() || pref == "auto") return;
    try { set_ui_scale(std::stof(pref)); } catch (...) {}
}
std::string RootlessCompositor::scale_pref() const {
    if (impl_->scale_auto.load()) return "auto";
    char buf[32];
    std::snprintf(buf, sizeof(buf), "%g", static_cast<double>(impl_->ui_scale.load()));
    return buf;
}
double RootlessCompositor::host_scale() const { return impl_->drawn_scale.load(); }
double RootlessCompositor::effective_scale() const { return impl_->drawn_scale.load(); }
double RootlessCompositor::guest_density() const { return impl_->frame_density.load(); }
uint64_t RootlessCompositor::wl_buffer_busy_drops_total() const { return 0; }

void RootlessCompositor::set_frame_density(float pixels_per_point) {
    if (pixels_per_point > 0.1f && pixels_per_point < 8.0f) impl_->frame_density.store(pixels_per_point);
}

bool RootlessCompositor::window_screen_rect(uint64_t window_id, int& left, int& top, int& right, int& bottom) const {
    std::lock_guard<std::recursive_mutex> lock(impl_->mutex);
    auto it = impl_->windows.find(window_id);
    if (it == impl_->windows.end() || !it->second->hwnd || !IsWindowVisible(it->second->hwnd) || IsIconic(it->second->hwnd))
        return false;
    RECT r{};
    if (!GetWindowRect(it->second->hwnd, &r)) return false;
    left = r.left; top = r.top; right = r.right; bottom = r.bottom;
    return true;
}
bool RootlessCompositor::window_guest_origin(uint64_t window_id, int& x, int& y) const {
    std::lock_guard<std::recursive_mutex> lock(impl_->mutex);
    auto it = impl_->windows.find(window_id);
    if (it == impl_->windows.end()) return false;
    x = it->second->bounds.x;
    y = it->second->bounds.y;
    return true;
}
RootlessCompositor::~RootlessCompositor() { stop(); }

bool RootlessCompositor::start(InputCallbacks callbacks, std::string& err) {
    if (impl_->running.load()) return true;
    impl_->callbacks = std::move(callbacks);

    if (!impl_->init_d3d_and_dcomp(err)) {
        return false;
    }

    std::atomic<bool> ready{false};
    impl_->pump_thread = std::thread([this, &ready]() {
        SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
        WNDCLASSEXW wc{};
        wc.cbSize = sizeof(wc);
        wc.lpfnWndProc = Impl::WindowProc;
        wc.hInstance = GetModuleHandleW(nullptr);
        wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
        wc.lpszClassName = L"LsmRootlessWindowClass";
        RegisterClassExW(&wc);

        impl_->control_hwnd = CreateWindowExW(
            0, L"LsmRootlessWindowClass", L"LsmControl", 0,
            0, 0, 0, 0, HWND_MESSAGE, nullptr, GetModuleHandleW(nullptr), nullptr
        );
        // Parity item 289: without the control
        // window every create/control post fails;
        // name the root cause once instead of
        // leaving only the downstream failures.
        if (!impl_->control_hwnd) {
            std::lock_guard<std::recursive_mutex> lock(impl_->mutex);
            if (!impl_->create_failure_log_path.empty())
                std::ofstream(impl_->create_failure_log_path,
                              std::ios::app)
                    << "Couldn't create the macOS runtime "
                       "window control on this PC; runtime "
                       "windows may stay missing.\n";
        }
        SetWindowLongPtrW(impl_->control_hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(impl_.get()));
        impl_->pump_thread_id = GetCurrentThreadId();
        impl_->running.store(true);
        ready.store(true);

        MSG msg{};
        while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }

        // Cleanup remaining windows
        std::lock_guard<std::recursive_mutex> lock(impl_->mutex);
        for (auto& [id, entry] : impl_->windows) {
            if (entry->hwnd) DestroyWindow(entry->hwnd);
        }
        impl_->windows.clear();
        impl_->hwnd_to_id.clear();
        impl_->create_warned.clear();  // parity item 289
        if (impl_->control_hwnd) {
            DestroyWindow(impl_->control_hwnd);
            impl_->control_hwnd = nullptr;
        }
        impl_->running.store(false);
    });

    while (!ready.load()) {
        Sleep(1);
    }
    return true;
}

void RootlessCompositor::stop() {
    // Parity item 288: the quit post was discarded
    // in front of an unconditional join(), so a
    // failed post hung the caller instead of
    // stopping the pump. Retry the post (with a
    // thread-message fallback for a dead control
    // window) until it lands or the pump exited.
    while (impl_->pump_thread.joinable() &&
           impl_->running.load()) {
        bool posted = false;
        if (impl_->control_hwnd)
            posted = PostMessageW(impl_->control_hwnd,
                                  WM_LSM_QUIT, 0, 0) != 0;
        if (!posted && impl_->pump_thread_id)
            posted = PostThreadMessageW(
                         impl_->pump_thread_id,
                         WM_QUIT, 0, 0) != 0;
        if (posted) break;
        Sleep(10);
    }
    if (impl_->pump_thread.joinable()) {
        impl_->pump_thread.join();
    }
}

bool RootlessCompositor::set_windows_visible(bool visible) {
    const bool changed =
        impl_->windows_visible.exchange(visible) != visible;
    // Never ShowWindow the rootless windows from here: they belong
    // to the pump thread, and a synchronous ShowWindow under the
    // compositor mutex deadlocks against its WindowProc (see
    // WM_LSM_SET_VISIBLE). Post it to the pump instead; windows
    // created later read windows_visible directly.
    if (!impl_->control_hwnd) {
        impl_->visible_post_pending.store(false);
        return true;
    }
    // Parity item 288: an unchanged visibility
    // still re-posts while a previous show/hide
    // post is pending, so a failed post does not
    // leave the windows shown/hidden for good.
    if (!changed && !impl_->visible_post_pending.load())
        return true;
    bool posted = PostMessageW(impl_->control_hwnd,
                               WM_LSM_SET_VISIBLE,
                               visible ? 1 : 0, 0) != 0;
    if (!posted)
        posted = PostMessageW(impl_->control_hwnd,
                              WM_LSM_SET_VISIBLE,
                              visible ? 1 : 0, 0) != 0;
    impl_->visible_post_pending.store(!posted);
    return posted;
}
bool RootlessCompositor::windows_visible() const { return impl_->windows_visible.load(); }
void RootlessCompositor::refresh_windows() {}
bool RootlessCompositor::is_running() const noexcept {
    return impl_->running.load();
}

std::string RootlessCompositor::gpu_adapter_name() const {
    return impl_->adapter_name;
}

bool RootlessCompositor::create_or_update_window(const proto::WindowDescriptor& desc, const std::string& title, const std::string&) {
    if (!impl_->running.load() || !impl_->control_hwnd) return false;
    auto* payload = new CreateUpdatePayload{desc, title};
    if (PostMessageW(impl_->control_hwnd, WM_LSM_CREATE_OR_UPDATE, 0,
                     reinterpret_cast<LPARAM>(payload)) != 0)
        return true;
    // Parity item 228: the streamer now retries a failed sync on
    // the next window list; a payload leaked per failed post
    // would grow with every retry.
    delete payload;
    return false;
}

void RootlessCompositor::set_create_failure_log_path(const std::string& path) {
    std::lock_guard<std::recursive_mutex> lock(impl_->mutex);
    impl_->create_failure_log_path = path;
}

bool RootlessCompositor::destroy_window(uint64_t window_id) {
    if (!impl_->running.load() || !impl_->control_hwnd) return false;
    return PostMessageW(impl_->control_hwnd, WM_LSM_DESTROY, static_cast<WPARAM>(window_id), 0) != 0;
}

bool RootlessCompositor::present_bgra_frame(uint64_t window_id, uint32_t width, uint32_t height,
                                            uint32_t stride, const uint8_t* bgra_pixels,
                                            uint32_t dirty_x, uint32_t dirty_y,
                                            uint32_t dirty_w, uint32_t dirty_h,
                                            bool /*dirty_payload*/,
                                            bool count_frame,
                                            bool /*defer_present*/,
                                            bool full_frame) {
    if (!bgra_pixels || width == 0 || height == 0) return false;
    std::lock_guard<std::recursive_mutex> lock(impl_->mutex);
    auto it = impl_->windows.find(window_id);
    if (it == impl_->windows.end()) return false;
    auto& entry = *it->second;

    if (!impl_->ensure_swapchain(entry, width, height)) return false;

    // Parity item 291: name a present-stage
    // failure (GetBuffer / Present1 / Present)
    // once per window instead of leaving a blank
    // or stale window whose every frame fails
    // silently; the window-not-found return above
    // (create still queued, item 287) and the
    // swapchain stage (item 290) stay as they are.
    auto present_failed = [&]() {
        const std::string warning =
            compositor_present_warning(
                false, entry.present_warned);
        if (!warning.empty() &&
            !impl_->create_failure_log_path.empty())
            std::ofstream(impl_->create_failure_log_path,
                          std::ios::app)
                << warning << "\n";
        entry.present_warned = true;
        return false;
    };
    ComPtr<ID3D11Texture2D> backbuffer;
    if (FAILED(entry.swap_chain->GetBuffer(0, IID_PPV_ARGS(&backbuffer))))
        return present_failed();

    bool partial = (!full_frame && dirty_w > 0 && dirty_h > 0 &&
                    dirty_x + dirty_w <= width && dirty_y + dirty_h <= height &&
                    entry.frames_presented > 0);

    if (partial) {
        D3D11_BOX box{dirty_x, dirty_y, 0, dirty_x + dirty_w, dirty_y + dirty_h, 1};
        const uint8_t* src = bgra_pixels + static_cast<size_t>(dirty_y) * stride + static_cast<size_t>(dirty_x) * 4u;
        impl_->d3d_context->UpdateSubresource(backbuffer.Get(), 0, &box, src, stride, 0);

        RECT dirty_rect{
            static_cast<LONG>(dirty_x), static_cast<LONG>(dirty_y),
            static_cast<LONG>(dirty_x + dirty_w), static_cast<LONG>(dirty_y + dirty_h)
        };
        DXGI_PRESENT_PARAMETERS params{};
        params.DirtyRectsCount = 1;
        params.pDirtyRects = &dirty_rect;
        HRESULT hr = entry.swap_chain->Present1(0, 0, &params);
        if (SUCCEEDED(hr)) {
            entry.present_warned = false;
            if (count_frame) entry.frames_presented++;
            return true;
        }
        return present_failed();
    }

    D3D11_BOX box{0, 0, 0, width, height, 1};
    impl_->d3d_context->UpdateSubresource(backbuffer.Get(), 0, &box, bgra_pixels, stride, 0);
    HRESULT hr = entry.swap_chain->Present(0, 0);
    if (SUCCEEDED(hr)) {
        entry.present_warned = false;
        if (count_frame) entry.frames_presented++;
        return true;
    }
    return present_failed();
}

RootlessCompositor::PerfMetrics RootlessCompositor::benchmark_present(uint32_t width, uint32_t height,
                                                                      uint32_t frame_count,
                                                                      bool dirty_rect_only) {
    PerfMetrics m{};
    if (!impl_->running.load() || frame_count == 0) return m;

    const uint64_t bench_wid = 88888;
    proto::WindowDescriptor desc{};
    desc.window_id = bench_wid;
    desc.pid = GetCurrentProcessId();
    desc.bounds = {40, 40, static_cast<int32_t>(width), static_cast<int32_t>(height)};
    desc.visible = 1;
    // Parity item 227: like the Linux
    // benchmark, a window that cannot
    // be created presented no frame;
    // report zero frames (bench then
    // exits 1, item 151) instead of
    // timing presents against a
    // window that does not exist.
    if (!create_or_update_window(desc, "LSM DirectComposition Benchmark")) return m;
    Sleep(150);

    std::vector<uint8_t> pixels(static_cast<size_t>(width) * height * 4u, 0xCC);
    std::vector<double> samples_us;
    samples_us.reserve(frame_count);

    // Warmup frame (not a sample).
    present_bgra_frame(bench_wid, width, height, width * 4u, pixels.data());

    auto t_start = std::chrono::steady_clock::now();
    for (uint32_t i = 0; i < frame_count; ++i) {
        auto t0 = std::chrono::steady_clock::now();
        bool presented = dirty_rect_only
            ? present_bgra_frame(bench_wid, width, height, width * 4u, pixels.data(), 64, 64, 128, 64)
            : present_bgra_frame(bench_wid, width, height, width * 4u, pixels.data());
        auto t1 = std::chrono::steady_clock::now();
        // Parity item 227: only a
        // present that succeeded is a
        // presented frame; a failed
        // present is not a sample and
        // does not count toward
        // `frames`.
        bench_record_sample(samples_us, presented,
                            std::chrono::duration<double, std::micro>(t1 - t0).count());
    }
    auto t_end = std::chrono::steady_clock::now();

    // Best-effort on purpose (parity item 287):
    // the bench window id is reused by the next
    // benchmark pass and the CLI stops the
    // compositor right after, whose pump cleanup
    // destroys every tracked window.
    destroy_window(bench_wid);
    Sleep(50);

    double total_sec = std::chrono::duration<double>(t_end - t_start).count();
    BenchMetrics agg = bench_metrics(samples_us);
    m.frames = agg.frames;
    m.avg_us = agg.avg_us;
    m.p50_us = agg.p50_us;
    m.p99_us = agg.p99_us;
    m.fps = total_sec > 0.0 ? static_cast<double>(m.frames) / total_sec : 0.0;
    return m;
}

bool RootlessCompositor::set_window_identity(uint64_t window_id, const std::string& app_user_model_id,
                                             const std::string& icon_path) {
    HWND hwnd = nullptr;
    {
        std::lock_guard<std::recursive_mutex> lock(impl_->mutex);
        auto it = impl_->windows.find(window_id);
        if (it == impl_->windows.end()) return false;
        hwnd = it->second->hwnd;
    }
    if (!hwnd) return false;
    // Parity item 285: report whether what was asked
    // for actually landed. Success used to be returned
    // even when the property store or the icon load
    // failed, so the streamer's retry loop broke on a
    // failure and the window kept a generic taskbar
    // identity with nothing logged. An icon counts as
    // applied when at least one size loads (the other
    // size is scaled by Windows as before).
    bool applied = true;
    if (!app_user_model_id.empty()) {
        bool id_set = false;
        CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
        IPropertyStore* props = nullptr;
        if (SUCCEEDED(SHGetPropertyStoreForWindow(hwnd, IID_PPV_ARGS(&props)))) {
            PROPVARIANT pv;
            std::wstring id = utf8_to_wide(app_user_model_id);
            if (SUCCEEDED(InitPropVariantFromString(id.c_str(), &pv))) {
                id_set = SUCCEEDED(props->SetValue(PKEY_AppUserModel_ID, pv));
                PropVariantClear(&pv);
            }
            props->Release();
        }
        applied = id_set;
    }
    if (!icon_path.empty()) {
        std::wstring ip = utf8_to_wide(icon_path);
        auto big = static_cast<HICON>(LoadImageW(nullptr, ip.c_str(), IMAGE_ICON, 32, 32, LR_LOADFROMFILE));
        auto little = static_cast<HICON>(LoadImageW(nullptr, ip.c_str(), IMAGE_ICON, 16, 16, LR_LOADFROMFILE));
        if (big) SendMessageW(hwnd, WM_SETICON, ICON_BIG, reinterpret_cast<LPARAM>(big));
        if (little) SendMessageW(hwnd, WM_SETICON, ICON_SMALL, reinterpret_cast<LPARAM>(little));
        if (!big && !little) applied = false;
    }
    return applied;
}

bool RootlessCompositor::clear_windows() {
    std::vector<uint64_t> ids;
    {
        std::lock_guard<std::recursive_mutex> lock(impl_->mutex);
        for (const auto& [id, e] : impl_->windows) ids.push_back(id);
    }
    // Parity item 286: every destroy result used to be
    // discarded, so a failed PostMessage left a ghost
    // host window behind a clear that claimed success.
    // Retry the failures once; any still failing stay
    // tracked (handle_destroy never ran) for a later
    // clear or the pump thread's stop cleanup, and the
    // caller learns the clear was incomplete. There is
    // no Windows caller today (DesktopMode hides via
    // set_windows_visible, stop destroys via the pump
    // cleanup); Linux callers clear synchronously.
    std::vector<uint64_t> failed;
    for (uint64_t id : ids)
        if (!destroy_window(id)) failed.push_back(id);
    if (!failed.empty()) {
        Sleep(50);
        std::vector<uint64_t> still_failed;
        for (uint64_t id : failed)
            if (!destroy_window(id)) still_failed.push_back(id);
        failed = std::move(still_failed);
    }
    return failed.empty();
}

bool RootlessCompositor::shift_retained_frame(uint64_t, uint32_t, uint32_t,
                                              int32_t, uint32_t, uint32_t) {
    return false; // no CPU retained frame on the D3D path
}
uint64_t RootlessCompositor::presented_total() const { return 0; }
uint64_t RootlessCompositor::present_rejected_total() const { return 0; }
bool RootlessCompositor::ime_active() const { return false; }  // Windows IME detached; guest IME composes
PhysicalInputStats RootlessCompositor::physical_input_stats() const {
    return {}; // physical-input diagnostics are Linux seat counters
}
std::vector<WindowSummary> RootlessCompositor::list_windows() const {
    std::lock_guard<std::recursive_mutex> lock(impl_->mutex);
    std::vector<WindowSummary> out;
    out.reserve(impl_->windows.size());
    for (const auto& [id, e] : impl_->windows) {
        WindowSummary s{};
        s.window_id = e->window_id;
        s.pid = e->pid;
        s.title = e->title;
        s.x = e->bounds.x;
        s.y = e->bounds.y;
        s.width = e->bounds.width;
        s.height = e->bounds.height;
        s.visible = e->visible;
        // Parity item 315: host and/or guest
        // minimized, like Linux; this was
        // always false on Windows.
        s.minimized = guest_minimize_summary_minimized(
            e->guest_min,
            e->hwnd && IsIconic(e->hwnd) != FALSE);
        s.focused = e->focused;
        s.frames_presented = e->frames_presented;
        out.push_back(std::move(s));
    }
    return out;
}


std::vector<MonitorInfo> RootlessCompositor::monitors() const { return {}; }
bool RootlessCompositor::inject_input_for_test(uint64_t id, const std::string& action,
                                               int x, int y, int arg) {
    if (!impl_->windows_visible.load()) return false;  // Desktop mode
    std::lock_guard<std::recursive_mutex> lk(impl_->mutex);
    auto it = impl_->windows.find(id);
    if (it == impl_->windows.end()) return false;
    auto& e = *it->second;
    auto& cb = impl_->callbacks;
    const bool point_action = action == "click" || action == "double-click" ||
        action == "right-click" || action == "right-down" || action == "right-up" ||
        action == "left-down" || action == "left-up" || action == "scroll";
    if (point_action && (x < 0 || y < 0 || x >= e.bounds.width || y >= e.bounds.height))
        return false;
    // Parity item 299: window-local points, exactly as physical
    // input reports them; the streamer adds the guest origin and
    // the bridge fallback translates by it. Adding bounds here
    // double-counted the origin for streamer windows.
    const int gx = x, gy = y;
    auto button_event = [&](uint8_t button, uint16_t clicks, uint8_t pressed) {
        if (!cb.on_mouse_button) return false;
        proto::InputMouseMoveEvent me{}; me.window_id = id; me.x = gx; me.y = gy;
        if (cb.on_mouse_move) cb.on_mouse_move(me);
        proto::InputMouseButtonEvent be{};
        be.window_id = id; be.x = gx; be.y = gy;
        be.button = button; be.clicks = clicks; be.pressed = pressed;
        cb.on_mouse_button(be);
        return true;
    };
    auto click = [&](uint8_t button, uint16_t clicks) {
        return button_event(button, clicks, 1) && button_event(button, clicks, 0);
    };
    if (action == "click") return click(0, 1);
    if (action == "double-click") return click(0, 1) && click(0, 2);
    if (action == "right-click") return click(1, 1);
    if (action == "right-down") return button_event(1, 1, 1);
    if (action == "right-up") return button_event(1, 1, 0);
    if (action == "left-down") return button_event(0, 1, 1);
    if (action == "left-up") return button_event(0, 1, 0);
    if (action == "key") {
        if (!cb.on_key) return false;
        proto::InputKeyEvent ke{};
        ke.window_id = id; ke.mac_keycode = static_cast<uint32_t>(arg);
        ke.modifiers = static_cast<uint32_t>(x);
        ke.pressed = 1; cb.on_key(ke);
        ke.pressed = 0; cb.on_key(ke);
        return true;
    }
    if (action == "scroll") {
        if (!cb.on_scroll) return false;
        proto::InputScrollEvent se{};
        se.window_id = id; se.x = gx; se.y = gy;
        se.delta_y = static_cast<float>(arg);
        cb.on_scroll(se);
        return true;
    }
    if (action == "move-window" || action == "resize" ||
        action == "close" || action == "focus") {
        if (!cb.on_window_action) return false;
        proto::WindowActionEvent ae{}; ae.window_id = id;
        ae.action = static_cast<uint32_t>(
            action == "move-window" ? proto::WindowActionKind::Move :
            action == "resize" ? proto::WindowActionKind::Resize :
            action == "close" ? proto::WindowActionKind::Close :
                                proto::WindowActionKind::Focus);
        ae.arg1 = x; ae.arg2 = y;
        cb.on_window_action(ae);
        return true;
    }
    return false;
}

} // namespace lsm::compositor
