// Parity item 122: the daemon
// VM select answers
// (POST /api/vm/select) follow
// the Linux contract on both
// OSes, with the Linux
// escaping; Windows keeps its
// 409 restart_required answer
// for selecting another VM.
#include "lsm/vm_select_answers.hpp"

#include <cassert>
#include <iostream>
#include <string>

namespace {
using lsm::runtime::vm_select_current_json;
using lsm::runtime::vm_select_json_escape;
using lsm::runtime::
    vm_select_restart_required_json;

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
    expect(vm_select_json_escape(
               "a\"b\\c\nd\re\tf\x01g"),
           "a\\\"b\\\\c\\nd\\re\tf\x01g",
           "escape");

    expect(vm_select_current_json(
               "Tahoe\r\n\t\x01"),
           "{\"ok\":true,\"current\":"
           "\"Tahoe\\r\\n\t\x01\"}",
           "select current");

    // Windows restart_required:
    // error/current/selected in
    // that order, then the flag.
    expect(vm_select_restart_required_json(
               "Selected VM 'Sequoia\t1' "
               "for the next WSM start.\r\n",
               "Tahoe\x01",
               "Sequoia\t1"),
           "{\"ok\":false,\"error\":"
           "\"Selected VM 'Sequoia\t1' "
           "for the next WSM start."
           "\\r\\n\","
           "\"current\":\"Tahoe\x01\","
           "\"selected\":\"Sequoia\t1\","
           "\"restart_required\":true}",
           "select restart required");

    std::cout
        << "lsm_vm_select_answers_tests ok\n";
    return 0;
}
