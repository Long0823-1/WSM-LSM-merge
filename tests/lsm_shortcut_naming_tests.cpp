// Per-VM Windows shortcut identity (parity item 20): the same app
// in two VMs gets two .lnk files, each launching its own VM via
// lsmlaunch --vm; the legacy no-VM form is byte-identical to the
// pre-per-VM shortcuts already on users' desktops.
#include "lsm/shortcut_naming.hpp"
#include <iostream>
static int failures = 0;
#define CHECK(x) do { if (!(x)) { std::cerr << "FAIL " << __LINE__ << ": " #x "\n"; ++failures; } } while (0)

int main() {
  using namespace lsm::runtime;

  // Legacy form unchanged.
  CHECK(shortcut_file_name("Safari", "", 0) == "Safari.lnk");
  CHECK(shortcut_file_name("Safari", "", 1) == "Safari (macOS).lnk");
  CHECK(shortcut_file_name("Safari", "", 2) == "Safari (macOS 2).lnk");
  CHECK(shortcut_launcher_args("com.apple.Safari", "") ==
        "\"com.apple.Safari\"");
  CHECK(shortcut_aumid("com.apple.Safari", "") == "LSM.App.com.apple.Safari");

  // Per-VM form: distinct file, args and taskbar identity per VM.
  CHECK(shortcut_file_name("Safari", "Tahoe", 0) == "Safari (Tahoe).lnk");
  CHECK(shortcut_file_name("Safari", "GoldenGate", 0) ==
        "Safari (GoldenGate).lnk");
  CHECK(shortcut_file_name("Safari", "Tahoe", 1) ==
        "Safari (Tahoe) (macOS).lnk");
  CHECK(shortcut_launcher_args("com.apple.Safari", "Tahoe") ==
        "\"--vm\" \"Tahoe\" \"com.apple.Safari\"");
  CHECK(shortcut_aumid("com.apple.Safari", "Tahoe") ==
        "LSM.App.Tahoe.com.apple.Safari");
  CHECK(shortcut_aumid("com.apple.Safari", "Tahoe") !=
        shortcut_aumid("com.apple.Safari", "GoldenGate"));

  // Windows-forbidden characters in app/VM names are neutralised.
  CHECK(shortcut_file_name("Foo: Bar/Baz", "VM<1>", 0) ==
        "Foo  Bar Baz (VM 1).lnk");
  CHECK(shortcut_file_name("", "", 0) == "Mac app.lnk");
  CHECK(shortcut_file_name("...", "", 0) == "Mac app.lnk");
  CHECK(shortcut_launcher_args("a\"b", "v\"m") == "\"--vm\" \"vm\" \"ab\"");
  CHECK(shortcut_aumid("com.example.App", "my vm") ==
        "LSM.App.my-vm.com.example.App");

  // Launcher argument parsing round-trips both forms, rejects junk.
  auto legacy = shortcut_parse_launch_args({"com.apple.Safari"});
  CHECK(legacy.valid && legacy.vm_name.empty() &&
        legacy.bundle_id == "com.apple.Safari");
  auto per_vm = shortcut_parse_launch_args(
      {"--vm", "Tahoe", "com.apple.Safari"});
  CHECK(per_vm.valid && per_vm.vm_name == "Tahoe" &&
        per_vm.bundle_id == "com.apple.Safari");
  CHECK(!shortcut_parse_launch_args({}).valid);
  CHECK(!shortcut_parse_launch_args({"--vm"}).valid);
  CHECK(!shortcut_parse_launch_args({"--vm", "Tahoe"}).valid);
  CHECK(!shortcut_parse_launch_args({"--vm", "", "com.apple.Safari"}).valid);
  CHECK(!shortcut_parse_launch_args({"a", "b"}).valid);

  // Manager desktop shortcut (parity item 23): the installer's
  // "WSM" name, numbered from 2 past a foreign file, like Linux.
  CHECK(manager_shortcut_file_name(0) == "WSM.lnk");
  CHECK(manager_shortcut_file_name(1) == "WSM (2).lnk");
  CHECK(manager_shortcut_file_name(2) == "WSM (3).lnk");
  CHECK(manager_shortcut_description() ==
        "WSM (Windows Subsystem for macOS) Manager");

  if (failures) { std::cerr << failures << " failures\n"; return 1; }
  std::cout << "shortcut naming tests OK\n";
  return 0;
}
