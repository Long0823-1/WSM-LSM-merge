// Parity item 114: the daemon
// runtime command answers
// (/api/runtime/doctor|list|
// show|command and the
// /api/reims/* compat aliases)
// follow the Linux contract on
// both OSes: {"ok":...,
// "exit_code":N,"output":"..."}
// with the Linux escaping, so
// CRLF line ends and tabbed
// runtime output read back as
// printed.
#include "lsm/runtime_command_answers.hpp"

#include <cassert>
#include <iostream>
#include <string>

namespace {
using lsm::runtime::runtime_command_args;
using lsm::runtime::runtime_command_endpoint;
using lsm::runtime::runtime_command_json;
using lsm::runtime::runtime_command_json_escape;
using lsm::runtime::runtime_command_sub;

void expect(const std::string& got,
            const std::string& want,
            const char* what) {
    if (got != want) {
        std::cerr << what << ": got ["
                  << got << "] want ["
                  << want << "]\n";
        assert(false);
    }
}
}  // namespace

int main() {
    // The eight endpoint
    // spellings, and only those.
    for (const char* p :
         {"/api/runtime/doctor",
          "/api/runtime/list",
          "/api/runtime/show",
          "/api/runtime/command",
          "/api/reims/doctor",
          "/api/reims/list",
          "/api/reims/show",
          "/api/reims/command"})
        assert(runtime_command_endpoint(p));
    for (const char* p :
         {"/api/runtime/start",
          "/api/runtime",
          "/api/runtime/doctor/extra",
          "/api/reims",
          "/api/vm/status", ""})
        assert(!runtime_command_endpoint(p));

    // The subcommand is the last
    // segment; doctor/list take
    // no VM, show/command name it.
    expect(runtime_command_sub(
               "/api/runtime/doctor"),
           "doctor", "sub doctor");
    expect(runtime_command_sub(
               "/api/reims/command"),
           "command", "sub command");
    expect(runtime_command_args("doctor",
                                "tahoe"),
           "doctor", "args doctor");
    expect(runtime_command_args("list",
                                "tahoe"),
           "list", "args list");
    expect(runtime_command_args("show",
                                "tahoe"),
           "show tahoe", "args show");
    expect(runtime_command_args("command",
                                "wsm-default"),
           "command wsm-default",
           "args command");

    // The Linux escaping,
    // verbatim: quote, backslash,
    // newline and carriage return
    // escape; a tab and other
    // control characters stay raw
    // (the old Windows escaping
    // dropped the carriage return
    // and control characters and
    // escaped the tab).
    expect(runtime_command_json_escape(
               "a\"b\\c\nd\re\tf\x01g"),
           "a\\\"b\\\\c\\nd\\re\tf\x01g",
           "escape");
    expect(runtime_command_json_escape(""),
           "", "escape empty");

    // The Linux answer, byte for
    // byte: ok follows the exit
    // code, CRLF output keeps its
    // carriage returns.
    expect(runtime_command_json(
               0, "vm tahoe\r\nstate\trunning\r\n"),
           "{\"ok\":true,\"exit_code\":0,"
           "\"output\":\"vm tahoe\\r\\n"
           "state\trunning\\r\\n\"}",
           "ok answer");
    expect(runtime_command_json(3, "nope\n"),
           "{\"ok\":false,\"exit_code\":3,"
           "\"output\":\"nope\\n\"}",
           "failed answer");
    expect(runtime_command_json(127, ""),
           "{\"ok\":false,\"exit_code\":127,"
           "\"output\":\"\"}",
           "not installed answer");

    // The not-installed remedies
    // keep each OS's installer.
    expect(lsm::runtime::
               kRuntimeCommandNotInstalledErrorLinux,
           "The LSM runtime is not "
           "installed; run packaging/linux/"
           "install-lsm-runtime.sh",
           "linux remedy");
    expect(lsm::runtime::
               kRuntimeCommandNotInstalledErrorWindows,
           "The WSM runtime is not "
           "installed; run WSM Setup "
           "(environment setup) from the "
           "Start menu.",
           "windows remedy");

    std::cout
        << "runtime command answers ok\n";
    return 0;
}
