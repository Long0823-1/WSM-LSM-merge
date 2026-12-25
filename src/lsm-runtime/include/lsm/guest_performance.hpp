#pragma once
// Per-VM guest visual-effects performance mode ("guest_performance":
// off / balanced / performance), portable and header-only so both
// daemons and the tests can use it without OS headers.
//
// On Linux the daemon sends the mode to the in-guest agent over the
// bridge (proto SetGuestPerformance 0x0128, 0=off, 1=balanced,
// 2=performance) and the agent applies it with CFPreferences
// (lsm_guest_agent.m lsm_apply_guest_performance). The Windows
// daemon does not run that bridge -- windows, input and launching go
// through the streamer's SSH/QMP path -- so Windows applies the same
// preference set over the streamer's shell session instead. The
// script below is guest-side `sh` (it runs inside macOS) and writes
// exactly the keys/values the agent writes, including deleting keys
// back to the macOS default and always writing the accessibility
// mirrors. A marker file in the guest home records the applied mode
// so re-applying an unchanged mode is a no-op (the agent dedups the
// same way in memory); only a real change restarts Dock/Finder.
#include <string>

namespace lsm::runtime {

// Proto value for a mode string, mirroring the Linux daemon's send
// mapping (performance=2, off=0, anything else=balanced=1).
inline int guest_performance_mode_value(const std::string& mode) {
    return mode == "performance" ? 2 : mode == "off" ? 0 : 1;
}

inline bool guest_performance_mode_valid(const std::string& mode) {
    return mode == "off" || mode == "balanced" || mode == "performance";
}

// Guest-side shell script applying `mode`. Empty for an invalid mode
// (callers must refuse rather than guess). Preference writes mirror
// lsm_apply_guest_performance in the guest agent:
//   balanced: window/Dock/Finder animations off
//   performance: balanced + scroll animation off, Dock autohide
//     delays zeroed, reduced transparency/motion
//   off: every key above deleted back to the macOS default, and the
//     accessibility mirrors written false (never just deleted, so a
//     previous performance apply cannot leave them solid).
inline std::string guest_performance_guest_script(const std::string& mode) {
    if (!guest_performance_mode_valid(mode)) return std::string();
    const bool balanced = mode != "off";
    const bool perf = mode == "performance";
    std::string s;
    s += "mode='" + mode + "'; ";
    s += "marker=\"$HOME/.lsm-guest-performance-mode\"; ";
    s += "if [ \"$(cat \"$marker\" 2>/dev/null)\" = \"$mode\" ]; then "
         "echo \"guest-performance already $mode\"; exit 0; fi; ";
    auto write_bool = [&](const char* domain, const char* key, bool value) {
        s += std::string("defaults write ") + domain + " " + key +
             (value ? " -bool true; " : " -bool false; ");
    };
    auto write_float = [&](const char* domain, const char* key,
                           const char* value) {
        s += std::string("defaults write ") + domain + " " + key +
             " -float " + value + "; ";
    };
    auto delete_key = [&](const char* domain, const char* key) {
        // Deleting a key that was never set is the desired end
        // state, not an error.
        s += std::string("defaults delete ") + domain + " " + key +
             " >/dev/null 2>&1; ";
    };
    // kCFPreferencesAnyApplication in the agent == -g (NSGlobalDomain).
    if (balanced) {
        write_bool("-g", "NSAutomaticWindowAnimationsEnabled", false);
        write_float("-g", "NSWindowResizeTime", "0.001");
    } else {
        delete_key("-g", "NSAutomaticWindowAnimationsEnabled");
        delete_key("-g", "NSWindowResizeTime");
    }
    if (perf) write_bool("-g", "NSScrollAnimationEnabled", false);
    else delete_key("-g", "NSScrollAnimationEnabled");
    if (balanced) {
        write_bool("com.apple.dock", "launchanim", false);
        write_bool("com.apple.dock", "magnification", false);
    } else {
        delete_key("com.apple.dock", "launchanim");
        delete_key("com.apple.dock", "magnification");
    }
    if (perf) {
        write_float("com.apple.dock", "autohide-delay", "0");
        write_float("com.apple.dock", "autohide-time-modifier", "0");
        write_float("com.apple.dock", "expose-animation-duration", "0.1");
    } else {
        delete_key("com.apple.dock", "autohide-delay");
        delete_key("com.apple.dock", "autohide-time-modifier");
        delete_key("com.apple.dock", "expose-animation-duration");
    }
    if (balanced) write_bool("com.apple.finder", "DisableAllAnimations", true);
    else delete_key("com.apple.finder", "DisableAllAnimations");
    // Both the com.apple.Accessibility mirror and
    // com.apple.universalaccess itself, always written (see agent).
    write_bool("com.apple.Accessibility", "ReduceTransparencyEnabled", perf);
    write_bool("com.apple.Accessibility", "ReduceMotionEnabled", perf);
    write_bool("com.apple.universalaccess", "reduceTransparency", perf);
    write_bool("com.apple.universalaccess", "reduceMotion", perf);
    s += "printf '%s\\n' \"$mode\" > \"$marker\"; ";
    // Dock/Finder read these at launch; restart them so the change is
    // live without a re-login. They relaunch automatically.
    s += "killall Dock Finder >/dev/null 2>&1; ";
    s += "echo \"guest-performance applied $mode\"";
    return s;
}

}  // namespace lsm::runtime
