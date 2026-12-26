#pragma once
#include <set>
#include <string>
#include <vector>

namespace lsm::runtime {

// Parity item 58: Windows app icons are cached once per bundle id
// under <root>\runtime\apps\icons\<id>.ico|.png and shared by every
// VM whose app library lists that bundle (the libraries and the
// "App (VM).lnk" shortcuts are per-VM, items 19/20; the icon cache
// is not). Removing an app from the served VM deleted the shared
// .ico/.png unconditionally, so the same app's shortcut in another
// VM lost its icon; deleting a VM left its orphaned icons behind
// forever. The cache file may only go when no remaining VM lists
// the bundle -- the same guard the legacy shortcut removal already
// used. Pure string/set arithmetic so both OSes' tests pin it;
// Linux keeps its own per-user icon theme paths, unchanged.
inline std::string app_icon_cache_dir(const std::string& root) {
    if (root.empty()) return {};
    return root + "\\runtime\\apps\\icons";
}

// Empty when the bundle id could escape the cache directory (a
// registry entry is data, not a path): callers must not write or
// delete through an empty result.
inline std::string app_icon_cache_path(const std::string& root,
                                       const std::string& bundle_id,
                                       const std::string& extension) {
    if (root.empty() || bundle_id.empty() ||
        bundle_id.find_first_of("\\/:") != std::string::npos ||
        bundle_id == "." || bundle_id == ".." ||
        (extension != ".ico" && extension != ".png"))
        return {};
    return app_icon_cache_dir(root) + "\\" + bundle_id + extension;
}

inline bool app_icon_cache_removable(bool listed_in_other_vm) {
    return !listed_in_other_vm;
}

// Bundle ids whose cached icon no remaining VM references after a
// VM deletion: the deleted VM's ids minus every kept id, in first-
// seen order, without duplicates.
inline std::vector<std::string> app_icon_cache_orphan_ids(
    const std::vector<std::string>& gone_ids,
    const std::set<std::string>& kept_ids) {
    std::vector<std::string> orphans;
    std::set<std::string> seen;
    for (const std::string& id : gone_ids) {
        if (id.empty() || kept_ids.count(id) || !seen.insert(id).second)
            continue;
        orphans.push_back(id);
    }
    return orphans;
}

} // namespace lsm::runtime
