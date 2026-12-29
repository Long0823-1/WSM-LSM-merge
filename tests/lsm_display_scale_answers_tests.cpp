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

    // Parity item 166: the per-VM
    // settings form's rootless_scale
    // value is checked with atof()
    // directly on Linux, so a
    // numeric prefix with trailing
    // junk is accepted (and stored
    // verbatim) there; the Windows
    // daemon required the whole
    // trimmed value to parse as one
    // number and refused the same
    // form 400.
    assert(vm_settings_rootless_scale_valid("auto"));
    assert(vm_settings_rootless_scale_valid("1.5"));
    assert(vm_settings_rootless_scale_valid("0.5"));
    assert(vm_settings_rootless_scale_valid("3"));
    assert(vm_settings_rootless_scale_valid("1.5x"));
    assert(vm_settings_rootless_scale_valid("1,5"));
    assert(vm_settings_rootless_scale_valid(" 2 "));
    assert(vm_settings_rootless_scale_valid("+1.5"));
    assert(vm_settings_rootless_scale_valid(".5"));
    // A NaN reading is neither below
    // 0.5 nor above 3, so the form
    // accepts it -- unlike the
    // display-scale endpoint check
    // above, which refuses it. Both
    // readings are Linux's and stay.
    assert(vm_settings_rootless_scale_valid("nan"));
    assert(!display_scale_valid("nan"));
    // Out of range, empty and the
    // inexact "auto" spellings stay
    // refused, with the same 400.
    assert(!vm_settings_rootless_scale_valid("0.49x"));
    assert(!vm_settings_rootless_scale_valid("3.01x"));
    assert(!vm_settings_rootless_scale_valid("inf"));
    assert(!vm_settings_rootless_scale_valid(""));
    assert(!vm_settings_rootless_scale_valid("Auto"));
    assert(!vm_settings_rootless_scale_valid("auto "));
    assert(!vm_settings_rootless_scale_valid(" auto"));

    // Parity item 248: persistence
    // is both files read back raw:
    // display-scale verbatim and
    // the legacy ui-scale percent
    // alias in sync. A stale
    // primary, a stale alias or an
    // unreadable file proves
    // neither and is answered the
    // named 500 instead of a
    // success the session never
    // took. Form values stored
    // verbatim (item 166) verify
    // as written, raw.
    assert(display_scale_legacy_alias("auto") ==
           "auto");
    assert(display_scale_legacy_alias("1.5") ==
           "150");
    assert(display_scale_legacy_alias("0.5") ==
           "50");
    assert(display_scale_legacy_alias("1.5x") ==
           "150");
    assert(display_scale_legacy_alias("nan") ==
           "nan");
    assert(display_scale_persisted(
        "auto", "auto", true, "auto", true));
    assert(display_scale_persisted(
        "1.5", "1.5", true, "150", true));
    assert(display_scale_persisted(
        "1.5x", "1.5x", true, "150", true));
    assert(display_scale_persisted(
        "nan", "nan", true, "nan", true));
    assert(!display_scale_persisted(
        "1.5", "auto", true, "150", true));
    assert(!display_scale_persisted(
        "1.5", "1.5", true, "100", true));
    assert(!display_scale_persisted(
        "auto", "auto", true, "150", true));
    assert(!display_scale_persisted(
        "1.5", "1.5", false, "150", true));
    assert(!display_scale_persisted(
        "1.5", "1.5", true, "150", false));
    assert(display_scale_persist_http_code(
               true) == 200);
    assert(display_scale_persist_http_code(
               false) == 500);
    assert(display_scale_persist_error_json() ==
           "{\"ok\":false,\"error\":\"Could "
           "not change display scale "
           "settings.\"}");

    std::cout << "display scale answers ok\n";
    return 0;
}
