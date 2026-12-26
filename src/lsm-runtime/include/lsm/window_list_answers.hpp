#pragma once
// Parity item 92: the WindowMode window list is the
// Linux contract -- GET /api/windows and its alias
// GET /api/stream/windows answer the same JSON array
// of window summaries (window_id, pid, title, x, y,
// width, height, visible, focused, frames_presented,
// monitor, host_scale, zoom, minimized, frame_width,
// frame_height), and the list is empty unless the
// display mode is window, the rootless windows are
// visible, and the guest bridge is connected for the
// named VM (?vm= / ?name=, else the served VM). The
// Windows daemon instead answered /api/windows with
// its own smaller shape (id/frames, no geometry or
// focus), interpolated the title unescaped (a quote
// in a window title broke the JSON the Manager
// parses for its running-apps set), ignored the
// named VM and the display mode (the served VM's
// windows were reported for whichever VM was
// selected, and in desktop mode too), and answered
// the /api/stream/windows alias with streamer debug
// JSON. The JSON arithmetic lives here so both OSes
// pin it; the escaping, field order and number
// formatting are the Linux daemon's verbatim, so
// Linux behaviour/strings are unchanged.
#include <cstdint>
#include <sstream>
#include <string>
#include <vector>

namespace lsm::runtime {

struct WindowListEntry {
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
    std::string monitor;
    double host_scale = 1.0;
    double zoom = 1.0;
    bool minimized = false;
    int32_t frame_width = 0;
    int32_t frame_height = 0;
};

// The Linux daemon's esc(), verbatim.
inline std::string window_list_json_escape(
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

// The Linux window-list answer, verbatim.
inline std::string window_list_json(
    const std::vector<WindowListEntry>& windows) {
    std::ostringstream o;
    o << "[";
    bool first = true;
    for (const auto& w : windows) {
        if (!first) o << ',';
        first = false;
        o << "{\"window_id\":" << w.window_id
          << ",\"pid\":" << w.pid
          << ",\"title\":\"" << window_list_json_escape(w.title)
          << "\",\"x\":" << w.x
          << ",\"y\":" << w.y
          << ",\"width\":" << w.width
          << ",\"height\":" << w.height
          << ",\"visible\":" << (w.visible ? "true" : "false")
          << ",\"focused\":" << (w.focused ? "true" : "false")
          << ",\"frames_presented\":" << w.frames_presented
          << ",\"monitor\":\""
          << window_list_json_escape(w.monitor)
          << "\",\"host_scale\":" << w.host_scale
          << ",\"zoom\":" << w.zoom
          << ",\"minimized\":" << (w.minimized ? "true" : "false")
          << ",\"frame_width\":" << w.frame_width
          << ",\"frame_height\":" << w.frame_height << "}";
    }
    o << "]";
    return o.str();
}

// The Linux window-list endpoints, verbatim:
// /api/stream/windows is an alias of /api/windows.
inline bool window_list_endpoint(const std::string& path) {
    return path == "/api/windows" ||
           path == "/api/stream/windows";
}

// The Linux gating, verbatim: no list outside window
// mode, while the rootless windows are hidden, or
// while the guest bridge is not connected for the
// named VM.
inline bool window_list_shown(const std::string& display_mode,
                              bool windows_visible,
                              bool bridge_for_vm) {
    return display_mode == "window" && windows_visible &&
           bridge_for_vm;
}

}  // namespace lsm::runtime
