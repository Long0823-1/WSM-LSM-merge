// Parity item 126: the daemon
// VM install answers
// (POST /api/vm/install and
// POST /api/guest/offline-repair
// success) follow the Linux
// contract on both OSes, with
// the Linux escaping; each OS
// keeps its own install and
// repair mechanics, error
// answers and status codes.
#include "lsm/vm_install_answers.hpp"

#include <cassert>
#include <iostream>
#include <string>

namespace {
using lsm::runtime::
    offline_repair_started_json;
using lsm::runtime::
    vm_install_json;
using lsm::runtime::
    daemon_license_accepted;
using lsm::runtime::
    vm_install_json_escape;

void expect(const std::string& got,
            const std::string& want,
            const char* what) {
    if (got != want) {
        std::cerr << what << ": got ["
                  << got << "] want ["
                  << want << "]\n";
        assert(false);
    }
}
}  // namespace

int main() {
    // The Linux escaping: quote,
    // backslash, newline and
    // carriage return escape; a
    // tab and another control
    // character stay raw.
    expect(vm_install_json_escape(
               "a\"b\\c\nd\re\tf\x01g"),
           "a\\\"b\\\\c\\nd\\re\tf\x01g",
           "escape");

    // Field order: ok, vm_name,
    // progress.
    expect(vm_install_json(
               "Tahoe\r\n\t\x01"
               "\"VM\\1\""),
           "{\"ok\":true,\"vm_name\":"
           "\"Tahoe\\r\\n\t\x01"
           "\\\"VM\\\\1\\\"\","
           "\"progress\":"
           "\"/api/setup/progress\"}",
           "vm install");

    expect(vm_install_json(""),
           "{\"ok\":true,\"vm_name\":\"\","
           "\"progress\":"
           "\"/api/setup/progress\"}",
           "vm install empty");

    // Field order: ok, repair,
    // progress.
    expect(offline_repair_started_json(),
           "{\"ok\":true,"
           "\"repair\":\"started\","
           "\"progress\":"
           "\"/api/setup/progress\"}",
           "offline repair started");

    // Parity item 135: both
    // license spellings count
    // (the Manager's JSON and
    // the key=value form), as a
    // substring match; spacing
    // variants and false do not.
    assert(daemon_license_accepted(
        "{\"os\":\"tahoe\","
        "\"license_accepted\":true}"));
    assert(daemon_license_accepted(
        "{\"os\":\"tahoe\"} "
        "license_accepted=true"));
    assert(daemon_license_accepted(
        "license_accepted=true\n"));
    assert(!daemon_license_accepted(
        "{\"license_accepted\":false}"));
    assert(!daemon_license_accepted(
        "license_accepted=false"));
    assert(!daemon_license_accepted(
        "{\"license_accepted\": true}"));
    assert(!daemon_license_accepted(
        "license_accepted = true"));
    assert(!daemon_license_accepted(""));

    std::cout
        << "lsm_vm_install_answers_tests ok\n";
    return 0;
}
