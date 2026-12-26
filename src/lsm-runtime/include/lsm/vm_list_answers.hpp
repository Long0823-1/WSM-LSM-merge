#pragma once
// Parity item 95: the VM list / VM settings run
// state is the Linux contract -- GET /api/vms and
// GET /api/vm/settings report a running VM as
// "running_headless" when it runs without its
// desktop window (WindowMode rootless apps) and
// "running" only with the desktop window, and the
// settings answer carries the matching "headless"
// flag. The Manager renders running_headless as
// "Running headless (rootless apps)" and running
// as "Running with desktop window" in the VM
// selector and the settings header. The Windows
// daemon instead always answered "running" in
// both places and hardcoded "headless":false in
// the settings answer, so a WindowMode VM (whose
// runtime windows the daemon hides) was shown as
// running with a desktop window that does not
// exist. The JSON lives here so both OSes pin it;
// the escaping, field order and state decision
// are the Linux daemon's verbatim, so Linux
// behaviour/strings are unchanged. Windows keeps
// its sorted VM order and derives headless from
// the VM's display mode (window mode hides the
// runtime windows; desktop mode shows them).
#include <sstream>
#include <string>
#include <vector>

namespace lsm::runtime {

// The Linux daemon's esc(), verbatim.
inline std::string vm_list_json_escape(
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

// The Linux state decision, verbatim:
// running ? (headless ? "running_headless"
//                     : "running")
//         : "stopped".
inline std::string vm_run_state(bool running,
                                bool headless) {
    return running
        ? (headless ? "running_headless" : "running")
        : "stopped";
}

struct VmListEntry {
    std::string name;
    bool current = false;
    bool running = false;
    bool headless = false;
};

// GET /api/vms, Linux field order verbatim.
inline std::string vm_list_json(
    const std::string& current,
    const std::vector<VmListEntry>& entries) {
    std::ostringstream o;
    o << "{\"ok\":true,\"current\":\""
      << vm_list_json_escape(current)
      << "\",\"vms\":[";
    bool first = true;
    for (const auto& e : entries) {
        if (!first) o << ",";
        first = false;
        o << "{\"name\":\""
          << vm_list_json_escape(e.name)
          << "\",\"current\":"
          << (e.current ? "true" : "false")
          << ",\"state\":\""
          << vm_run_state(e.running, e.headless)
          << "\"}";
    }
    o << "]}";
    return o.str();
}

}  // namespace lsm::runtime
