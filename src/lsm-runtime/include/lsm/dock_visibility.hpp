#pragma once
// Dock visibility follows the display mode. WindowMode crops each
// app window out of the runtime's screen on Windows, so the Dock
// must stay out of those pixels: autohide on with a day-long delay
// (lsm-trim.sh sets the same). Desktop mode shows the whole macOS
// screen, so the Dock must be visible there -- with the trim's
// autohide left in place the desktop came up with no Dock at all
// (measured 2026-12-26, TahoeFresh: Dock running, autohide=1,
// autohide-delay=86400). The Windows daemon applies this over the
// streamer's shell session, like guest_performance; the guest-side
// marker records the applied mode so lsm-trim.sh (which runs on
// every streamer connect) keeps a desktop Dock visible instead of
// re-hiding it, and so re-applying an unchanged mode restarts
// nothing. The script also checks the live autohide value, so a
// guest whose Dock was re-hidden by an older trim self-heals on
// the next apply instead of trusting a stale marker.
#include <string>

namespace lsm::runtime {

inline bool dock_visibility_mode_valid(const std::string& mode) {
    return mode == "window" || mode == "desktop";
}

// Guest-side shell script applying `mode`. Empty for an invalid
// mode (callers must refuse rather than guess).
inline std::string dock_visibility_guest_script(const std::string& mode) {
    if (!dock_visibility_mode_valid(mode)) return std::string();
    const bool desktop = mode == "desktop";
    std::string s;
    s += "mode='" + mode + "'; ";
    s += "marker=\"$HOME/.lsm-dock-mode\"; ";
    s += desktop ? "want=0; " : "want=1; ";
    s += "cur=$(defaults read com.apple.dock autohide 2>/dev/null); ";
    if (!desktop)
        s += "delay=$(defaults read com.apple.dock autohide-delay "
             "2>/dev/null); ";
    s += "if [ \"$(cat \"$marker\" 2>/dev/null)\" = \"$mode\" ] && "
         "[ \"$cur\" = \"$want\" ]";
    if (!desktop) s += " && [ \"$delay\" = \"86400\" ]";
    s += "; then echo \"dock-visibility already $mode\"; exit 0; fi; ";
    if (desktop) {
        s += "defaults write com.apple.dock autohide -bool false; ";
        s += "defaults delete com.apple.dock autohide-delay "
             ">/dev/null 2>&1; ";
        s += "defaults delete com.apple.dock autohide-time-modifier "
             ">/dev/null 2>&1; ";
    } else {
        s += "defaults write com.apple.dock autohide -bool true; ";
        s += "defaults write com.apple.dock autohide-delay "
             "-float 86400; ";
        s += "defaults write com.apple.dock autohide-time-modifier "
             "-float 0; ";
        s += "defaults write com.apple.dock no-bouncing -bool true; ";
    }
    s += "printf '%s\\n' \"$mode\" > \"$marker\"; ";
    // The Dock reads autohide at launch; restart it so the change
    // is live without a re-login. It relaunches automatically.
    s += "killall Dock >/dev/null 2>&1; ";
    s += "echo \"dock-visibility applied $mode\"";
    return s;
}

}  // namespace lsm::runtime
