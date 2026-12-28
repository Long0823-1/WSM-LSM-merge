// Parity item 211: the setup-input
// validation. The Windows-only
// POST /api/setup/click clicked 0,0
// for a malformed body (atoi
// fall-through) and sent unchecked
// coordinates to QMP;
// POST /api/setup/key embedded the
// raw body into the QMP JSON; and a
// failed click or key answered 200
// {"ok":false} with no error.
#include "lsm/setup_input_answers.hpp"

#include <cassert>
#include <iostream>
#include <string>

int main() {
    using namespace lsm::runtime;

    // Well-formed clicks parse to the
    // exact point, corners included;
    // surrounding whitespace (a script's
    // trailing newline) is not part of
    // the request.
    auto click =
        parse_setup_click_body("0,0");
    assert(click.valid && click.x == 0 &&
           click.y == 0);
    click = parse_setup_click_body(
        "32767,32767");
    assert(click.valid &&
           click.x == 32767 &&
           click.y == 32767);
    click = parse_setup_click_body(
        " 4585,466\n");
    assert(click.valid &&
           click.x == 4585 &&
           click.y == 466);

    // Everything the old atoi reading
    // silently turned into a click is
    // refused: no comma, empty or
    // non-numeric halves, signs, spaces
    // inside, extra fields, trailing
    // junk, and coordinates past the
    // QMP absolute-axis range.
    for (const char* body :
         {"", "garbage", "100", ",100",
          "100,", "a,b", "100,b",
          "-1,100", "100,-1", "+1,100",
          "100, 200", "100 ,200",
          "100,200,300", "100,200x",
          "32768,0", "0,32768",
          "99999,99999", "100000,0"}) {
        assert(!parse_setup_click_body(body)
                    .valid);
    }

    // Qcodes pass through verbatim,
    // digit and underscore forms
    // included; surrounding whitespace
    // is trimmed.
    assert(parse_setup_key_body("esc") ==
           "esc");
    assert(parse_setup_key_body(
               "meta_l") == "meta_l");
    assert(parse_setup_key_body(
               "kp_1") == "kp_1");
    assert(parse_setup_key_body("1") ==
           "1");
    assert(parse_setup_key_body(
               "shift\n") == "shift");

    // Anything that is not one qcode is
    // refused before QMP: empty, spaces
    // inside, uppercase, and the quote
    // or brace that would break out of
    // the QMP JSON string.
    for (const char* body :
         {"", "  \n", "esc ret", "ESC",
          "esc\"", "esc}", "{\"execute\"",
          "esc\\", "esc-ret", "esc.ret"}) {
        assert(parse_setup_key_body(body)
                   .empty());
    }
    assert(parse_setup_key_body(
               std::string(33, 'a'))
               .empty());

    // The refusal shape: malformed is a
    // 400, an undeliverable request a
    // 409, each naming what failed.
    assert(kSetupInputInvalidHttpCode ==
           400);
    assert(kSetupInputFailureHttpCode ==
           409);
    assert(std::string(
               kSetupClickInvalidError) ==
           "invalid setup click "
           "coordinates");
    assert(std::string(
               kSetupClickFailureError) ==
           "could not send the setup "
           "click");
    assert(std::string(
               kSetupKeyInvalidError) ==
           "invalid setup key");
    assert(std::string(
               kSetupKeyFailureError) ==
           "could not send the setup key");
    assert(kSetupClickCoordinateMax ==
           32767);

    std::cout << "setup input answers "
                 "tests passed\n";
    return 0;
}
