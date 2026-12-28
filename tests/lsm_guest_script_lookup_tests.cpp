// Guest provisioning script lookup + Recovery screen wake rule,
// shared by both provisioners. The Windows provisioner used to
// read lsm-stage-installer.sh / lsm-offline-setup.sh only from
// <root>/src/lsm-guest/provision, which an installed payload
// (share/lsm/guest, no src tree) does not have, and its
// boot-recovery wait never woke a slept Recovery display; both
// broke a G83 fresh install on 2026-12-25. These tests pin the
// candidate order (same as Linux) and the wake predicate.
#include "lsm/guest_script_lookup.hpp"
#include "lsm/recovery_screen_wake.hpp"
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>
#include <vector>
static int failures = 0;
#define CHECK(x) do { if (!(x)) { std::cerr << "FAIL " << __LINE__ << ": " #x "\n"; ++failures; } } while (0)

namespace fs = std::filesystem;
using namespace lsm::runtime;

static std::string generic(const fs::path& p) { return p.generic_string(); }

static void touch(const fs::path& p) {
  std::error_code ec;
  fs::create_directories(p.parent_path(), ec);
  std::ofstream(p) << "#!/bin/sh\n";
}

int main() {
  // Env resolution: LSM name wins, WSM name is the fallback, an
  // empty LSM value does not mask a set WSM one.
  CHECK(guest_script_asset_dir("/a", "/b") == "/a");
  CHECK(guest_script_asset_dir("", "/b") == "/b");
  CHECK(guest_script_asset_dir("/a", "") == "/a");
  CHECK(guest_script_asset_dir("", "").empty());

  GuestScriptSearch s;
  s.asset_dir = "/assets";
  s.exe_dir = "/opt/wsm/bin";
  s.root = "/data/root";
  s.home = "/home/user";
  s.current_path = "/work/checkout";

  // Candidate order: env, installed share trees (lsm before the
  // wsm compat tree), home share, then source-checkout paths.
  auto cand = guest_script_candidates(s, "lsm-stage-installer.sh");
  std::vector<std::string> got;
  for (auto& c : cand) got.push_back(generic(c));
  const std::vector<std::string> want = {
      "/assets/guest/lsm-stage-installer.sh",
      "/opt/wsm/bin/share/lsm/guest/lsm-stage-installer.sh",
      "/opt/wsm/bin/share/wsm/guest/lsm-stage-installer.sh",
      "/opt/wsm/bin/../share/lsm/guest/lsm-stage-installer.sh",
      "/opt/wsm/bin/../share/wsm/guest/lsm-stage-installer.sh",
      "/data/root/share/lsm/guest/lsm-stage-installer.sh",
      "/data/root/share/wsm/guest/lsm-stage-installer.sh",
      "/home/user/.local/share/lsm/guest/lsm-stage-installer.sh",
      "/home/user/.local/share/wsm/guest/lsm-stage-installer.sh",
      "/data/root/src/lsm-guest/provision/lsm-stage-installer.sh",
      "/opt/wsm/bin/../../src/lsm-guest/provision/lsm-stage-installer.sh",
      // Ancestor walk (deduped against the explicit candidates):
      // /opt/wsm contributes only its src tree, /opt its share
      // trees (its src tree duplicates the ../../ candidate).
      "/opt/wsm/src/lsm-guest/provision/lsm-stage-installer.sh",
      "/opt/share/lsm/guest/lsm-stage-installer.sh",
      "/opt/share/wsm/guest/lsm-stage-installer.sh",
      "/work/checkout/src/lsm-guest/provision/lsm-stage-installer.sh",
  };
  CHECK(got == want);

  // Without env/home those candidates drop out, order otherwise same.
  GuestScriptSearch bare;
  bare.exe_dir = "/opt/wsm/bin";
  bare.root = "/data/root";
  bare.current_path = "/work/checkout";
  auto bare_cand = guest_script_candidates(bare, "lsm-offline-setup.sh");
  CHECK(bare_cand.size() == 12);
  CHECK(generic(bare_cand.front()) ==
        "/opt/wsm/bin/share/lsm/guest/lsm-offline-setup.sh");
  CHECK(generic(bare_cand.back()) ==
        "/work/checkout/src/lsm-guest/provision/lsm-offline-setup.sh");

  // Existence: first existing regular file wins; the installed
  // share/lsm/guest payload (the G83 layout, no src tree) is found
  // for both scripts, and a higher-priority candidate shadows it.
  std::error_code ec;
  fs::path tmp = fs::temp_directory_path(ec) / "lsm-guest-script-lookup-tests";
  fs::remove_all(tmp, ec);
  GuestScriptSearch t;
  t.exe_dir = tmp / "bin";
  t.root = tmp / "root";
  t.current_path = tmp / "cwd";
  CHECK(find_guest_script(t, "lsm-stage-installer.sh").empty());
  touch(t.root / "share" / "lsm" / "guest" / "lsm-stage-installer.sh");
  touch(t.root / "share" / "lsm" / "guest" / "lsm-offline-setup.sh");
  CHECK(generic(find_guest_script(t, "lsm-stage-installer.sh")) ==
        generic(fs::weakly_canonical(
            t.root / "share" / "lsm" / "guest" / "lsm-stage-installer.sh")));
  CHECK(!find_guest_script(t, "lsm-offline-setup.sh").empty());
  // Source-checkout copy does not shadow the installed payload.
  touch(t.root / "src" / "lsm-guest" / "provision" / "lsm-stage-installer.sh");
  CHECK(generic(find_guest_script(t, "lsm-stage-installer.sh"))
            .find("share/lsm/guest") != std::string::npos);
  // Env asset dir shadows everything.
  t.asset_dir = (tmp / "assets").string();
  touch(tmp / "assets" / "guest" / "lsm-stage-installer.sh");
  CHECK(generic(find_guest_script(t, "lsm-stage-installer.sh"))
            .find("assets/guest") != std::string::npos);
  // A directory with the script's name is not a script.
  fs::create_directories(tmp / "assets" / "guest" / "lsm-offline-setup.sh", ec);
  CHECK(generic(find_guest_script(t, "lsm-offline-setup.sh"))
            .find("share/lsm/guest") != std::string::npos);
  fs::remove_all(tmp, ec);

  // Guest agent scripts (parity item 55): same installed
  // share/lsm/guest candidates, but the source-checkout fallback
  // is src/lsm-guest/agent, not provision. The Windows
  // daemon/streamer/app installer read only
  // <root>/src/lsm-guest/agent, so an installed payload (no src
  // tree) could not copy lsm-install.sh into the guest and the
  // trim/shrink cleanup silently never ran.
  auto agent_cand = guest_agent_script_candidates(s, "lsm-install.sh");
  std::vector<std::string> agent_got;
  for (auto& c : agent_cand) agent_got.push_back(generic(c));
  const std::vector<std::string> agent_want = {
      "/assets/guest/lsm-install.sh",
      "/opt/wsm/bin/share/lsm/guest/lsm-install.sh",
      "/opt/wsm/bin/share/wsm/guest/lsm-install.sh",
      "/opt/wsm/bin/../share/lsm/guest/lsm-install.sh",
      "/opt/wsm/bin/../share/wsm/guest/lsm-install.sh",
      "/data/root/share/lsm/guest/lsm-install.sh",
      "/data/root/share/wsm/guest/lsm-install.sh",
      "/home/user/.local/share/lsm/guest/lsm-install.sh",
      "/home/user/.local/share/wsm/guest/lsm-install.sh",
      "/data/root/src/lsm-guest/agent/lsm-install.sh",
      "/opt/wsm/bin/../../src/lsm-guest/agent/lsm-install.sh",
      "/opt/wsm/src/lsm-guest/agent/lsm-install.sh",
      "/opt/share/lsm/guest/lsm-install.sh",
      "/opt/share/wsm/guest/lsm-install.sh",
      "/work/checkout/src/lsm-guest/agent/lsm-install.sh",
  };
  CHECK(agent_got == agent_want);

  GuestScriptSearch a;
  a.exe_dir = tmp / "bin";
  a.root = tmp / "root";
  a.current_path = tmp / "cwd";
  CHECK(find_guest_agent_script(a, "lsm-install.sh").empty());
  // Installed payload layout (share/lsm/guest beside bin, data
  // root elsewhere, no src tree) is found for all three scripts.
  for (const char* name : {"lsm-install.sh", "lsm-trim.sh",
                           "lsm-shrink.sh"})
    touch(tmp / "share" / "lsm" / "guest" / name);
  for (const char* name : {"lsm-install.sh", "lsm-trim.sh",
                           "lsm-shrink.sh"})
    CHECK(generic(find_guest_agent_script(a, name))
              .find("share/lsm/guest") != std::string::npos);
  // Source-checkout agent copy is the fallback and does not
  // shadow the installed payload; the provision tree is not
  // searched for agent scripts.
  touch(a.root / "src" / "lsm-guest" / "agent" / "lsm-install.sh");
  CHECK(generic(find_guest_agent_script(a, "lsm-install.sh"))
            .find("share/lsm/guest") != std::string::npos);
  touch(a.root / "src" / "lsm-guest" / "provision" / "lsm-trim.sh");
  fs::remove(tmp / "share" / "lsm" / "guest" / "lsm-trim.sh", ec);
  CHECK(find_guest_agent_script(a, "lsm-trim.sh").empty());
  touch(a.root / "src" / "lsm-guest" / "agent" / "lsm-trim.sh");
  CHECK(generic(find_guest_agent_script(a, "lsm-trim.sh"))
            .find("src/lsm-guest/agent") != std::string::npos);
  fs::remove_all(tmp, ec);

  // Dev-build layout (parity item 232; DESKTOP-AQUBLRL,
  // 2026-12-28): lsmd runs
  // from build/windows/bin/Release inside a checkout, the data
  // root is elsewhere with no share tree, and Stage 4/10 died
  // with "The installer preparation script is missing" because
  // no candidate reached the checkout scripts. The ancestor
  // walk must find provision and agent scripts there, while a
  // share tree beside the exe still shadows the checkout copy.
  {
    GuestScriptSearch d;
    fs::path checkout = tmp / "checkout";
    d.exe_dir = checkout / "build" / "windows" / "bin" / "Release";
    d.root = tmp / "AppData" / "Local" / "LSM";
    d.current_path = tmp / "elsewhere";
    CHECK(find_guest_script(d, "lsm-stage-installer.sh").empty());
    touch(checkout / "src" / "lsm-guest" / "provision" /
          "lsm-stage-installer.sh");
    touch(checkout / "src" / "lsm-guest" / "agent" / "lsm-install.sh");
    CHECK(generic(find_guest_script(d, "lsm-stage-installer.sh")) ==
          generic(fs::weakly_canonical(checkout / "src" / "lsm-guest" /
                                       "provision" /
                                       "lsm-stage-installer.sh")));
    CHECK(generic(find_guest_agent_script(d, "lsm-install.sh")) ==
          generic(fs::weakly_canonical(checkout / "src" / "lsm-guest" /
                                       "agent" / "lsm-install.sh")));
    touch(d.exe_dir / "share" / "lsm" / "guest" /
          "lsm-stage-installer.sh");
    CHECK(generic(find_guest_script(d, "lsm-stage-installer.sh"))
              .find("Release/share/lsm/guest") != std::string::npos);
    fs::remove_all(tmp, ec);
  }

  // Wake rule: dark screen wakes at the interval, lit screen and
  // failed dumps never do.
  CHECK(recovery_wake_due(0.0, 0, -60));        // resumed onto a slept display
  CHECK(recovery_wake_due(0.0, 30, 0));
  CHECK(!recovery_wake_due(0.0, 29, 0));        // too soon after last wake
  CHECK(recovery_wake_due(0.05, 60, 0));
  CHECK(!recovery_wake_due(0.051, 600, -60));   // Recovery UI is lit
  CHECK(!recovery_wake_due(0.5, 600, -60));
  CHECK(!recovery_wake_due(-1.0, 600, -60));    // screendump failed
  CHECK(recovery_wake_due(0.0, 60, 0, 60));     // 60 s interval form
  CHECK(!recovery_wake_due(0.0, 59, 0, 60));

  // The wake pointer command is the exact QMP JSON both
  // provisioners already sent (move only, no buttons).
  CHECK(recovery_wake_pointer_event_cmd() ==
        "{\"execute\":\"input-send-event\",\"arguments\":{\"events\":["
        "{\"type\":\"abs\",\"data\":{\"axis\":\"x\",\"value\":1000}},"
        "{\"type\":\"abs\",\"data\":{\"axis\":\"y\",\"value\":1000}}]}}");

  if (failures) {
    std::cerr << failures << " failure(s)\n";
    return 1;
  }
  std::cout << "all guest script lookup / wake tests passed\n";
  return 0;
}
