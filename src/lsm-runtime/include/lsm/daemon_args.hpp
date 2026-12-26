#pragma once
// Parity item 110: the daemon
// command-line arguments. On Linux
// `lsmd --root <dir> --port <n>`
// (also forwarded by `lsm daemon
// --root <dir> --port <n>`) serves
// that root on that port: the last
// occurrence wins, a flag with no
// following value is ignored, the
// value is consumed even when it
// looks like another flag, unknown
// arguments are ignored, and the
// port is std::stoi narrowed to
// uint16_t. The Windows daemon took
// no arguments at all, so the same
// command silently served the
// default root on the default port
// instead -- a daemon meant for an
// isolated root could act on the
// user's real VM. Both daemons now
// parse the arguments here (the
// Linux parser, verbatim); Windows
// additionally records an explicit
// root/port in the environment so
// its root/port resolvers (and the
// children they spawn) follow the
// same choice.
#include <cstdint>
#include <string>

namespace lsm::runtime {

struct DaemonArgs {
    std::string root;
    std::uint16_t port = 0;
    bool root_given = false;
    bool port_given = false;
};

// The Linux parser, verbatim: scan
// argv[1..], --root/--port consume
// the next argument when one exists,
// anything else is ignored, and the
// port value goes through std::stoi
// (so "17421x" reads as 17421, a
// value stoi rejects throws as it
// did on Linux, and the result
// narrows to uint16_t).
inline DaemonArgs parse_daemon_args(
    int argc, char** argv,
    const std::string& default_root,
    std::uint16_t default_port) {
    DaemonArgs args;
    args.root = default_root;
    args.port = default_port;
    for (int i = 1; i < argc; ++i) {
        const std::string a = argv[i];
        if (a == "--root" && i + 1 < argc) {
            args.root = argv[++i];
            args.root_given = true;
        } else if (a == "--port" && i + 1 < argc) {
            args.port = static_cast<std::uint16_t>(
                std::stoi(argv[++i]));
            args.port_given = true;
        }
    }
    return args;
}

}  // namespace lsm::runtime
