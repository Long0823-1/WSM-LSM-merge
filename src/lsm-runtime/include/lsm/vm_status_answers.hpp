#pragma once
// Parity item 94: the VM status answer is the Linux
// contract -- GET /api/vm/status?name=<vm> (or ?vm=)
// answers that VM's own state, vm_name, current,
// installed, pid, exit_code, uptime_ms,
// qmp_reachable, guest_connected, open_windows,
// last_error, qemu_log_tail, vcpus, ram_mb,
// working_set_mb and platform, with an invalid VM
// name a 400. The Manager asks for the selected VM
// by name and treats the answer as that VM's own
// status. The Windows daemon instead ignored the
// name and always answered the served VM's status
// (no vm_name/current/installed/platform), so
// selecting another VM showed the served VM's state
// and memory as the selected VM's. The JSON lives
// here so both OSes pin it; the escaping, field
// order and state decision are the Linux daemon's
// verbatim, so Linux behaviour/strings are
// unchanged. Windows keeps its legacy_state/
// headless/reims_vgpu/compositor_gpu/audio_device
// diagnostics after the Linux fields (extra_json,
// served VM only) and its richer served-VM state
// vocabulary (starting/paused/waiting_for_guest/
// setup_attention, which the Manager renders).
#include <cstddef>
#include <sstream>
#include <string>

namespace lsm::runtime {

// The Linux daemon's esc(), verbatim.
inline std::string vm_status_json_escape(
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

// The Linux state decision, verbatim: a VM with no
// disks that is not running is not_installed, a
// running VM is ready only with its guest bridge
// connected (else booting), anything else stopped.
inline std::string vm_status_state(bool installed,
                                   bool running,
                                   bool guest_connected) {
    if (!installed && !running) return "not_installed";
    if (running) return guest_connected ? "ready" : "booting";
    return "stopped";
}

// Parity item 221: "installed" is the two disks, as
// the Linux daemon always judged it
// (vm_installed(): disk.qcow2 and opencore.qcow2
// both present; vm.toml alone proves nothing --
// reims-ctl writes it before macOS exists). The
// Windows served-VM status instead took its state
// from RuntimeHost, whose NotInstalled meant only
// "vm.toml missing", so a VM folder holding
// vm.toml but no (or one) disk answered
// installed:false with state "stopped" where
// Linux answers "not_installed", and the desktop
// and app-launch refusals below never fired (the
// desktop press even rewrote display_mode to
// "desktop" before the start failed). The disk
// judgement and the not-running served state live
// here so both OSes pin them; a running served VM
// keeps the Windows runtime vocabulary
// (starting/paused/waiting_for_guest/...), as
// before.
inline bool vm_disks_installed(
    bool system_disk_exists,
    bool opencore_disk_exists) {
    return system_disk_exists &&
           opencore_disk_exists;
}

inline std::string vm_status_served_state(
    bool installed, bool running,
    const std::string& runtime_state) {
    if (running) return runtime_state;
    return vm_status_state(installed, false, false);
}

struct VmStatus {
    std::string state = "stopped";
    std::string vm_name;
    bool current = false;
    bool installed = false;
    long long pid = 0;
    long long exit_code = 0;
    long long uptime_ms = 0;
    bool qmp_reachable = false;
    bool guest_connected = false;
    std::size_t open_windows = 0;
    std::string last_error;
    std::string qemu_log_tail;
    long long vcpus = 0;
    long long ram_mb = 0;
    long long working_set_mb = 0;
    std::string platform = "linux";
};

// The Linux answer, verbatim field order/spelling.
// extra_json (leading comma included) is inserted
// before the closing brace; Linux passes none.
inline std::string vm_status_json(
    const VmStatus& st,
    const std::string& extra_json = "") {
    std::ostringstream o;
    o << "{\"state\":\"" << st.state
      << "\",\"vm_name\":\""
      << vm_status_json_escape(st.vm_name)
      << "\",\"current\":" << (st.current ? "true" : "false")
      << ",\"installed\":" << (st.installed ? "true" : "false")
      << ",\"pid\":" << st.pid
      << ",\"exit_code\":" << st.exit_code
      << ",\"uptime_ms\":" << st.uptime_ms
      << ",\"qmp_reachable\":"
      << (st.qmp_reachable ? "true" : "false")
      << ",\"guest_connected\":"
      << (st.guest_connected ? "true" : "false")
      << ",\"open_windows\":" << st.open_windows
      << ",\"last_error\":\""
      << vm_status_json_escape(st.last_error)
      << "\",\"qemu_log_tail\":\""
      << vm_status_json_escape(st.qemu_log_tail)
      << "\",\"vcpus\":" << st.vcpus
      << ",\"ram_mb\":" << st.ram_mb
      << ",\"working_set_mb\":" << st.working_set_mb
      << ",\"platform\":\"" << st.platform << "\""
      << extra_json << "}";
    return o.str();
}

}  // namespace lsm::runtime
