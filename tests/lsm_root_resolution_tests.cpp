// Parity item 53: installed Windows PowerShell entry points must
// resolve the data root in the daemon/CLI order (env, recorded
// root.txt, install-tree ancestor, %LOCALAPPDATA%\LSM) instead of
// env-or-default. These pin the shared arithmetic both OSes
// compile; the contract test pins the ps1 wiring.
#include "lsm/root_resolution.hpp"

#include <cassert>
#include <iostream>

int main() {
    using namespace lsm::core;

    // root.txt parsing: first line only, CRLF/space stripped.
    assert(parse_recorded_root("D:\\WSM data\r\n") == "D:\\WSM data");
    assert(parse_recorded_root("D:\\WSM\nsecond line\n") == "D:\\WSM");
    assert(parse_recorded_root("D:\\WSM   \r\n") == "D:\\WSM");
    assert(parse_recorded_root("") == "");
    assert(parse_recorded_root("\r\n") == "");
    assert(parse_recorded_root("   \n") == "");

    // Resolution order: env beats the recorded root, the recorded
    // root beats the install tree, the install tree beats the
    // compatibility default.
    assert(resolve_root_from("E:\\env", "D:\\recorded", "C:\\install",
                             "C:\\Users\\u\\AppData\\Local") == "E:\\env");
    assert(resolve_root_from("", "D:\\recorded", "C:\\install",
                             "C:\\Users\\u\\AppData\\Local") ==
           "D:\\recorded");
    assert(resolve_root_from("", "", "C:\\install",
                             "C:\\Users\\u\\AppData\\Local") ==
           "C:\\install");
    assert(resolve_root_from("", "", "", "C:\\Users\\u\\AppData\\Local") ==
           "C:\\Users\\u\\AppData\\Local\\LSM");
    assert(resolve_root_from("", "", "", "") == "C:\\LSM");

    // Parity item 54: first-run setup keeps an existing pin
    // against a differing candidate from either source (explicit
    // parameter or env) unless forced; the env used to win for
    // the setup run only while the pin still named the old root.
    {
        auto r = resolve_first_run_root("", "E:\\env", "D:\\pinned",
                                        "C:\\default", false);
        assert(r.root == "D:\\pinned" && r.kept_recorded &&
               r.source == FirstRunRootSource::Recorded);
        r = resolve_first_run_root("E:\\explicit", "", "D:\\pinned",
                                   "C:\\default", false);
        assert(r.root == "D:\\pinned" && r.kept_recorded);
        // Forced: the candidate wins (caller re-pins with backup).
        r = resolve_first_run_root("", "E:\\env", "D:\\pinned",
                                   "C:\\default", true);
        assert(r.root == "E:\\env" && !r.kept_recorded &&
               r.source == FirstRunRootSource::Env);
        // Explicit beats env; no pin means the candidate is used.
        r = resolve_first_run_root("E:\\explicit", "F:\\env", "",
                                   "C:\\default", false);
        assert(r.root == "E:\\explicit" &&
               r.source == FirstRunRootSource::Explicit);
        // Same root in another spelling is not a move.
        r = resolve_first_run_root("", "d:\\pinned\\", "D:\\Pinned",
                                   "C:\\default", false);
        assert(r.root == "d:\\pinned\\" && !r.kept_recorded);
        // No candidate: pin, then default.
        r = resolve_first_run_root("", "", "D:\\pinned", "C:\\default",
                                   false);
        assert(r.root == "D:\\pinned" &&
               r.source == FirstRunRootSource::Recorded);
        r = resolve_first_run_root("", "", "", "C:\\default", false);
        assert(r.root == "C:\\default" &&
               r.source == FirstRunRootSource::Default);
        assert(same_windows_root("C:\\", "c:\\"));
        assert(!same_windows_root("D:\\a", "D:\\b"));
    }

    std::cout << "root resolution tests passed\n";
    return 0;
}
