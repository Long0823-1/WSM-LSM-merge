#include "lsm/guest_bridge.hpp"

#include "lsm/app_install_status.hpp"

#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>

#include <cstring>
#include <fstream>
#include <map>
#include <utility>
#include <vector>

#pragma comment(lib, "ws2_32.lib")

namespace lsm::runtime {

namespace {

bool recv_exact(SOCKET s, void* buf, size_t len) {
    auto* p = static_cast<uint8_t*>(buf);
    while (len > 0) {
        int n = recv(s, reinterpret_cast<char*>(p), static_cast<int>(len), 0);
        if (n <= 0) return false;
        p += n;
        len -= static_cast<size_t>(n);
    }
    return true;
}

bool send_exact(SOCKET s, const void* buf, size_t len) {
    const auto* p = static_cast<const uint8_t*>(buf);
    while (len > 0) {
        int n = send(s, reinterpret_cast<const char*>(p), static_cast<int>(len), 0);
        if (n <= 0) return false;
        p += n;
        len -= static_cast<size_t>(n);
    }
    return true;
}

} // namespace

GuestBridge::GuestBridge(compositor::RootlessCompositor& compositor,
                         services::ClipboardBridge& clipboard,
                         services::WasapiAudioBridge& audio,
                         std::string log_path)
    : compositor_(compositor), clipboard_(clipboard), audio_(audio),
      log_path_(std::move(log_path)) {}

GuestBridge::~GuestBridge() {
    stop();
}

void GuestBridge::start(const std::string& host, uint16_t port) {
    if (running_.exchange(true)) return;
    host_ = host;
    port_ = port;
    thread_ = std::thread(&GuestBridge::io_loop, this);
}

void GuestBridge::stop() {
    if (!running_.exchange(false)) return;
    {
        std::lock_guard<std::mutex> lock(send_mutex_);
        if (sock_ != INVALID_SOCKET) {
            closesocket(static_cast<SOCKET>(sock_));
            sock_ = INVALID_SOCKET;
        }
    }
    if (thread_.joinable()) thread_.join();
    connected_.store(false);
}

bool GuestBridge::send_frame(proto::Channel ch, proto::MsgType type, const void* payload, uint32_t size) {
    if (!connected_.load()) return false;
    std::lock_guard<std::mutex> lock(send_mutex_);
    if (sock_ == INVALID_SOCKET) return false;

    proto::FrameHeader hdr{};
    hdr.channel = static_cast<uint16_t>(ch);
    hdr.type = static_cast<uint16_t>(type);
    hdr.seq = seq_.fetch_add(1);
    hdr.payload_size = size;

    SOCKET s = static_cast<SOCKET>(sock_);
    if (!send_exact(s, &hdr, sizeof(hdr))) return false;
    if (size > 0 && payload) {
        if (!send_exact(s, payload, size)) return false;
    }
    events_tx_.fetch_add(1);
    return true;
}

void GuestBridge::io_loop() {
    std::vector<uint8_t> payload;
    // Parity item 286: window ids whose host destroy
    // PostMessage failed, mapped to whether the failure
    // was already named. Only this thread touches it.
    std::map<uint64_t, bool> pending_destroy;
    // Parity item 287: window ids whose create was
    // already named as failed; cleared when a
    // create lands or the window is destroyed.
    // Only this thread touches it.
    std::map<uint64_t, bool> create_warned;
    auto retry_pending_destroy = [&] {
        if (pending_destroy.empty()) return;
        if (!compositor_.is_running()) {
            // The pump thread's exit cleanup destroys
            // every tracked window; nothing is left to
            // close, so drop the pendings silently.
            pending_destroy.clear();
            return;
        }
        for (auto it = pending_destroy.begin();
             it != pending_destroy.end();) {
            if (compositor_.destroy_window(it->first))
                it = pending_destroy.erase(it);
            else
                ++it;
        }
    };

    while (running_.load()) {
        SOCKET s = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
        if (s == INVALID_SOCKET) {
            Sleep(500);
            continue;
        }

        sockaddr_in addr{};
        addr.sin_family = AF_INET;
        addr.sin_port = htons(port_);
        inet_pton(AF_INET, host_.c_str(), &addr.sin_addr);

        if (connect(s, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) != 0) {
            closesocket(s);
            Sleep(500);
            continue;
        }

        {
            std::lock_guard<std::mutex> lock(send_mutex_);
            sock_ = static_cast<uintptr_t>(s);
        }
        session_frames_.store(0);
        create_warned.clear();
        connected_.store(true);

        while (running_.load()) {
            retry_pending_destroy();
            proto::FrameHeader hdr{};
            if (!recv_exact(s, &hdr, sizeof(hdr))) break;
            if (!proto::validate_header(hdr)) break;

            payload.resize(hdr.payload_size);
            if (hdr.payload_size > 0 && !recv_exact(s, payload.data(), hdr.payload_size)) {
                break;
            }
            frames_rx_.fetch_add(1);
            session_frames_.fetch_add(1);

            auto msg_type = static_cast<proto::MsgType>(hdr.type);
            if (msg_type == proto::MsgType::WindowCreated || msg_type == proto::MsgType::WindowUpdated) {
                if (payload.size() >= sizeof(proto::WindowDescriptor)) {
                    proto::WindowDescriptor desc{};
                    std::memcpy(&desc, payload.data(), sizeof(desc));
                    size_t max_title = payload.size() - sizeof(desc);
                    size_t tlen = (desc.title_len < max_title) ? desc.title_len : max_title;
                    std::string title(reinterpret_cast<const char*>(payload.data() + sizeof(desc)), tlen);
                    // A recreated id supersedes a pending
                    // destroy of its previous incarnation.
                    pending_destroy.erase(desc.window_id);
                    // Parity item 287: the result used
                    // to be discarded, so a failed
                    // PostMessage left the window
                    // missing silently; the agent's
                    // descriptor heartbeat retries it.
                    // Name it once per window (no
                    // title: it may hold a document
                    // name). A failure while the
                    // compositor is not running is
                    // silent, as in item 286.
                    if (compositor_.create_or_update_window(
                            desc, title)) {
                        create_warned.erase(desc.window_id);
                    } else if (compositor_.is_running()) {
                        bool& warned =
                            create_warned[desc.window_id];
                        const std::string warning =
                            bridge_window_create_warning(
                                false, warned);
                        if (!warning.empty() &&
                            !log_path_.empty())
                            std::ofstream(log_path_,
                                          std::ios::app)
                                << warning << "\n";
                        warned = true;
                    }
                }
            } else if (msg_type == proto::MsgType::WindowDestroyed) {
                if (payload.size() >= sizeof(uint64_t)) {
                    uint64_t wid = 0;
                    std::memcpy(&wid, payload.data(), sizeof(wid));
                    create_warned.erase(wid);
                    // Parity item 286: the result used to
                    // be discarded and the bridge keeps no
                    // tracking, so a failed PostMessage
                    // left a ghost host window the agent
                    // never reports again. Keep it pending
                    // for retry on later frames and name it
                    // once. A failure while the compositor
                    // is not running is silent: the pump
                    // cleanup destroys tracked windows.
                    if (!compositor_.destroy_window(wid) &&
                        compositor_.is_running()) {
                        bool& warned = pending_destroy[wid];
                        const std::string warning =
                            bridge_window_destroy_warning(false, warned);
                        if (!warning.empty() && !log_path_.empty())
                            std::ofstream(log_path_, std::ios::app)
                                << warning << "\n";
                        warned = true;
                    }
                }
            } else if (msg_type == proto::MsgType::WindowFrame) {
                if (payload.size() > sizeof(proto::WindowFrameHeader)) {
                    proto::WindowFrameHeader fh{};
                    std::memcpy(&fh, payload.data(), sizeof(fh));
                    const uint8_t* pixels = payload.data() + sizeof(fh);
                    size_t avail = payload.size() - sizeof(fh);
                    size_t needed = static_cast<size_t>(fh.stride) * fh.height;
                    if (fh.pixel_format == 0 && needed > 0 && needed <= avail) {
                        // A present can fail while the
                        // create is still queued (silent,
                        // item 287) and the next frame
                        // retries; a present-stage failure
                        // after the swapchain is ready is
                        // named by the compositor itself
                        // once per window (item 291).
                        compositor_.present_bgra_frame(fh.window_id, fh.width, fh.height, fh.stride, pixels,
                                                       fh.dirty_x, fh.dirty_y, fh.dirty_w, fh.dirty_h);
                    }
                }
            } else if (msg_type == proto::MsgType::ClipboardData) {
                if (!payload.empty()) {
                    std::string text(reinterpret_cast<const char*>(payload.data()), payload.size());
                    // Parity item 287: name a guest
                    // copy that never reached the
                    // host clipboard (the text itself
                    // is never logged); copies arrive
                    // only on change, so each failed
                    // copy is named.
                    if (const std::string warning =
                            bridge_clipboard_warning(
                                clipboard_.set_host_text(
                                    text));
                        !warning.empty() &&
                        !log_path_.empty())
                        std::ofstream(log_path_,
                                      std::ios::app)
                            << warning << "\n";
                }
            } else if (msg_type == proto::MsgType::AudioPcmOut) {
                if (payload.size() > sizeof(proto::AudioPcmHeader)) {
                    proto::AudioPcmHeader ah{};
                    std::memcpy(&ah, payload.data(), sizeof(ah));
                    const float* samples = reinterpret_cast<const float*>(payload.data() + sizeof(ah));
                    size_t avail_bytes = payload.size() - sizeof(ah);
                    size_t needed_bytes = static_cast<size_t>(ah.frame_count) * ah.channels * sizeof(float);
                    if (needed_bytes > 0 && needed_bytes <= avail_bytes) {
                        // Best-effort on purpose (item
                        // 287): a full buffer is
                        // backpressure, not a failure to
                        // name; the next chunk follows.
                        audio_.write_float_pcm(samples, ah.frame_count);
                    }
                }
            }
        }

        connected_.store(false);
        session_frames_.store(0);
        {
            std::lock_guard<std::mutex> lock(send_mutex_);
            if (sock_ != INVALID_SOCKET) {
                closesocket(static_cast<SOCKET>(sock_));
                sock_ = INVALID_SOCKET;
            }
        }
    }
}

} // namespace lsm::runtime
