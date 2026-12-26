// Dock visibility follows the display mode: hidden (autohide with
// a day-long delay) in WindowMode so it stays out of rootless
// window crops, visible in Desktop mode. Regression: the trim's
// autohide was never undone, so the desktop had no Dock
// (2026-12-26).
#include "lsm/dock_visibility.hpp"
#include <iostream>
#include <string>
static int failures = 0;
#define CHECK(x) do { if (!(x)) { std::cerr << "FAIL " << __LINE__ << ": " #x "\n"; ++failures; } } while (0)
static bool has(const std::string& s, const std::string& needle) {
  return s.find(needle) != std::string::npos;
}
int main() {
  using namespace lsm::runtime;
  CHECK(dock_visibility_mode_valid("window"));
  CHECK(dock_visibility_mode_valid("desktop"));
  CHECK(!dock_visibility_mode_valid(""));
  CHECK(!dock_visibility_mode_valid("bogus"));
  // An invalid mode produces no script: refuse, never guess.
  CHECK(dock_visibility_guest_script("bogus").empty());
  CHECK(dock_visibility_guest_script("").empty());
  CHECK(dock_visibility_guest_script("desktop; rm -rf /").empty());

  const std::string desktop = dock_visibility_guest_script("desktop");
  const std::string window = dock_visibility_guest_script("window");
  for (const std::string* script : {&desktop, &window}) {
    // Marker records the mode for lsm-trim.sh, and the live
    // autohide value is checked too, so a stale marker cannot
    // leave the Dock in the wrong state.
    CHECK(has(*script, "marker=\"$HOME/.lsm-dock-mode\""));
    CHECK(has(*script, "cur=$(defaults read com.apple.dock autohide"));
    CHECK(has(*script, "dock-visibility already $mode"));
    CHECK(has(*script, "killall Dock"));
    CHECK(has(*script, "dock-visibility applied $mode"));
  }
  // Desktop: Dock visible, trim's day-long delay removed.
  CHECK(has(desktop, "mode='desktop'"));
  CHECK(has(desktop, "want=0"));
  CHECK(has(desktop, "defaults write com.apple.dock autohide -bool false"));
  CHECK(has(desktop, "defaults delete com.apple.dock autohide-delay"));
  CHECK(has(desktop, "defaults delete com.apple.dock autohide-time-modifier"));
  CHECK(!has(desktop, "86400"));
  // Window: Dock hidden out of rootless crops, as the trim sets.
  CHECK(has(window, "mode='window'"));
  CHECK(has(window, "want=1"));
  CHECK(has(window, "defaults write com.apple.dock autohide -bool true"));
  CHECK(has(window, "defaults write com.apple.dock autohide-delay -float 86400"));
  CHECK(has(window, "defaults write com.apple.dock autohide-time-modifier -float 0"));

  if (failures) {
    std::cerr << failures << " dock_visibility test failure(s)\n";
    return 1;
  }
  std::cout << "dock_visibility tests OK\n";
  return 0;
}
