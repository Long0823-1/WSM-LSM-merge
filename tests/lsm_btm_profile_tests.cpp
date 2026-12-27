// Parity item 149: the btm-profile
// command's path answers. Linux
// streams the std::filesystem path
// itself, which prints quoted
// (std::quoted: double quotes around
// it, '"' and '\' escaped), so it
// answers
//   Wrote "com.lsm.btm-notifications.mobileconfig"
// with the same quoting in both error
// lines. The Windows command printed
// the path bare. The shared Linux
// formatting is pinned here; the
// brand word stays each OS's own.
#include "lsm/btm_profile.hpp"

#include <cassert>
#include <iostream>

int main() {
    using namespace lsm::runtime;

    // The default output path, as both
    // commands name it.
    assert(btm_profile_path_display(
               "com.lsm.btm-notifications.mobileconfig") ==
           "\"com.lsm.btm-notifications.mobileconfig\"");

    // Spaces stay inside the quotes,
    // and '"' / '\' are escaped, like
    // std::quoted on Linux (a Windows
    // path's backslashes double).
    assert(btm_profile_path_display("a b.mobileconfig") ==
           "\"a b.mobileconfig\"");
    assert(btm_profile_path_display("a\"b") == "\"a\\\"b\"");
    assert(btm_profile_path_display(
               "C:\\Users\\x\\p.mobileconfig") ==
           "\"C:\\\\Users\\\\x\\\\p.mobileconfig\"");
    assert(btm_profile_path_display("") == "\"\"");

    // The three answer lines, byte for
    // byte as Linux prints them.
    assert(btm_profile_exists_error("p.mobileconfig") ==
           "Error: \"p.mobileconfig\" already exists; "
           "not overwriting.\n");
    assert(btm_profile_cannot_write_error("p.mobileconfig") ==
           "Error: cannot write \"p.mobileconfig\"\n");
    assert(btm_profile_wrote_message("p.mobileconfig", "LSM") ==
           "Wrote \"p.mobileconfig\"\n"
           "Copy it into macOS and double-click it to install "
           "(macOS asks for the admin password). LSM does not "
           "stage or install it automatically.\n");
    assert(btm_profile_wrote_message("p.mobileconfig", "WSM") ==
           "Wrote \"p.mobileconfig\"\n"
           "Copy it into macOS and double-click it to install "
           "(macOS asks for the admin password). WSM does not "
           "stage or install it automatically.\n");

    std::cout << "btm profile answers ok\n";
    return 0;
}
