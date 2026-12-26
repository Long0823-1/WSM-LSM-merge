#pragma once
// Parity item 101: the daemon's Mac app
// size setting -- GET/POST
// /api/settings/ui-scale -- answers the
// Linux way: the GET is
// {"setting":"<auto|percent>","scale":N}
// with the setting escaped, and the POST
// reads an empty body as "auto" (the
// Linux rule) and answers {"ok":true}.
// The Manager posts exactly the select
// values ("auto"/"100"/"125"/...), but a
// script posting "auto\n" (echo) or an
// empty body worked on Linux and was a
// bare 400 {"ok":false} -- no error
// field, the last one in the Windows
// daemon -- on Windows, which demanded
// the exact body; "125\n" slipped
// through atoi, so the two spellings of
// the same request disagreed. Both
// daemons now parse and answer through
// here (Linux bytes unchanged, including
// its fixed scale:100; Windows keeps
// reporting its real scale and its
// "windows" DPI field after the Linux
// fields, and keeps rejecting percents
// outside 50-300 -- the display-scale
// endpoint's 0.5-3 range -- now carrying
// the error).
#include <cstdio>
#include <cstdlib>
#include <string>

namespace lsm::runtime {

// The Linux daemon's esc(), verbatim:
// quote/backslash escaped, newline and
// carriage return as \n / \r, everything
// else (tab included) passed through.
inline std::string ui_scale_escape(
    const std::string& s) {
    std::string o;
    for (char c : s) {
        if (c == '"' || c == '\\') o += '\\';
        if (c == '\n') o += "\\n";
        else if (c == '\r') o += "\\r";
        else o += c;
    }
    return o;
}

// {"setting":"...","scale":N<extra>} --
// the Linux GET answer (scale 100 there),
// byte-identical. Windows passes its real
// scale and ,\"windows\":N as the extra.
inline std::string ui_scale_setting_json(
    const std::string& setting, int scale,
    const std::string& extra = "") {
    return std::string("{\"setting\":\"") +
           ui_scale_escape(setting) +
           "\",\"scale\":" +
           std::to_string(scale) + extra + "}";
}

// {"ok":true} -- the Linux ok_json(true)
// POST answer, byte-identical.
inline std::string ui_scale_success_json() {
    return "{\"ok\":true}";
}

// {"ok":false,"error":"..."} -- the Linux
// err_json() shape, byte-identical.
inline std::string ui_scale_error_json(
    const std::string& error) {
    return "{\"ok\":false,\"error\":\"" +
           ui_scale_escape(error) + "\"}";
}

// The Windows rejection for a percent
// outside 50-300 (or no percent at all);
// Linux stores any body verbatim, so this
// text only ever answers on Windows.
inline constexpr const char*
    kUiScaleInvalidError =
        "ui scale must be auto or 50-300";

// A parsed POST body: "auto" (or the
// empty body Linux reads as "auto"), or
// a percent in 50-300.
struct UiScalePost {
    bool ok = false;
    bool is_auto = false;
    int percent = 0;
};

inline UiScalePost parse_ui_scale_post(
    const std::string& body) {
    // The trailing trim the Linux
    // display-mode/display-scale handlers
    // apply verbatim, so "auto\n" from a
    // script is the "auto" the Manager
    // posts.
    std::string value = body;
    while (!value.empty() &&
           (value.back() == '\n' ||
            value.back() == '\r' ||
            value.back() == ' '))
        value.pop_back();
    UiScalePost post;
    // Linux: an empty body is "auto".
    if (value.empty() || value == "auto") {
        post.ok = true;
        post.is_auto = true;
        return post;
    }
    const int pct = std::atoi(value.c_str());
    if (pct >= 50 && pct <= 300) {
        post.ok = true;
        post.percent = pct;
    }
    return post;
}

// The ratio spelling Windows persists
// (125 -> "1.25"), the same %g the
// handler always used.
inline std::string ui_scale_ratio_string(
    int percent) {
    char buf[32];
    std::snprintf(buf, sizeof(buf), "%g",
                  percent / 100.0);
    return buf;
}

}  // namespace lsm::runtime
