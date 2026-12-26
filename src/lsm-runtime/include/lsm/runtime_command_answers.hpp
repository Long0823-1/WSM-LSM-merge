#pragma once
// Parity item 114: the daemon
// runtime command answers
// (GET /api/runtime/doctor|list|
// show|command and the
// /api/reims/* compat aliases).
// On Linux the answer is
// {"ok":...,"exit_code":N,
// "output":"..."} with the Linux
// escaping (quote, backslash,
// newline and carriage return;
// a tab or another control
// character stays raw), so the
// runtime tool's own output --
// CRLF line ends and tabbed
// tables included -- reaches the
// caller as printed. The Windows
// daemon built the same fields
// but escaped the output its own
// way (a carriage return or a
// control character dropped, a
// tab escaped), so the same
// command's output did not read
// back the same on Windows.
// Both daemons now classify the
// endpoint, build the runtime
// arguments and build the answer
// here (the Linux bytes
// verbatim); Linux still
// rebrands the output to LSM
// first, Windows keeps its WSM
// not-installed remedy, its GET
// requirement and its VM-name
// validation.
#include <string>

namespace lsm::runtime {

// The eight endpoint spellings,
// verbatim from the Linux
// daemon (/api/reims/* is a
// compat alias).
inline bool runtime_command_endpoint(
    const std::string& path) {
    return path == "/api/runtime/doctor" ||
           path == "/api/runtime/list" ||
           path == "/api/runtime/show" ||
           path == "/api/runtime/command" ||
           path == "/api/reims/doctor" ||
           path == "/api/reims/list" ||
           path == "/api/reims/show" ||
           path == "/api/reims/command";
}

// The subcommand is the last
// path segment, as on Linux.
inline std::string runtime_command_sub(
    const std::string& path) {
    return path.substr(path.rfind('/') + 1);
}

// doctor/list take no VM;
// show/command name it, as on
// Linux.
inline std::string runtime_command_args(
    const std::string& sub,
    const std::string& vm) {
    return sub == "doctor" || sub == "list"
               ? sub
               : sub + " " + vm;
}

// The not-installed (exit 127)
// remedies: the Linux installer
// script on Linux, WSM Setup on
// Windows (WSM branding).
inline constexpr const char*
    kRuntimeCommandNotInstalledErrorLinux =
        "The LSM runtime is not installed; "
        "run packaging/linux/"
        "install-lsm-runtime.sh";
inline constexpr const char*
    kRuntimeCommandNotInstalledErrorWindows =
        "The WSM runtime is not installed; "
        "run WSM Setup (environment setup) "
        "from the Start menu.";

// The Linux daemon's esc(),
// verbatim.
inline std::string
runtime_command_json_escape(
    const std::string& s) {
    std::string o;
    for (char c : s) {
        if (c == '"' || c == '\\')
            o += '\\';
        if (c == '\n') o += "\\n";
        else if (c == '\r') o += "\\r";
        else o += c;
    }
    return o;
}

// The Linux answer, byte for
// byte for the same inputs.
inline std::string runtime_command_json(
    int exit_code,
    const std::string& output) {
    return std::string("{\"ok\":") +
           (exit_code == 0 ? "true" : "false") +
           ",\"exit_code\":" +
           std::to_string(exit_code) +
           ",\"output\":\"" +
           runtime_command_json_escape(output) +
           "\"}";
}

}  // namespace lsm::runtime
