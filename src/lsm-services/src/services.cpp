#include "lsm/services.hpp"

#include <windows.h>
#include <mmdeviceapi.h>
#include <audioclient.h>
#include <functiondiscoverykeys_devpkey.h>
#include <wrl/client.h>

#include <atomic>
#include <chrono>
#include <cstring>
#include <filesystem>
#include <mutex>
#include <thread>

#pragma comment(lib, "ole32.lib")
#pragma comment(lib, "user32.lib")

namespace lsm::services {

using Microsoft::WRL::ComPtr;

namespace {
std::string wide_to_utf8(const wchar_t* s) {
    if (!s || !*s) return {};
    int len = WideCharToMultiByte(CP_UTF8, 0, s, -1, nullptr, 0, nullptr, nullptr);
    if (len <= 1) return {};
    std::string out(static_cast<size_t>(len - 1), '\0');
    WideCharToMultiByte(CP_UTF8, 0, s, -1, out.data(), len, nullptr, nullptr);
    return out;
}

std::wstring utf8_to_wide(const std::string& s) {
    if (s.empty()) return {};
    int len = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), static_cast<int>(s.size()), nullptr, 0);
    if (len <= 0) return {};
    std::wstring out(static_cast<size_t>(len), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.c_str(), static_cast<int>(s.size()), out.data(), len);
    return out;
}
} // namespace

// ============================================================================
// ClipboardBridge
// ============================================================================
struct ClipboardBridge::Impl {
    TextCallback on_change;
    FailureCallback on_failure;
    std::atomic<bool> running{false};
    std::atomic<bool> stopping{false};
    std::atomic<bool> suppress_next{false};
    HWND hwnd = nullptr;
    DWORD thread_id = 0;
    std::thread thread;

    static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
        auto* self = reinterpret_cast<Impl*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
        if (self && msg == WM_CLIPBOARDUPDATE) {
            if (self->suppress_next.exchange(false)) return 0;
            if (self->on_change) {
                if (OpenClipboard(hwnd)) {
                    HANDLE hData = GetClipboardData(CF_UNICODETEXT);
                    if (hData) {
                        auto* psz = static_cast<const wchar_t*>(GlobalLock(hData));
                        if (psz) {
                            std::string text = wide_to_utf8(psz);
                            GlobalUnlock(hData);
                            CloseClipboard();
                            self->on_change(text);
                            return 0;
                        }
                    }
                    CloseClipboard();
                }
            }
            return 0;
        }
        return DefWindowProcW(hwnd, msg, wParam, lParam);
    }
};

ClipboardBridge::ClipboardBridge() : impl_(std::make_unique<Impl>()) {}
ClipboardBridge::~ClipboardBridge() { stop(); }

void ClipboardBridge::set_on_monitor_failure(
    FailureCallback cb) {
    impl_->on_failure = std::move(cb);
}

bool ClipboardBridge::start(TextCallback on_host_clipboard_change) {
    if (impl_->running.load()) return true;
    // Parity item 298: a monitor that died mid-run
    // left its thread joinable; join it before
    // reassigning instead of terminating on the
    // overwrite.
    if (impl_->thread.joinable()) impl_->thread.join();
    impl_->stopping.store(false);
    impl_->on_change = std::move(on_host_clipboard_change);
    // Parity item 294: report whether the monitor
    // actually started. This used to return true
    // unconditionally, so a failed window creation
    // or clipboard-listener registration left host
    // copies silently never reaching the runtime.
    // 0 = pending, 1 = started, -1 = failed.
    std::atomic<int> ready{0};

    impl_->thread = std::thread([this, &ready]() {
        bool first = true;
        // Parity item 298: an error exit from
        // GetMessage (-1) used to end this thread
        // silently, so host copies never reached
        // the runtime again until the daemon
        // restarted. Restart the monitor instead
        // (throttled, named once per episode via
        // on_failure); WM_QUIT / an explicit stop
        // still ends it. A recreate failure after
        // the first start retries on the same
        // throttle without re-naming the episode.
        while (!impl_->stopping.load()) {
            WNDCLASSEXW wc{};
            wc.cbSize = sizeof(wc);
            wc.lpfnWndProc = Impl::WndProc;
            wc.hInstance = GetModuleHandleW(nullptr);
            wc.lpszClassName = L"LsmClipboardMonitorClass";
            // An already-registered class (a restart of
            // the monitor in this process) still creates
            // its window fine below.
            bool created = false;
            if (RegisterClassExW(&wc) ||
                GetLastError() == ERROR_CLASS_ALREADY_EXISTS) {
                impl_->hwnd = CreateWindowExW(
                    0, L"LsmClipboardMonitorClass", L"LsmClip", 0,
                    0, 0, 0, 0, HWND_MESSAGE, nullptr,
                    GetModuleHandleW(nullptr), nullptr);
                if (impl_->hwnd) {
                    SetWindowLongPtrW(
                        impl_->hwnd, GWLP_USERDATA,
                        reinterpret_cast<LONG_PTR>(impl_.get()));
                    impl_->thread_id = GetCurrentThreadId();
                    if (AddClipboardFormatListener(impl_->hwnd)) {
                        created = true;
                    } else {
                        DestroyWindow(impl_->hwnd);
                        impl_->hwnd = nullptr;
                    }
                }
            }
            if (!created) {
                if (first) {
                    ready.store(-1);
                    return;
                }
            } else {
                // A guest copy that landed while the
                // monitor was down must not suppress
                // the first real host copy after the
                // restart.
                impl_->suppress_next.store(false);
                impl_->running.store(true);
                if (first) {
                    ready.store(1);
                    first = false;
                }
                MSG msg{};
                int result = 0;
                while ((result = GetMessageW(
                            &msg, nullptr, 0, 0)) > 0) {
                    TranslateMessage(&msg);
                    DispatchMessageW(&msg);
                }
                if (impl_->hwnd) {
                    RemoveClipboardFormatListener(impl_->hwnd);
                    DestroyWindow(impl_->hwnd);
                    impl_->hwnd = nullptr;
                }
                impl_->running.store(false);
                if (!clipboard_monitor_should_restart(
                        result, impl_->stopping.load()))
                    break;
                if (impl_->on_failure) impl_->on_failure();
            }
            // Throttle restarts / recreate retries;
            // stop() interrupts the wait via stopping.
            for (int i = 0;
                 i < 500 && !impl_->stopping.load(); ++i)
                Sleep(10);
        }
        impl_->running.store(false);
    });

    while (ready.load() == 0) Sleep(1);
    if (ready.load() < 0) {
        // The thread has exited; join it so a later
        // start can retry instead of overwriting a
        // joinable thread.
        if (impl_->thread.joinable()) impl_->thread.join();
        return false;
    }
    return true;
}

void ClipboardBridge::stop() {
    // Parity item 298: always join a joinable
    // thread, even one that already died mid-run
    // (running false); returning early left it
    // for the destructor to terminate on.
    // stopping also interrupts a restart wait and
    // keeps a racing error exit from restarting.
    impl_->stopping.store(true);
    if (!impl_->thread.joinable()) return;
    // Parity item 288: the quit post was discarded
    // in front of an unconditional join(), so a
    // failed post hung the caller instead of
    // stopping the monitor thread. Retry the post
    // (with a thread-message fallback for a dead
    // window) until it lands or the thread exited.
    while (impl_->thread.joinable() &&
           impl_->running.load()) {
        bool posted = false;
        if (impl_->hwnd)
            posted = PostMessageW(impl_->hwnd,
                                  WM_QUIT, 0, 0) != 0;
        if (!posted && impl_->thread_id)
            posted = PostThreadMessageW(
                         impl_->thread_id,
                         WM_QUIT, 0, 0) != 0;
        if (posted) break;
        Sleep(10);
    }
    if (impl_->thread.joinable()) impl_->thread.join();
}

bool ClipboardBridge::set_host_text(const std::string& utf8_text) {
    std::wstring w = utf8_to_wide(utf8_text);
    if (!OpenClipboard(impl_->hwnd)) return false;
    // Parity item 287: report whether the text
    // actually landed; this used to return true
    // even when EmptyClipboard/SetClipboardData
    // failed, so callers naming a failed copy
    // (item 287) would still have seen success.
    if (!EmptyClipboard()) {
        CloseClipboard();
        return false;
    }
    size_t bytes = (w.size() + 1) * sizeof(wchar_t);
    HGLOBAL hMem = GlobalAlloc(GMEM_MOVEABLE, bytes);
    if (!hMem) {
        CloseClipboard();
        return false;
    }
    void* dst = GlobalLock(hMem);
    if (!dst) {
        GlobalFree(hMem);
        CloseClipboard();
        return false;
    }
    std::memcpy(dst, w.c_str(), bytes);
    GlobalUnlock(hMem);
    // Parity item 298: only suppress when the
    // monitor is actually watching; a copy landed
    // while it is down would otherwise suppress
    // the first real host copy after a restart.
    impl_->suppress_next.store(impl_->running.load());
    if (!SetClipboardData(CF_UNICODETEXT, hMem)) {
        impl_->suppress_next.store(false);
        GlobalFree(hMem);
        CloseClipboard();
        return false;
    }
    CloseClipboard();
    return true;
}

std::string ClipboardBridge::get_host_text() const {
    if (!OpenClipboard(nullptr)) return {};
    std::string res;
    HANDLE hData = GetClipboardData(CF_UNICODETEXT);
    if (hData) {
        auto* psz = static_cast<const wchar_t*>(GlobalLock(hData));
        if (psz) {
            res = wide_to_utf8(psz);
            GlobalUnlock(hData);
        }
    }
    CloseClipboard();
    return res;
}

// ============================================================================
// WasapiAudioBridge
// ============================================================================
struct WasapiAudioBridge::Impl {
    bool initialized = false;
    bool com_inited = false;
    uint32_t sample_rate = 48000;
    uint16_t channels = 2;
    uint32_t buffer_frames = 0;
    // Parity item 296: requested format + last retry,
    // so a write can re-initialize a down bridge.
    uint32_t req_sample_rate = 48000;
    uint16_t req_channels = 2;
    int64_t last_retry_ms = -1;
    bool wanted = false;  // initialize() asked; shutdown() clears
    std::string device_name;

    ComPtr<IMMDeviceEnumerator> enumerator;
    ComPtr<IMMDevice> device;
    ComPtr<IAudioClient> audio_client;
    ComPtr<IAudioRenderClient> render_client;
    std::mutex mutex;
};

WasapiAudioBridge::WasapiAudioBridge() : impl_(std::make_unique<Impl>()) {}
WasapiAudioBridge::~WasapiAudioBridge() { shutdown(); }

bool WasapiAudioBridge::initialize(uint32_t sample_rate, uint16_t channels) {
    std::lock_guard<std::mutex> lock(impl_->mutex);
    return initialize_locked(sample_rate, channels);
}

bool WasapiAudioBridge::initialize_locked(uint32_t sample_rate, uint16_t channels) {
    impl_->req_sample_rate = sample_rate;
    impl_->req_channels = channels;
    impl_->wanted = true;
    if (impl_->initialized) return true;

    // Parity item 295: a failed initialize used to
    // keep the enumerator/device/clients, the COM
    // reference and the device name, so status kept
    // naming a device that never started and a
    // retry stacked a second COM reference on the
    // first. Clear every leftover on failure; the
    // caller already names the failed start
    // (item 294). Success is unchanged.
    auto fail = [this] {
        if (impl_->audio_client) impl_->audio_client->Stop();
        impl_->render_client.Reset();
        impl_->audio_client.Reset();
        impl_->device.Reset();
        impl_->enumerator.Reset();
        impl_->device_name.clear();
        impl_->buffer_frames = 0;
        if (impl_->com_inited) {
            CoUninitialize();
            impl_->com_inited = false;
        }
        impl_->initialized = false;
        return false;
    };

    HRESULT hr = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    if (SUCCEEDED(hr)) impl_->com_inited = true;

    hr = CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL,
                          IID_PPV_ARGS(&impl_->enumerator));
    if (FAILED(hr)) return fail();

    hr = impl_->enumerator->GetDefaultAudioEndpoint(eRender, eConsole, &impl_->device);
    if (FAILED(hr)) return fail();

    ComPtr<IPropertyStore> props;
    if (SUCCEEDED(impl_->device->OpenPropertyStore(STGM_READ, &props))) {
        PROPVARIANT pv;
        PropVariantInit(&pv);
        if (SUCCEEDED(props->GetValue(PKEY_Device_FriendlyName, &pv)) && pv.vt == VT_LPWSTR) {
            impl_->device_name = wide_to_utf8(pv.pwszVal);
        }
        PropVariantClear(&pv);
    }

    hr = impl_->device->Activate(__uuidof(IAudioClient), CLSCTX_ALL, nullptr,
                                 reinterpret_cast<void**>(impl_->audio_client.GetAddressOf()));
    if (FAILED(hr)) return fail();

    WAVEFORMATEX* mix_fmt = nullptr;
    hr = impl_->audio_client->GetMixFormat(&mix_fmt);
    if (FAILED(hr) || !mix_fmt) return fail();

    impl_->sample_rate = mix_fmt->nSamplesPerSec;
    impl_->channels = mix_fmt->nChannels;
    (void)sample_rate;
    (void)channels;

    // 20ms low-latency shared-mode buffer
    REFERENCE_TIME duration = 200000;
    hr = impl_->audio_client->Initialize(AUDCLNT_SHAREMODE_SHARED, 0, duration, 0, mix_fmt, nullptr);
    CoTaskMemFree(mix_fmt);
    if (FAILED(hr)) return fail();

    // Parity item 295: a discarded GetBufferSize
    // failure claimed success with buffer_frames
    // still 0, so every write found no room and
    // the bridge stayed silent behind a ready log.
    hr = impl_->audio_client->GetBufferSize(&impl_->buffer_frames);
    if (FAILED(hr) || impl_->buffer_frames == 0) return fail();
    hr = impl_->audio_client->GetService(IID_PPV_ARGS(&impl_->render_client));
    if (FAILED(hr)) return fail();

    hr = impl_->audio_client->Start();
    if (FAILED(hr)) return fail();

    impl_->initialized = true;
    return true;
}

void WasapiAudioBridge::shutdown() {
    std::lock_guard<std::mutex> lock(impl_->mutex);
    impl_->wanted = false;
    if (impl_->audio_client) impl_->audio_client->Stop();
    impl_->render_client.Reset();
    impl_->audio_client.Reset();
    impl_->device.Reset();
    impl_->enumerator.Reset();
    if (impl_->com_inited) {
        CoUninitialize();
        impl_->com_inited = false;
    }
    impl_->initialized = false;
}

bool WasapiAudioBridge::write_float_pcm(const float* interleaved_samples, uint32_t frame_count) {
    std::lock_guard<std::mutex> lock(impl_->mutex);
    if (!interleaved_samples || frame_count == 0) return false;
    // Parity item 296: a bridge that failed at daemon
    // start (no device yet) or lost its device retries
    // here, throttled, instead of staying silent until
    // the daemon restarts. The chunk that triggers a
    // successful retry is written normally below.
    if (!impl_->initialized) {
        const int64_t now = std::chrono::duration_cast<std::chrono::milliseconds>(
            std::chrono::steady_clock::now().time_since_epoch()).count();
        if (!impl_->wanted ||
            !audio_bridge_retry_due(false, impl_->last_retry_ms, now))
            return false;
        impl_->last_retry_ms = now;
        if (!initialize_locked(impl_->req_sample_rate, impl_->req_channels))
            return false;
    }
    // Parity item 296: a device error (unplugged /
    // invalidated / service stopped) drops the claim
    // like Linux's dead player (item 295), so the
    // retry above can bring the bridge back on the
    // next chunk instead of failing every write
    // behind a ready claim. A full buffer is not an
    // error and keeps the claim.
    auto drop_claim = [this] {
        if (impl_->audio_client) impl_->audio_client->Stop();
        impl_->render_client.Reset();
        impl_->audio_client.Reset();
        impl_->device.Reset();
        impl_->enumerator.Reset();
        impl_->device_name.clear();
        impl_->buffer_frames = 0;
        if (impl_->com_inited) {
            CoUninitialize();
            impl_->com_inited = false;
        }
        impl_->initialized = false;
        return false;
    };

    UINT32 padding = 0;
    if (FAILED(impl_->audio_client->GetCurrentPadding(&padding))) return drop_claim();
    // Parity item 295: padding past the buffer size
    // underflowed avail to a huge room claim.
    if (padding >= impl_->buffer_frames) return false;
    UINT32 avail = impl_->buffer_frames - padding;
    if (avail == 0) return false;

    UINT32 to_write = (frame_count < avail) ? frame_count : avail;
    BYTE* dst = nullptr;
    if (FAILED(impl_->render_client->GetBuffer(to_write, &dst))) return drop_claim();
    std::memcpy(dst, interleaved_samples, static_cast<size_t>(to_write) * impl_->channels * sizeof(float));
    // Parity item 295: report a failed release
    // instead of claiming the chunk landed.
    // Item 296: it also drops the claim (above).
    if (FAILED(impl_->render_client->ReleaseBuffer(to_write, 0)))
        return drop_claim();
    return true;
}

std::string WasapiAudioBridge::device_name() const { return impl_->device_name; }
bool WasapiAudioBridge::is_initialized() const noexcept { return impl_->initialized; }

// ============================================================================
// SharedFolderManager
// ============================================================================
bool SharedFolderManager::add_mapping(const SharedFolderMapping& mapping, std::string& err) {
    if (mapping.id.empty() || mapping.host_path.empty()) {
        err = "Mapping id and host_path are required.";
        return false;
    }
    std::error_code ec;
    auto canon = std::filesystem::weakly_canonical(mapping.host_path, ec);
    if (ec) {
        err = "Invalid host_path: " + ec.message();
        return false;
    }
    // Security rule: never allow mapping the entire system drive root
    std::string s = canon.string();
    if (s == "C:\\" || s == "c:\\") {
        err = "Mapping the entire C:\\ system drive is disallowed by LSM security policy.";
        return false;
    }
    for (const auto& m : mappings_) {
        if (m.id == mapping.id) {
            err = "Duplicate mapping id: " + mapping.id;
            return false;
        }
    }
    SharedFolderMapping clean = mapping;
    clean.host_path = s;
    mappings_.push_back(std::move(clean));
    return true;
}

bool SharedFolderManager::remove_mapping(const std::string& id) {
    for (auto it = mappings_.begin(); it != mappings_.end(); ++it) {
        if (it->id == id) {
            mappings_.erase(it);
            return true;
        }
    }
    return false;
}

std::vector<SharedFolderMapping> SharedFolderManager::list() const { return mappings_; }

bool SharedFolderManager::resolve_safe_host_path(const std::string& mapping_id,
                                                 const std::string& rel_path,
                                                 std::string& out_path) const {
    for (const auto& m : mappings_) {
        if (m.id != mapping_id) continue;
        std::error_code ec;
        auto base = std::filesystem::weakly_canonical(m.host_path, ec);
        if (ec) return false;
        auto combined = std::filesystem::weakly_canonical(base / rel_path, ec);
        if (ec) return false;
        std::string b = base.string();
        std::string c = combined.string();
        if (c.size() >= b.size() && c.compare(0, b.size(), b) == 0) {
            out_path = c;
            return true;
        }
        return false; // Path traversal blocked
    }
    return false;
}

} // namespace lsm::services
