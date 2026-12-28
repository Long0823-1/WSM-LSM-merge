#pragma once
// Parity item 214: the stream-key
// validation. `POST /api/stream/key`
// is Windows-only diagnostics (Linux
// has no such route and no
// Manager/CLI caller uses it; the
// Linux input diagnostics route is
// `POST /api/stream/input-test`, a
// different JSON shape). The body is
// one QEMU qcode pressed through the
// real rootless input path, but the
// daemon answered 200 {"ok":true}
// before it validated: `debug_key`
// silently did nothing for a body
// with any non-alphanumeric
// character (a script's trailing
// newline included), an empty body
// queued an empty qcode press and
// release, and an uppercase body was
// queued verbatim for QMP to reject
// -- every one of them reported as
// success, the validation-after-
// answer shape item 211 retired for
// `POST /api/setup/key`. The qcode
// grammar is the same one, so the
// item 211 parser is shared; only
// the refusal wording is this
// route's own. There is no 409
// counterpart: delivery runs through
// the streamer's asynchronous input
// queue (the input loop retries,
// logs and drops an undeliverable
// event), so at answer time the
// route can decide the body's
// validity, not its delivery, and
// gating on the SSH watcher would
// refuse boot-time diagnostics QMP
// could still deliver. The success
// answer 200 {"ok":true} is
// unchanged.
#include "lsm/setup_input_answers.hpp"

#include <string>

namespace lsm::runtime {

// A malformed body is a 400 before
// anything is queued, the item 211
// code; the wording names this
// route, not the setup trio.
inline constexpr int
    kStreamKeyInvalidHttpCode =
        kSetupInputInvalidHttpCode;
inline constexpr const char*
    kStreamKeyInvalidError =
        "invalid stream key";

// The body is one QEMU qcode
// (lowercase letters, digits and
// underscores), surrounding
// whitespace trimmed -- the shared
// item 211 reading. Returns the
// qcode to press, or empty when the
// body names none.
inline std::string parse_stream_key_body(
    const std::string& body) {
    return parse_setup_key_body(body);
}

}  // namespace lsm::runtime
