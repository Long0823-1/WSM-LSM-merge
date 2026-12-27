// Parity item 147: the display-scale
// endpoint body. Linux reads
// POST /api/settings/display-scale
// literally -- the bare scale with
// trailing newline / carriage
// return / space dropped, checked
// as "auto" or an atof() reading in
// 0.5-3 -- and refuses the per-VM
// settings form's
// "rootless_scale=1.5" key=value
// spelling (that belongs to
// /api/vm/settings) with 400. The
// Windows daemon stripped that
// prefix and set the scale for a
// body Linux refuses. The shared
// Linux reading is pinned here.
#include "lsm/display_scale_answers.hpp"

#include <cassert>
#include <iostream>

int main() {
    using namespace lsm::runtime;

    // The bare bodies the CLI posts.
    assert(display_scale_from_body("auto\n") == "auto");
    assert(display_scale_from_body("1.5\n") == "1.5");
    assert(display_scale_from_body("1.5") == "1.5");
    assert(display_scale_valid(
        display_scale_from_body("auto\n")));
    assert(display_scale_valid(
        display_scale_from_body("1.5\r\n")));

    // Trailing space drops, like Linux.
    assert(display_scale_from_body("1.5 \n") == "1.5");
    assert(display_scale_valid(
        display_scale_from_body("0.5  ")));
    assert(display_scale_valid(
        display_scale_from_body("3")));

    // The key=value spelling is not
    // stripped: it stays whole, reads
    // as 0, and is not valid, so both
    // daemons refuse it 400.
    assert(display_scale_from_body(
               "rootless_scale=1.5\n") ==
           "rootless_scale=1.5");
    assert(!display_scale_valid(
        display_scale_from_body(
            "rootless_scale=1.5\n")));
    assert(!display_scale_valid(
        display_scale_from_body(
            "rootless_scale=auto")));

    // Out-of-range and empty stay
    // invalid; atof()'s numeric-prefix
    // reading is Linux's and stays.
    assert(!display_scale_valid(
        display_scale_from_body("0.49\n")));
    assert(!display_scale_valid(
        display_scale_from_body("3.01\n")));
    assert(!display_scale_valid(
        display_scale_from_body("")));
    assert(!display_scale_valid(
        display_scale_from_body("Auto\n")));
    assert(display_scale_valid(
        display_scale_from_body("1.5x\n")));

    std::cout << "display scale answers ok\n";
    return 0;
}
