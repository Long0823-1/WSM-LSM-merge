#pragma once
#include "lsm/protocol.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <unordered_map>
#include <vector>

namespace lsm::compositor {

// Parity item 289: on Windows a guest window's
// host window is created asynchronously on the
// compositor pump thread, after
// create_or_update_window has already reported
// the create queued (item 287 names a failed
// queue post). A failed CreateWindowExW on the
// pump was discarded (`if (!hwnd) return;`), so
// the window stayed missing with nothing logged
// while the bridge heartbeat / streamer sync
// kept retrying it, and the streamer's host-sync
// record (item 228) read the queued create as
// synced. The pump now retries the creation
// once and names a still-failed creation once
// per window (no title: it may hold a document
// name) in the log the daemon points it at;
// success, destroy and pump exit reset the
// naming. Linux creates synchronously and
// reports failure to the caller, which already
// names it (item 287), so it needs no log path.
// Success behaviour is unchanged.
inline std::string compositor_window_create_warning(
    bool created, bool already_warned) {
    if (created || already_warned) return {};
    return "Couldn't create a macOS runtime window "
           "on this PC; it may stay missing while "
           "creating it is retried.";
}

// Parity item 290: on Windows a created host
// window whose swapchain / DirectComposition
// wiring failed (ensure_swapchain) stayed blank
// forever with nothing logged: the create-time
// result was discarded and every later present
// failed the same way, also discarded by the
// bridge. The failure is now named once per
// window in the same log (no title, which may
// hold a document name); a later success (the
// next present retries) or destroy resets the
// naming. Linux presents through its own
// compositor surface and needs no such log.
// Success behaviour is unchanged.
inline std::string compositor_swapchain_warning(
    bool ready, bool already_warned) {
    if (ready || already_warned) return {};
    return "Couldn't prepare a macOS runtime "
           "window for display on this PC; it may "
           "stay blank while preparing it is "
           "retried.";
}

// Parity item 291: after ensure_swapchain
// succeeds, a Windows present could still fail
// at GetBuffer / Present1 / Present (device
// lost, driver reset) and every caller discarded
// it -- the bridge as best-effort (item 287:
// the create may still be queued, which is the
// window-not-found case and stays silent) and
// the streamer by skipping the frame -- so a
// window stayed blank or stale forever with
// nothing logged while the next frame retried
// the same failing present. The compositor now
// names that stage once per window in the same
// log as items 289/290 (no title, which may
// hold a document name); a later successful
// present or destroy resets the naming. Linux
// presents through its own surface, where
// stale-geometry and buffer-busy drops are
// already counted (and banded present drops
// logged), so it needs no such log. Success
// behaviour is unchanged.
inline std::string compositor_present_warning(
    bool presented, bool already_warned) {
    if (presented || already_warned) return {};
    return "Couldn't show a macOS runtime "
           "window's contents on this PC; it may "
           "stay blank or stale while showing "
           "them is retried.";
}

// Parity item 301: a Windows host window's
// Move/Resize window-action args were taken
// from WM_MOVE/WM_SIZE, which report the
// *client* area, while the host window is
// placed by its window rectangle
// (display_rect: tracked bounds x UI scale).
// For a popup (streamer) window the two
// coincide, but a bridge app window carries a
// Windows frame (guest style 0x7 has no popup
// bit), so every programmatic sync echoed a
// Move offset by the frame and a Resize short
// by the frame to the guest; the guest moved
// and shrank, the descriptor heartbeat synced
// the host window to the new bounds, and the
// echo repeated -- the window crept
// down-right and shrank by the frame each
// round. Args are now the window rectangle in
// runtime points, and a geometry that still
// matches the tracked bounds (within the same
// 2-point tolerance the Linux X11 sync uses)
// is not sent at all, so a sync echo --
// including one the guest would clamp, e.g. a
// window partly off the guest display --
// cannot move the guest window. A user drag
// past the tolerance still sends, as on
// Linux; fullscreen/minimized sizes are host
// states, not guest geometry, and are not
// sent. Success behaviour is otherwise
// unchanged.
inline int32_t window_geometry_points(
    int32_t host_px, double scale) {
    if (!(scale > 0)) return host_px;
    return static_cast<int32_t>(
        std::lround(host_px / scale));
}

inline bool window_geometry_action_due(
    int32_t tracked_a, int32_t tracked_b,
    int32_t proposed_a, int32_t proposed_b) {
    auto differs = [](int32_t tracked,
                      int32_t proposed) {
        int64_t d = static_cast<int64_t>(proposed) -
                    static_cast<int64_t>(tracked);
        return d > 2 || d < -2;
    };
    return differs(tracked_a, proposed_a) ||
           differs(tracked_b, proposed_b);
}

// Parity item 302: horizontal scrolling never
// reached the guest on Windows -- the compositor
// handled only WM_MOUSEWHEEL, so a tilt wheel /
// horizontal wheel / precision-touchpad sideways
// scroll was discarded, and the streamer dropped
// delta_x even when an event carried it (Linux
// Wayland already reports it, the protocol and
// the guest agent already carry it, and the
// bridge already forwards it). WM_MOUSEHWHEEL is
// positive to the right; the shared delta_x sign
// is the Linux one (a rightward scroll is
// negative, matching the guest agent's CGEvent
// axis 2, where negative scrolls right), so the
// Windows delta is negated. The streamer now
// queues QMP wheel-left/wheel-right with its own
// fractional remainder, X11 buttons 6/7 report
// the same delta_x instead of falling through as
// button 6/7 presses (which the guest read as a
// centre-button click), and an X11 wheel-button
// release (4-7) is swallowed instead of likewise
// becoming a spurious button release. Success
// behaviour is otherwise unchanged.
inline float horizontal_wheel_delta_x(
    int32_t wheel_delta, int32_t wheel_unit) {
    if (wheel_unit <= 0) return 0.0f;
    return -static_cast<float>(wheel_delta) /
           static_cast<float>(wheel_unit);
}

// Parity item 313: the mouse side buttons
// (back/forward) never reached the guest as
// themselves, although the protocol already
// defines them (button 3 = x1, 4 = x2). The
// Windows compositor handled no
// WM_XBUTTON* message, so they fell to
// DefWindowProc; the streamer dropped every
// button above 2; Linux Wayland mapped an
// unlisted evdev code (BTN_SIDE 0x113 /
// BTN_EXTRA 0x114) to button 0, so pressing
// back acted as a left click in the guest;
// and X11 forwarded buttons 8/9 raw (click
// count read as middle), which the streamer
// dropped and the guest agent read as a
// centre-button click. The host-code ->
// protocol-button table now lives once here
// (-1 = not a guest button: drop it instead
// of guessing left/middle), Windows reports
// WM_XBUTTONDOWN/UP/DBLCLK, and the streamer
// queues the QMP side/extra buttons (held-
// button release included). Buttons 0-2 keep
// their exact values on every path. Still a
// feature gap: bridge windows forward 3/4 to
// the guest agent, which posts every button
// above 1 as other/centre until the next
// agent release teaches it button numbers
// 3/4. Success behaviour and bytes are
// otherwise unchanged.
inline int32_t mouse_button_from_evdev_code(
    uint32_t code) {
    switch (code) {
        case 0x110: return 0;  // BTN_LEFT
        case 0x111: return 1;  // BTN_RIGHT
        case 0x112: return 2;  // BTN_MIDDLE
        case 0x113: return 3;  // BTN_SIDE (back)
        case 0x114: return 4;  // BTN_EXTRA (forward)
        default: return -1;
    }
}

inline int32_t mouse_button_from_x11_button(
    uint32_t button) {
    switch (button) {
        case 1: return 0;
        case 3: return 1;
        case 2: return 2;
        case 8: return 3;  // back
        case 9: return 4;  // forward
        default: return -1;  // 4-7 are wheel
    }
}

inline int32_t mouse_button_from_windows_xbutton(
    uint32_t xbutton) {
    switch (xbutton) {
        case 1: return 3;  // XBUTTON1 (back)
        case 2: return 4;  // XBUTTON2 (forward)
        default: return -1;
    }
}

inline const char* qmp_mouse_button_name(
    int32_t button) {
    switch (button) {
        case 0: return "left";
        case 1: return "right";
        case 2: return "middle";
        case 3: return "side";
        case 4: return "extra";
        default: return "";
    }
}

// Parity item 317: bridge windows forward
// protocol buttons 3/4 to the guest agent,
// which posted every button above 1 as
// other/centre, so back/forward acted as a
// centre click inside macOS (item 313's
// remaining gap). CGMouseButton numbers
// match the protocol for every defined
// button (0 left, 1 right, 2 centre, 3/4
// the side buttons, posted as
// kCGEventOtherMouseDown/Up with that
// button number); an undefined button is
// dropped instead of guessed as centre,
// like the host tables above. The agent
// (Objective-C, no shared C++ header)
// carries the same table; this is the
// tested copy. Buttons 0-2 keep their
// exact values and event types.
inline int32_t guest_cg_mouse_button(
    int32_t button) {
    switch (button) {
        case 0: return 0;  // kCGMouseButtonLeft
        case 1: return 1;  // kCGMouseButtonRight
        case 2: return 2;  // kCGMouseButtonCenter
        case 3: return 3;  // side (back)
        case 4: return 4;  // side (forward)
        default: return -1;
    }
}

// Parity item 318: side buttons pressed
// over a bridge window's caption still
// never reached the guest. The caption
// hit-test (HTCAPTION) makes Windows post
// WM_NCXBUTTONDOWN/UP/DBLCLK instead of
// the client-area WM_XBUTTON* item 313
// taught the compositor, and only the
// non-client right/middle messages were
// handled, so back/forward on the title
// bar fell to DefWindowProc while the
// same press a few pixels lower (client
// area) reached the guest as button 3/4.
// The non-client message -> protocol
// button / pressed / clicks decision now
// lives once here (message numbers are
// the Win32 WM_NC*BUTTON* values; the X
// button id is the high word of wParam,
// GET_XBUTTON_WPARAM, read through the
// item 313 table). Button -1 = not a
// guest button (an undefined X id, or a
// message that is not a non-client
// button): drop it. Right/middle keep
// their exact previous values.
struct WindowsNonclientMouseButton {
    int32_t button;
    bool pressed;
    int32_t clicks;
};

inline WindowsNonclientMouseButton
windows_nonclient_mouse_button(
    uint32_t message, uint32_t xbutton) {
    switch (message) {
        case 0x00A4:  // WM_NCRBUTTONDOWN
            return {1, true, 1};
        case 0x00A5:  // WM_NCRBUTTONUP
            return {1, false, 1};
        case 0x00A6:  // WM_NCRBUTTONDBLCLK
            return {1, true, 2};
        case 0x00A7:  // WM_NCMBUTTONDOWN
            return {2, true, 1};
        case 0x00A8:  // WM_NCMBUTTONUP
            return {2, false, 1};
        case 0x00A9:  // WM_NCMBUTTONDBLCLK
            return {2, true, 2};
        case 0x00AB:  // WM_NCXBUTTONDOWN
            return {mouse_button_from_windows_xbutton(
                        xbutton),
                    true, 1};
        case 0x00AC:  // WM_NCXBUTTONUP
            return {mouse_button_from_windows_xbutton(
                        xbutton),
                    false, 1};
        case 0x00AD:  // WM_NCXBUTTONDBLCLK
            return {mouse_button_from_windows_xbutton(
                        xbutton),
                    true, 2};
        default:
            return {-1, false, 1};
    }
}

// Parity item 303: a framed (non-popup) bridge
// window on Windows was placed by its window
// rectangle at tracked bounds x UI scale, so
// its client area -- where the frame is drawn
// at bounds x scale, top-left aligned -- was
// smaller than the frame by the Windows frame
// (caption + sizing borders) and the right and
// bottom strips of the guest window were
// clipped away and unreachable by the pointer.
// Linux X11 sizes the client to the bounds and
// the window manager's frame sits outside it.
// The host window rectangle is now the client
// rectangle (bounds x scale, guest origin at
// the client origin) expanded by the measured
// frame insets, and Move/Resize / resize-drag
// geometry is read back from the client
// rectangle, so item 301's echo suppression
// still compares like with like. Popup
// (streamer) windows have no frame, so their
// insets are zero and nothing changes for
// them. Success behaviour is otherwise
// unchanged.
struct WindowFrameInsets {
    int32_t left = 0;
    int32_t top = 0;
    int32_t right = 0;
    int32_t bottom = 0;
};

struct WindowHostRect {
    int32_t left = 0;
    int32_t top = 0;
    int32_t right = 0;
    int32_t bottom = 0;
};

inline int32_t frame_inset_clamped(int32_t v) {
    return v > 0 ? v : 0;
}

inline WindowFrameInsets frame_insets_from_rects(
    WindowHostRect window, WindowHostRect client) {
    return {frame_inset_clamped(client.left - window.left),
            frame_inset_clamped(client.top - window.top),
            frame_inset_clamped(window.right - client.right),
            frame_inset_clamped(window.bottom - client.bottom)};
}

inline WindowHostRect window_rect_for_client(
    WindowHostRect client, WindowFrameInsets insets) {
    return {client.left - frame_inset_clamped(insets.left),
            client.top - frame_inset_clamped(insets.top),
            client.right + frame_inset_clamped(insets.right),
            client.bottom + frame_inset_clamped(insets.bottom)};
}

inline WindowHostRect client_rect_for_window(
    WindowHostRect window, WindowFrameInsets insets) {
    WindowHostRect client{
        window.left + frame_inset_clamped(insets.left),
        window.top + frame_inset_clamped(insets.top),
        window.right - frame_inset_clamped(insets.right),
        window.bottom - frame_inset_clamped(insets.bottom)};
    if (client.right < client.left) client.right = client.left;
    if (client.bottom < client.top) client.bottom = client.top;
    return client;
}

// Parity item 304: the Windows caption
// hit-test (hit_caption) receives the pointer
// in guest (runtime) points -- map_point has
// already divided the client pixels by the UI
// scale -- but it sampled the retained frame
// as if those points were frame pixels. The
// frame is bounds x frame density (sx =
// framebuffer width / guest screen width), so
// at any density other than 1 the smoothness /
// title sampling read the wrong place (the
// top-left 1/sx of the title bar), and the
// detected yellow/green button centres were
// stored in frame pixels and compared against
// guest points, so at density 2 they sat twice
// as far out as the pointer could ever report
// and minimize / host-fullscreen clicks on the
// traffic lights never hit. Linux divides by
// its zoom before the same test. The centres
// are now stored in guest points (like their
// defaults), the detection scan region and
// pixel-count threshold scale with the
// density, and the sampling converts the
// guest point to frame pixels and steps by
// the density so the sampled neighbourhood
// covers the same guest-point extent. At
// density 1 every value is identical to
// before. Success behaviour is otherwise
// unchanged.
struct CaptionPoint {
    int32_t x = -1;
    int32_t y = -1;
};

inline int32_t caption_scaled_coord(
    int32_t value, int32_t from_dim,
    int32_t to_dim) {
    if (from_dim <= 0 || to_dim <= 0) return -1;
    int64_t scaled =
        static_cast<int64_t>(value) * to_dim / from_dim;
    if (scaled < 0) scaled = 0;
    if (scaled > to_dim - 1) scaled = to_dim - 1;
    return static_cast<int32_t>(scaled);
}

// Guest point -> retained-frame pixel.
inline CaptionPoint caption_frame_point(
    int32_t guest_x, int32_t guest_y,
    int32_t guest_w, int32_t guest_h,
    int32_t frame_w, int32_t frame_h) {
    return {caption_scaled_coord(guest_x, guest_w, frame_w),
            caption_scaled_coord(guest_y, guest_h, frame_h)};
}

// Retained-frame pixel -> guest point (the
// detected traffic-light centres).
inline CaptionPoint caption_guest_point(
    int32_t frame_x, int32_t frame_y,
    int32_t guest_w, int32_t guest_h,
    int32_t frame_w, int32_t frame_h) {
    return {caption_scaled_coord(frame_x, frame_w, guest_w),
            caption_scaled_coord(frame_y, frame_h, guest_h)};
}

// A guest-point extent (the detection scan
// region) in frame pixels at this density,
// rounded up so the region never shrinks
// below the point extent it must cover.
inline int32_t caption_scan_extent(
    int32_t points, double density) {
    if (points <= 0) return 0;
    if (!(density > 0)) return points;
    return static_cast<int32_t>(
        std::ceil(points * density));
}

// Frame-pixel step covering one guest point,
// for the smoothness neighbourhood.
inline int32_t caption_sample_step(
    int32_t guest_dim, int32_t frame_dim) {
    if (guest_dim <= 0 || frame_dim <= 0) return 1;
    int32_t step = static_cast<int32_t>(std::lround(
        static_cast<double>(frame_dim) / guest_dim));
    return step > 0 ? step : 1;
}

// Parity item 304 (continued): a maximized
// host window is a host state like the
// fullscreen / minimized ones item 301
// already excludes, but WM_SIZE with
// SIZE_MAXIMIZED still sent the work-area
// size to the guest as a Resize (and the
// accompanying WM_MOVE its origin), with no
// pre-maximize bounds remembered and no
// aspect-fit bookkeeping of the kind Linux
// applies on maximize -- the guest window
// was resized/moved to the host work area
// and the descriptor sync then fought the
// maximized host window. Move/Resize are
// now not sent while the host window is
// maximized; the frame keeps drawing at the
// tracked bounds in the larger client and
// restoring returns the exact guest
// geometry. (Host-maximize resizing the
// guest, as Linux does, remains a feature
// gap, not a geometry corruption.)
// size_kind is the WM_SIZE wParam:
// SIZE_RESTORED 0, SIZE_MINIMIZED 1,
// SIZE_MAXIMIZED 2, SIZE_MAXSHOW 3,
// SIZE_MAXHIDE 4.
inline bool window_size_action_due(
    int32_t size_kind) {
    return size_kind != 1 && size_kind != 2;
}

// Parity item 308: item 304 stopped a
// maximized host window sending its
// work-area geometry to the guest, but the
// descriptor sync still placed the host
// window itself: every heartbeat compared
// the maximized (work-area) rectangle with
// the tracked guest bounds, found them
// different, and SetWindowPos'd the window
// back to the guest bounds -- maximizing a
// framed bridge window was undone by the
// next sync (~100 ms), and a UI-scale
// rescale did the same. Linux keeps the
// host client size while maximized/
// fullscreen (host_sized: resetting it on
// every descriptor update shrank the
// window back below the monitor). Sync and
// rescale placement are now suppressed
// while maximized, like the in-move and
// fullscreen cases; the tracked bounds and
// drawing still update, and restoring
// returns to the pre-maximize rectangle,
// which the next sync then reconciles with
// the tracked bounds. (Host-maximize
// resizing the guest to the host aspect,
// as Linux does, remains the feature gap
// items 304-306 left; this is its sync-
// placement prerequisite.) Minimized
// placement is unchanged: placing an iconic
// window updates its restored rectangle,
// which is where a guest move made while
// minimized should land.
inline bool window_sync_placement_due(
    bool in_move, bool fullscreen,
    bool maximized) {
    return !in_move && !fullscreen && !maximized;
}

// Parity item 309: with placement held
// while maximized (item 308), the frame
// still drew at the tracked bounds x UI
// scale in the top-left of the work-area
// client and the rest of the maximized
// client stayed empty; pointer input
// outside that small rectangle was
// dropped (press/scroll) or clamped to
// its edge (hover), so a maximized
// bridge window was mostly dead space.
// Linux host-scales a maximized/
// fullscreen window: the guest frame is
// aspect-fitted and centred in the host
// client (host_fit_scale / host_offset_*)
// and input uses the same fit. Windows
// now does the same while maximized --
// the fitted rectangle below, over a
// black letterbox like fullscreen --
// and map_point maps onto the drawn
// crop extent (item 306) in that state
// too, so hover/click/scroll and the
// caption hit-test read drawn-frame
// points at the fitted scale. (Item 311
// later added the guest-side aspect
// resize for bridge windows, and item
// 312 the streamer drag path.)
// Restoring returns to the tracked
// bounds drawing exactly. Audited and
// already correct: anchor_right (left-
// edge drag) -- frame_view offsets the
// view by client_w - view.width and
// map_point subtracts that offset, so
// drawn-frame points and hit_caption
// already agree with the crop.
// Success behaviour is otherwise
// unchanged.
struct HostFitRect {
    float x = 0, y = 0, width = 0, height = 0;
};

inline HostFitRect host_maximized_fit_rect(
    int32_t client_w, int32_t client_h,
    int32_t source_w, int32_t source_h) {
    if (client_w <= 0 || client_h <= 0 ||
        source_w <= 0 || source_h <= 0)
        return {};
    const float scale = std::min(
        static_cast<float>(client_w) / source_w,
        static_cast<float>(client_h) / source_h);
    const float w = source_w * scale;
    const float h = source_h * scale;
    return {(client_w - w) / 2, (client_h - h) / 2,
            w, h};
}

inline bool maximized_fit_drawing(
    bool fullscreen, bool maximized, bool menu) {
    return maximized && !fullscreen && !menu;
}

// Parity item 310: restoring a maximized
// host window reports the pre-maximize
// rectangle Windows remembered (WM_MOVE /
// WM_SIZE SIZE_RESTORED), and item 301's
// echo suppression only drops it while it
// still matches the tracked bounds. While
// maximized, though, the tracked bounds
// keep updating (item 308 holds only the
// placement) and a UI-scale rescale still
// advances the drawn scale, so a guest
// move/resize or a scale change made
// while maximized made the restore
// rectangle differ from the tracked
// bounds by more than the tolerance --
// and the restore then sent Move/Resize
// rolling the guest back to the
// pre-maximize geometry (at the new
// scale, an old-pixel rectangle even
// reads as a shrunken/moved guest
// window). Linux never sends the
// unmaximize configure geometry to the
// guest: leaving maximized/fullscreen
// only sends the guest-side restore
// (apply_host_fs_state mode 2) and the
// host window is then reconciled with
// the tracked bounds. The first Move and
// the first Size after leaving maximized
// are that restore echo and are not
// sent; the next descriptor sync places
// the host window at the current tracked
// bounds x current scale. A restore that
// reports only one of Move/Size leaves
// the other echo armed, so sync/rescale
// expire leftovers (the echo itself is
// sent synchronously during the restore,
// before the next sync can run) instead
// of eating a later genuine drag. While
// maximized the gate also suppresses the
// work-area Move/Size, as item 304 did.
// Success behaviour is otherwise
// unchanged.
struct WindowRestoreEchoGate {
    bool maximized = false;
    bool move_echo = false;
    bool size_echo = false;
};

// True when this Move (is_move) or Size
// is a maximized/restore host-state echo
// that must not reach the guest.
inline bool window_restore_echo_suppress(
    WindowRestoreEchoGate& gate, bool is_move,
    bool zoomed) {
    if (zoomed) {
        gate.maximized = true;
        gate.move_echo = false;
        gate.size_echo = false;
        return true;
    }
    if (gate.maximized) {
        gate.maximized = false;
        gate.move_echo = true;
        gate.size_echo = true;
    }
    if (is_move && gate.move_echo) {
        gate.move_echo = false;
        return true;
    }
    if (!is_move && gate.size_echo) {
        gate.size_echo = false;
        return true;
    }
    return false;
}

// Called from descriptor sync / rescale
// before placement: a maximized window
// observed there arms the gate even if
// its WM_SIZE was missed, and leftover
// restore echoes expire so they cannot
// suppress a later genuine Move/Size.
inline void window_restore_echo_expire(
    WindowRestoreEchoGate& gate, bool zoomed) {
    if (zoomed) {
        gate.maximized = true;
        gate.move_echo = false;
        gate.size_echo = false;
        return;
    }
    gate.maximized = false;
    gate.move_echo = false;
    gate.size_echo = false;
}

// Parity item 311: a maximized/fullscreen
// host window aspect-fits the guest frame
// (item 309), but the guest window itself
// kept its old aspect, so the fit always
// letterboxed. Linux resizes the guest
// window to the largest rectangle of host
// aspect fitting the guest visible frame
// (apply_host_fs_state): Maximize mode 1
// (arg1/arg2 = host client size) on
// entering maximized/fullscreen or when
// the host aspect changes by more than
// 0.5%, mode 2 (restore the pre-maximize
// bounds the agent saved on the first
// ensure) on leaving both. Windows never
// sent Maximize at all. The decision is
// shared here so both compositors send
// the same modes; the caller sends the
// returned mode (0 = send nothing) and
// owns excluding menu/transient windows.
// An active state with no usable client
// size sends nothing and keeps the state,
// so the exact size can still apply when
// it arrives. Success behaviour is
// otherwise unchanged.
struct HostFsGuestState {
    bool applied = false;
    int32_t aspect_w = 0;
    int32_t aspect_h = 0;
};

inline int32_t host_fs_guest_mode(
    HostFsGuestState& state, bool active,
    int32_t client_w, int32_t client_h) {
    if (active) {
        if (client_w <= 0 || client_h <= 0)
            return 0;
        const double aspect =
            static_cast<double>(client_w) / client_h;
        const double sent = state.aspect_h > 0
            ? static_cast<double>(state.aspect_w) /
                  state.aspect_h
            : 0;
        if (!state.applied || sent <= 0 ||
            std::abs(aspect - sent) > 0.005 * sent) {
            state.applied = true;
            state.aspect_w = client_w;
            state.aspect_h = client_h;
            return 1;
        }
        return 0;
    }
    if (!state.applied) return 0;
    state = {};
    return 2;
}

// Parity item 312: streamer windows
// swallowed Maximize (item 311), so a
// fullscreen/maximized streamer window
// letterboxed at the guest's old aspect
// while bridge windows resized through
// the guest agent. The streamer has no
// agent geometry call -- it drags the
// guest window over QMP, like its edge
// resize drag -- so it needs the same
// target rectangle the agent computes
// (largest host-aspect rectangle in the
// guest visible frame, centred) and a
// drag plan that reaches it: press the
// bottom-right corner (1 pt inside, as
// the edge drag does) and drag it to
// the target corner, then drag the
// title bar by the remaining origin
// delta. Corner first, so the title
// grab reads the post-resize width and
// the move preserves the target size.
// The streamer knows the guest screen
// and menu-bar height but not the Dock,
// so its visible frame is the screen
// below the menu bar (30 pt fallback,
// the agent's); a Dock-clamped drag
// simply stops at the visible frame,
// as a user edge drag would. A window
// already at the target (within the
// agent's 2 pt) needs no drag and saves
// no restore bounds. A target corner
// at/left of (or above) the window's
// origin cannot be dragged to -- the
// corner press would shrink past the
// app minimum and the title move would
// then misplace it -- so the plan is
// empty and the caller names the skip.
// Success behaviour is otherwise
// unchanged.
struct GuestWindowRect {
    int32_t x = 0, y = 0, w = 0, h = 0;
};

inline GuestWindowRect host_aspect_guest_rect(
    int32_t screen_w, int32_t screen_h,
    int32_t menu_h, int32_t client_w,
    int32_t client_h) {
    if (screen_w <= 0 || screen_h <= 0 ||
        client_w <= 0 || client_h <= 0)
        return {};
    const int32_t top = menu_h > 0 ? menu_h : 30;
    const int32_t visible_h = screen_h - top;
    if (visible_h <= 0) return {};
    const double aspect =
        static_cast<double>(client_w) / client_h;
    const double tw = std::min(
        static_cast<double>(screen_w),
        visible_h * aspect);
    const double th = tw / aspect;
    GuestWindowRect rect;
    rect.w = static_cast<int32_t>(std::floor(tw));
    rect.h = static_cast<int32_t>(std::floor(th));
    if (rect.w <= 0 || rect.h <= 0) return {};
    rect.x = static_cast<int32_t>(std::floor(
        (screen_w - tw) / 2.0));
    rect.y = top + static_cast<int32_t>(std::floor(
        (visible_h - th) / 2.0));
    return rect;
}

inline bool guest_rect_at_target(
    GuestWindowRect cur, GuestWindowRect target) {
    return std::abs(cur.x - target.x) <= 2 &&
           std::abs(cur.y - target.y) <= 2 &&
           std::abs(cur.w - target.w) <= 2 &&
           std::abs(cur.h - target.h) <= 2;
}

struct GuestDragStep {
    int32_t from_x = 0, from_y = 0;
    int32_t to_x = 0, to_y = 0;
};

struct GuestDragPlan {
    GuestDragStep steps[2];
    int32_t count = 0;
    bool blocked = false;  // target unreachable by drag
};

inline GuestDragPlan guest_rect_drag_plan(
    GuestWindowRect cur, GuestWindowRect target) {
    GuestDragPlan plan;
    if (cur.w <= 2 || cur.h <= 2 ||
        target.w <= 0 || target.h <= 0) {
        plan.blocked = true;
        return plan;
    }
    if (guest_rect_at_target(cur, target))
        return plan;
    const int32_t corner_x = target.x + target.w - 1;
    const int32_t corner_y = target.y + target.h - 1;
    if (corner_x <= cur.x + 40 ||
        corner_y <= cur.y + 40) {
        plan.blocked = true;
        return plan;
    }
    int32_t width = cur.w;
    if (std::abs(corner_x - (cur.x + cur.w - 1)) > 2 ||
        std::abs(corner_y - (cur.y + cur.h - 1)) > 2) {
        plan.steps[plan.count++] = {
            cur.x + cur.w - 1, cur.y + cur.h - 1,
            corner_x, corner_y};
        width = target.x + target.w - cur.x;
    }
    const int32_t dx = target.x - cur.x;
    const int32_t dy = target.y - cur.y;
    if (std::abs(dx) > 2 || std::abs(dy) > 2) {
        // Title-bar grab clear of the traffic
        // lights (zoom centre ~72 pt) when the
        // post-resize width allows it.
        int32_t grab_x = cur.x + width / 2;
        if (width > 200)
            grab_x = std::clamp(grab_x, cur.x + 90,
                                cur.x + width - 10);
        const int32_t grab_y = cur.y + 8;
        plan.steps[plan.count++] = {
            grab_x, grab_y, grab_x + dx, grab_y + dy};
    }
    return plan;
}

// A held guest button or an edge drag in
// progress owns the pointer; a synthetic
// maximize drag queued behind it would
// hijack the user's drag, so it is
// skipped and named instead (the fitted
// letterbox stays, as before item 312).
inline std::string streamer_maximize_skip_warning(
    const std::string& app_name, bool restore) {
    const std::string name =
        app_name.empty() ? "app" : app_name;
    return "Couldn't " +
           std::string(restore ? "restore " : "resize ") +
           name +
           (restore ? " from" : " to") +
           " the host aspect in the macOS "
           "runtime while input was held; "
           "toggle fullscreen/maximize again.";
}

// Parity item 319: a non-resizable guest
// window still took the maximize move.
// The streamer cannot know a window is
// non-resizable before dragging it -- the
// CGWindowList report carries no such flag
// and its descriptors hardcode popup -- so
// item 312's corner drag pressed the
// window's bottom-right content, changed
// no size, and the title drag then moved
// the unresized window to the target
// origin anyway (and saved restore bounds
// for a resize that never happened, so
// leaving maximized dragged it back).
// The corner step is now verified against
// the window list before the title step
// is queued: the title move is due once
// the size reaches the target (2 pt, the
// agent's tolerance) or changes at all
// (a Dock/minimum-clamped resize still
// counts, and the move then centres the
// actual size in the target rectangle);
// if the size is unchanged once the wait
// expires, the window did not resize --
// non-resizable, or slower than the wait
// -- so the title move is skipped, no
// restore bounds are saved/forgotten, and
// the skip is named. A restore whose
// target size already equals the current
// size (bounds saved by an older build
// for a window that only moved) is due
// at once, so it still moves back. The
// bridge path can ask the guest directly:
// the agent checks whether kAXSize is
// settable before setting geometry, and
// a known non-settable size that would
// have to change refuses the whole set
// (no position move, no corner-drag or
// Option-zoom fallback); an unknown
// answer keeps the previous behaviour,
// and a target size equal to the current
// one still moves. Success behaviour is
// otherwise unchanged.
inline constexpr int64_t
    kGuestResizeDragVerifyMs = 1200;

inline int32_t guest_resize_drag_outcome(
    GuestWindowRect before,
    GuestWindowRect current,
    GuestWindowRect target,
    int64_t elapsed_ms) {
    if (std::abs(current.w - target.w) <= 2 &&
        std::abs(current.h - target.h) <= 2)
        return 1;
    if (std::abs(current.w - before.w) > 2 ||
        std::abs(current.h - before.h) > 2)
        return 1;
    if (elapsed_ms >= kGuestResizeDragVerifyMs)
        return 2;
    return 0;
}

// The title step for a verified resize:
// centre the window's actual size in the
// target rectangle (the target origin
// exactly when it reached the target
// size), grab clear of the traffic
// lights like guest_rect_drag_plan.
// count is 0 when already centred.
inline GuestDragPlan guest_title_move_plan(
    GuestWindowRect current,
    GuestWindowRect target) {
    GuestDragPlan plan;
    if (current.w <= 0 || current.h <= 0 ||
        target.w <= 0 || target.h <= 0) {
        plan.blocked = true;
        return plan;
    }
    const int32_t want_x =
        target.x + (target.w - current.w) / 2;
    const int32_t want_y =
        target.y + (target.h - current.h) / 2;
    const int32_t dx = want_x - current.x;
    const int32_t dy = want_y - current.y;
    if (std::abs(dx) <= 2 && std::abs(dy) <= 2)
        return plan;
    int32_t grab_x = current.x + current.w / 2;
    if (current.w > 200)
        grab_x = std::clamp(grab_x, current.x + 90,
                            current.x + current.w - 10);
    const int32_t grab_y = current.y + 8;
    plan.steps[plan.count++] = {
        grab_x, grab_y, grab_x + dx, grab_y + dy};
    return plan;
}

inline std::string
streamer_maximize_not_resized_warning(
    const std::string& app_name, bool restore) {
    const std::string name =
        app_name.empty() ? "app" : app_name;
    return "Couldn't " +
           std::string(restore ? "restore " : "resize ") +
           name +
           (restore ? " from" : " to") +
           " the host aspect in the macOS "
           "runtime; its window did not "
           "resize, so it was left where it "
           "was.";
}

// The tested copy of the guest agent's
// kAXSize-settable decision (item 319).
inline bool guest_ax_size_set_allows(
    bool settable_known, bool settable,
    int32_t current_w, int32_t current_h,
    int32_t target_w, int32_t target_h) {
    if (!settable_known || settable) return true;
    return std::abs(target_w - current_w) <= 2 &&
           std::abs(target_h - current_h) <= 2;
}

// Parity item 315: a guest-minimized bridge
// window (Cmd+M / Dock minimize; the agent
// re-announces it visible=0, style 0x7, so
// the host keeps its taskbar icon) was
// hidden outright on Windows -- every
// descriptor sync ShowWindow(SW_HIDE)'d it,
// the taskbar button vanished with it, and
// no Restore action was ever sent, so the
// only way back was un-minimizing inside
// macOS. Linux minimizes the host window
// instead (minimize_host_locked: icon
// stays) and a host restore of a
// guest-minimized window sends Restore to
// the guest (note_host_restored_locked ->
// agent ax_unminimize_window). A host-only
// minimize (yellow button / taskbar) keeps
// the guest window on screen and sends
// nothing on restore, on both OSes. The
// decision is shared here: the caller maps
// the returned action onto its window
// calls (Windows: Minimize = SW_MINIMIZE
// when shown, SW_SHOWMINNOACTIVE when
// hidden so the icon appears without
// activation; Hide = SW_HIDE; Show =
// SW_SHOWNOACTIVATE) and sends Restore
// when guest_minimize_host_restored says
// so. While a restore is pending the sync
// must not re-minimize the window the user
// just restored before the guest
// re-announces it visible; minimizing it
// again by hand clears the pending flag so
// the next restore retries. A guest that
// un-minimizes itself leaves the host
// window exactly as the user left it
// (Linux maps only when not host-
// minimized). Transient (style 0x20)
// invisible descriptors still hide, and
// Desktop mode hides everything; returning
// to Window mode re-applies this decision
// so a guest-minimized window comes back
// as a taskbar icon, not hidden or shown.
// Success behaviour is otherwise unchanged.
struct GuestMinimizeState {
    bool guest_minimized = false;
    bool restore_pending = false;
};

inline bool guest_minimized_descriptor(
    bool visible, uint32_t style_flags) {
    return !visible && !(style_flags & 0x20u);
}

// Descriptor-sync / mode-return decision:
// 0 = leave the host window as it is,
// 1 = minimize it (taskbar icon stays),
// 2 = hide it, 3 = show it without
// activating.
inline int32_t guest_minimize_sync_action(
    GuestMinimizeState& state, bool visible,
    uint32_t style_flags, bool windows_visible,
    bool host_iconic, bool host_shown) {
    if (guest_minimized_descriptor(visible,
                                   style_flags)) {
        state.guest_minimized = true;
        if (!windows_visible) return 2;
        if (state.restore_pending || host_iconic)
            return 0;
        return 1;
    }
    state = {};
    if (!windows_visible || !visible) return 2;
    if (host_shown || host_iconic) return 0;
    return 3;
}

// The user restored the host window (taskbar
// click): true when a Restore action must
// reach the guest. Host-only minimizes and
// repeat restores send nothing.
inline bool guest_minimize_host_restored(
    GuestMinimizeState& state) {
    if (!state.guest_minimized ||
        state.restore_pending)
        return false;
    state.restore_pending = true;
    return true;
}

// The host window minimized again: a later
// restore retries the guest Restore.
inline void guest_minimize_host_minimized(
    GuestMinimizeState& state) {
    state.restore_pending = false;
}

// Window-list summary (Linux: host and/or
// guest minimized, taskbar keeps icon).
inline bool guest_minimize_summary_minimized(
    const GuestMinimizeState& state,
    bool host_iconic) {
    return state.guest_minimized || host_iconic;
}

// Parity item 316: returning from Desktop
// to Window mode must restore each window
// in the state the user left it, not undo
// a minimize or lose the taskbar icon.
// Item 315's Windows return path fell back
// to SW_SHOWNA whenever the sync decision
// was "leave it" and the guest window was
// visible, so a host-minimized window
// (iconic and hidden by Desktop mode) was
// un-minimized by the mode switch; a
// guest-minimized iconic+hidden window
// got no fallback (its descriptor is
// invisible) and stayed hidden with no
// taskbar icon. Linux X11's explicit
// re-map in set_windows_visible likewise
// ignored host_minimized, bypassing the
// heartbeat's "do not un-iconify" rule,
// and a Wayland surface destroyed in
// Desktop mode was recreated without
// re-minimizing a host/guest-minimized
// window. The shared return decision:
// 0 = leave hidden (transient invisible),
// 1 = show it (Windows SW_SHOWNA, Linux
// map + draw / present on configure),
// 2 = show it minimized so the taskbar
// icon returns without activation
// (Windows SW_SHOWMINNOACTIVE, Linux X11
// map + re-iconify, Wayland set_minimized
// on the recreated surface). A pending
// guest Restore (the user already
// restored the host window and the guest
// has not re-announced it visible yet)
// shows the window instead of
// re-minimizing it. Success behaviour is
// otherwise unchanged.
inline int32_t window_mode_return_action(
    bool visible, uint32_t style_flags,
    bool host_minimized, bool restore_pending) {
    if (guest_minimized_descriptor(visible,
                                   style_flags))
        return restore_pending ? 1 : 2;
    if (!visible) return 0;
    return host_minimized ? 2 : 1;
}

// Parity item 305: item 304's conversions
// assumed the retained frame covers the
// whole guest window (frame = bounds x
// density), but the streamer's crop is
// clipped to the guest screen: a window
// hanging off the right/bottom edge keeps
// a narrower/shorter frame, and one off
// the left/top edge starts part-way into
// the window. Scaling by frame/bounds
// then compressed the caption sampling
// toward the top-left and inflated the
// detected traffic-light centres (a
// half-off-right window put the yellow
// centre at twice its guest x, outside
// the hit radius), and the sample step
// shrank with the crop. The crop now
// records its offset (guest points
// clipped from the left/top) and the
// frame density it was cut at; the
// pointer's drawn-frame points convert
// to frame pixels by the density alone,
// detected centres convert back by the
// density plus the offset (window-
// relative guest points, as item 304
// stores them), and the title-band /
// traffic-light exclusion checks run on
// window-relative points. An unclipped
// crop (offset 0) is identical to item
// 304 at the same density.
struct CaptionCrop {
    int32_t offset_x = 0;  // guest points clipped left
    int32_t offset_y = 0;  // guest points clipped top
    double density_x = 1.0;
    double density_y = 1.0;
};

inline CaptionPoint caption_crop_offset(
    int32_t guest_x, int32_t guest_y) {
    return {guest_x < 0 ? -guest_x : 0,
            guest_y < 0 ? -guest_y : 0};
}

inline int32_t caption_clamped_frame_coord(
    int64_t value, int32_t frame_dim) {
    if (frame_dim <= 0) return -1;
    if (value < 0) value = 0;
    if (value > frame_dim - 1) value = frame_dim - 1;
    return static_cast<int32_t>(value);
}

// Drawn-frame point (0 at the crop's
// left/top edge, as map_point reports
// over the drawn view) -> frame pixel.
inline CaptionPoint caption_frame_point_cropped(
    int32_t drawn_x, int32_t drawn_y,
    CaptionCrop crop,
    int32_t frame_w, int32_t frame_h) {
    if (!(crop.density_x > 0) ||
        !(crop.density_y > 0))
        return {-1, -1};
    return {caption_clamped_frame_coord(
                static_cast<int64_t>(drawn_x * crop.density_x),
                frame_w),
            caption_clamped_frame_coord(
                static_cast<int64_t>(drawn_y * crop.density_y),
                frame_h)};
}

// Frame pixel -> window-relative guest
// point (the detected traffic-light
// centres).
inline CaptionPoint caption_guest_point_cropped(
    int32_t frame_x, int32_t frame_y,
    CaptionCrop crop) {
    if (!(crop.density_x > 0) ||
        !(crop.density_y > 0))
        return {-1, -1};
    return {static_cast<int32_t>(
                crop.offset_x +
                static_cast<int64_t>(frame_x / crop.density_x)),
            static_cast<int32_t>(
                crop.offset_y +
                static_cast<int64_t>(frame_y / crop.density_y))};
}

// Frame-pixel step covering one guest
// point, from the crop density alone
// (a clipped frame must not shrink it).
inline int32_t caption_sample_step_density(
    double density) {
    if (!(density > 0)) return 1;
    int32_t step = static_cast<int32_t>(
        std::lround(density));
    return step > 0 ? step : 1;
}

// Parity item 305 (continued): the
// WM_NCHITTEST resize band excluded the
// title bar with a bare `pt.y > 52`,
// but pt is in host client pixels while
// 52 is the caption band in guest points
// (hit_caption's y >= 52): at UI scale 2
// the side resize bands started halfway
// down the title bar and stole its
// edges, and at scale 0.5 they were
// missing for the first 52 guest points
// below it. The band width already
// scaled; the title exclusion now scales
// the same way. At scale 1 both values
// are exactly the old constants.
inline int32_t caption_title_band_host_px(
    double ui_scale) {
    if (!(ui_scale > 0)) return 52;
    return static_cast<int32_t>(
        std::lround(52.0 * ui_scale));
}

inline bool resize_band_below_caption(
    int32_t client_y, double ui_scale) {
    return client_y >
           caption_title_band_host_px(ui_scale);
}

inline int32_t resize_band_host_px(
    double ui_scale) {
    if (!(ui_scale > 0)) return 5;
    int32_t band = static_cast<int32_t>(
        std::lround(4.0 * ui_scale));
    return band > 5 ? band : 5;
}

// Parity item 306: pointer points the
// Windows compositor reports are
// drawn-frame points (0 at the retained
// crop's left/top edge, as item 305
// established for hit_caption), but the
// streamer's input handlers added the
// guest window origin verbatim
// (g.x + ev.x). For a window clipped by
// the guest screen's left/top edge the
// crop starts at guest (0, 0), so every
// hover / click / scroll landed the
// clipped amount too far left/up --
// off-screen, clamped to the screen
// edge, in another app. The absolute
// guest point is the crop's guest
// origin (the window origin clamped to
// the screen) plus the drawn point, and
// the window-relative point (the red
// close-button area check) is the drawn
// point plus the clipped offset. An
// unclipped window is identical to
// before. Fullscreen had the same
// mismatch inside map_point: it mapped
// the fitted view onto the full bounds
// while the drawn surface is the
// clipped crop, stretching coordinates
// over the clipped strip (and feeding
// hit_caption bounds points where it
// expects drawn-frame points); the
// mapped source extent is now the drawn
// crop in points (surface / density,
// capped at the bounds), exactly what
// the non-fullscreen path already used,
// so fullscreen reports drawn-frame
// points like every other state. No
// surface yet, or an unclipped surface,
// keeps the old bounds extent.
inline CaptionPoint drawn_frame_guest_point(
    int32_t drawn_x, int32_t drawn_y,
    int32_t guest_x, int32_t guest_y) {
    return {(guest_x > 0 ? guest_x : 0) + drawn_x,
            (guest_y > 0 ? guest_y : 0) + drawn_y};
}

inline CaptionPoint drawn_frame_window_point(
    int32_t drawn_x, int32_t drawn_y,
    int32_t guest_x, int32_t guest_y) {
    const auto offset =
        caption_crop_offset(guest_x, guest_y);
    return {drawn_x + offset.x,
            drawn_y + offset.y};
}

inline int32_t drawn_source_extent(
    int32_t bounds_dim, int32_t surface_px,
    double density) {
    if (bounds_dim <= 0) return bounds_dim;
    if (surface_px <= 0 || !(density > 0))
        return bounds_dim;
    int32_t points = static_cast<int32_t>(
        std::lround(surface_px / density));
    if (points < 1) points = 1;
    if (points > bounds_dim) points = bounds_dim;
    return points;
}

struct WindowSummary {
    uint64_t window_id = 0;
    uint32_t pid = 0;
    std::string title;
    int32_t x = 0;
    int32_t y = 0;
    int32_t width = 0;
    int32_t height = 0;
    bool visible = false;
    bool focused = false;
    uint64_t frames_presented = 0;
    std::string monitor;      // host display the window is shown on
    double host_scale = 1.0;  // that display's scale/DPI factor
    double zoom = 1.0;        // host logical/X pixels per macOS point
    bool minimized = false;   // host and/or guest minimized (taskbar keeps icon)
    int32_t frame_width = 0;  // retained guest frame pixels (density check)
    int32_t frame_height = 0;
};

// Physical (host seat) input diagnostics. Synthetic input-test events
// bypass the seat handlers, so when a person reports "clicks/keys do
// nothing" while input-test works, these counters separate the stages:
// seat event received -> consumed locally (traffic light / title-bar
// drag / edge resize / IME preedit) -> dropped (no focused window,
// unmapped key) -> forwarded to the guest callback. Counts are
// cumulative since compositor start; last_* describe the most recent
// physical event (unix ms, kind, target window id, 0 = none).
struct PhysicalInputStats {
    // Wayland seat events received.
    uint64_t wl_pointer_enter = 0, wl_pointer_leave = 0;
    uint64_t wl_pointer_motion = 0, wl_pointer_button = 0;
    uint64_t wl_pointer_axis = 0;
    uint64_t wl_keyboard_enter = 0, wl_keyboard_leave = 0;
    uint64_t wl_keyboard_key = 0, wl_keyboard_modifiers = 0;
    uint64_t wl_seat_capabilities_events = 0;
    uint32_t wl_seat_capabilities = 0;  // last caps bitmask (1=ptr,2=kbd)
    bool wl_pointer_bound = false, wl_keyboard_bound = false;
    // Wayland disposition.
    uint64_t wl_button_forwarded = 0;
    uint64_t wl_button_consumed_traffic_light = 0;
    uint64_t wl_button_consumed_move_resize = 0;
    uint64_t wl_button_dropped_no_window = 0;
    uint64_t wl_button_release_swallowed = 0;  // press was consumed
    uint64_t wl_key_forwarded = 0;
    uint64_t wl_key_dropped_no_window = 0;
    uint64_t wl_key_dropped_preedit = 0;    // host IME composing
    uint64_t wl_key_dropped_unmapped = 0;
    uint64_t wl_key_release_swallowed = 0;  // press was dropped
    uint64_t wl_text_commit_forwarded = 0;  // IME commit_string
    uint64_t wl_leave_stale_ignored = 0;    // leave for non-current surface
    // X11 events received / forwarded.
    uint64_t x11_button = 0, x11_key = 0, x11_motion = 0;
    uint64_t x11_focus_in = 0, x11_focus_out = 0;
    uint64_t x11_button_forwarded = 0, x11_key_forwarded = 0;
    uint64_t x11_button_consumed_traffic_light = 0;
    uint64_t x11_button_release_swallowed = 0;
    uint64_t x11_key_dropped_unmapped = 0;
    uint64_t x11_text_commit_forwarded = 0;
    // Current seat focus (0 = none) and IME composition state.
    uint64_t wl_pointer_window = 0, wl_keyboard_window = 0;
    bool ime_preedit_active = false;
    // Most recent physical event.
    uint64_t last_unix_ms = 0;
    std::string last_kind;
    uint64_t last_window_id = 0;
};

struct MonitorInfo {
    std::string name;
    int32_t x = 0, y = 0, width = 0, height = 0; // host logical (Wayland) or X pixels
    double scale = 1.0;
    double dpi = 96.0;
    bool primary = false;
};

struct InputCallbacks {
    std::function<void(const proto::InputKeyEvent&)> on_key;
    std::function<void(const proto::InputMouseMoveEvent&)> on_mouse_move;
    std::function<void(const proto::InputMouseButtonEvent&)> on_mouse_button;
    std::function<void(const proto::InputScrollEvent&)> on_scroll;
    std::function<void(const proto::WindowActionEvent&)> on_window_action;
    // For popup (guest-drawn) windows: a Win32 hit-test code for client point (x, y), e.g.
    // HTCAPTION for empty title bar (native drag) or HTMINBUTTON for the guest's minimize
    // button; 0 sends the point to the guest as normal input.
    std::function<int(uint64_t window_id, int x, int y)> hit_caption;
    // Files dropped from File Explorer onto an app window (full Windows paths, UTF-16).
    std::function<void(uint64_t window_id, const std::vector<std::wstring>& paths)> on_files_dropped;
    // The user drags an edge of an app window (Windows' size loop). phase 0 = start, 1 = moved,
    // 2 = released; edge = WMSZ_* (left, right, bottom and the bottom corners); x/y/w/h = the
    // window's new rectangle in runtime points (Windows pixels / UI scale). The runtime resizes
    // its window to match; the Windows window follows its geometry once the drag ends.
    std::function<void(uint64_t window_id, int phase, int edge, int x, int y, int w, int h)> on_resize;
    // Keyboard focus left the app windows for a Windows window (Start menu, Alt+Tab, Win+Shift+S
    // ...). Keys and buttons still held go up there, so the runtime never sees them released.
    std::function<void(uint64_t window_id)> on_focus_lost;
    // Host IME committed text (Wayland text-input-v3 commit_string),
    // UTF-8. The guest injects it as unicode key events, so Japanese
    // etc. composition on the host lands in the macOS app.
    std::function<void(uint64_t window_id, const std::string& utf8)> on_input_text;
};

// Parity item 307: translates a Windows VK
// code to a macOS Carbon/CGKeyCode virtual
// keycode. Each OS carried its own copy of
// this table and the Windows copy had fallen
// behind the Linux one: it mapped only
// letters, digits, Return/Tab/Space/Backspace/
// Escape, the left modifiers, arrows and
// Delete, so on Windows every punctuation key
// (VK_OEM_*: - = [ ] ; ' ` \ , . /), F1-F12,
// the numpad, Home/End/PgUp/PgDn, Caps Lock,
// Insert and the right Windows key produced
// mac_keycode 0xFF, which the guest agent
// drops silently -- typing a hyphen or a
// period in a macOS app did nothing, while
// the same keys worked from Linux. The table
// now lives here, shared by both OSes (the
// Linux punctuation / numpad / navigation /
// F-key / caps / insert entries verbatim,
// plus the right-side modifiers the Linux
// X11/Wayland paths already produce --
// VK_RSHIFT / VK_RCONTROL / VK_RMENU /
// VK_RWIN, which also mapped to 0xFF -- at
// their right-side mac keycodes). Keys that
// already mapped keep their exact mac
// keycode; an unmapped VK still yields 0xFF.
//
// Parity item 320: guest-IME / JIS keys with
// no Windows VK of their own travel as
// private VKs above the byte range. They used
// to be 0xF0-0xF3, but those are real Windows
// VKs on a Japanese layout (VK_DBE_* /
// VK_OEM_*): 0xF2 is the hiragana/katakana key
// and 0xF3 is hankaku/zenkaku, so on Windows
// those keys typed yen / ro in the guest,
// while henkan (VK_CONVERT 0x1C), muhenkan
// (VK_NONCONVERT 0x1D) and ro (VK_OEM_102
// 0xE2, scancode 0x73) were dropped as 0xFF
// and yen (VK_OEM_5 0xDC, scancode 0x7D) read
// as backslash. The private values moved out
// of the Windows byte range, the real JIS VKs
// map like the Linux keysym path (henkan /
// kanji / kana -> kana, muhenkan /
// zenkaku-hankaku -> eisu), and the two keys
// whose VK is shared with a US/ISO key (yen,
// ro) are told apart by scancode, so a US
// backslash (0x2B) and an ISO less key (0x56)
// keep their old behaviour.
inline constexpr uint32_t kPrivateVkEisu = 0x100;
inline constexpr uint32_t kPrivateVkKana = 0x101;
inline constexpr uint32_t kPrivateVkYen = 0x102;
inline constexpr uint32_t kPrivateVkRo = 0x103;

// Effective VK for a Windows key message:
// the JIS yen / ro keys become the private
// VKs above; every other key (including the
// US backslash and ISO less keys sharing
// their VKs) passes through unchanged.
inline uint32_t windows_key_vk(
    uint32_t vk, uint32_t scancode) noexcept {
    if (vk == 0xDC && scancode == 0x7D)
        return kPrivateVkYen;  // VK_OEM_5, JIS yen
    if (vk == 0xE2 && scancode == 0x73)
        return kPrivateVkRo;  // VK_OEM_102, JIS ro
    return vk;
}

inline uint32_t vk_to_mac_keycode(
    uint32_t vk) noexcept {
    switch (vk) {
        case 'A': return 0x00; case 'S': return 0x01;
        case 'D': return 0x02; case 'F': return 0x03;
        case 'H': return 0x04; case 'G': return 0x05;
        case 'Z': return 0x06; case 'X': return 0x07;
        case 'C': return 0x08; case 'V': return 0x09;
        case 'B': return 0x0B; case 'Q': return 0x0C;
        case 'W': return 0x0D; case 'E': return 0x0E;
        case 'R': return 0x0F; case 'Y': return 0x10;
        case 'T': return 0x11; case '1': return 0x12;
        case '2': return 0x13; case '3': return 0x14;
        case '4': return 0x15; case '6': return 0x16;
        case '5': return 0x17; case '9': return 0x19;
        case '7': return 0x1A; case '8': return 0x1C;
        case '0': return 0x1D; case 'O': return 0x1F;
        case 'U': return 0x20; case 'I': return 0x22;
        case 'P': return 0x23; case 'L': return 0x25;
        case 'J': return 0x26; case 'K': return 0x28;
        case 'N': return 0x2D; case 'M': return 0x2E;
        case 0x0D: return 0x24;  // VK_RETURN
        case 0x09: return 0x30;  // VK_TAB
        case 0x20: return 0x31;  // VK_SPACE
        case 0x08: return 0x33;  // VK_BACK
        case 0x1B: return 0x35;  // VK_ESCAPE
        case 0x5B: return 0x37;  // VK_LWIN (Command)
        case 0x5C: return 0x36;  // VK_RWIN (right Command)
        case 0x10: case 0xA0: return 0x38;  // VK_SHIFT / VK_LSHIFT
        case 0xA1: return 0x3C;  // VK_RSHIFT
        case 0x12: case 0xA4: return 0x3A;  // VK_MENU / VK_LMENU (Option)
        case 0xA5: return 0x3D;  // VK_RMENU (right Option)
        case 0x11: case 0xA2: return 0x3B;  // VK_CONTROL / VK_LCONTROL
        case 0xA3: return 0x3E;  // VK_RCONTROL
        case 0x25: return 0x7B;  // VK_LEFT
        case 0x27: return 0x7C;  // VK_RIGHT
        case 0x28: return 0x7D;  // VK_DOWN
        case 0x26: return 0x7E;  // VK_UP
        case 0x2E: return 0x75;  // VK_DELETE
        // Punctuation row (VK_OEM_*): without
        // these, - (=\u30fc in Japanese input), =,
        // brackets, ; ' ` \ , . / produced
        // mac_keycode 0xFF and were silently
        // dropped by the guest.
        case 0xBD: return 0x1B; case 0xBB: return 0x18;
        case 0xDB: return 0x21; case 0xDD: return 0x1E;
        case 0xBA: return 0x29; case 0xDE: return 0x27;
        case 0xC0: return 0x32; case 0xDC: return 0x2A;
        case 0xBC: return 0x2B; case 0xBE: return 0x2F;
        case 0xBF: return 0x2C;
        case 0x14: return 0x39;  // VK_CAPITAL (caps lock)
        case 0x2D: return 0x72;  // VK_INSERT -> help
        // Numpad (VK_NUMPAD0-9, VK_MULTIPLY..).
        case 0x60: return 0x52; case 0x61: return 0x53;
        case 0x62: return 0x54; case 0x63: return 0x55;
        case 0x64: return 0x56; case 0x65: return 0x57;
        case 0x66: return 0x58; case 0x67: return 0x59;
        case 0x68: return 0x5B; case 0x69: return 0x5C;
        case 0x6A: return 0x43; case 0x6B: return 0x45;
        case 0x6D: return 0x4E; case 0x6E: return 0x41;
        case 0x6F: return 0x4B;
        case 0x24: return 0x73;  // VK_HOME
        case 0x23: return 0x77;  // VK_END
        case 0x21: return 0x74;  // VK_PRIOR (PgUp)
        case 0x22: return 0x79;  // VK_NEXT (PgDn)
        // F1-F12 (VK_F1..VK_F12).
        case 0x70: return 0x7A; case 0x71: return 0x78;
        case 0x72: return 0x63; case 0x73: return 0x76;
        case 0x74: return 0x60; case 0x75: return 0x61;
        case 0x76: return 0x62; case 0x77: return 0x64;
        case 0x78: return 0x65; case 0x79: return 0x6D;
        case 0x7A: return 0x67; case 0x7B: return 0x6F;
        // Japanese IME keys (parity item 320),
        // following the Linux keysym path:
        // henkan / kanji / kana -> kana,
        // muhenkan / zenkaku-hankaku -> eisu.
        case 0x15: return 0x68;  // VK_KANA
        case 0x16: return 0x68;  // VK_IME_ON
        case 0x19: return 0x68;  // VK_KANJI
        case 0x1A: return 0x66;  // VK_IME_OFF
        case 0x1C: return 0x68;  // VK_CONVERT (henkan)
        case 0x1D: return 0x66;  // VK_NONCONVERT (muhenkan)
        case 0xF0: return 0x66;  // VK_DBE_ALPHANUMERIC (eisu position)
        case 0xF1: return 0x68;  // VK_DBE_KATAKANA
        case 0xF2: return 0x68;  // VK_DBE_HIRAGANA (hiragana/katakana key)
        case 0xF3: return 0x66;  // VK_DBE_SBCSCHAR (hankaku/zenkaku key)
        // Private VKs (Linux producers, and the
        // Windows yen / ro keys via
        // windows_key_vk above).
        case kPrivateVkEisu: return 0x66;
        case kPrivateVkKana: return 0x68;
        case kPrivateVkYen: return 0x5D;
        case kPrivateVkRo: return 0x5E;
        default:   return 0xFF;
    }
}

class RootlessCompositor {
public:
    RootlessCompositor();
    ~RootlessCompositor();

    RootlessCompositor(const RootlessCompositor&) = delete;
    RootlessCompositor& operator=(const RootlessCompositor&) = delete;

    // Initializes D3D11 + DXGI + DirectComposition on the host GPU and starts the HWND message pump thread
    bool start(InputCallbacks callbacks, std::string& err);
    void stop();

    bool is_running() const noexcept;
    std::string gpu_adapter_name() const;
    // Rootless host-window backend: "auto" (native Wayland in a Wayland
    // session, X11 otherwise), "x11" (X11/Xwayland, undecorated), or
    // "wayland" (native xdg-shell surfaces, no Xwayland). Takes effect on
    // the next start(); the daemon restarts the compositor to apply it
    // immediately without touching the VM.
    void set_backend_pref(const std::string& pref);
    std::string backend_pref() const;
    std::string active_backend() const;   // "x11", "wayland", or "" stopped
    std::string started_pref() const;     // pref the running backend used
    std::string backend_note() const;     // fallback reason, if any
    // Rootless display scale: "auto" follows the host monitor the window
    // is on (Wayland fractional-scale/wl_output, X11 Xft.dpi), or a manual
    // multiplier ("1", "1.25", "1.5", "1.75", "2"). Applies immediately.
    void set_scale_pref(const std::string& pref);
    std::string scale_pref() const;
    double host_scale() const;       // detected host monitor scale
    double effective_scale() const;  // manual value, or host scale in auto
    double guest_density() const;    // frame pixels per macOS point
    std::vector<MonitorInfo> monitors() const; // detected host displays
    // Synthesize one input event through the same callback path the
    // Wayland/X11 seat handlers use (unattended verification; the guest
    // sees a normal click/key/scroll/action). action: click, double-click,
    // right-click, key, scroll, move-window, resize, close, focus.
    // x/y are window-local macOS points; key is a macOS keycode for "key".
    bool inject_input_for_test(uint64_t window_id, const std::string& action,
                               int x, int y, int arg);
    void refresh_windows();          // re-apply size/scale to host windows
    // Desktop mode must not show rootless windows: hiding destroys /
    // unmaps only the host surfaces, tracked guest windows and their
    // retained frames survive, and no new host window is created
    // while hidden. Showing again recreates host windows from the
    // tracked descriptors (Window mode return).
    // Returns whether the show/hide landed (parity
    // item 288): on Windows it is a PostMessage to
    // the pump thread that can fail, kept pending
    // so the next call with the same value retries
    // it; Linux applies it synchronously.
    bool set_windows_visible(bool visible);
    bool windows_visible() const;

    // Guest -> Host window lifecycle & frame submission
    // identity: guest bundle ID (e.g. com.apple.finder) for taskbar
    // icon/grouping via Wayland app_id / X11 WM_CLASS; empty = generic.
    bool create_or_update_window(const proto::WindowDescriptor& desc, const std::string& title,
                                 const std::string& identity = "");
    // Where a failed asynchronous host-window
    // creation is named (parity item 289, Windows
    // pump thread; empty = no log). Linux creates
    // synchronously and ignores this.
    void set_create_failure_log_path(const std::string& path);
    bool destroy_window(uint64_t window_id);
    // Supports full-frame or partial dirty-rect upload + DXGI Present1 damage tracking
    bool present_bgra_frame(uint64_t window_id, uint32_t width, uint32_t height,
                            uint32_t stride, const uint8_t* bgra_pixels,
                            uint32_t dirty_x = 0, uint32_t dirty_y = 0,
                            uint32_t dirty_w = 0, uint32_t dirty_h = 0,
                            bool dirty_payload = false,
                            bool count_frame = true,
                            bool defer_present = false,
                            bool full_frame = false);
    // Scroll-shift: move retained rows [region_y, region_y+region_h)
    // by -dy (dy>0 = content moved up), mirroring the guest agent's
    // prev-frame shift before it diffs the exposed rows. The next
    // present's dirty span is unioned with the shifted region.
    bool shift_retained_frame(uint64_t window_id, uint32_t width,
                              uint32_t height, int32_t dy,
                              uint32_t region_y, uint32_t region_h);
    // Frames actually committed to the host surface (Wayland
    // wl_surface.commit / X11 put), all windows. Counted on
    // commit success since 0.3.22; before that it incremented
    // before presenting, so buffer-held drops were invisible.
    uint64_t presented_total() const;
    uint64_t present_rejected_total() const; // stale-geometry drops
    // Wayland presents dropped because all 3 shm buffers were
    // still compositor-held (retained frame advanced, screen did
    // not). Always 0 on the X11 backend.
    uint64_t wl_buffer_busy_drops_total() const;
    bool ime_active() const;           // host text-input-v3 bound+enabled
    PhysicalInputStats physical_input_stats() const;

    // Benchmarks real DirectComposition hardware frame submission latency (microseconds)
    struct PerfMetrics {
        uint64_t frames = 0;
        double avg_us = 0.0;
        double p50_us = 0.0;
        double p99_us = 0.0;
        double fps = 0.0;
    };
    PerfMetrics benchmark_present(uint32_t width, uint32_t height, uint32_t frame_count, bool dirty_rect_only);

    std::vector<WindowSummary> list_windows() const;
    // Drop every tracked window (guest disconnected / VM stopped or
    // restarted): summaries from a previous boot must not linger.
    // Returns whether every destroy landed (parity item 286): on
    // Windows a destroy is a PostMessage that can fail, leaving the
    // entry tracked for a later clear/stop; Linux destroys
    // synchronously and always reports true.
    bool clear_windows();

    // Groups the window on the taskbar with its app's shortcut (AppUserModelID) and sets its icon.
    bool set_window_identity(uint64_t window_id, const std::string& app_user_model_id,
                             const std::string& icon_path);

    // Size of macOS windows on Windows: runtime points x scale = Windows pixels (1.0 to 3.0).
    // Without it a 150 % / 200 % Windows display showed Mac apps at their 100 % size, with text
    // far smaller than every Windows app. Windows follow on their next geometry update.
    // Returns whether the rescale landed (parity
    // item 288), like set_windows_visible above.
    bool set_ui_scale(float scale);
    float ui_scale() const;
    // Frame pixels per runtime point (2 on a HiDPI runtime screen). Frames are drawn at their
    // own size, never stretched to the window: a window partly outside the runtime's screen
    // only has that part's pixels, and stretching them over the whole window squashed it.
    void set_frame_density(float pixels_per_point);
    // The window's rectangle on the Windows desktop (pixels) as it is now, wherever the user
    // dragged it; false if there is no such window.
    bool window_screen_rect(uint64_t window_id, int& left, int& top, int& right, int& bottom) const;
    // The tracked guest origin (descriptor bounds) of a window, for
    // translating window-local pointer input to absolute guest
    // coordinates (parity item 299); false if untracked.
    bool window_guest_origin(uint64_t window_id, int& x, int& y) const;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace lsm::compositor
