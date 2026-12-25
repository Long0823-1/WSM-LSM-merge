#pragma once
// Parity item 53: the Windows data-root resolution order, shared as
// pure arithmetic so both OSes pin it. The daemon/CLI
// (resolve_lsm_root in lsm/paths.hpp) resolve the root as
//   1. %WSM_ROOT% (%LSM_ROOT% compatibility alias),
//   2. the recorded storage root pinned in
//      %LOCALAPPDATA%\LSM\root.txt by first-run setup / the Manager,
//   3. an ancestor of the executable holding the Manager UI
//      (portable / build-tree layout),
//   4. %LOCALAPPDATA%\LSM (compatibility default).
// The installed PowerShell entry points (agent-iso.ps1,
// provision-guest.ps1, goldengate-install.ps1,
// build-wsm-runtime.ps1) used to stop at step 1 and fall straight
// to step 4, so running one directly on a PC whose data root was
// pinned elsewhere (root.txt) silently operated on the empty
// default root instead of the root the daemon serves. The scripts
// now mirror this order exactly; this header is the rule they and
// paths.hpp both follow. Linux behaviour/strings are unchanged
// (Linux resolves its root in the #else branch of paths.hpp).
#include <string>

namespace lsm::core {

// The recorded root from root.txt contents: the first line, with
// trailing CR/LF/space stripped (the file is written as
// "<root>\r\n"). Empty when the file holds no usable first line.
inline std::string parse_recorded_root(const std::string& contents) {
    std::string line = contents.substr(0, contents.find('\n'));
    while (!line.empty() &&
           (line.back() == '\r' || line.back() == '\n' ||
            line.back() == ' '))
        line.pop_back();
    return line;
}

// Root from the four resolution inputs, in daemon order. Any input
// may be empty (unset / not found); local_app_data empty keeps the
// historical C:\LSM fallback.
inline std::string resolve_root_from(const std::string& env_root,
                                     const std::string& recorded_root,
                                     const std::string& install_root,
                                     const std::string& local_app_data) {
    if (!env_root.empty()) return env_root;
    if (!recorded_root.empty()) return recorded_root;
    if (!install_root.empty()) return install_root;
    if (!local_app_data.empty()) return local_app_data + "\\LSM";
    return "C:\\LSM";
}

// Parity item 54: first-run setup (wsm-first-run-setup.ps1) is the
// step that pins root.txt and builds the runtime into the data
// root, so its choice must be the root later daemon/Manager runs
// resolve to. An explicit -WsmRoot differing from an existing pin
// was already kept to the pin unless -ForceRoot, but a differing
// WSM_ROOT/LSM_ROOT in the setup process environment silently won
// for that run only: the runtime was built into the env root while
// root.txt still pinned the old root, so the next launch without
// the env served a root with no runtime. Env is therefore treated
// like the explicit parameter here: a differing candidate (either
// source) keeps the recorded pin unless force is given, in which
// case the candidate wins and the caller re-pins it (with backup).
// Comparison ignores ASCII case and trailing separators, so
// "D:\WSM\" and "d:\wsm" are the same root, not a move.
inline bool same_windows_root(const std::string& a, const std::string& b) {
    auto norm = [](std::string s) {
        while (s.size() > 3 && (s.back() == '\\' || s.back() == '/'))
            s.pop_back();
        for (char& c : s)
            if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
        return s;
    };
    return norm(a) == norm(b);
}

enum class FirstRunRootSource { Explicit, Env, Recorded, Default };

struct FirstRunRoot {
    std::string root;
    FirstRunRootSource source;
    // True when a differing candidate was refused in favour of the
    // recorded pin (caller warns; pin is left untouched).
    bool kept_recorded = false;
};

inline FirstRunRoot resolve_first_run_root(
    const std::string& explicit_root, const std::string& env_root,
    const std::string& recorded_root, const std::string& default_root,
    bool force_root) {
    const std::string& candidate =
        !explicit_root.empty() ? explicit_root : env_root;
    const FirstRunRootSource candidate_source =
        !explicit_root.empty() ? FirstRunRootSource::Explicit
                               : FirstRunRootSource::Env;
    if (!candidate.empty()) {
        if (!recorded_root.empty() && !force_root &&
            !same_windows_root(candidate, recorded_root))
            return {recorded_root, FirstRunRootSource::Recorded, true};
        return {candidate, candidate_source, false};
    }
    if (!recorded_root.empty())
        return {recorded_root, FirstRunRootSource::Recorded, false};
    return {default_root, FirstRunRootSource::Default, false};
}

}  // namespace lsm::core
