#pragma once
// Parity item 239 (fresh-install audit C): one ~ expansion rule
// for every setup path the user can type -- storage validate
// expanded ~ but storage apply created a literal "~" folder,
// and import inspect/start never expanded at all, so the same
// typed path meant different places per endpoint. "~" and
// "~/..." (or "~\\..." on Windows) expand to the user's home
// (USERPROFILE on Windows, HOME elsewhere); "~user" is refused
// by name instead of being treated as a relative folder.
#include <cstdlib>
#include <string>

namespace lsm::runtime {

inline std::string home_directory() {
#ifdef _WIN32
    const char* home = std::getenv("USERPROFILE");
    if (!home || !*home) home = std::getenv("HOME");
#else
    const char* home = std::getenv("HOME");
#endif
    return home && *home ? home : "";
}

// Expands a leading ~ in `path` into `out`. Paths without a
// leading ~ pass through unchanged. Returns false (with
// `error` naming the problem) for "~user" forms and when no
// home directory is known.
inline bool expand_home_path(const std::string& path, std::string& out,
                             std::string& error) {
    if (path.empty() || path[0] != '~') {
        out = path;
        error.clear();
        return true;
    }
    if (path.size() > 1 && path[1] != '/' && path[1] != '\\') {
        error = "~user paths are not supported: " + path;
        return false;
    }
    const std::string home = home_directory();
    if (home.empty()) {
#ifdef _WIN32
        error = "USERPROFILE is not set";
#else
        error = "HOME is not set";
#endif
        return false;
    }
    out = home + path.substr(1);
    error.clear();
    return true;
}

}  // namespace lsm::runtime
