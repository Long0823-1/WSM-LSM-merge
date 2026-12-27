#pragma once
// Parity item 193: the `lsm disk resize <image> <gib>` size
// reading. On Linux the size argument is read with a plain
// std::strtoull(argv[4], nullptr, 10) and handed straight to
// the shared disk_resize: a leading number is the size
// ("64abc", " 64" and "+64" all resize to 64 GiB), and a
// size with no leading number ("abc", "0", "0x40") reads 0
// and is refused by disk_resize itself -- after the image
// inspect -- with "Error: new size must be > 0", exit 1.
// The Windows CLI pre-validated the whole argument first
// and refused anything but a bare positive number with
// "Error: size must be a positive number of GiB", exit 2,
// before touching the image, so the same command line
// resized on Linux and was a usage error on Windows, and
// the zero-size refusal differed in wording, exit code and
// order. Both CLIs now read the size through here (the
// Linux reading verbatim); disk_resize's own guards (zero
// size, shrink without --allow-shrink) are unchanged and
// still refuse a bad size on both OSes. Linux behaviour
// and strings unchanged.
#include <cstdint>
#include <cstdlib>
#include <string>

namespace lsm::runtime {

// The Linux size reading, verbatim: the leading decimal
// number of the argument, or 0 when there is none.
inline uint64_t disk_resize_cli_gib(const char* text) {
    return std::strtoull(text, nullptr, 10);
}

// The byte size handed to disk_resize: gib * 2^30, as on
// Linux.
inline uint64_t disk_resize_cli_bytes(uint64_t gib) {
    return gib * (1ull << 30);
}

// The success line, verbatim from the Linux CLI.
inline std::string disk_resize_cli_success_message(
    uint64_t gib, const std::string& note) {
    return "Resized to " + std::to_string(gib) + " GiB. " +
           note + "\n";
}

}  // namespace lsm::runtime
