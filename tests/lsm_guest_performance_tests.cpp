// Per-VM guest_performance mode: proto mapping + the guest-side
// apply script the Windows daemon runs over SSH. The script must
// write exactly the preference set the in-guest agent applies for
// the Linux daemon's SetGuestPerformance frame
// (lsm_guest_agent.m lsm_apply_guest_performance).
#include "lsm/guest_performance.hpp"
#include <iostream>
#include <string>
static int failures = 0;
#define CHECK(x) do { if (!(x)) { std::cerr << "FAIL " << __LINE__ << ": " #x "\n"; ++failures; } } while (0)
static bool has(const std::string& s, const std::string& needle) {
  return s.find(needle) != std::string::npos;
}
int main() {
  using namespace lsm::runtime;
  // Proto values match the Linux daemon's send mapping.
  CHECK(guest_performance_mode_value("off") == 0);
  CHECK(guest_performance_mode_value("balanced") == 1);
  CHECK(guest_performance_mode_value("performance") == 2);
  CHECK(guest_performance_mode_value("bogus") == 1);
  CHECK(guest_performance_mode_valid("off"));
  CHECK(guest_performance_mode_valid("balanced"));
  CHECK(guest_performance_mode_valid("performance"));
  CHECK(!guest_performance_mode_valid(""));
  CHECK(!guest_performance_mode_valid("turbo"));
  // An invalid mode produces no script: refuse, never guess.
  CHECK(guest_performance_guest_script("turbo").empty());
  CHECK(guest_performance_guest_script("").empty());
  CHECK(guest_performance_guest_script("off; rm -rf /").empty());

  const std::string off = guest_performance_guest_script("off");
  const std::string balanced = guest_performance_guest_script("balanced");
  const std::string perf = guest_performance_guest_script("performance");
  for (const std::string* script : {&off, &balanced, &perf}) {
    // Idempotent: an unchanged mode exits before touching prefs or
    // restarting Dock/Finder (the agent dedups the same way).
    CHECK(has(*script, "marker=\"$HOME/.lsm-guest-performance-mode\""));
    CHECK(has(*script, "guest-performance already $mode"));
    CHECK(has(*script, "killall Dock Finder"));
    CHECK(has(*script, "guest-performance applied $mode"));
    // Accessibility mirrors are always written, never just deleted.
    CHECK(has(*script, "defaults write com.apple.Accessibility ReduceTransparencyEnabled -bool"));
    CHECK(has(*script, "defaults write com.apple.Accessibility ReduceMotionEnabled -bool"));
    CHECK(has(*script, "defaults write com.apple.universalaccess reduceTransparency -bool"));
    CHECK(has(*script, "defaults write com.apple.universalaccess reduceMotion -bool"));
  }
  CHECK(has(off, "mode='off'"));
  CHECK(has(balanced, "mode='balanced'"));
  CHECK(has(perf, "mode='performance'"));

  // Balanced: window/Dock/Finder animations off, stock transparency.
  CHECK(has(balanced, "defaults write -g NSAutomaticWindowAnimationsEnabled -bool false"));
  CHECK(has(balanced, "defaults write -g NSWindowResizeTime -float 0.001"));
  CHECK(has(balanced, "defaults delete -g NSScrollAnimationEnabled"));
  CHECK(has(balanced, "defaults write com.apple.dock launchanim -bool false"));
  CHECK(has(balanced, "defaults write com.apple.dock magnification -bool false"));
  CHECK(has(balanced, "defaults delete com.apple.dock autohide-delay"));
  CHECK(has(balanced, "defaults delete com.apple.dock expose-animation-duration"));
  CHECK(has(balanced, "defaults write com.apple.finder DisableAllAnimations -bool true"));
  CHECK(has(balanced, "defaults write com.apple.universalaccess reduceTransparency -bool false"));
  CHECK(!has(balanced, "reduceTransparency -bool true"));

  // Performance: balanced plus scroll/autohide/reduced transparency.
  CHECK(has(perf, "defaults write -g NSAutomaticWindowAnimationsEnabled -bool false"));
  CHECK(has(perf, "defaults write -g NSScrollAnimationEnabled -bool false"));
  CHECK(has(perf, "defaults write com.apple.dock autohide-delay -float 0"));
  CHECK(has(perf, "defaults write com.apple.dock autohide-time-modifier -float 0"));
  CHECK(has(perf, "defaults write com.apple.dock expose-animation-duration -float 0.1"));
  CHECK(has(perf, "defaults write com.apple.finder DisableAllAnimations -bool true"));
  CHECK(has(perf, "defaults write com.apple.Accessibility ReduceTransparencyEnabled -bool true"));
  CHECK(has(perf, "defaults write com.apple.universalaccess reduceTransparency -bool true"));
  CHECK(has(perf, "defaults write com.apple.universalaccess reduceMotion -bool true"));

  // Off: every trimmed key deleted back to the macOS default.
  CHECK(has(off, "defaults delete -g NSAutomaticWindowAnimationsEnabled"));
  CHECK(has(off, "defaults delete -g NSWindowResizeTime"));
  CHECK(has(off, "defaults delete -g NSScrollAnimationEnabled"));
  CHECK(has(off, "defaults delete com.apple.dock launchanim"));
  CHECK(has(off, "defaults delete com.apple.dock magnification"));
  CHECK(has(off, "defaults delete com.apple.dock autohide-delay"));
  CHECK(has(off, "defaults delete com.apple.finder DisableAllAnimations"));
  CHECK(has(off, "defaults write com.apple.universalaccess reduceTransparency -bool false"));
  CHECK(!has(off, "-bool true"));

  if (failures) {
    std::cerr << failures << " guest_performance test failure(s)\n";
    return 1;
  }
  std::cout << "guest_performance tests OK\n";
  return 0;
}
