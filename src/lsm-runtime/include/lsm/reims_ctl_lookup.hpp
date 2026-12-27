#pragma once
#include <filesystem>
#include <string>
#include <vector>

namespace lsm::runtime {

// Parity item 202: where the CLI looks for reims-ctl.
// The Linux CLI searches, in order, the root's
// cache/cargo/bin, runtime/reims-ctl/bin and bin, then
// $HOME/.cargo/bin and $HOME/.local/bin, and finally
// falls back to the bare name so execvp searches PATH --
// so a reims-ctl installed by cargo or by hand outside
// the LSM root is still found. The Windows CLI searched
// only the three root locations (with bin before
// runtime/reims-ctl/bin, the reverse of Linux), so
// `lsm runtime ...` -- and the offline `lsm vm delete`
// stop that shares the passthrough -- failed with
// "reims-ctl.exe not found under <root>" on a machine
// whose reims-ctl lives in %USERPROFILE%\.cargo\bin or
// on PATH, exactly where a cargo install puts it. The
// candidate list below is the Linux search verbatim
// (exe_name carries the .exe on Windows); the Linux CLI
// keeps its bare-name PATH fallback, the Windows CLI
// walks PATH itself with the same empty-entry rule the
// Linux provisioner's find_in_path uses (an empty entry
// is the current directory), additionally tolerating
// the quoted entries Windows PATH values may carry.
inline std::vector<std::filesystem::path> reims_ctl_candidates(
    const std::string& root, const std::string& home,
    const std::string& exe_name) {
    namespace fs = std::filesystem;
    std::vector<fs::path> cand = {
        fs::path(root) / "cache" / "cargo" / "bin" / exe_name,
        fs::path(root) / "runtime" / "reims-ctl" / "bin" / exe_name,
        fs::path(root) / "bin" / exe_name};
    if (!home.empty()) {
        cand.push_back(fs::path(home) / ".cargo" / "bin" / exe_name);
        cand.push_back(fs::path(home) / ".local" / "bin" / exe_name);
    }
    return cand;
}

inline std::vector<std::filesystem::path> reims_ctl_path_candidates(
    const std::string& path_env, const std::string& exe_name,
    char separator) {
    namespace fs = std::filesystem;
    std::vector<fs::path> cand;
    size_t s = 0;
    while (s <= path_env.size()) {
        const size_t e = path_env.find(separator, s);
        std::string d = path_env.substr(
            s, e == std::string::npos ? std::string::npos : e - s);
        if (d.size() >= 2 && d.front() == '"' && d.back() == '"')
            d = d.substr(1, d.size() - 2);
        if (d.empty()) d = ".";
        cand.push_back(fs::path(d) / exe_name);
        if (e == std::string::npos) break;
        s = e + 1;
    }
    return cand;
}

// First candidate the caller's existence test accepts
// (X_OK on Linux, a regular file on Windows), or "".
template <typename Exists>
inline std::string find_reims_ctl_in(
    const std::vector<std::filesystem::path>& candidates,
    Exists exists) {
    for (const auto& c : candidates)
        if (exists(c)) return c.string();
    return {};
}

// The Windows not-found refusal, naming every place the
// search now covers; the WSM Setup remedy is unchanged.
inline std::string reims_ctl_not_found_error(
    const std::string& root) {
    return "Error: reims-ctl.exe not found under " + root +
           ", in your home folder, or on PATH; run WSM Setup "
           "(environment setup) first.\n";
}

}  // namespace lsm::runtime
