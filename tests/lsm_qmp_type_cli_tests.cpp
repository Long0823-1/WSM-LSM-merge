// Parity item 85: `lsm qmp-type <text>` joins every argument
// with single spaces and types it exactly as given on both
// OSes (no Ctrl+C prefix, no appended newline, exit code is
// the typing result). Linux behaviour/strings unchanged.
#include "lsm/qmp_type_cli.hpp"

#include <cassert>
#include <iostream>
#include <string>

int main() {
    using namespace lsm::runtime;

    // One argument is typed as-is.
    assert(qmp_type_cli_text({"hello"}) == "hello");
    // Later words are kept, joined with single spaces -- the
    // Windows CLI used to drop everything after argv[2].
    assert(qmp_type_cli_text({"hello", "world"}) == "hello world");
    assert(qmp_type_cli_text({"ls", "-la", "/tmp"}) == "ls -la /tmp");
    // No newline is appended and none is stripped: an explicit
    // trailing newline in the argument survives untouched.
    assert(qmp_type_cli_text({"echo", "hi\n"}) == "echo hi\n");
    // Empty input stays empty so the caller reports usage.
    assert(qmp_type_cli_text({}).empty());
    assert(std::string(qmp_type_cli_usage()) ==
           "usage: lsm qmp-type <text>\n");
    assert(std::string(qmp_type_cli_failure_message()) ==
           "QMP type failed.\n");

    std::cout << "lsm_qmp_type_cli_tests: ok\n";
    return 0;
}
