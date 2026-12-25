#pragma once
// The runtime's SSH forward (127.0.0.1:<port> -> macOS :22) lives in vm.toml ([network] ssh_port).
// It used to be 2222 everywhere; another program already listening on 2222 (a dev container,
// another VM, Docker, WSL port proxy, ...) made QEMU fail to start or LSM talk to the wrong server.
// Everything now reads the port from vm.toml, and RuntimeHost/Provisioner move it to a free port
// before starting the runtime when the configured one is taken.
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>

#include "lsm/setup_repair_contract.hpp"

#include <cstdlib>
#include <fstream>
#include <iterator>
#include <string>

namespace lsm::runtime {

inline constexpr int kDefaultSshPort = 2222;

inline std::string runtime_vm_toml_path(const std::string& root, const std::string& vm = "wsm-default") {
    return root + "\\runtime\\reims-ctl\\vms\\" + vm + "\\vm.toml";
}

// Reads `ssh_port = N` from vm.toml; 2222 when the file or key is
// missing. Parsing is the shared parse_ssh_port_toml (parity item
// 45) so the repair endpoint and this reader cannot drift apart.
inline int runtime_ssh_port(const std::string& root, const std::string& vm = "wsm-default") {
    std::ifstream in(runtime_vm_toml_path(root, vm), std::ios::binary);
    if (!in) return kDefaultSshPort;
    std::string all((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    return parse_ssh_port_toml(all);
}

// True when nothing listens on 127.0.0.1:<port> (and nothing holds it exclusively).
inline bool tcp_port_free(int port) {
    WSADATA wsa{};
    const bool started = WSAStartup(MAKEWORD(2, 2), &wsa) == 0;
    SOCKET s = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    bool free_port = false;
    if (s != INVALID_SOCKET) {
        BOOL excl = TRUE;
        setsockopt(s, SOL_SOCKET, SO_EXCLUSIVEADDRUSE, reinterpret_cast<const char*>(&excl), sizeof(excl));
        sockaddr_in a{};
        a.sin_family = AF_INET;
        a.sin_port = htons(static_cast<u_short>(port));
        inet_pton(AF_INET, "127.0.0.1", &a.sin_addr);
        free_port = bind(s, reinterpret_cast<sockaddr*>(&a), sizeof(a)) == 0;
        closesocket(s);
    }
    if (started) WSACleanup();
    return free_port;
}

// A free loopback port for the SSH forward: the preferred one, 2222, then a LSM range, then one
// the system hands out. 0 only if the system has no ports at all.
inline int pick_free_ssh_port(int preferred) {
    if (preferred > 0 && tcp_port_free(preferred)) return preferred;
    if (tcp_port_free(kDefaultSshPort)) return kDefaultSshPort;
    for (int p = 52222; p < 52322; ++p) if (tcp_port_free(p)) return p;
    WSADATA wsa{};
    const bool started = WSAStartup(MAKEWORD(2, 2), &wsa) == 0;
    int got = 0;
    SOCKET s = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (s != INVALID_SOCKET) {
        sockaddr_in a{};
        a.sin_family = AF_INET;
        inet_pton(AF_INET, "127.0.0.1", &a.sin_addr);
        int len = sizeof(a);
        if (bind(s, reinterpret_cast<sockaddr*>(&a), sizeof(a)) == 0 &&
            getsockname(s, reinterpret_cast<sockaddr*>(&a), &len) == 0)
            got = ntohs(a.sin_port);
        closesocket(s);
    }
    if (started) WSACleanup();
    return got;
}

} // namespace lsm::runtime
