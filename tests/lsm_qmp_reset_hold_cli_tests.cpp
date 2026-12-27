// Parity item 200: `lsm qmp-reset-hold <combo> <seconds>`
// validates the combo and hold time before any reset is
// issued, and its exit code is the work's result -- never
// a "reset, held ..." success for a reset or key press
// that QMP refused. Linux has no counterpart command;
// behaviour/strings unchanged.
#include "lsm/qmp_reset_hold_cli.hpp"

#include <cassert>
#include <cstdint>
#include <iostream>
#include <string>
#include <vector>

int main() {
    using namespace lsm::runtime;

    std::vector<std::string> keys;
    // The documented firmware hotkey and other well-formed
    // qcodes parse in order.
    assert(qmp_reset_hold_parse_combo("meta_l+r", keys));
    assert((keys == std::vector<std::string>{"meta_l", "r"}));
    assert(qmp_reset_hold_parse_combo("shift", keys));
    assert((keys == std::vector<std::string>{"shift"}));
    assert(qmp_reset_hold_parse_combo("ctrl+alt+f12", keys));
    assert(qmp_reset_hold_parse_combo("1", keys));
    // An empty combo or segment, or any character outside
    // a qcode name, rejects before QMP is touched -- the
    // old CLI interpolated these into the send-key JSON.
    for (const char* bad : {"", "meta_l+", "+r", "meta_l++r",
                            "meta_l + r", "Meta_L+r", "meta-l",
                            "r\"}", "r\\", "_r", "meta_l+r\n"}) {
        assert(!qmp_reset_hold_parse_combo(bad, keys));
    }

    uint64_t hold_ms = 0;
    assert(qmp_reset_hold_parse_seconds("10", hold_ms));
    assert(hold_ms == 10000);
    assert(qmp_reset_hold_parse_seconds("2.5", hold_ms));
    assert(hold_ms == 2500);
    assert(qmp_reset_hold_parse_seconds("3600", hold_ms));
    assert(hold_ms == 3600000);
    // Junk, trailing text, zero, negative and overflow
    // reject where atof read 0 or a wrapped deadline.
    for (const char* bad : {"", "abc", "10s", "0", "-5",
                            "3601", "1e9", "nan", "inf",
                            "0.0001"}) {
        assert(!qmp_reset_hold_parse_seconds(bad, hold_ms));
    }

    // The send-key command is built from the validated
    // keys only, hold-time unchanged.
    assert(qmp_reset_hold_parse_combo("meta_l+r", keys));
    assert(qmp_reset_hold_send_key_command(keys) ==
           "{\"execute\":\"send-key\",\"arguments\":"
           "{\"keys\":[{\"type\":\"qcode\",\"data\":"
           "\"meta_l\"},{\"type\":\"qcode\",\"data\":"
           "\"r\"}],\"hold-time\":250}}");

    assert(std::string(qmp_reset_hold_usage()) ==
           "usage: lsm qmp-reset-hold <combo> <seconds>\n");
    assert(qmp_reset_hold_reset_failure_message("no socket") ==
           "QMP reset failed: no socket\n");
    // Exit 0 requires the reset and every press accepted.
    assert(qmp_reset_hold_exit_code(true, 40, 0) == 0);
    assert(qmp_reset_hold_exit_code(false, 0, 0) == 1);
    assert(qmp_reset_hold_exit_code(true, 0, 40) == 1);
    assert(qmp_reset_hold_exit_code(true, 39, 1) == 1);
    assert(qmp_reset_hold_exit_code(true, 0, 0) == 1);

    std::cout << "lsm_qmp_reset_hold_cli_tests: ok\n";
    return 0;
}
