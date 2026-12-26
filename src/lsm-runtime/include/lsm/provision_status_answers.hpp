#pragma once
// Parity item 97: GET /api/provision/status is
// the Linux alias of GET /api/setup/progress --
// one handler answers both with the setup
// progress JSON (item 96), and the Manager's
// status pill reads running / stage_index /
// stage_total / stage_name / title from the
// alias to show "Installing - stage x/y". The
// Windows daemon instead answered the alias
// from its legacy ProvisionState (running /
// stage / percent / exit_code / reims_ctl_ready
// / qemu_ready / vm_exists / logs), which only
// the template-save job drives, so during a
// fresh install or import the pill never showed
// the installing stage and the alias disagreed
// with /api/setup/progress. Both daemons now
// classify the two paths through
// setup_progress_endpoint (Linux bytes
// unchanged); Windows keeps its legacy fields
// after the Linux fields (legacy_running /
// legacy_stage / legacy_percent for the ones
// whose names the Linux answer already uses,
// exit_code / reims_ctl_ready / qemu_ready /
// logs verbatim) so the template-save job
// stays observable on both paths.
#include <sstream>
#include <string>
#include <vector>

namespace lsm::runtime {

// The two paths the Linux daemon answers with
// the setup progress JSON.
inline bool setup_progress_endpoint(
    const std::string& path) {
    return path == "/api/setup/progress" ||
           path == "/api/provision/status";
}

// Windows-only legacy provision job state (the
// template-save command), appended after the
// Linux fields.
struct LegacyProvisionStatus {
    bool running = false;
    std::string stage = "idle";
    int percent = 0;
    int exit_code = 0;
    bool reims_ctl_ready = false;
    bool qemu_ready = false;
    std::vector<std::string> logs;
};

// The Windows daemon's json_escape_str,
// verbatim (the escaping the legacy answer
// always used for stage/logs).
inline std::string provision_status_json_escape(
    const std::string& s) {
    std::string out;
    out.reserve(s.size() + 16);
    for (unsigned char c : s) {
        switch (c) {
            case '"': out += "\\\""; break;
            case '\\': out += "\\\\"; break;
            case '\n': out += "\\n"; break;
            case '\r': break;
            case '\t': out += "\\t"; break;
            default:
                if (c >= 0x20)
                    out.push_back(
                        static_cast<char>(c));
                break;
        }
    }
    return out;
}

inline std::string provision_status_legacy_extra(
    const LegacyProvisionStatus& legacy) {
    auto boolean = [](bool v) {
        return v ? "true" : "false";
    };
    std::ostringstream o;
    o << ",\"legacy_running\":"
      << boolean(legacy.running)
      << ",\"legacy_stage\":\""
      << provision_status_json_escape(legacy.stage)
      << "\",\"legacy_percent\":" << legacy.percent
      << ",\"exit_code\":" << legacy.exit_code
      << ",\"reims_ctl_ready\":"
      << boolean(legacy.reims_ctl_ready)
      << ",\"qemu_ready\":"
      << boolean(legacy.qemu_ready) << ",\"logs\":[";
    for (size_t i = 0; i < legacy.logs.size(); ++i)
        o << (i ? "," : "") << "\""
          << provision_status_json_escape(
                 legacy.logs[i])
          << "\"";
    o << "]";
    return o.str();
}

// Splice the legacy fields in before the
// closing brace of the Linux answer, so the
// Linux fields keep their order and bytes.
inline std::string provision_status_with_legacy(
    const std::string& progress_json,
    const LegacyProvisionStatus& legacy) {
    if (progress_json.empty() ||
        progress_json.back() != '}')
        return progress_json;
    return progress_json.substr(
               0, progress_json.size() - 1) +
           provision_status_legacy_extra(legacy) +
           "}";
}

}  // namespace lsm::runtime
