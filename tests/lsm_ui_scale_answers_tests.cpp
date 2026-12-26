// Parity item 101: the Mac app size
// setting (settings/ui-scale) answers
// the Linux way -- GET
// {"setting":...,"scale":N} with the
// setting escaped, an empty POST body
// read as "auto", success {"ok":true}.
// Windows demanded the exact body, so a
// script's "auto\n" (or an empty body)
// was a bare 400 {"ok":false} -- the
// last one in the Windows daemon --
// while "125\n" slipped through atoi.
// The shared parse and answer shapes
// (Linux bytes, including its escaping)
// are pinned here.
#include "lsm/ui_scale_answers.hpp"

#include <cassert>
#include <iostream>
#include <string>

int main() {
    using namespace lsm::runtime;

    // The Manager's exact bodies.
    auto post = parse_ui_scale_post("auto");
    assert(post.ok && post.is_auto);
    post = parse_ui_scale_post("125");
    assert(post.ok && !post.is_auto &&
           post.percent == 125);
    // Script bodies Linux accepts: empty
    // (read as "auto") and trailing
    // newline/CR/space.
    post = parse_ui_scale_post("");
    assert(post.ok && post.is_auto);
    post = parse_ui_scale_post("auto\n");
    assert(post.ok && post.is_auto);
    post = parse_ui_scale_post("auto\r\n");
    assert(post.ok && post.is_auto);
    post = parse_ui_scale_post("150 ");
    assert(post.ok && post.percent == 150);
    // The range edges the display-scale
    // endpoint's 0.5-3 rule implies.
    assert(parse_ui_scale_post("50").ok);
    assert(parse_ui_scale_post("300").ok);
    assert(!parse_ui_scale_post("49").ok);
    assert(!parse_ui_scale_post("301").ok);
    assert(!parse_ui_scale_post("0").ok);
    assert(!parse_ui_scale_post("big").ok);
    // A newline-only body trims to the
    // empty body Linux reads as "auto".
    assert(parse_ui_scale_post("\n").is_auto);

    // The persisted ratio spelling.
    assert(ui_scale_ratio_string(100) == "1");
    assert(ui_scale_ratio_string(125) ==
           "1.25");
    assert(ui_scale_ratio_string(250) ==
           "2.5");
    assert(ui_scale_ratio_string(50) ==
           "0.5");
    assert(ui_scale_ratio_string(300) == "3");

    // Linux GET bytes (fixed scale 100),
    // and the Windows shape: real scale
    // plus the windows field after it.
    assert(ui_scale_setting_json("auto",
                                 100) ==
           "{\"setting\":\"auto\","
           "\"scale\":100}");
    assert(ui_scale_setting_json(
               "125", 125,
               ",\"windows\":150") ==
           "{\"setting\":\"125\","
           "\"scale\":125,"
           "\"windows\":150}");
    assert(ui_scale_success_json() ==
           "{\"ok\":true}");
    assert(ui_scale_error_json(
               kUiScaleInvalidError) ==
           "{\"ok\":false,\"error\":"
           "\"ui scale must be auto or "
           "50-300\"}");
    // Linux esc() verbatim: quote/backslash
    // escaped, newline/carriage return as
    // \n / \r, tab passed through raw.
    assert(ui_scale_escape(
               "a\"b\\c\nd\re\tf") ==
           "a\\\"b\\\\c\\nd\\re\tf");

    std::cout << "ui scale answers ok\n";
    return 0;
}
