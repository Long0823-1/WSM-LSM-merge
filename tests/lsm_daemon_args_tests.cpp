// Parity item 110: the daemon
// command-line arguments follow the
// Linux contract on both OSes:
// --root/--port consume the next
// argument (even a flag-looking
// one), the last occurrence wins, a
// trailing flag with no value and
// unknown arguments are ignored,
// and the port is std::stoi
// narrowed to uint16_t.
#include "lsm/daemon_args.hpp"

#include <cassert>
#include <cstdint>
#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>

namespace {
using lsm::runtime::DaemonArgs;
using lsm::runtime::parse_daemon_args;

DaemonArgs parse(std::vector<std::string> words) {
    std::vector<char*> argv;
    for (auto& w : words) argv.push_back(w.data());
    return parse_daemon_args(
        static_cast<int>(argv.size()), argv.data(),
        "/default/root", 17421);
}

void expect(const DaemonArgs& got,
            const std::string& root,
            std::uint16_t port, bool root_given,
            bool port_given, const char* what) {
    if (got.root != root || got.port != port ||
        got.root_given != root_given ||
        got.port_given != port_given) {
        std::cerr << what << ": got root=[" << got.root
                  << "] port=" << got.port
                  << " root_given=" << got.root_given
                  << " port_given=" << got.port_given
                  << " want root=[" << root
                  << "] port=" << port
                  << " root_given=" << root_given
                  << " port_given=" << port_given
                  << "\n";
        assert(false);
    }
}
}  // namespace

int main() {
    // No arguments: the defaults stand.
    expect(parse({"lsmd"}), "/default/root", 17421,
           false, false, "defaults");
    // The documented pair, either order.
    expect(parse({"lsmd", "--root", "/iso",
                  "--port", "27828"}),
           "/iso", 27828, true, true, "pair");
    expect(parse({"lsmd", "--port", "27828",
                  "--root", "/iso"}),
           "/iso", 27828, true, true, "pair reversed");
    // Last occurrence wins.
    expect(parse({"lsmd", "--root", "/a", "--root",
                  "/b", "--port", "20001", "--port",
                  "20002"}),
           "/b", 20002, true, true, "last wins");
    // A trailing flag with no value is
    // ignored, as are unknown arguments.
    expect(parse({"lsmd", "--root"}),
           "/default/root", 17421, false, false,
           "trailing --root");
    expect(parse({"lsmd", "--port"}),
           "/default/root", 17421, false, false,
           "trailing --port");
    expect(parse({"lsmd", "--bogus", "x", "y"}),
           "/default/root", 17421, false, false,
           "unknown ignored");
    // The value is consumed even when it
    // looks like another flag.
    expect(parse({"lsmd", "--root", "--port",
                  "20003"}),
           "--port", 17421, true, false,
           "flag-looking value");
    // std::stoi semantics: trailing junk
    // is dropped, the result narrows to
    // uint16_t.
    expect(parse({"lsmd", "--port", "27828x"}),
           "/default/root", 27828, false, true,
           "stoi trailing junk");
    expect(parse({"lsmd", "--port", "70000"}),
           "/default/root",
           static_cast<std::uint16_t>(70000), false,
           true, "port narrows");
    expect(parse({"lsmd", "--port", "-1"}),
           "/default/root", 65535, false, true,
           "negative narrows");
    // A value stoi rejects throws, as it
    // did on Linux (no silent default).
    bool threw = false;
    try {
        (void)parse({"lsmd", "--port", "abc"});
    } catch (const std::invalid_argument&) {
        threw = true;
    }
    assert(threw);
    std::cout << "lsm_daemon_args_tests ok\n";
    return 0;
}
