#pragma once
// Parity item 146: the display-mode
// endpoint body. Linux reads
// POST /api/settings/display-mode
// literally: the body is the bare
// mode ("window\n" from the CLI and
// the Manager), trailing newline /
// carriage return / space drop, and
// anything else -- including the
// per-VM settings form's
// "display_mode=window" key=value
// spelling, which belongs to
// /api/vm/settings -- is refused
// 400 "display mode must be window
// or desktop". The Windows daemon
// additionally stripped a
// "display_mode=" prefix, so the
// same body switched the mode there
// and was refused on Linux. The
// Linux reading lives here verbatim
// so both daemons read through it;
// Linux behaviour and strings are
// unchanged.
#include <string>

namespace lsm::runtime {

// The Linux body reading verbatim:
// trailing '\n', '\r' and ' ' drop,
// nothing else is stripped -- no
// key=value prefix, no leading
// whitespace.
inline std::string display_mode_from_body(std::string body) {
    while (!body.empty() &&
           (body.back() == '\n' || body.back() == '\r' ||
            body.back() == ' '))
        body.pop_back();
    return body;
}

inline bool display_mode_valid(const std::string& mode) {
    return mode == "window" || mode == "desktop";
}

}  // namespace lsm::runtime
