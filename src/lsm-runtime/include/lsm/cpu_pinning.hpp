#pragma once
// QEMU vCPU thread pinning ("cpu_pinning": on / off), portable and
// header-only so both daemons and the tests can use it without OS
// headers.
//
// The Linux daemon pins each QEMU vCPU thread to its own host core
// and confines QEMU's emulator/reims/IO threads to a reserved tail
// of cores, so the hot vCPUs do not migrate across cores/NUMA nodes
// and rootless FPS does not drop (lsmd_linux.cpp apply_cpu_pinning,
// measured 2026-12-08). The setting is global, not per-VM, and
// defaults to on; turning it off restores every thread to all host
// cores. The Windows daemon applies the same plan with
// SetThreadGroupAffinity over the QEMU process's threads, identified
// by the same "CPU <n>/<accel>" thread names QEMU sets on both OSes.
//
// The plan below mirrors the Linux arithmetic exactly: hosts with
// fewer than 4 CPUs are left alone, the reserve is
// min(8, max(1, host_cpus/5)) tail cores, vCPU n goes to core
// n % (host_cpus - reserve), and every other thread gets the tail.
#include <algorithm>
#include <string>
#include <vector>

namespace lsm::runtime {

// Linux default (Settings::cpu_pinning): on unless explicitly off.
inline bool cpu_pinning_default() { return true; }

inline bool cpu_pinning_value_valid(const std::string& value) {
    return value == "on" || value == "off";
}

// Parse a persisted setting value the way the Linux daemon's
// load_settings does: only "on"/"off" change the value, anything
// else (missing file, unknown text) keeps the default.
inline bool cpu_pinning_parse(const std::string& text) {
    size_t b = text.find_first_not_of(" \t\r\n");
    if (b == std::string::npos) return cpu_pinning_default();
    size_t e = text.find_last_not_of(" \t\r\n");
    const std::string v = text.substr(b, e - b + 1);
    if (v == "on") return true;
    if (v == "off") return false;
    return cpu_pinning_default();
}

// Persisted form, matching the Linux settings line value.
inline std::string cpu_pinning_serialize(bool enabled) {
    return enabled ? "on\n" : "off\n";
}

// Parity item 267: a save counts only when the stream was good
// after close and the file reads back as exactly the serialized
// value just written. The parse above defaults to on for a
// missing or unreadable file, so judging by the parsed value
// alone would call a failed "off" save persisted; the exact
// bytes are the verdict, like the Linux settings save's
// read-back (save_settings) and items 248/252/253.
inline bool cpu_pinning_persisted(bool enabled, bool stream_good,
                                  const std::string& read_back,
                                  bool read_ok) {
    return stream_good && read_ok &&
           read_back == cpu_pinning_serialize(enabled);
}

// vCPU index from a QEMU thread name ("CPU 3/KVM", "CPU 3/WHPX"),
// or -1 for any other thread. Mirrors the Linux parse: the "CPU "
// prefix and the '/' separator are both required and the index must
// be a plain non-negative integer.
inline long long cpu_pinning_vcpu_index(const std::string& thread_name) {
    if (thread_name.rfind("CPU ", 0) != 0) return -1;
    const size_t slash = thread_name.find('/', 4);
    if (slash == std::string::npos || slash == 4) return -1;
    long long vcpu = 0;
    for (size_t i = 4; i < slash; ++i) {
        const char c = thread_name[i];
        if (c < '0' || c > '9') return -1;
        vcpu = vcpu * 10 + (c - '0');
        if (vcpu > 1000000) return -1;
    }
    return vcpu;
}

struct CpuPinningPlan {
    bool active = false;   // false: host too small, touch nothing
    long reserve = 0;      // tail cores for non-vCPU threads
    long vcpu_cores = 0;   // leading cores vCPUs are spread over
};

inline CpuPinningPlan cpu_pinning_plan(long host_cpus) {
    CpuPinningPlan plan;
    if (host_cpus < 4) return plan;
    plan.active = true;
    plan.reserve = std::min(8L, std::max(1L, host_cpus / 5));
    plan.vcpu_cores = host_cpus - plan.reserve;
    return plan;
}

// Host CPUs (global indices, 0-based) one QEMU thread may run on.
// Empty means "leave this thread alone" (host too small), exactly
// like the Linux daemon returning before touching any thread.
inline std::vector<int> cpu_pinning_cpus(bool enabled, long host_cpus,
                                         const std::string& thread_name) {
    const CpuPinningPlan plan = cpu_pinning_plan(host_cpus);
    if (!plan.active) return {};
    std::vector<int> cpus;
    if (!enabled) {
        for (long c = 0; c < host_cpus; ++c) cpus.push_back(static_cast<int>(c));
        return cpus;
    }
    const long long vcpu = cpu_pinning_vcpu_index(thread_name);
    if (vcpu >= 0) {
        cpus.push_back(static_cast<int>(vcpu % plan.vcpu_cores));
        return cpus;
    }
    for (long c = plan.vcpu_cores; c < host_cpus; ++c)
        cpus.push_back(static_cast<int>(c));
    return cpus;
}

}  // namespace lsm::runtime
