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

}  // namespace lsm::core
