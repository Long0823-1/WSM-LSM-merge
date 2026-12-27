#pragma once
// Parity item 80: the `lsm setup-progress [--watch]` report.
//
// Linux formats the daemon's GET /api/setup/progress JSON as a
// human stage report (bar, stage x/10, elapsed, title/detail,
// measured bytes, indeterminate note, error + resumable on
// failure) and exits 1 on a failed job -- watched or not --
// while --watch polls until the job is ready/idle/failed.
// Windows dumped the raw JSON instead, polled every 2 s, and
// decided failure by a "failed":true field the provisioner
// progress JSON never emits (it reports state:"failed"; only
// the import record carries failed:true), so a failed fresh
// install watched on Windows exited 0 and an unwatched one
// always exited 0.
//
// The formatting/decision arithmetic is the Linux CLI's,
// extracted verbatim (including its naive first-occurrence
// field extraction) so both CLIs print and exit identically.
#include <algorithm>
#include <cstdlib>
#include <sstream>
#include <string>

namespace lsm::runtime {

inline std::string setup_progress_cli_field(const std::string& json,
                                            const std::string& key) {
    const std::string needle = "\"" + key + "\":\"";
    auto p = json.find(needle);
    if (p == std::string::npos) return {};
    p += needle.size();
    const auto e = json.find('"', p);
    return e == std::string::npos ? "" : json.substr(p, e - p);
}

inline long long setup_progress_cli_number(const std::string& json,
                                           const std::string& key) {
    const std::string needle = "\"" + key + "\":";
    const auto p = json.find(needle);
    if (p == std::string::npos) return 0;
    return std::atoll(json.c_str() + p + needle.size());
}

inline std::string setup_progress_cli_state(const std::string& json) {
    return setup_progress_cli_field(json, "state");
}

// The Linux report text for one progress JSON snapshot,
// including the error/resumable lines on failure.
inline std::string setup_progress_cli_format(const std::string& json) {
    static const char* stages[] = {
        "preflight", "download", "vm-create", "installer-prep",
        "macos-install", "offline-provisioning", "first-boot",
        "desktop-check", "guest-sync", "done"};
    long long idx = setup_progress_cli_number(json, "stage_index");
    long long count = setup_progress_cli_number(json, "stage_count");
    if (count <= 0) count = 10;
    if (idx <= 0) idx = 1;
    const long long elapsed =
        setup_progress_cli_number(json, "elapsed_sec");
    const std::string state = setup_progress_cli_state(json);
    std::ostringstream o;
    o << "[";
    for (long long i = 1; i <= count; ++i)
        o << (i < idx || state == "ready"
                  ? "#"
                  : (i == idx ? (state == "failed" ? "x" : ">") : "."));
    o << "] stage " << idx << "/" << count << " "
      << setup_progress_cli_field(json, "stage") << " ("
      << stages[std::min<long long>(idx, 10) - 1] << ")"
      << "  elapsed " << elapsed / 60 << "m " << elapsed % 60 << "s"
      << "  state=" << state << "\n";
    o << "  " << setup_progress_cli_field(json, "title");
    const std::string detail = setup_progress_cli_field(json, "detail");
    if (!detail.empty()) o << " \u2014 " << detail;
    const long long bytes = setup_progress_cli_number(json, "bytes_done");
    if (bytes > 0) o << "  [" << (bytes / 1000000000.0) << " GB measured]";
    if (json.find("\"indeterminate\":true") != std::string::npos &&
        state != "ready")
        o << "  (stage progress indeterminate)";
    o << "\n";
    if (state == "failed") {
        o << "  error: " << setup_progress_cli_field(json, "error") << "\n";
        o << "  resumable: "
          << (json.find("\"resumable\":true") != std::string::npos
                  ? "yes \u2014 re-enter settings in Manager/CLI to resume"
                  : "no")
          << "\n";
    }
    return o.str();
}

// Exit code for one snapshot, or -1 to keep watching. A failed
// job exits 1 watched or not; unwatched always stops; watched
// stops on ready/idle.
inline int setup_progress_cli_exit_code(const std::string& json,
                                        bool watch) {
    const std::string state = setup_progress_cli_state(json);
    if (state == "failed") return 1;
    if (!watch || state == "ready" || state == "idle") return 0;
    return -1;
}

// Parity item 150: the progress
// guidance lines the commands that
// start background work print after
// the daemon accepts it. Linux names
// the command that shows the progress
// in all three places:
//   Setup started. Progress: lsm manager --setup
//   Install started in the background. Progress: lsm setup-progress --watch
//   Repair running; progress: lsm setup-progress --watch
// Windows pointed two of them at the
// raw endpoint instead ("Progress:
// GET /api/setup/progress", not a
// command a user can run) and named
// setup-progress for the first, so
// the same command's guidance line
// differed and two of them gave no
// runnable next step. Both CLIs now
// print the Linux lines through here.
inline const char* setup_started_message() {
    return "Setup started. Progress: lsm manager --setup\n";
}

inline const char* install_started_message() {
    return "Install started in the background. "
           "Progress: lsm setup-progress --watch\n";
}

inline const char* repair_running_message() {
    return "Repair running; progress: "
           "lsm setup-progress --watch\n";
}

}  // namespace lsm::runtime
