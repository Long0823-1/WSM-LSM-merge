#pragma once
// Parity item 222: sending a daemon
// HTTP response. On Linux every
// answer goes through a send_all
// loop: a partial send() (a large
// answer -- the app list, an icon,
// a log -- filling the socket
// buffer while the Manager is
// slow to read) is followed by
// sends of the remainder until
// the whole response is queued or
// a send fails. The Windows
// daemon issued one send() per
// answer (ten call sites) and
// discarded the result, so a
// partial send truncated the
// response at whatever byte
// count Winsock accepted: the
// head still promised the full
// Content-Length, and the client
// hung or failed on a short
// body. Both daemons now send
// through this loop; only the
// platform send() differs (the
// callable returns the byte count
// accepted, or <= 0 on failure).
// Neither daemon sets a send
// timeout, on Linux or Windows,
// so none is added here.
#include <cstddef>
#include <string>

namespace lsm::runtime {

// Send all of `data` through
// `send_some(const char*, size_t)`,
// which returns how many bytes it
// accepted (> 0) or <= 0 on
// failure. Returns false on the
// first failed send, or if the
// sender reports accepting more
// than it was offered.
template <typename SendSome>
inline bool daemon_http_send_all(
    const std::string& data,
    SendSome&& send_some) {
    std::size_t sent = 0;
    while (sent < data.size()) {
        const std::size_t remaining =
            data.size() - sent;
        const long long n = send_some(
            data.data() + sent, remaining);
        if (n <= 0 ||
            static_cast<unsigned long long>(n) >
                remaining) {
            return false;
        }
        sent += static_cast<std::size_t>(n);
    }
    return true;
}

}  // namespace lsm::runtime
