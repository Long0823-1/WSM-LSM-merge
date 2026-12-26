#pragma once
// Parity item 93: the WindowMode stream status is
// the Linux contract -- GET /api/stream/status
// answers guest_connected, compositor_running,
// display_mode, rootless_visible, the rootless
// backend/scale fields, agent_version,
// presented_total/present_rejected_total/
// presented_fps, the guest-bridge frame/event and
// guest-agent pipeline counters, physical_input and
// monitors. The Windows daemon instead answered its
// own streamer shape (watching/launching/windows/
// frames/transport), so a diagnostic fetch that
// reads guest_connected/presented_fps/agent_version
// on Linux read absent fields on Windows even though
// the Windows guest bridge and compositor track the
// same counters. The JSON arithmetic lives here so
// both OSes pin it; the escaping, field order and
// number formatting are the Linux daemon's verbatim,
// so Linux behaviour/strings are unchanged. Windows
// keeps its streamer fields after the Linux fields
// (extra_json).
#include <cstdint>
#include <sstream>
#include <string>
#include <vector>

namespace lsm::runtime {

// The Linux daemon's esc(), verbatim.
inline std::string stream_status_json_escape(
    const std::string& s) {
    std::string o;
    for (char c : s) {
        if (c == '"' || c == '\\') o += '\\';
        if (c == '\n') o += "\\n";
        else if (c == '\r') o += "\\r";
        else o += c;
    }
    return o;
}

// The Linux physical-input diagnostics object,
// verbatim field order/spelling. The counters are
// the compositor's PhysicalInputStats fields.
struct StreamPhysicalInput {
    uint64_t wl_pointer_enter = 0;
    uint64_t wl_pointer_leave = 0;
    uint64_t wl_pointer_motion = 0;
    uint64_t wl_pointer_button = 0;
    uint64_t wl_pointer_axis = 0;
    uint64_t wl_keyboard_enter = 0;
    uint64_t wl_keyboard_leave = 0;
    uint64_t wl_keyboard_key = 0;
    uint64_t wl_keyboard_modifiers = 0;
    uint64_t wl_seat_capabilities_events = 0;
    uint32_t wl_seat_capabilities = 0;
    bool wl_pointer_bound = false;
    bool wl_keyboard_bound = false;
    uint64_t wl_button_forwarded = 0;
    uint64_t wl_button_consumed_traffic_light = 0;
    uint64_t wl_button_consumed_move_resize = 0;
    uint64_t wl_button_dropped_no_window = 0;
    uint64_t wl_button_release_swallowed = 0;
    uint64_t wl_key_forwarded = 0;
    uint64_t wl_key_dropped_no_window = 0;
    uint64_t wl_key_dropped_preedit = 0;
    uint64_t wl_key_dropped_unmapped = 0;
    uint64_t wl_key_release_swallowed = 0;
    uint64_t wl_text_commit_forwarded = 0;
    uint64_t wl_leave_stale_ignored = 0;
    uint64_t x11_button = 0;
    uint64_t x11_key = 0;
    uint64_t x11_motion = 0;
    uint64_t x11_focus_in = 0;
    uint64_t x11_focus_out = 0;
    uint64_t x11_button_forwarded = 0;
    uint64_t x11_key_forwarded = 0;
    uint64_t x11_button_consumed_traffic_light = 0;
    uint64_t x11_button_release_swallowed = 0;
    uint64_t x11_key_dropped_unmapped = 0;
    uint64_t x11_text_commit_forwarded = 0;
    uint64_t wl_pointer_window = 0;
    uint64_t wl_keyboard_window = 0;
    bool ime_preedit_active = false;
    uint64_t last_unix_ms = 0;
    std::string last_kind;
    uint64_t last_window_id = 0;
};

inline std::string stream_physical_input_json(
    const StreamPhysicalInput& st) {
    std::ostringstream o;
    o << "{\"wl_pointer_enter\":" << st.wl_pointer_enter
      << ",\"wl_pointer_leave\":" << st.wl_pointer_leave
      << ",\"wl_pointer_motion\":" << st.wl_pointer_motion
      << ",\"wl_pointer_button\":" << st.wl_pointer_button
      << ",\"wl_pointer_axis\":" << st.wl_pointer_axis
      << ",\"wl_keyboard_enter\":" << st.wl_keyboard_enter
      << ",\"wl_keyboard_leave\":" << st.wl_keyboard_leave
      << ",\"wl_keyboard_key\":" << st.wl_keyboard_key
      << ",\"wl_keyboard_modifiers\":"
      << st.wl_keyboard_modifiers
      << ",\"wl_seat_capabilities_events\":"
      << st.wl_seat_capabilities_events
      << ",\"wl_seat_capabilities\":"
      << st.wl_seat_capabilities
      << ",\"wl_pointer_bound\":"
      << (st.wl_pointer_bound ? "true" : "false")
      << ",\"wl_keyboard_bound\":"
      << (st.wl_keyboard_bound ? "true" : "false")
      << ",\"wl_button_forwarded\":"
      << st.wl_button_forwarded
      << ",\"wl_button_consumed_traffic_light\":"
      << st.wl_button_consumed_traffic_light
      << ",\"wl_button_consumed_move_resize\":"
      << st.wl_button_consumed_move_resize
      << ",\"wl_button_dropped_no_window\":"
      << st.wl_button_dropped_no_window
      << ",\"wl_button_release_swallowed\":"
      << st.wl_button_release_swallowed
      << ",\"wl_key_forwarded\":" << st.wl_key_forwarded
      << ",\"wl_key_dropped_no_window\":"
      << st.wl_key_dropped_no_window
      << ",\"wl_key_dropped_preedit\":"
      << st.wl_key_dropped_preedit
      << ",\"wl_key_dropped_unmapped\":"
      << st.wl_key_dropped_unmapped
      << ",\"wl_key_release_swallowed\":"
      << st.wl_key_release_swallowed
      << ",\"wl_text_commit_forwarded\":"
      << st.wl_text_commit_forwarded
      << ",\"wl_leave_stale_ignored\":"
      << st.wl_leave_stale_ignored
      << ",\"x11_button\":" << st.x11_button
      << ",\"x11_key\":" << st.x11_key
      << ",\"x11_motion\":" << st.x11_motion
      << ",\"x11_focus_in\":" << st.x11_focus_in
      << ",\"x11_focus_out\":" << st.x11_focus_out
      << ",\"x11_button_forwarded\":"
      << st.x11_button_forwarded
      << ",\"x11_key_forwarded\":"
      << st.x11_key_forwarded
      << ",\"x11_button_consumed_traffic_light\":"
      << st.x11_button_consumed_traffic_light
      << ",\"x11_button_release_swallowed\":"
      << st.x11_button_release_swallowed
      << ",\"x11_key_dropped_unmapped\":"
      << st.x11_key_dropped_unmapped
      << ",\"x11_text_commit_forwarded\":"
      << st.x11_text_commit_forwarded
      << ",\"wl_pointer_window\":" << st.wl_pointer_window
      << ",\"wl_keyboard_window\":"
      << st.wl_keyboard_window
      << ",\"ime_preedit_active\":"
      << (st.ime_preedit_active ? "true" : "false")
      << ",\"last_unix_ms\":" << st.last_unix_ms
      << ",\"last_kind\":\""
      << stream_status_json_escape(st.last_kind)
      << "\",\"last_window_id\":" << st.last_window_id
      << "}";
    return o.str();
}

// The Linux monitors array, verbatim.
struct StreamMonitor {
    std::string name;
    int32_t x = 0;
    int32_t y = 0;
    int32_t width = 0;
    int32_t height = 0;
    double scale = 1.0;
    double dpi = 96.0;
    bool primary = false;
};

inline std::string stream_monitors_json(
    const std::vector<StreamMonitor>& monitors) {
    std::ostringstream o;
    o << "[";
    bool first = true;
    for (const auto& m : monitors) {
        if (!first) o << ',';
        first = false;
        o << "{\"name\":\""
          << stream_status_json_escape(m.name)
          << "\",\"x\":" << m.x << ",\"y\":" << m.y
          << ",\"width\":" << m.width
          << ",\"height\":" << m.height
          << ",\"scale\":" << m.scale
          << ",\"dpi\":" << m.dpi
          << ",\"primary\":"
          << (m.primary ? "true" : "false") << "}";
    }
    o << "]";
    return o.str();
}

struct StreamStatus {
    bool guest_connected = false;
    bool compositor_running = false;
    std::string display_mode;
    bool rootless_visible = false;
    std::string rootless_backend;
    std::string rootless_backend_active;
    std::string rootless_backend_note;
    std::string rootless_scale;
    double host_scale = 0;
    double effective_scale = 0;
    double guest_density = 0;
    std::string agent_version;
    std::string display;
    std::string wayland_display;
    uint64_t presented_total = 0;
    uint64_t present_rejected_total = 0;
    double presented_fps = 0;
    bool ime_active = false;
    uint64_t frames_received = 0;
    uint64_t events_sent = 0;
    uint64_t wl_buffer_busy_drops_total = 0;
    uint64_t guest_stream_complete = 0;
    uint64_t guest_win_complete = 0;
    uint64_t guest_coalesced = 0;
    uint64_t guest_frames_sent = 0;
    uint64_t guest_dirty_rect_seen = 0;
    uint64_t guest_dirty_rect_full = 0;
    uint64_t guest_dirty_rect_used = 0;
    uint64_t guest_dirty_rect_rows = 0;
    uint64_t guest_dirty_rect_frame_rows = 0;
    StreamPhysicalInput physical_input;
    std::vector<StreamMonitor> monitors;
    // OS-specific fields appended after the Linux
    // fields, each already comma-prefixed
    // (",\"watching\":true"); empty on Linux.
    std::string extra_json;
};

// The Linux presented-fps sampling, verbatim: the
// rate over the interval since the previous sample,
// resampled only when that interval exceeds 0.2 s.
// prev_at_secs == 0 means no previous sample.
inline double stream_presented_fps(
    uint64_t& prev_presented, double& prev_at_secs,
    uint64_t presented, double now_secs) {
    double fps = 0;
    if (prev_at_secs != 0) {
        const double secs = now_secs - prev_at_secs;
        if (secs > 0.2)
            fps = static_cast<double>(
                      presented - prev_presented) /
                  secs;
    }
    if (prev_at_secs == 0 || now_secs - prev_at_secs > 0.2) {
        prev_presented = presented;
        prev_at_secs = now_secs;
    }
    return fps;
}

// The Linux stream-status answer, verbatim.
inline std::string stream_status_json(
    const StreamStatus& s) {
    return std::string("{\"guest_connected\":") +
        (s.guest_connected ? "true" : "false") +
        ",\"compositor_running\":" +
        (s.compositor_running ? "true" : "false") +
        ",\"display_mode\":\"" + s.display_mode +
        "\",\"rootless_visible\":" +
        (s.rootless_visible ? "true" : "false") +
        ",\"rootless_backend\":\"" + s.rootless_backend +
        "\",\"rootless_backend_active\":\"" +
        s.rootless_backend_active +
        "\",\"rootless_backend_note\":\"" +
        stream_status_json_escape(
            s.rootless_backend_note) +
        "\",\"rootless_scale\":\"" + s.rootless_scale +
        "\",\"host_scale\":" +
        std::to_string(s.host_scale) +
        ",\"effective_scale\":" +
        std::to_string(s.effective_scale) +
        ",\"guest_density\":" +
        std::to_string(s.guest_density) +
        ",\"agent_version\":\"" +
        stream_status_json_escape(s.agent_version) +
        "\",\"display\":\"" +
        stream_status_json_escape(s.display) +
        "\",\"wayland_display\":\"" +
        stream_status_json_escape(s.wayland_display) +
        "\",\"presented_total\":" +
        std::to_string(s.presented_total) +
        ",\"present_rejected_total\":" +
        std::to_string(s.present_rejected_total) +
        ",\"presented_fps\":" +
        std::to_string(s.presented_fps) +
        ",\"ime_active\":" +
        (s.ime_active ? "true" : "false") +
        ",\"frames_received\":" +
        std::to_string(s.frames_received) +
        ",\"events_sent\":" +
        std::to_string(s.events_sent) +
        ",\"wl_buffer_busy_drops_total\":" +
        std::to_string(s.wl_buffer_busy_drops_total) +
        ",\"guest_stream_complete\":" +
        std::to_string(s.guest_stream_complete) +
        ",\"guest_win_complete\":" +
        std::to_string(s.guest_win_complete) +
        ",\"guest_coalesced\":" +
        std::to_string(s.guest_coalesced) +
        ",\"guest_frames_sent\":" +
        std::to_string(s.guest_frames_sent) +
        ",\"guest_dirty_rect_seen\":" +
        std::to_string(s.guest_dirty_rect_seen) +
        ",\"guest_dirty_rect_full\":" +
        std::to_string(s.guest_dirty_rect_full) +
        ",\"guest_dirty_rect_used\":" +
        std::to_string(s.guest_dirty_rect_used) +
        ",\"guest_dirty_rect_rows\":" +
        std::to_string(s.guest_dirty_rect_rows) +
        ",\"guest_dirty_rect_frame_rows\":" +
        std::to_string(s.guest_dirty_rect_frame_rows) +
        ",\"physical_input\":" +
        stream_physical_input_json(s.physical_input) +
        ",\"monitors\":" +
        stream_monitors_json(s.monitors) +
        s.extra_json + "}";
}

}  // namespace lsm::runtime
