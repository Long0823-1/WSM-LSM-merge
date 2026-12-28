#pragma once
// Parity item 228: a streamed
// window whose host-window sync
// failed is retried on the next
// window list instead of staying
// missing until it happens to
// move. On Linux the guest agent
// re-sends every window
// descriptor as a heartbeat
// (~every 2-4 s) and a failed
// create erases the compositor
// entry, so the next heartbeat
// creates the host window. The
// Windows streamer discarded
// the create_or_update_window
// result (compositor not
// running yet, no control
// window, or a full message
// queue), marked the window
// created anyway, and only
// re-synced it when its guest
// geometry moved -- a window
// that never moved never
// appeared on the Windows
// desktop, and its taskbar
// identity thread polled for a
// window that did not exist.
// The menu bar strip had the
// same hole through its
// changed-geometry gate. A sync
// is therefore due when the
// window moved or its last sync
// did not go through, and only
// a sync that went through
// counts as created; the
// identity thread starts on the
// first successful sync, not
// on a failed one, and is not
// restarted when a later move
// sync fails and is retried.

namespace lsm::runtime {

// Host-window sync state for one
// streamed guest window.
struct WindowHostSync {
    // The last create_or_update
    // request reached the
    // compositor.
    bool synced = false;
    // The taskbar identity
    // (AppUserModelID/icon) has
    // been started for this
    // window.
    bool identity_started = false;
};

// Whether this window list must
// (re-)sync the host window: it
// moved in the guest, or no sync
// has gone through yet / the
// last one failed. An unmoved,
// already-synced window is left
// alone, as before.
inline bool window_host_sync_due(
    const WindowHostSync& sync, bool moved) {
    return moved || !sync.synced;
}

// Record one sync attempt.
// Returns true only for the
// first successful sync, which
// is when the caller starts the
// taskbar identity thread. A
// failed attempt leaves the
// window unsynced so the next
// list retries it; a failed
// move sync of an already
// identified window retries
// without restarting identity.
inline bool window_host_sync_record(
    WindowHostSync& sync, bool posted) {
    if (!posted) {
        sync.synced = false;
        return false;
    }
    sync.synced = true;
    if (sync.identity_started) return false;
    sync.identity_started = true;
    return true;
}

}  // namespace lsm::runtime
