// Parity item 58: the Windows app icon cache is shared by bundle
// id across VMs, so removal is reference-guarded.
#include "lsm/app_icon_cache.hpp"

#include <cassert>
#include <iostream>
#include <set>
#include <string>
#include <vector>

int main() {
    using namespace lsm::runtime;

    assert(app_icon_cache_dir("C:\\WSM") ==
           "C:\\WSM\\runtime\\apps\\icons");
    assert(app_icon_cache_dir("").empty());
    assert(app_icon_cache_path("C:\\WSM", "com.apple.Safari", ".ico") ==
           "C:\\WSM\\runtime\\apps\\icons\\com.apple.Safari.ico");
    assert(app_icon_cache_path("C:\\WSM", "com.apple.Safari", ".png") ==
           "C:\\WSM\\runtime\\apps\\icons\\com.apple.Safari.png");
    // A registry id is data, not a path: nothing may escape the
    // cache directory through write or delete.
    assert(app_icon_cache_path("C:\\WSM", "..\\..\\evil", ".ico").empty());
    assert(app_icon_cache_path("C:\\WSM", "a/b", ".ico").empty());
    assert(app_icon_cache_path("C:\\WSM", "..", ".ico").empty());
    assert(app_icon_cache_path("C:\\WSM", "", ".ico").empty());
    assert(app_icon_cache_path("", "com.apple.Safari", ".ico").empty());
    assert(app_icon_cache_path("C:\\WSM", "com.apple.Safari", ".exe")
               .empty());

    // The shared icon survives while another VM lists the bundle.
    assert(!app_icon_cache_removable(true));
    assert(app_icon_cache_removable(false));

    // VM deletion: only ids no remaining VM lists are orphaned,
    // first-seen order, no duplicates, empties dropped.
    const std::vector<std::string> gone = {
        "com.apple.Safari", "com.example.App", "com.apple.Safari", "",
        "com.example.Other"};
    const std::set<std::string> kept = {"com.example.App"};
    const std::vector<std::string> orphans =
        app_icon_cache_orphan_ids(gone, kept);
    assert((orphans == std::vector<std::string>{
                           "com.apple.Safari", "com.example.Other"}));
    assert(app_icon_cache_orphan_ids({}, kept).empty());
    assert(app_icon_cache_orphan_ids(gone, {"com.apple.Safari",
                                            "com.example.App",
                                            "com.example.Other"})
               .empty());

    std::cout << "lsm_app_icon_cache_tests ok\n";
    return 0;
}
