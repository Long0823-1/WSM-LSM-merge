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

// Parity item 248: whether a
// display-mode change actually
// persisted on Windows. The
// setting is the
// runtime\\config\\display-mode
// file the GET and the next
// daemon start read. The
// Windows handler applied the
// mode to the live session
// first and discarded the file
// write (and the per-VM
// lsm-settings.conf save)
// result, answering 200
// regardless, so a mode that
// never persisted silently
// reverted at the next start
// while the session, the Dock
// apply (which re-reads the
// file) and the persisted
// state disagreed. The verdict
// is the raw file content read
// back after the write: it
// must be readable and equal
// the requested mode. Callers
// persist (and verify) before
// applying to the session, so
// an unpersisted change leaves
// the session on the persisted
// mode and is answered a 500
// carrying the error, like the
// share toggle (item 244) and
// the idle-shutdown toggle
// (item 246). Success bytes
// are unchanged.
inline bool display_mode_persisted(
    const std::string& requested,
    const std::string& read_back,
    bool read_ok) {
    return read_ok && read_back == requested;
}

inline int display_mode_persist_http_code(
    bool persisted) {
    return persisted ? 200 : 500;
}

inline std::string display_mode_persist_error_json() {
    return "{\"ok\":false,\"error\":\"Could "
           "not change display mode "
           "settings.\"}";
}

}  // namespace lsm::runtime
