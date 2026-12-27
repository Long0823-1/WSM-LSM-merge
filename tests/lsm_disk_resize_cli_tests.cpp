// Parity item 193: the `lsm disk resize <image> <gib>`
// size reading (lsm/disk_resize_cli.hpp), shared by the
// Linux and Windows CLIs. Linux reads the size with a
// plain strtoull and hands it to the shared disk_resize,
// whose own guards refuse a zero size (after the image
// inspect, exit 1) and a shrink without --allow-shrink;
// Windows used to pre-validate the whole argument and
// refuse anything but a bare positive number with exit 2
// before touching the image.
#include "lsm/disk_resize_cli.hpp"

#include <cstdint>
#include <cstdio>
#include <limits>

static int failures = 0;
#define CHECK(cond)                                                     \
    do {                                                                \
        if (!(cond)) {                                                  \
            std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
            ++failures;                                                 \
        }                                                               \
    } while (0)

int main() {
    using namespace lsm::runtime;

    // A bare size reads as itself.
    CHECK(disk_resize_cli_gib("64") == 64);
    CHECK(disk_resize_cli_gib("1") == 1);
    // The leading number is the size, exactly as the
    // Linux strtoull reading: trailing text, leading
    // whitespace and a leading plus do not refuse it.
    CHECK(disk_resize_cli_gib("64abc") == 64);
    CHECK(disk_resize_cli_gib("64.5") == 64);
    CHECK(disk_resize_cli_gib(" 64") == 64);
    CHECK(disk_resize_cli_gib("+64") == 64);
    // No leading number reads 0; disk_resize then
    // refuses it ("new size must be > 0") on both OSes.
    CHECK(disk_resize_cli_gib("abc") == 0);
    CHECK(disk_resize_cli_gib("") == 0);
    CHECK(disk_resize_cli_gib("0") == 0);
    CHECK(disk_resize_cli_gib("0x40") == 0);
    // strtoull semantics verbatim, saturation included.
    CHECK(disk_resize_cli_gib("-1") ==
          std::numeric_limits<uint64_t>::max());
    CHECK(disk_resize_cli_gib("99999999999999999999999999") ==
          std::numeric_limits<uint64_t>::max());

    // The byte size handed to disk_resize.
    CHECK(disk_resize_cli_bytes(0) == 0);
    CHECK(disk_resize_cli_bytes(1) == (1ull << 30));
    CHECK(disk_resize_cli_bytes(64) == 64ull * (1ull << 30));

    // The success line, byte-identical to the Linux CLI.
    CHECK(disk_resize_cli_success_message(64, "note") ==
          "Resized to 64 GiB. note\n");

    if (failures) {
        std::printf("%d failure(s)\n", failures);
        return 1;
    }
    std::printf("all disk resize cli tests passed\n");
    return 0;
}
