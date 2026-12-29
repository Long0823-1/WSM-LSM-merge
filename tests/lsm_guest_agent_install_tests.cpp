// Both-OS tests for the shared `guest-agent install` SSH route
// pieces (parity item 30): payload file list, alternate-location
// set, env preference, and ssh/scp argv shapes.
#include <cassert>
#include <iostream>
#include <string>
#include <vector>

#include "lsm/guest_agent_install.hpp"

using namespace lsm::runtime;

static void expect_argv(const std::vector<std::string>& got,
                        const std::vector<std::string>& want) {
    if (got != want) {
        std::cerr << "argv mismatch:\n got:";
        for (auto& a : got) std::cerr << " [" << a << "]";
        std::cerr << "\n want:";
        for (auto& a : want) std::cerr << " [" << a << "]";
        std::cerr << "\n";
        assert(false);
    }
}

int main() {
    const auto& files = guest_agent_install_files();
    assert(files.size() == 16);
    assert(files.front() == "lsm_guest_agent.m");
    assert(files[2] == "install-in-guest-linux.sh");
    assert(files[5] == "lsm-guest-agent");
    assert(files.back() == "hao-embed-toolchain.tar.gz");
    // No duplicates: each payload file is copied once.
    for (size_t i = 0; i < files.size(); ++i)
        for (size_t j = i + 1; j < files.size(); ++j)
            assert(files[i] != files[j]);

    assert(guest_agent_install_has_alt_locations("lsm-session-policy.sh"));
    assert(guest_agent_install_has_alt_locations("hao-embed-toolchain.tar.gz"));
    // Item 235: every payload file has an alternate home in
    // some layout (the compiled agent in prebuilt/, the
    // installer script in src/lsm-guest-agent), so these are
    // true now; this test still pinned the item 30 subset
    // because assert() was compiled out (item 268).
    assert(guest_agent_install_has_alt_locations("lsm-guest-agent"));
    assert(guest_agent_install_has_alt_locations("install-in-guest-linux.sh"));

    assert(guest_agent_env_first("wsm", "lsm") == "wsm");
    assert(guest_agent_env_first("", "lsm") == "lsm");
    assert(guest_agent_env_first(nullptr, "lsm") == "lsm");
    assert(guest_agent_env_first("", "").empty());
    assert(guest_agent_env_first(nullptr, nullptr).empty());

    expect_argv(guest_agent_mkdir_argv("ssh.exe", 2222, "",
                                       "user@127.0.0.1"),
                {"ssh.exe", "-o", "BatchMode=yes", "-o",
                 "ConnectTimeout=5", "-p", "2222", "user@127.0.0.1",
                 "mkdir -p ~/.local/share/lsm/guest-agent"});
    expect_argv(guest_agent_scp_argv("scp.exe", 2200, "C:\\keys\\id",
                                     "user@127.0.0.1",
                                     "C:\\WSM\\share\\lsm\\guest-agent\\"
                                     "lsm-guest-agent"),
                {"scp.exe", "-r", "-o", "BatchMode=yes", "-o",
                 "ConnectTimeout=5", "-P", "2200", "-i", "C:\\keys\\id",
                 "C:\\WSM\\share\\lsm\\guest-agent\\lsm-guest-agent",
                 "user@127.0.0.1:.local/share/lsm/guest-agent/"});
    expect_argv(guest_agent_run_argv("ssh", 2222, "key", "user@127.0.0.1"),
                {"ssh", "-tt", "-o", "ConnectTimeout=5", "-p", "2222",
                 "-i", "key", "user@127.0.0.1",
                 "sh ~/.local/share/lsm/guest-agent/"
                 "install-in-guest-linux.sh"});
    std::cout << "lsm_guest_agent_install_tests OK\n";
    return 0;
}
