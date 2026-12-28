#include <cassert>
#include <iostream>

#include "lsm/window_host_sync.hpp"

using namespace lsm::runtime;

int main() {
    // Parity item 228: a streamed
    // window whose host-window
    // sync failed is retried on
    // the next window list. The
    // Windows streamer discarded
    // the create result, marked
    // the window created, and
    // only re-synced on a guest
    // geometry move, so a window
    // that never moved never
    // appeared. Linux retries via
    // the guest descriptor
    // heartbeat after a failed
    // create erases the entry.
    WindowHostSync sync;
    // A new window is due even
    // though nothing moved yet.
    assert(window_host_sync_due(sync, false));
    // A failed first sync (the
    // compositor not running yet,
    // a full message queue) does
    // not count as created and
    // does not start identity.
    assert(!window_host_sync_record(sync, false));
    assert(!sync.synced);
    assert(!sync.identity_started);
    // The next list retries it
    // without any move, for as
    // many lists as it takes.
    assert(window_host_sync_due(sync, false));
    assert(!window_host_sync_record(sync, false));
    assert(window_host_sync_due(sync, false));
    // The first sync that goes
    // through starts identity
    // exactly once.
    assert(window_host_sync_record(sync, true));
    assert(sync.synced);
    assert(sync.identity_started);
    // An unmoved, synced window
    // is left alone, as before.
    assert(!window_host_sync_due(sync, false));
    // A move is always due.
    assert(window_host_sync_due(sync, true));
    assert(!window_host_sync_record(sync, true));
    assert(sync.synced);
    // A failed move sync makes
    // the window due again on the
    // next list even if it does
    // not move further, and the
    // retry does not restart
    // identity.
    assert(window_host_sync_due(sync, true));
    assert(!window_host_sync_record(sync, false));
    assert(!sync.synced);
    assert(sync.identity_started);
    assert(window_host_sync_due(sync, false));
    assert(!window_host_sync_record(sync, true));
    assert(sync.synced);
    assert(!window_host_sync_due(sync, false));

    std::cout << "lsm_window_host_sync_tests ok\n";
    return 0;
}
