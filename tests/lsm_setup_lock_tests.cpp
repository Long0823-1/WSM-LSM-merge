// Parity item 63: the Windows setup-running marker records its
// owner (daemon pid + process creation time + VM), so a marker
// left by a daemon that died mid-setup is stale and cleared
// instead of blocking every later start forever; a legacy
// ownerless marker is cleared at daemon start only when no other
// daemon is live.
#include "lsm/setup_lock.hpp"

#include <cassert>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>

int main() {
    using namespace lsm::runtime;

    assert(setup_lock_path("C:\\WSM") ==
           "C:\\WSM\\runtime\\config\\setup-running");
    assert(setup_lock_path("").empty());

    // Round trip: first line stays the historical "setup".
    const std::string content =
        setup_lock_content(4242, 133500000000000000ull, "Tahoe");
    assert(content.rfind("setup\n", 0) == 0);
    const SetupLockRecord rec = parse_setup_lock(content);
    assert(rec.pid == 4242);
    assert(rec.created == 133500000000000000ull);
    assert(rec.vm == "Tahoe");

    // Legacy marker: no owner recorded.
    const SetupLockRecord legacy = parse_setup_lock("setup\n");
    assert(legacy.pid == 0 && legacy.created == 0 && legacy.vm.empty());
    assert(parse_setup_lock("").pid == 0);

    // Garbage values never become an owner.
    assert(parse_setup_lock("setup\npid=abc\n").pid == 0);
    assert(parse_setup_lock("setup\npid=-1\n").pid == 0);
    assert(parse_setup_lock("setup\npid=0\n").pid == 0);
    assert(parse_setup_lock("setup\npid=99999999999999999999\n").pid == 0);
    assert(parse_setup_lock("setup\npid=12x\n").pid == 0);
    assert(parse_setup_lock("setup\r\npid=7\r\nvm=GoldenGate\r\n").pid == 7);
    assert(parse_setup_lock("setup\r\npid=7\r\nvm=GoldenGate\r\n").vm ==
           "GoldenGate");
    // Unknown keys are ignored, known ones still parse.
    const SetupLockRecord mixed =
        parse_setup_lock("setup\nnote=hi\npid=9\ncreated=55\n");
    assert(mixed.pid == 9 && mixed.created == 55);

    // Stale only when the named owner is provably gone: dead or
    // its pid recycled by a later process. Alive/unknown owners
    // and legacy markers are never stale on their own.
    assert(setup_lock_stale(rec, SetupLockOwner::Dead));
    assert(setup_lock_stale(rec, SetupLockOwner::Recycled));
    assert(!setup_lock_stale(rec, SetupLockOwner::Alive));
    assert(!setup_lock_stale(rec, SetupLockOwner::Unknown));
    assert(!setup_lock_stale(legacy, SetupLockOwner::Dead));
    assert(!setup_lock_stale(legacy, SetupLockOwner::Recycled));

    // Legacy markers clear at daemon start only with no other
    // live daemon to own them; owner markers never take this path.
    assert(setup_lock_legacy_clearable(legacy, false));
    assert(!setup_lock_legacy_clearable(legacy, true));
    assert(!setup_lock_legacy_clearable(rec, false));

#ifdef _WIN32
    // File behaviour in a scratch root. On Windows the written
    // marker names this process, so it is active and a sweep
    // leaves it; removing our own lock deletes it. A legacy
    // marker survives while another daemon is live and is
    // swept when none is.
    namespace fs = std::filesystem;
    const fs::path scratch =
        fs::temp_directory_path() / "lsm-setup-lock-tests";
    std::error_code ec;
    fs::remove_all(scratch, ec);
    const std::string root = scratch.string();
    assert(!setup_lock_active(root));
    assert(!clear_stale_setup_lock(root, false));

    assert(write_setup_lock(root, "Tahoe"));
    SetupLockRecord written;
    assert(read_setup_lock(root, written));
    assert(written.vm == "Tahoe");
    assert(written.pid != 0 && written.created != 0);
    assert(setup_lock_active(root));
    assert(!clear_stale_setup_lock(root, false));
    assert(fs::exists(setup_lock_path(root)));
    assert(remove_own_setup_lock(root));
    assert(!fs::exists(setup_lock_path(root)));

    fs::create_directories(fs::path(setup_lock_path(root)).parent_path());
    std::ofstream(setup_lock_path(root), std::ios::binary) << "setup\n";
    assert(setup_lock_active(root));  // legacy: not stale on its own
    assert(!clear_stale_setup_lock(root, true));   // other daemon live
    assert(fs::exists(setup_lock_path(root)));
    assert(clear_stale_setup_lock(root, false));   // none live: swept
    assert(!fs::exists(setup_lock_path(root)));
    assert(!setup_lock_active(root));

    fs::remove_all(scratch, ec);
#endif
    std::cout << "lsm_setup_lock_tests ok\n";
    return 0;
}
