#pragma once
// Parity item 85: `lsm qmp-type <text>` is the Linux raw-QMP
// typing command -- every argument after the command is joined
// with single spaces and typed exactly as given (no leading
// Ctrl+C, no trailing newline), and the exit code is the
// type_ascii_text result. The Windows CLI was a leftover dev
// aid instead: it sent Ctrl+C first, typed only argv[2] plus a
// newline (dropping every later word), printed a success line
// and exited 0 even when QMP was unreachable, and its usage
// omitted the qmp commands entirely. The text arithmetic lives
// here so both OSes pin it; Linux behaviour/strings unchanged.
#include <string>
#include <vector>

namespace lsm::runtime {

// The Linux join, verbatim: argv[2], then " " + each later
// argument. Empty input stays empty (the caller reports usage).
inline std::string qmp_type_cli_text(
    const std::vector<std::string>& args) {
    std::string text;
    for (size_t i = 0; i < args.size(); ++i) {
        if (i > 0) text += " ";
        text += args[i];
    }
    return text;
}

inline const char* qmp_type_cli_usage() {
    return "usage: lsm qmp-type <text>\n";
}

// Windows failure line (Linux exits 1 silently); never claim
// success for text that was not typed.
inline const char* qmp_type_cli_failure_message() {
    return "QMP type failed.\n";
}

}  // namespace lsm::runtime
