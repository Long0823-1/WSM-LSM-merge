#pragma once
// Parity item 215: the stream-dump
// validation. `POST /api/stream/dump`
// is Windows-only diagnostics (Linux
// has no such route and no
// Manager/CLI caller uses it; a
// script posts a runtime window id
// from the stream windows list and
// the daemon saves the frame last
// presented for it as a .bmp). The
// body went through `strtoul`
// unchecked: an empty or non-numeric
// body became window id 0 and
// answered 404 {"ok":false} with no
// error text, "123abc" was truncated
// to 123 and could dump a different
// window than the one named, "-1"
// wrapped to the largest id, and an
// id past the 32-bit range saturated
// onto it -- the
// validation-before-answer shape
// items 211/214 retired for
// `POST /api/setup/click|key` and
// `POST /api/stream/key`. A
// malformed body is now a 400 naming
// the reason before any frame is
// looked up or written. A
// well-formed id keeps the previous
// answers byte for byte: 200
// {"ok":true} when the frame was
// saved, 404 {"ok":false} when no
// presented frame is held for it
// (or the .bmp could not be
// written; debug_dump_frame does not
// distinguish the two, so the answer
// does not invent a distinction).
#include <cstddef>
#include <cstdint>
#include <string>

namespace lsm::runtime {

// A malformed body is a 400 before
// any lookup, the item 211/214 code;
// the wording names this route.
inline constexpr int
    kStreamDumpInvalidHttpCode = 400;
inline constexpr const char*
    kStreamDumpInvalidError =
        "invalid stream dump window id";
// A well-formed id with no held
// frame is the previous 404.
inline constexpr int
    kStreamDumpNotFoundHttpCode = 404;

struct StreamDumpRequest {
    bool valid = false;
    std::uint32_t window_id = 0;
};

// The body is one runtime window id:
// decimal digits only, surrounding
// whitespace trimmed (a script's
// trailing newline, the item 100
// reading). The id type is uint32_t
// end to end -- the guest window id
// the streamer keys frames by, with
// LSM's own menu-bar strip at
// 0xFFFFFF01 -- so the whole uint32
// range is a well-formed id,
// 4294967295 included, and anything
// past it is refused instead of
// saturating onto another window.
// No sign (the item 211 coordinate
// reading): "-1" wrapped and "+5"
// was accepted only by strtoul's
// leniency, and no caller sends
// either. Leading zeros stay valid,
// as they were under strtoul; the
// saved file name is normalized from
// the parsed id either way. Zero is
// well-formed too: it names no
// window (no frame is ever keyed by
// it), so it keeps the previous 404
// rather than becoming a 400 -- the
// refusal is for a body that does
// not name an id at all.
inline StreamDumpRequest
parse_stream_dump_body(
    const std::string& body) {
    const std::size_t first =
        body.find_first_not_of(
            " \t\r\n");
    if (first == std::string::npos)
        return {};
    const std::size_t last =
        body.find_last_not_of(
            " \t\r\n");
    const std::string text = body.substr(
        first, last - first + 1);
    // 4294967295 is ten digits; more
    // digits than that cannot fit.
    if (text.size() > 10) return {};
    std::uint64_t value = 0;
    for (char c : text) {
        if (c < '0' || c > '9')
            return {};
        value = value * 10 +
                static_cast<std::uint64_t>(
                    c - '0');
    }
    if (value > 0xFFFFFFFFull)
        return {};
    StreamDumpRequest request;
    request.valid = true;
    request.window_id =
        static_cast<std::uint32_t>(value);
    return request;
}

}  // namespace lsm::runtime
