#pragma once
// `reims-ctl create` argument compatibility. Older reims-ctl took
// `--prev-lang <language>:0` to seed the installer language; the
// pinned Windows runtime build (reims-vgpu 3731afd9) dropped the
// option, so passing it unconditionally made every clean-Windows
// fresh install fail at Stage 2/10 (download) with clap's
// "unexpected argument '--prev-lang' found" before any download
// started (measured DESKTOP-AQUBLRL, 2026-12-28). Probe the
// installed binary's `create --help` and pass the flag only when
// it is still offered; the chosen locale is applied by offline
// provisioning either way, and Setup Assistant recognition covers
// both the localized and the default-language screens.
#include <string>

namespace lsm::runtime {

inline bool reims_create_supports_prev_lang(const std::string& create_help) {
    return create_help.find("--prev-lang") != std::string::npos;
}

// " --prev-lang <language>:0" when supported and a language was
// chosen, else empty. Leading space: callers splice it into a
// command string (Windows) or check emptiness before pushing the
// two argv entries (Linux).
inline std::string reims_create_prev_lang_arg(const std::string& create_help,
                                              const std::string& language) {
    if (language.empty() || !reims_create_supports_prev_lang(create_help))
        return std::string();
    return " --prev-lang " + language + ":0";
}

}  // namespace lsm::runtime
