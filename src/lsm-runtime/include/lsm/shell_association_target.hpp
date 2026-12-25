#pragma once
#include <string>

namespace lsm::runtime {

// Parity item 57: the Windows Explorer double-click handler for
// .dmg/.pkg/.app is `lsmlaunch.exe --install "%1"` (the GUI
// launcher beside lsm.exe/lsmd.exe in the installed payload's bin
// folder, and in a build tree). The daemon registers exactly that
// sibling path. The CLI `lsm register-shell` instead registered
// `<data root>\build\native\bin\lsm.exe --install "%1"`: the data
// root of an installed PC has no build tree, and lsm.exe does not
// handle --install at all, so running the CLI overwrote the
// daemon's working associations with a handler that cannot run.
// Every Windows caller now derives the target the same way: the
// lsmlaunch.exe sibling of the running executable. Pure string
// arithmetic so both OSes' tests pin it; Linux behaviour (the XDG
// handler runs `lsm open`) is unchanged.
inline std::string shell_association_launcher_path(
    const std::string& exe_path) {
    if (exe_path.empty()) return {};
    const std::size_t sep = exe_path.find_last_of("\\/");
    if (sep == std::string::npos) return "lsmlaunch.exe";
    // Keep the caller's separator spelling (installed paths use
    // backslashes; a forward-slash exe path stays forward-slash).
    return exe_path.substr(0, sep + 1) + "lsmlaunch.exe";
}

} // namespace lsm::runtime
