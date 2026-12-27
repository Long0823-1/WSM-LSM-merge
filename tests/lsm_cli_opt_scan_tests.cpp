// Parity item 145: where the CLI
// option scan starts. Linux scans
// each subcommand's options only
// after its positional arguments,
// so a positional spelled like a
// flag (an image named `--dest`, a
// resize image named
// `--allow-shrink`, an esp-restore
// backup named
// `--allow-running-replace`) is
// never read as that option or
// flag. The Windows CLI scanned
// from argv[2] for every command,
// so the same command line took
// the option/flag from the
// positional there. The shared
// scan and its per-command start
// indices are pinned here.
#include "lsm/cli_opt_scan.hpp"

#include <cassert>
#include <iostream>
#include <vector>

namespace {

struct Args {
    std::vector<std::string> storage;
    std::vector<char*> argv;
    explicit Args(std::vector<std::string> a)
        : storage(std::move(a)) {
        for (auto& s : storage)
            argv.push_back(s.data());
    }
    int argc() const {
        return static_cast<int>(argv.size());
    }
};

}  // namespace

int main() {
    using namespace lsm::runtime;

    // disk import: options scan from
    // argv[4], after the image
    // positional. An image named
    // `--dest` does not name the
    // destination; the real --dest
    // after it does.
    {
        Args a({"lsm", "disk", "import",
                "--dest", "next"});
        assert(cli_opt_from(a.argc(),
                            a.argv.data(), 4,
                            "--dest")
                   .empty());
        Args b({"lsm", "disk", "import",
                "--dest", "--dest",
                "real-dest"});
        assert(cli_opt_from(b.argc(),
                            b.argv.data(), 4,
                            "--dest") ==
               "real-dest");
        Args c({"lsm", "disk", "import",
                "img.qcow2", "--dest",
                "out", "--no-agent-iso"});
        assert(cli_opt_from(c.argc(),
                            c.argv.data(), 4,
                            "--dest") == "out");
        assert(cli_flag_from(c.argc(),
                             c.argv.data(), 4,
                             "--no-agent-iso"));
        Args d({"lsm", "disk", "import",
                "--no-agent-iso"});
        assert(!cli_flag_from(
            d.argc(), d.argv.data(), 4,
            "--no-agent-iso"));
    }

    // vm import: same start, after
    // the source positional.
    {
        Args a({"lsm", "vm", "import",
                "--name", "next"});
        assert(cli_opt_from(a.argc(),
                            a.argv.data(), 4,
                            "--name")
                   .empty());
        Args b({"lsm", "vm", "import",
                "src", "--name", "Tahoe"});
        assert(cli_opt_from(b.argc(),
                            b.argv.data(), 4,
                            "--name") ==
               "Tahoe");
    }

    // disk resize / smbios
    // esp-restore: flags scan from
    // argv[5], after two
    // positionals, so a positional
    // spelled like the safety flag
    // does not set it.
    {
        Args a({"lsm", "disk", "resize",
                "--allow-shrink", "10"});
        assert(!cli_flag_from(
            a.argc(), a.argv.data(), 5,
            "--allow-shrink"));
        Args b({"lsm", "disk", "resize",
                "img", "10",
                "--allow-shrink"});
        assert(cli_flag_from(b.argc(),
                             b.argv.data(), 5,
                             "--allow-shrink"));
        Args c({"lsm", "smbios",
                "esp-restore", "img",
                "--allow-running-replace"});
        assert(!cli_flag_from(
            c.argc(), c.argv.data(), 5,
            "--allow-running-replace"));
        Args d({"lsm", "smbios",
                "esp-apply", "img",
                "--allow-running-replace"});
        assert(cli_flag_from(d.argc(),
                             d.argv.data(), 4,
                             "--allow-running-replace"));
    }

    // smbios: options scan from
    // argv[3], after the subcommand,
    // as on Linux (the config-path
    // positional stays in the scan,
    // exactly as Linux reads it).
    {
        Args a({"lsm", "smbios",
                "generate", "--model",
                "iMac20,1"});
        assert(cli_opt_from(a.argc(),
                            a.argv.data(), 3,
                            "--model") ==
               "iMac20,1");
        // A trailing flag with no
        // value reads as absent.
        Args b({"lsm", "smbios",
                "generate", "--model"});
        assert(cli_opt_from(b.argc(),
                            b.argv.data(), 3,
                            "--model")
                   .empty());
        // First occurrence wins.
        Args c({"lsm", "smbios",
                "generate", "--seed", "1",
                "--seed", "2"});
        assert(cli_opt_from(c.argc(),
                            c.argv.data(), 3,
                            "--seed") == "1");
    }

    std::cout << "cli opt scan ok\n";
    return 0;
}
