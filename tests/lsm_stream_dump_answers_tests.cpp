// Parity item 215: the stream-dump
// validation. The Windows-only
// POST /api/stream/dump fed its body
// to strtoul unchecked: empty or
// non-numeric became window id 0
// (404 {"ok":false}, no error text),
// "123abc" truncated to 123 and
// could dump a different window,
// "-1" wrapped to the largest id,
// and an id past the 32-bit range
// saturated onto it.
#include "lsm/stream_dump_answers.hpp"

#include <cassert>
#include <iostream>
#include <string>

int main() {
    using namespace lsm::runtime;

    // Well-formed ids pass through:
    // ordinary ids, surrounding
    // whitespace (a script's trailing
    // newline), leading zeros, zero
    // itself (names no window, keeps
    // the previous 404), LSM's
    // menu-bar strip id, and the
    // largest uint32 id.
    const auto check =
        [](const char* body,
           std::uint32_t expected) {
            const StreamDumpRequest r =
                parse_stream_dump_body(body);
            assert(r.valid);
            assert(r.window_id == expected);
        };
    check("1", 1);
    check("123", 123);
    check("123\n", 123);
    check(" 123 ", 123);
    check("0123", 123);
    check("0", 0);
    check("4294967041", 4294967041u);
    check("4294967295", 4294967295u);

    // Anything that does not name one
    // uint32 id is refused before any
    // lookup: empty, whitespace only,
    // trailing or inner junk, signs,
    // hex, a decimal point, and values
    // past the uint32 range (ten
    // digits over the max, or more
    // digits than the max has).
    for (const char* body :
         {"", "  \n", "abc", "123abc",
          "12 3", "-1", "+5", "0x10",
          "1.5", "123,456",
          "4294967296", "9999999999",
          "12345678901"}) {
        assert(!parse_stream_dump_body(body)
                    .valid);
    }

    // The refusal shape: malformed is
    // a 400 naming this route; a
    // well-formed id with no held
    // frame keeps the previous 404.
    assert(kStreamDumpInvalidHttpCode ==
           400);
    assert(std::string(
               kStreamDumpInvalidError) ==
           "invalid stream dump window id");
    assert(kStreamDumpNotFoundHttpCode ==
           404);

    std::cout << "stream dump answers "
                 "tests passed\n";
    return 0;
}
