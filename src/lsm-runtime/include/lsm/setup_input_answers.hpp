#pragma once
// Parity item 211: the setup-input
// validation. `POST /api/setup/click`
// and `POST /api/setup/key` are
// Windows-only (Linux has no such
// routes and no Manager/CLI caller
// uses them; with
// `GET /api/setup/frame` they are the
// manual setup-assist trio driving
// the provisioner VM over QMP). The
// Windows daemon acted before it
// validated: a click body with no
// comma, or non-numeric halves, fell
// through `atoi` to a real click at
// 0,0 -- the top-left corner of the
// installer screen -- and out-of-range
// coordinates went to QMP unchecked;
// a key body was embedded raw into
// the QMP input-send-event JSON, so
// quotes or braces in it broke (or
// bent) the command; and a failed
// click or key still answered 200
// {"ok":false} with no error text,
// the shape items 89/206/209 retired
// elsewhere. The parsing and the
// refusal wording now live here; the
// success answer 200 {"ok":true} is
// unchanged.
#include <cstddef>
#include <string>

namespace lsm::runtime {

// A malformed body is a 400 before
// QMP is touched; a well-formed
// request QMP cannot deliver is a
// 409, the daemon's failure shape
// (items 89/209).
inline constexpr int
    kSetupInputInvalidHttpCode = 400;
inline constexpr int
    kSetupInputFailureHttpCode = 409;
inline constexpr const char*
    kSetupClickInvalidError =
        "invalid setup click coordinates";
inline constexpr const char*
    kSetupClickFailureError =
        "could not send the setup click";
inline constexpr const char*
    kSetupKeyInvalidError =
        "invalid setup key";
inline constexpr const char*
    kSetupKeyFailureError =
        "could not send the setup key";

// QMP absolute-axis coordinates run
// 0..32767; every internal caller
// scales into that range (the
// provisioner clicks at
// fraction * 32767 on both OSes).
inline constexpr int
    kSetupClickCoordinateMax = 32767;

struct SetupClick {
    bool valid = false;
    int x = 0;
    int y = 0;
};

namespace setup_input_detail {

// Surrounding ASCII whitespace is
// not part of the request: a script
// posting "esc\n" or "100,200\n"
// means the same as the Manager's
// bare body (the item 100 reading).
inline std::string trimmed(
    const std::string& body) {
    const std::size_t first =
        body.find_first_not_of(
            " \t\r\n");
    if (first == std::string::npos)
        return {};
    const std::size_t last =
        body.find_last_not_of(
            " \t\r\n");
    return body.substr(
        first, last - first + 1);
}

// One coordinate: decimal digits
// only (no sign, no spaces, no
// trailing junk `atoi` would have
// dropped), within the QMP
// absolute-axis range.
inline bool coordinate(
    const std::string& text, int& out) {
    if (text.empty() || text.size() > 5)
        return false;
    int value = 0;
    for (char c : text) {
        if (c < '0' || c > '9')
            return false;
        value = value * 10 + (c - '0');
    }
    if (value > kSetupClickCoordinateMax)
        return false;
    out = value;
    return true;
}

}  // namespace setup_input_detail

// The click body is exactly
// "<x>,<y>" in QMP absolute-axis
// coordinates. Anything else -- no
// comma, an empty or non-numeric
// half, a sign, extra fields, a
// coordinate past 32767 -- is
// refused instead of clicking 0,0
// or an unchecked point.
inline SetupClick parse_setup_click_body(
    const std::string& body) {
    const std::string text =
        setup_input_detail::trimmed(body);
    const std::size_t comma =
        text.find(',');
    if (comma == std::string::npos)
        return {};
    SetupClick click;
    if (!setup_input_detail::coordinate(
            text.substr(0, comma),
            click.x) ||
        !setup_input_detail::coordinate(
            text.substr(comma + 1),
            click.y))
        return {};
    click.valid = true;
    return click;
}

// The key body is one QEMU qcode.
// Qcodes are lowercase letters,
// digits and underscores (esc,
// shift, meta_l, kp_1, 1); anything
// else -- empty, spaces inside, a
// quote or brace that would break
// out of the QMP JSON string the
// qcode is embedded in -- is refused
// before QMP is touched. Returns the
// qcode to send, or empty when the
// body names none.
inline std::string parse_setup_key_body(
    const std::string& body) {
    const std::string text =
        setup_input_detail::trimmed(body);
    if (text.empty() || text.size() > 32)
        return {};
    for (char c : text) {
        const bool ok =
            (c >= 'a' && c <= 'z') ||
            (c >= '0' && c <= '9') ||
            c == '_';
        if (!ok) return {};
    }
    return text;
}

}  // namespace lsm::runtime
