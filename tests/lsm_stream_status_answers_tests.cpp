// Parity item 93: the WindowMode stream status
// follows the Linux contract on both OSes --
// GET /api/stream/status answers guest_connected,
// compositor_running, display_mode,
// rootless_visible, the rootless backend/scale
// fields, agent_version, presented totals/fps, the
// guest-bridge and guest-agent counters,
// physical_input and monitors (Linux field
// order/spelling and number formatting), with the
// Windows streamer fields after the Linux fields.
// Linux JSON bytes are pinned verbatim.
#include "lsm/stream_status_answers.hpp"

#include <cassert>
#include <iostream>
#include <string>

int main() {
    using namespace lsm::runtime;

    // Defaults: the idle answer, Linux bytes verbatim
    // (std::to_string double spelling included).
    const std::string idle =
        stream_status_json(StreamStatus{});
    assert(idle.rfind(
               "{\"guest_connected\":false,"
               "\"compositor_running\":false,"
               "\"display_mode\":\"\","
               "\"rootless_visible\":false,"
               "\"rootless_backend\":\"\","
               "\"rootless_backend_active\":\"\","
               "\"rootless_backend_note\":\"\","
               "\"rootless_scale\":\"\","
               "\"host_scale\":0.000000,"
               "\"effective_scale\":0.000000,"
               "\"guest_density\":0.000000,"
               "\"agent_version\":\"\","
               "\"display\":\"\","
               "\"wayland_display\":\"\","
               "\"presented_total\":0,"
               "\"present_rejected_total\":0,"
               "\"presented_fps\":0.000000,"
               "\"ime_active\":false,"
               "\"frames_received\":0,"
               "\"events_sent\":0,"
               "\"wl_buffer_busy_drops_total\":0,"
               "\"guest_stream_complete\":0,"
               "\"guest_win_complete\":0,"
               "\"guest_coalesced\":0,"
               "\"guest_frames_sent\":0,"
               "\"guest_dirty_rect_seen\":0,"
               "\"guest_dirty_rect_full\":0,"
               "\"guest_dirty_rect_used\":0,"
               "\"guest_dirty_rect_rows\":0,"
               "\"guest_dirty_rect_frame_rows\":0,"
               "\"physical_input\":"
               "{\"wl_pointer_enter\":0,",
               0) == 0);
    assert(idle.find("\"last_kind\":\"\","
                     "\"last_window_id\":0},"
                     "\"monitors\":[]}") !=
           std::string::npos);

    // A live status: values land in their Linux
    // fields, the note/version escape the Linux way,
    // and the Windows extra fields follow the Linux
    // fields.
    StreamStatus st;
    st.guest_connected = true;
    st.compositor_running = true;
    st.display_mode = "window";
    st.rootless_visible = true;
    st.rootless_backend = "auto";
    st.rootless_backend_active = "directcomposition";
    st.rootless_backend_note = "note \"quoted\"";
    st.rootless_scale = "auto";
    st.host_scale = 1.25;
    st.effective_scale = 1.25;
    st.guest_density = 2;
    st.agent_version = "0.3.34";
    st.presented_total = 987;
    st.present_rejected_total = 3;
    st.presented_fps = 59.5;
    st.frames_received = 1000;
    st.events_sent = 40;
    st.guest_stream_complete = 900;
    st.guest_dirty_rect_rows = 12;
    st.physical_input.wl_pointer_enter = 2;
    st.physical_input.last_kind = "button";
    st.physical_input.last_window_id = 42;
    StreamMonitor m;
    m.name = "primary";
    m.width = 1920;
    m.height = 1080;
    m.scale = 1.25;
    m.dpi = 120;
    m.primary = true;
    st.monitors.push_back(m);
    st.extra_json = ",\"watching\":true,"
                    "\"transport\":\"vnc\"";
    const std::string live = stream_status_json(st);
    assert(live.find("\"guest_connected\":true,"
                     "\"compositor_running\":true,"
                     "\"display_mode\":\"window\","
                     "\"rootless_visible\":true") !=
           std::string::npos);
    assert(live.find("\"rootless_backend_note\":"
                     "\"note \\\"quoted\\\"\"") !=
           std::string::npos);
    assert(live.find("\"host_scale\":1.250000,"
                     "\"effective_scale\":1.250000,"
                     "\"guest_density\":2.000000,"
                     "\"agent_version\":\"0.3.34\"") !=
           std::string::npos);
    assert(live.find("\"presented_total\":987,"
                     "\"present_rejected_total\":3,"
                     "\"presented_fps\":59.500000") !=
           std::string::npos);
    assert(live.find("\"frames_received\":1000,"
                     "\"events_sent\":40") !=
           std::string::npos);
    assert(live.find("\"guest_stream_complete\":900") !=
           std::string::npos);
    assert(live.find("\"guest_dirty_rect_rows\":12") !=
           std::string::npos);
    assert(live.find("\"wl_pointer_enter\":2") !=
           std::string::npos);
    assert(live.find("\"last_kind\":\"button\","
                     "\"last_window_id\":42}") !=
           std::string::npos);
    assert(live.find("\"monitors\":[{\"name\":"
                     "\"primary\",\"x\":0,\"y\":0,"
                     "\"width\":1920,\"height\":1080,"
                     "\"scale\":1.25,\"dpi\":120,"
                     "\"primary\":true}]") !=
           std::string::npos);
    // The tail is 35 chars (item 268: this said 34
    // while assert() was compiled out in Release CI).
    assert(live.size() >= 35 &&
           live.substr(live.size() - 35) ==
               ",\"watching\":true,"
               "\"transport\":\"vnc\"}");

    // Item 93: the presented-fps sampling, Linux
    // verbatim -- first sample and samples within
    // 0.2 s report 0 and keep the baseline; a later
    // sample rates over the whole interval.
    uint64_t prev_presented = 0;
    double prev_at = 0;
    assert(stream_presented_fps(prev_presented, prev_at,
                                100, 10.0) == 0);
    assert(prev_presented == 100 && prev_at == 10.0);
    assert(stream_presented_fps(prev_presented, prev_at,
                                110, 10.1) == 0);
    assert(prev_presented == 100 && prev_at == 10.0);
    assert(stream_presented_fps(prev_presented, prev_at,
                                160, 11.0) == 60.0);
    assert(prev_presented == 160 && prev_at == 11.0);

    std::cout << "stream status answers tests passed\n";
    return 0;
}
