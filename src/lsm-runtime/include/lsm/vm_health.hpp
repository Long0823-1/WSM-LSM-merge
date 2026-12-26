#pragma once
#include <cctype>
#include <cstdint>
#include <string>
namespace lsm::runtime {
inline std::string qmp_status_name(const std::string& json) {
    auto pos = json.find("\"status\"");
    if (pos == std::string::npos || (pos = json.find(':', pos + 8)) == std::string::npos) return {};
    do { ++pos; } while (pos < json.size() && std::isspace(static_cast<unsigned char>(json[pos])));
    if (pos >= json.size() || json[pos] != '"') return {};
    const auto end = json.find('"', ++pos);
    return end == std::string::npos ? std::string{} : json.substr(pos, end - pos);
}
inline bool unexpected_setup_stop(const std::string& state) {
    return state == "paused" || state == "internal-error" || state == "io-error" || state == "guest-panicked";
}
// A qcow2 at the Setup Assistant Country screen keeps allocating small clusters
// (measured on G83 2026-12-26: 64-128 KiB every ~45 s), so "size unchanged for
// 120 s" never held and first-boot detection stalled for hours. Quiet means the
// growth over the window is negligible next to install-time growth (GB/min).
inline bool setup_disk_quiet(uint64_t growth_bytes) {
    return growth_bytes <= 16ull * 1024 * 1024;
}
}
