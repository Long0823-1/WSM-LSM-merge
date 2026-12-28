// Parity item 214: the stream-key
// validation. The Windows-only
// POST /api/stream/key answered 200
// {"ok":true} before it validated:
// debug_key silently did nothing for
// a body with any non-alphanumeric
// character (a trailing newline
// included), an empty body queued an
// empty qcode press and release, and
// an uppercase body was queued for
// QMP to reject.
#include "lsm/stream_key_answers.hpp"

#include <cassert>
#include <iostream>
#include <string>

int main() {
    using namespace lsm::runtime;

    // Qcodes pass through verbatim,
    // digit and underscore forms
    // included; surrounding whitespace
    // (a script's trailing newline) is
    // trimmed, as on setup/key.
    assert(parse_stream_key_body("a") ==
           "a");
    assert(parse_stream_key_body("ret") ==
           "ret");
    assert(parse_stream_key_body(
               "meta_l") == "meta_l");
    assert(parse_stream_key_body(
               "kp_1") == "kp_1");
    assert(parse_stream_key_body("1") ==
           "1");
    assert(parse_stream_key_body(
               "esc\n") == "esc");

    // Anything that is not one qcode is
    // refused before anything is
    // queued: empty, whitespace only,
    // spaces inside, uppercase, and the
    // quote or brace that would break
    // out of the queued event JSON.
    for (const char* body :
         {"", "  \n", "esc ret", "ESC",
          "Ret", "esc\"", "esc}",
          "{\"execute\"", "esc\\",
          "esc-ret", "esc.ret"}) {
        assert(parse_stream_key_body(body)
                   .empty());
    }
    assert(parse_stream_key_body(
               std::string(33, 'a'))
               .empty());

    // The refusal shape: malformed is a
    // 400 naming this route. There is
    // no failure code: delivery is
    // asynchronous through the input
    // queue, so the route decides
    // validity, not delivery.
    assert(kStreamKeyInvalidHttpCode ==
           400);
    assert(std::string(
               kStreamKeyInvalidError) ==
           "invalid stream key");

    std::cout << "stream key answers "
                 "tests passed\n";
    return 0;
}
