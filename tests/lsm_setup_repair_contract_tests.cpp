// Parity items 45-46: Windows repair/deploy SSH target follows the
// served VM (setup/repair default port from the named VM's
// vm.toml, legacy deploy-agent retired).
#include "lsm/setup_repair_contract.hpp"

#include <iostream>
#include <string>

static int failures = 0;
#define CHECK(cond)                                                     \
    do {                                                                \
        if (!(cond)) {                                                  \
            std::cerr << "FAIL " << __LINE__ << ": " #cond "\n";        \
            ++failures;                                                 \
        }                                                               \
    } while (0)

int main() {
    using namespace lsm::runtime;

    // vm.toml ssh_port parsing (the Windows runtime_ssh_port
    // acceptance, now shared): moved forward wins, junk does not.
    CHECK(parse_ssh_port_toml("") == 2222);
    CHECK(parse_ssh_port_toml("name = \"tahoe-main\"\n") == 2222);
    CHECK(parse_ssh_port_toml("[network]\nssh_port = 52222\n") == 52222);
    CHECK(parse_ssh_port_toml("ssh_port=2202\n") == 2202);
    CHECK(parse_ssh_port_toml("  ssh_port = 2203\n") == 2203);
    CHECK(parse_ssh_port_toml("xssh_port = 2204\n") == 2222);
    CHECK(parse_ssh_port_toml("ssh_port = 0\n") == 2222);
    CHECK(parse_ssh_port_toml("ssh_port = 99999\n") == 2222);
    CHECK(parse_ssh_port_toml("ssh_port = nope\n") == 2222);

    // Empty body: served VM, port from its vm.toml (not 2222).
    const auto empty = parse_setup_repair_body("", "tahoe-main");
    CHECK(empty.valid && empty.vm == "tahoe-main" && empty.port == 0);
    CHECK(resolve_setup_repair_port(empty, "ssh_port = 52222\n") == 52222);
    CHECK(resolve_setup_repair_port(empty, "") == 2222);

    // Named VM without a port: that VM's vm.toml port.
    const auto named = parse_setup_repair_body("copy-vm", "tahoe-main");
    CHECK(named.valid && named.vm == "copy-vm" && named.port == 0);
    CHECK(resolve_setup_repair_port(named, "ssh_port = 2205\n") == 2205);

    // Explicit port wins over vm.toml.
    const auto explicit_port =
        parse_setup_repair_body("copy-vm 2206", "tahoe-main");
    CHECK(explicit_port.valid && explicit_port.port == 2206);
    CHECK(resolve_setup_repair_port(explicit_port,
                                    "ssh_port = 2205\n") == 2206);

    // Out-of-range explicit port is ignored, as before: vm.toml
    // applies instead of a bogus port.
    const auto bogus = parse_setup_repair_body("copy-vm 99999", "tahoe-main");
    CHECK(bogus.valid && bogus.port == 0);
    CHECK(resolve_setup_repair_port(bogus, "ssh_port = 2205\n") == 2205);

    // VM name validation is the historical Windows check.
    CHECK(!parse_setup_repair_body("../escape", "tahoe-main").valid);
    CHECK(!parse_setup_repair_body("bad.name", "tahoe-main").valid);
    CHECK(!parse_setup_repair_body(std::string(40, 'a'), "tahoe-main").valid);
    CHECK(parse_setup_repair_body("ok_vm-1", "tahoe-main").valid);

    // Retired deploy-agent points at the item 30 route.
    CHECK(std::string(kDeployAgentRetiredError) ==
          "Use 'lsm guest-agent install'.");

    // Parity item 46: guest SSH routes (guest-agent install,
    // guest-session, daemon status/verify). Explicit valid env
    // wins (WSM_* first); unset/invalid env falls back to the
    // served VM's vm.toml port, not hardcoded 2222.
    const std::string toml = "ssh_port = 52222\n";
    CHECK(resolve_guest_ssh_port(nullptr, nullptr, toml) == 52222);
    CHECK(resolve_guest_ssh_port("", "", toml) == 52222);
    CHECK(resolve_guest_ssh_port(nullptr, nullptr, "") == 2222);
    CHECK(resolve_guest_ssh_port("2207", "2208", toml) == 2207);
    CHECK(resolve_guest_ssh_port(nullptr, "2208", toml) == 2208);
    CHECK(resolve_guest_ssh_port("", "2208", toml) == 2208);
    CHECK(resolve_guest_ssh_port("bogus", "2208", toml) == 52222);
    CHECK(resolve_guest_ssh_port("22", nullptr, toml) == 52222);
    CHECK(resolve_guest_ssh_port("99999", nullptr, toml) == 52222);
    CHECK(resolve_guest_ssh_port("2207x", nullptr, toml) == 52222);

    if (failures) return 1;
    std::cout << "lsm_setup_repair_contract_tests OK\n";
    return 0;
}
