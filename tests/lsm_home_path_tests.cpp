// Parity item 239 (fresh-install audit C): one ~ expansion
// rule for every typed setup path (storage validate/apply,
// import inspect/start, disk inspect/import).
#include "lsm/home_path.hpp"

#include <cassert>
#include <cstdlib>
#include <iostream>
#include <string>

int main() {
    using lsm::runtime::expand_home_path;
    using lsm::runtime::home_directory;
    std::string out, error;

    // No leading ~: unchanged.
    assert(expand_home_path("/data/vm", out, error));
    assert(out == "/data/vm");
    assert(expand_home_path("relative/path", out, error));
    assert(out == "relative/path");
    assert(expand_home_path("", out, error));
    assert(out.empty());

    // ~user is refused by name, never a relative folder.
    assert(!expand_home_path("~other/vm", out, error));
    assert(error.find("~user") != std::string::npos);

    const std::string home = home_directory();
    if (!home.empty()) {
        assert(expand_home_path("~", out, error));
        assert(out == home);
        assert(expand_home_path("~/macos.img.gz", out, error));
        assert(out == home + "/macos.img.gz");
        assert(expand_home_path("~\\macos.img.gz", out, error));
        assert(out == home + "\\macos.img.gz");
    }
    std::cout << "home path ok\n";
    return 0;
}
