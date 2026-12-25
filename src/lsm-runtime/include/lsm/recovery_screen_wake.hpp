#pragma once
#include <string>

namespace lsm::runtime {

// Recovery turns its display off after ~10 idle minutes. A wait
// loop that only watches for a lit screen then sees black forever
// and times out even though Recovery is up (G83 fresh install,
// 2026-12-25: resumed after the display had slept, lit fraction
// stayed 0.0 until a manual pointer move + Shift woke it). Every
// long screen wait therefore wakes a dark screen periodically the
// same way: move the pointer (no click), then Shift (types
// nothing). Shared so both provisioners use one rule and one QMP
// command; the predicate is what the tests pin.

// lit_fraction is the non-black fraction of the last screendump,
// or negative when the dump failed (no wake: nothing is known
// about the screen, and the dump failure is handled elsewhere).
// A lit screen (Recovery's dark UI is a few percent lit; a slept
// display is 0) never needs waking.
inline bool recovery_wake_due(double lit_fraction, int elapsed_s,
                              int last_wake_s, int interval_s = 30) {
    return lit_fraction >= 0.0 && lit_fraction <= 0.05 &&
           elapsed_s - last_wake_s >= interval_s;
}

// Pointer move to a corner-ish absolute position, no buttons.
// Send this, then a Shift key press (send_key_qcode("shift")):
// some Tahoe screens ignore Shift alone while asleep (issue #42).
inline std::string recovery_wake_pointer_event_cmd() {
    return "{\"execute\":\"input-send-event\",\"arguments\":{\"events\":["
           "{\"type\":\"abs\",\"data\":{\"axis\":\"x\",\"value\":1000}},"
           "{\"type\":\"abs\",\"data\":{\"axis\":\"y\",\"value\":1000}}]}}";
}

} // namespace lsm::runtime
