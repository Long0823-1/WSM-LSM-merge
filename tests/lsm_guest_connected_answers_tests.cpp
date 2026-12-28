// Parity item 218: the daemon guest-connected
// answer on both OSes. Linux's signal is the
// started guest bridge; the Windows daemon never
// starts its bridge, so its live signal is the
// streamer watching the SSH window reporter --
// /api/windows, /api/stream/status and
// /api/guest-session/* read that instead of a
// permanently-false is_connected().
#include "lsm/guest_connected_answers.hpp"

#include <cassert>
#include <cstdio>

int main() {
    using namespace lsm::runtime;

    // Neither signal: not connected (Linux with
    // the bridge down; Windows before the reporter
    // connects).
    assert(!guest_connected_answer(false, false));
    // Linux contract: bridge alone connects.
    assert(guest_connected_answer(true, false));
    // Windows: streamer watching alone connects
    // (the bridge is never started there).
    assert(guest_connected_answer(false, true));
    assert(guest_connected_answer(true, true));

    // Named-VM gating: only the served VM can be
    // connected, whichever signal is up.
    assert(guest_connected_for_vm(true, true, false));
    assert(guest_connected_for_vm(true, false, true));
    assert(!guest_connected_for_vm(true, false, false));
    assert(!guest_connected_for_vm(false, true, true));
    assert(!guest_connected_for_vm(false, false, true));

    std::printf("all guest-connected answers tests passed\n");
    return 0;
}
