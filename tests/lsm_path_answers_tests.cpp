// Parity item 125: the daemon
// path answers
// (POST /api/diagnostics/export,
// POST /api/dialog/pick-app
// success) follow the Linux
// contract on both OSes, with
// the Linux escaping; each OS
// keeps its own export and
// picker mechanics, and the
// Windows diagnostics failure
// still answers ok false.
#include "lsm/path_answers.hpp"

#include <cassert>
#include <iostream>
#include <string>

namespace {
using lsm::runtime::
    diagnostics_export_json;
using lsm::runtime::path_json_escape;
using lsm::runtime::pick_app_json;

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
    expect(path_json_escape(
               "a\"b\\c\nd\re\tf\x01g"),
           "a\\\"b\\\\c\\nd\\re\tf\x01g",
           "escape");

    expect(diagnostics_export_json(
               true,
               "D:\\LSM-Runtime\r\n\t\x01"
               "\"diag.zip\""),
           "{\"ok\":true,\"path\":"
           "\"D:\\\\LSM-Runtime"
           "\\r\\n\t\x01"
           "\\\"diag.zip\\\"\"}",
           "diagnostics export ok");

    // The Windows export can
    // fail and keeps its ok
    // false, with the same path
    // escaping.
    expect(diagnostics_export_json(
               false, "D:\\x\r\n\t\x01"),
           "{\"ok\":false,\"path\":"
           "\"D:\\\\x\\r\\n\t\x01\"}",
           "diagnostics export failed");

    expect(diagnostics_export_json(
               true, ""),
           "{\"ok\":true,\"path\":\"\"}",
           "diagnostics export empty");

    expect(pick_app_json(
               "D:\\Apps\\A\r\n\t\x01"
               "\"B.app\""),
           "{\"ok\":true,\"path\":"
           "\"D:\\\\Apps\\\\A"
           "\\r\\n\t\x01"
           "\\\"B.app\\\"\"}",
           "pick app");

    std::cout
        << "lsm_path_answers_tests ok\n";
    return 0;
}
