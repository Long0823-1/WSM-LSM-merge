// Parity item 58: the Windows app icon cache is shared by bundle
// id across VMs, so removal is reference-guarded. Parity item
// 174: GET /api/apps/icon falls back to the cached <id>.png
// whenever the registry route yields no PNG.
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

    // item 174: an empty registry route (unregistered id, or a
    // registered app with no .ico / usable icon_path) falls back
    // to the shared cached PNG, like the Linux daemon; a PNG the
    // registry route already produced is never replaced.
    assert(app_icon_cache_fallback_path("C:\\WSM", "com.apple.Safari",
                                        true) ==
           "C:\\WSM\\runtime\\apps\\icons\\com.apple.Safari.png");
    assert(app_icon_cache_fallback_path("C:\\WSM", "com.apple.Safari",
                                        false)
               .empty());
    // An empty/invalid id keeps the previous 404: the fallback
    // path is empty and must not be read through.
    assert(app_icon_cache_fallback_path("C:\\WSM", "", true).empty());
    assert(app_icon_cache_fallback_path("C:\\WSM", "..\\..\\evil", true)
               .empty());
    assert(app_icon_cache_fallback_path("C:\\WSM", "a/b", true).empty());
    assert(app_icon_cache_fallback_path("C:\\WSM", "a:b", true).empty());
    assert(app_icon_cache_fallback_path("C:\\WSM", ".", true).empty());
    assert(app_icon_cache_fallback_path("C:\\WSM", "..", true).empty());
    assert(app_icon_cache_fallback_path("", "com.apple.Safari", true)
               .empty());

    std::cout << "lsm_app_icon_cache_tests ok\n";
    return 0;
}
