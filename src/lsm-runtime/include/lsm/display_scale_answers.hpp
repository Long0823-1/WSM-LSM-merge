#pragma once
// Parity item 147: the display-scale
// endpoint body. Linux reads
// POST /api/settings/display-scale
// literally: the body is the bare
// scale ("auto\n" / "1.5\n" from
// the CLI), trailing newline /
// carriage return / space drop, and
// the value is then checked as
// "auto" or an atof() reading in
// 0.5-3 -- so the per-VM settings
// form's "rootless_scale=1.5"
// key=value spelling, which belongs
// to /api/vm/settings, reads as 0
// and is refused 400 "rootless
// scale must be auto or 0.5-3". The
// Windows daemon additionally
// stripped a "rootless_scale="
// prefix, so the same body set the
// scale there and was refused on
// Linux (likewise the sibling
// display-backend endpoint's
// "rootless_backend=" prefix, see
// lsm/display_backend.hpp). The
// Linux reading lives here verbatim
// so both daemons read through it;
// Linux behaviour and strings are
// unchanged, including atof()'s
// reading of a numeric prefix.
#include <cstdlib>
#include <string>

namespace lsm::runtime {

// The Linux body reading verbatim:
// trailing '\n', '\r' and ' ' drop,
// nothing else is stripped -- no
// key=value prefix, no leading
// whitespace.
inline std::string display_scale_from_body(std::string body) {
    while (!body.empty() &&
           (body.back() == '\n' || body.back() == '\r' ||
            body.back() == ' '))
        body.pop_back();
    return body;
}

// The Linux validity check verbatim:
// "auto", or atof() of the value in
// 0.5-3.
inline bool display_scale_valid(const std::string& scale) {
    const double v = std::atof(scale.c_str());
    return scale == "auto" || (v >= 0.5 && v <= 3);
}

}  // namespace lsm::runtime
