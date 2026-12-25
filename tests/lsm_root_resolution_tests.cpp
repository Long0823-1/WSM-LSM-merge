// Parity item 53: installed Windows PowerShell entry points must
// resolve the data root in the daemon/CLI order (env, recorded
// root.txt, install-tree ancestor, %LOCALAPPDATA%\LSM) instead of
// env-or-default. These pin the shared arithmetic both OSes
// compile; the contract test pins the ps1 wiring.
#include "lsm/root_resolution.hpp"

#include <cassert>
#include <iostream>

int main() {
    using namespace lsm::core;

    // root.txt parsing: first line only, CRLF/space stripped.
    assert(parse_recorded_root("D:\\WSM data\r\n") == "D:\\WSM data");
    assert(parse_recorded_root("D:\\WSM\nsecond line\n") == "D:\\WSM");
    assert(parse_recorded_root("D:\\WSM   \r\n") == "D:\\WSM");
    assert(parse_recorded_root("") == "");
    assert(parse_recorded_root("\r\n") == "");
    assert(parse_recorded_root("   \n") == "");

    // Resolution order: env beats the recorded root, the recorded
    // root beats the install tree, the install tree beats the
    // compatibility default.
    assert(resolve_root_from("E:\\env", "D:\\recorded", "C:\\install",
                             "C:\\Users\\u\\AppData\\Local") == "E:\\env");
    assert(resolve_root_from("", "D:\\recorded", "C:\\install",
                             "C:\\Users\\u\\AppData\\Local") ==
           "D:\\recorded");
    assert(resolve_root_from("", "", "C:\\install",
                             "C:\\Users\\u\\AppData\\Local") ==
           "C:\\install");
    assert(resolve_root_from("", "", "", "C:\\Users\\u\\AppData\\Local") ==
           "C:\\Users\\u\\AppData\\Local\\LSM");
    assert(resolve_root_from("", "", "", "") == "C:\\LSM");

    std::cout << "root resolution tests passed\n";
    return 0;
}
