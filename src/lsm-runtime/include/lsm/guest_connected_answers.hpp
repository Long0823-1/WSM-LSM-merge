#pragma once
// Parity item 218: the daemon's guest-connected
// answer is the Linux contract -- /api/windows (and
// its alias) lists windows only while the guest is
// connected for the named VM, /api/stream/status
// answers guest_connected, /api/guest-session/status
// answers guest_bridge_connected, and
// /api/guest-session/verify treats a connected guest
// as a ready logged-in session. On Linux the signal
// is the guest bridge, which the daemon starts. The
// Windows daemon constructs its GuestBridge but
// never starts it (WindowMode pixels/input go over
// QMP and the window list over the streamer's SSH
// reporter), so every one of those answers read a
// permanently-false is_connected(): /api/windows
// was always empty (the Manager's running-apps set
// never populated), stream/status guest_connected
// was always false, and guest-session verify never
// took the connected shortcut. The Windows signal
// that a logged-in guest session is live is the
// streamer watching its SSH window reporter (the
// reporter only runs for the console user), which
// the Windows daemon already answers as
// guest_connected in vm/status, vm/settings and
// guest/permissions. The predicate lives here so
// both OSes pin it; Linux passes no streamer signal
// and is unchanged.
namespace lsm::runtime {

// Connected when either live guest signal is up:
// the guest bridge (Linux; Windows if it is ever
// started) or the Windows streamer's SSH window
// reporter watching a logged-in session.
inline bool guest_connected_answer(
    bool bridge_connected, bool streamer_watching) {
    return bridge_connected || streamer_watching;
}

// The named-VM form (the Linux bridge_for gating,
// verbatim): only the served VM can be connected;
// another VM's windows/session are never the
// served VM's.
inline bool guest_connected_for_vm(
    bool named_is_served, bool bridge_connected,
    bool streamer_watching) {
    return named_is_served &&
           guest_connected_answer(bridge_connected,
                                  streamer_watching);
}

}  // namespace lsm::runtime
