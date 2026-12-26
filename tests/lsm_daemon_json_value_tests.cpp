// Parity item 108: the daemon JSON
// boolean/number field readers
// follow the Linux contract on
// both OSes: a boolean is "true"/
// "false" found within the first
// four characters after the colon
// (a quoted "false" included), and
// a number is std::stoll on the
// rest with the fallback for a
// missing, non-number or
// overflowing value.
#include "lsm/daemon_json_value.hpp"

#include <cassert>
#include <iostream>
#include <string>

namespace {
using lsm::runtime::daemon_json_bool;
using lsm::runtime::daemon_json_ll;

void expect_bool(bool got, bool want,
                 const char* what) {
    if (got != want) {
        std::cerr << what << ": got " << got
                  << " want " << want << "\n";
        assert(false);
    }
}

void expect_ll(long long got, long long want,
               const char* what) {
    if (got != want) {
        std::cerr << what << ": got " << got
                  << " want " << want << "\n";
        assert(false);
    }
}
}  // namespace

int main() {
    // Plain booleans, with the usual
    // spacing.
    expect_bool(daemon_json_bool(
                    "{\"agent_iso\":true}",
                    "agent_iso", false),
                true, "plain true");
    expect_bool(daemon_json_bool(
                    "{\"agent_iso\": false}",
                    "agent_iso", true),
                false, "plain false");
    expect_bool(daemon_json_bool(
                    "{\"agent_iso\":   true}",
                    "agent_iso", false),
                true, "three spaces true");

    // A stringly typed boolean still
    // counts (the old Windows reader
    // fell back, so "false" left the
    // option enabled).
    expect_bool(daemon_json_bool(
                    "{\"agent_iso\":\"false\"}",
                    "agent_iso", true),
                false, "quoted false");
    expect_bool(daemon_json_bool(
                    "{\"include_runtime\": \"false\"}",
                    "include_runtime", true),
                false, "quoted false spaced");
    expect_bool(daemon_json_bool(
                    "{\"agent_iso\":\"true\"}",
                    "agent_iso", false),
                true, "quoted true");

    // The scan window is the first
    // four characters after the
    // colon: four spaces before true
    // falls back (the old Windows
    // reader trimmed and read true),
    // and a later field's true does
    // not leak in.
    expect_bool(daemon_json_bool(
                    "{\"agent_iso\":    true}",
                    "agent_iso", false),
                false, "four spaces fallback");
    expect_bool(daemon_json_bool(
                    "{\"agent_iso\":null,"
                    "\"other\":true}",
                    "agent_iso", false),
                false, "null no leak");
    expect_bool(daemon_json_bool(
                    "{\"agent_iso\":1}",
                    "agent_iso", true),
                true, "number fallback");
    expect_bool(daemon_json_bool(
                    "{\"other\":true}",
                    "agent_iso", true),
                true, "missing fallback");
    expect_bool(daemon_json_bool(
                    "{\"agent_iso\" true}",
                    "agent_iso", false),
                false, "no colon fallback");

    // Plain numbers, signs and
    // trailing junk.
    expect_ll(daemon_json_ll("{\"cpus\":4}",
                             "cpus", 2),
              4, "plain cpus");
    expect_ll(daemon_json_ll(
                  "{\"memory_mib\": 8192}",
                  "memory_mib", 1024),
              8192, "spaced memory");
    expect_ll(daemon_json_ll("{\"cpus\":+4}",
                             "cpus", 2),
              4, "plus sign");
    expect_ll(daemon_json_ll("{\"cpus\":-1}",
                             "cpus", 2),
              -1, "negative");
    expect_ll(daemon_json_ll("{\"cpus\":4.9}",
                             "cpus", 2),
              4, "fraction truncates");
    expect_ll(daemon_json_ll(
                  "{\"cpus\":\n4}", "cpus", 2),
              4, "newline before digits");

    // Missing, non-number and
    // overflowing values fall back
    // (the old Windows reader
    // saturated overflow to LLONG_MAX
    // and the range check rejected
    // the request).
    expect_ll(daemon_json_ll("{\"other\":4}",
                             "cpus", 2),
              2, "missing fallback");
    expect_ll(daemon_json_ll(
                  "{\"cpus\":\"4\"}", "cpus", 2),
              2, "quoted fallback");
    expect_ll(daemon_json_ll(
                  "{\"cpus\":99999999999999999999}",
                  "cpus", 2),
              2, "overflow fallback");
    expect_ll(daemon_json_ll(
                  "{\"cpus\":-99999999999999999999}",
                  "cpus", 2),
              2, "negative overflow fallback");
    expect_ll(daemon_json_ll("{\"cpus\":}",
                             "cpus", 2),
              2, "empty fallback");

    std::cout
        << "lsm_daemon_json_value_tests ok\n";
    return 0;
}
