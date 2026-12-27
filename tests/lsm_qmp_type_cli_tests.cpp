// Parity item 85: `lsm qmp-type <text>` joins every argument
// with single spaces and types it exactly as given on both
// OSes (no Ctrl+C prefix, no appended newline, exit code is
// the typing result; item 190: no text falls through to the
// generic usage print, exit 2). Linux behaviour/strings
// unchanged.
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
    // Empty input stays empty; the dispatch guard keeps it
    // from being typed.
    assert(qmp_type_cli_text({}).empty());
    // Parity item 190: no text argument means the dispatch
    // does not run at all -- Linux falls through to the
    // generic usage print (stdout) and exits 2, with no
    // dedicated qmp-type usage line. One or more text
    // arguments dispatch.
    assert(!qmp_type_cli_has_text(2));
    assert(qmp_type_cli_has_text(3));
    assert(qmp_type_cli_has_text(5));
    assert(std::string(qmp_type_cli_failure_message()) ==
           "QMP type failed.\n");

    std::cout << "lsm_qmp_type_cli_tests: ok\n";
    return 0;
}
