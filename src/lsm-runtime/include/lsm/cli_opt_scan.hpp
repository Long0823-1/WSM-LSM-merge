#pragma once
// Parity item 145: where the CLI
// option scan starts. On Linux each
// subcommand scans for its options
// only after its positional
// arguments: `smbios` options from
// argv[3], `disk import` /
// `vm import` options and flags from
// argv[4] (after the image / source
// positional), `disk resize` and
// `smbios esp-restore` flags from
// argv[5] (after image+size /
// image+backup). A positional that
// is spelled like a flag -- an image
// file literally named `--dest`, a
// resize image named
// `--allow-shrink`, an esp-restore
// backup named
// `--allow-running-replace` -- is
// therefore never read as that
// option or flag on Linux. The
// Windows CLI scanned from argv[2]
// for every command, so the same
// command line imported into the
// folder after the image name,
// allowed the shrink, or allowed
// replacing a running VM's ESP
// there. Both CLIs now scan through
// here with the Linux start index
// for each command (Linux behaviour
// unchanged; the Windows-only
// `share` command likewise scans
// after its subcommand / folder
// positional).
#include <string>

namespace lsm::runtime {

// First value after `name` at or
// after argv[first], or empty when
// absent (or when `name` is the
// last argument). The Linux CLI's
// option reading, verbatim.
inline std::string cli_opt_from(
    int argc, char** argv, int first,
    const char* name) {
    for (int i = first; i + 1 < argc; ++i)
        if (std::string(argv[i]) == name)
            return argv[i + 1];
    return {};
}

// Whether `name` appears at or
// after argv[first]. The Linux
// CLI's flag reading, verbatim.
inline bool cli_flag_from(
    int argc, char** argv, int first,
    const char* name) {
    for (int i = first; i < argc; ++i)
        if (std::string(argv[i]) == name)
            return true;
    return false;
}

}  // namespace lsm::runtime
