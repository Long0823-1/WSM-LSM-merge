#pragma once
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace lsm::services {

// Bidirectional Windows Clipboard Bridge
class ClipboardBridge {
public:
    ClipboardBridge();
    ~ClipboardBridge();

    using TextCallback = std::function<void(const std::string& utf8_text)>;
    using FailureCallback = std::function<void()>;

    // Parity item 298: called once per episode
    // when the monitor dies mid-run and is being
    // restarted, so the daemon can name it instead
    // of host copies silently stopping. Set before
    // start(). The Linux poll loop has no such
    // death path, so its setter is a no-op.
    void set_on_monitor_failure(FailureCallback cb);
    bool start(TextCallback on_host_clipboard_change);
    void stop();
    bool set_host_text(const std::string& utf8_text);
    std::string get_host_text() const;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

// Parity item 298: the Windows clipboard monitor
// treated every GetMessage exit alike, so an error
// exit (-1) killed host-to-guest copies silently
// for the rest of the daemon's life -- no restart,
// no naming -- and left a joinable thread that
// stop() skipped (running was already false), so
// the destructor terminated the process and a
// later start() overwrote a joinable thread. Only
// an error exit restarts (throttled in the monitor
// thread); WM_QUIT (0, an explicit stop) and a
// stop already in progress never do. Success
// behaviour is unchanged.
inline bool clipboard_monitor_should_restart(
    int message_result, bool stopping) {
    return message_result < 0 && !stopping;
}

// Parity item 296: the audio bridge was initialized
// once at daemon start, so a device plugged in later
// (or a PCM player that died) left macOS sound silent
// until the daemon restarted even though the failed
// claim is now dropped honestly (item 295). A write
// that finds the bridge down retries the initialize,
// throttled so a still-missing device is not probed
// per chunk; the first retry after a failure is due
// immediately (last_retry_ms < 0). Success behaviour
// is unchanged.
inline bool audio_bridge_retry_due(bool initialized,
                                   int64_t last_retry_ms,
                                   int64_t now_ms) {
    if (initialized) return false;
    if (last_retry_ms < 0) return true;
    return now_ms - last_retry_ms >= 5000;
}

// Low-Latency WASAPI Audio Output Bridge (CoreAudio PCM -> Windows WASAPI)
class WasapiAudioBridge {
public:
    WasapiAudioBridge();
    ~WasapiAudioBridge();

    bool initialize(uint32_t sample_rate = 48000, uint16_t channels = 2);
    void shutdown();
    bool write_float_pcm(const float* interleaved_samples, uint32_t frame_count);
    std::string device_name() const;
    bool is_initialized() const noexcept;

private:
    // Parity item 296: write_float_pcm retries a
    // down bridge (throttled) through this, under the
    // same lock initialize() takes.
    bool initialize_locked(uint32_t sample_rate, uint16_t channels);
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

// Shared Folder Security & Mapping Manager
struct SharedFolderMapping {
    std::string id;
    std::string host_path;
    std::string guest_mount; // e.g., /Volumes/LSM-Shared/<id>
    bool read_only = false;
};

class SharedFolderManager {
public:
    bool add_mapping(const SharedFolderMapping& mapping, std::string& err);
    bool remove_mapping(const std::string& id);
    std::vector<SharedFolderMapping> list() const;
    // Validates that a relative guest path stays strictly inside the mapped host folder
    bool resolve_safe_host_path(const std::string& mapping_id, const std::string& rel_path, std::string& out_path) const;

private:
    std::vector<SharedFolderMapping> mappings_;
};

} // namespace lsm::services
