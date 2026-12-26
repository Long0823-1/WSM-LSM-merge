#pragma once
// Parity item 88: the daemon diagnostic answers follow
// the Linux contract. GET /api/health answers
// {"status":"ok","version":"<kLsmVersion>",
// "service":"lsmd","platform":"<linux|windows>"} -- the
// Windows daemon hardcoded version "0.1.0" (stale since
// long before the current release) and omitted platform,
// so a version/platform probe read the wrong build.
// GET /api/vm/log and GET /api/vm/cmdline answer plain
// text (text/plain; charset=utf-8): the last 200 QEMU
// log lines and the raw QEMU command line. Windows
// wrapped both in JSON ({"log":...} with only 100
// lines, {"cmdline":...}), so the same fetch that
// prints the log/command on Linux printed escaped JSON
// on Windows. The shapes live here so both OSes pin
// them; Linux bytes are unchanged.
#include <string>

namespace lsm::runtime {

// The Linux health answer, verbatim field order.
inline std::string daemon_health_json(
    const std::string& version,
    const std::string& platform) {
    return "{\"status\":\"ok\",\"version\":\"" + version +
           "\",\"service\":\"lsmd\",\"platform\":\"" +
           platform + "\"}";
}

// QEMU log tail length and the plain-text content type
// both diagnostic answers carry, as on Linux.
inline constexpr int kDaemonVmLogTailLines = 200;
inline constexpr const char* kDaemonPlainTextContentType =
    "text/plain; charset=utf-8";

}  // namespace lsm::runtime
