// Parity item 134: the daemon
// key=value body readers follow
// the Linux contract on both
// OSes: split at the first '=',
// no trimming of line, key or
// value, lines without '='
// ignored, last value wins.
// daemon_parse_kv drops one
// trailing carriage return per
// line; daemon_parse_kv_raw
// (SMBIOS apply, disk
// import/resize) keeps it.
#include "lsm/daemon_kv.hpp"

#include <cassert>
#include <iostream>
#include <map>
#include <string>

namespace {
using lsm::runtime::daemon_parse_kv;
using lsm::runtime::daemon_parse_kv_raw;
using lsm::runtime::daemon_parse_ll;

void expect(
    const std::map<std::string, std::string>& kv,
    const std::string& key,
    const std::string& want,
    const char* what) {
    auto it = kv.find(key);
    const std::string got =
        it == kv.end() ? "<missing>" : it->second;
    if (got != want) {
        std::cerr << what << ": got [" << got
                  << "] want [" << want << "]\n";
        assert(false);
    }
}
}  // namespace

int main() {
    // Plain bodies read as before.
    auto kv = daemon_parse_kv(
        "action=start\nrestart_if_headless=true\n");
    expect(kv, "action", "start", "plain");
    expect(kv, "restart_if_headless", "true",
           "plain second");

    // No trimming: spaces around
    // the '=' stay in the key and
    // value, so "action" itself
    // is not set (the old Windows
    // reader trimmed and accepted
    // the same body).
    kv = daemon_parse_kv("action = start\n");
    expect(kv, "action ", " start", "untrimmed");
    expect(kv, "action", "<missing>",
           "untrimmed key");
    kv = daemon_parse_kv("confirm_name= Tahoe \n");
    expect(kv, "confirm_name", " Tahoe ",
           "value spaces kept");
    kv = daemon_parse_kv("\taction=start\t\n");
    expect(kv, "\taction", "start\t",
           "tabs kept");

    // One trailing carriage
    // return per line is dropped
    // by daemon_parse_kv, so a
    // CRLF body reads like LF;
    // a second carriage return
    // stays in the value.
    kv = daemon_parse_kv("action=start\r\n");
    expect(kv, "action", "start", "crlf");
    kv = daemon_parse_kv("action=start\r\r\n");
    expect(kv, "action", "start\r", "double cr");

    // The raw reader keeps the
    // carriage return, as the
    // Linux SMBIOS/disk routes
    // always have.
    kv = daemon_parse_kv_raw("confirm=apply\r\n");
    expect(kv, "confirm", "apply\r", "raw crlf");
    kv = daemon_parse_kv_raw("confirm = apply\n");
    expect(kv, "confirm ", " apply",
           "raw untrimmed");

    // Split at the first '=';
    // lines without '=' are
    // ignored; a repeated key
    // takes the last value; an
    // empty value is present.
    kv = daemon_parse_kv(
        "path=/a=b\nnoequals\nname=one\nname=\n");
    expect(kv, "path", "/a=b", "equals in value");
    expect(kv, "noequals", "<missing>",
           "bare line ignored");
    expect(kv, "name", "", "last empty wins");
    assert(kv.count("name") == 1);

    // Empty body, and a final
    // line without a newline.
    assert(daemon_parse_kv("").empty());
    assert(daemon_parse_kv_raw("").empty());
    kv = daemon_parse_kv("action=stop");
    expect(kv, "action", "stop", "no newline");

    // Parity item 144: the VM
    // settings integer values
    // (cpus/memory_mib/hdd_gib)
    // are read whole, with no
    // trimming: a trailing
    // space or tab is not an
    // integer (the old Windows
    // reader trimmed and
    // accepted the same body),
    // and an overflowing value
    // fails instead of
    // saturating into the range
    // error. Leading
    // whitespace and a sign are
    // part of the Linux
    // std::stoll reading.
    long long v = 0;
    assert(daemon_parse_ll("4", v) && v == 4);
    assert(daemon_parse_ll(" 4", v) && v == 4);
    assert(daemon_parse_ll("+4", v) && v == 4);
    assert(daemon_parse_ll("-4", v) && v == -4);
    assert(!daemon_parse_ll("4 ", v));
    assert(!daemon_parse_ll("4\t", v));
    assert(!daemon_parse_ll("4\r", v));
    assert(!daemon_parse_ll("4x", v));
    assert(!daemon_parse_ll("", v));
    assert(!daemon_parse_ll(" ", v));
    assert(!daemon_parse_ll(
        "99999999999999999999", v));
    // Through the body reader:
    // "cpus=4 " keeps its
    // trailing space (item 134)
    // and is refused here.
    kv = daemon_parse_kv("cpus=4 \n");
    expect(kv, "cpus", "4 ", "integer space kept");
    assert(!daemon_parse_ll(kv["cpus"], v));
    kv = daemon_parse_kv("cpus=4\n");
    assert(daemon_parse_ll(kv["cpus"], v) && v == 4);

    std::cout << "lsm_daemon_kv_tests ok\n";
    return 0;
}
