// Parity item 88: the daemon diagnostic answers
// (/api/health, /api/vm/log, /api/vm/cmdline) follow
// the Linux contract on both OSes. Linux bytes are
// pinned verbatim.
#include "lsm/daemon_diagnostic_answers.hpp"
#include "lsm/version.hpp"

#include <cassert>
#include <iostream>
#include <string>

int main() {
    using namespace lsm::runtime;

    // Health: real build version and platform, Linux
    // field order and spelling.
    assert(daemon_health_json(lsm::kLsmVersion, "linux") ==
           std::string("{\"status\":\"ok\",\"version\":\"") +
               lsm::kLsmVersion +
               "\",\"service\":\"lsmd\",\"platform\":"
               "\"linux\"}");
    assert(daemon_health_json(lsm::kLsmVersion,
                              "windows") ==
           std::string("{\"status\":\"ok\",\"version\":\"") +
               lsm::kLsmVersion +
               "\",\"service\":\"lsmd\",\"platform\":"
               "\"windows\"}");
    // The stale hardcoded Windows version is gone.
    assert(daemon_health_json(lsm::kLsmVersion, "windows")
               .find("0.1.0") == std::string::npos);

    // Log/cmdline: plain text, 200-line tail, as Linux.
    assert(kDaemonVmLogTailLines == 200);
    assert(std::string(kDaemonPlainTextContentType) ==
           "text/plain; charset=utf-8");

    std::cout << "lsm_daemon_diagnostic_answers_tests: ok\n";
    return 0;
}
