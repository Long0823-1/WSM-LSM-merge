#pragma once
// Parity item 77: Linux exposes the rootless display backend as
// `lsm display-backend [auto|x11|wayland]` over
// GET/POST /api/settings/display-backend, but Windows had neither
// the CLI command nor the endpoint -- the only Windows surface was
// the per-VM settings form's rootless_backend field, so a script
// or user following the Linux command got "unknown command" / 404
// instead of the answer the daemon already reports elsewhere
// (rootless_backend "auto", active "directcomposition"). The pure
// decision lives here so both OSes pin it; the Windows daemon and
// CLI apply it, Linux behaviour and strings are unchanged.
// WindowMode itself stays the LSM implementation standard; only
// the host compositor backend differs (DirectComposition).
//
// Parity item 147: the endpoint body is read the Linux way,
// literally -- the bare backend ("auto\n" from the CLI), trailing
// newline / carriage return / space dropped, and anything else
// refused 400, including the per-VM settings form's
// "rootless_backend=auto" key=value spelling, which belongs to
// /api/vm/settings. This header previously stripped that prefix
// on Windows, so the same body was accepted (or 409 for
// x11/wayland) there and refused 400 on Linux; both daemons now
// read through display_backend_from_body below. Linux behaviour
// and strings are unchanged.
//
// Parity item 148: the per-VM settings form's rootless_backend
// value is read exactly, as on Linux -- parse_kv keeps the
// value's spaces, so "rootless_backend=auto " (trailing space)
// is the Linux 400 there. The Windows form reused the endpoint
// decision below, whose body reading drops trailing newline /
// carriage return / space, so the same value was accepted
// (200 for auto, 409 for x11/wayland) on Windows. The form now
// goes through display_backend_windows_decision_for_value,
// which decides on the exact value; the endpoint keeps the
// body reading. Linux behaviour and strings are unchanged.
#include <string>

namespace lsm::runtime {

// The note the Windows daemon already reports for the backend.
inline const char* display_backend_windows_note() {
    return "Windows WindowMode uses DirectComposition; "
           "x11/wayland backends are Linux-only.";
}

inline bool display_backend_valid(const std::string& backend) {
    return backend == "auto" || backend == "x11" ||
           backend == "wayland";
}

// The Linux body reading verbatim (parity item 147): trailing
// '\n', '\r' and ' ' drop, nothing else is stripped -- no
// key=value prefix, no leading whitespace.
inline std::string display_backend_from_body(std::string body) {
    while (!body.empty() &&
           (body.back() == '\n' || body.back() == '\r' ||
            body.back() == ' '))
        body.pop_back();
    return body;
}

struct DisplayBackendDecision {
    int code = 200;           // HTTP status for the endpoint
    std::string backend;      // normalised requested backend
    std::string error;        // empty when code == 200
};

// Windows decision for a requested backend: "auto" is the only
// selectable value (it resolves to DirectComposition); x11/wayland
// are refused with the same 409 wording the per-VM settings form
// already used, anything else is the Linux 400.
// The decision on an already-read backend value, exactly as
// written (parity item 148): no trailing-whitespace drop, so
// the per-VM settings form's "auto " is the Linux 400.
inline DisplayBackendDecision
display_backend_windows_decision_for_value(
    const std::string& value) {
    DisplayBackendDecision d;
    d.backend = value;
    if (!display_backend_valid(d.backend)) {
        d.code = 400;
        d.error = "rootless backend must be auto, x11 or wayland";
    } else if (d.backend != "auto") {
        d.code = 409;
        d.error = "Windows WindowMode uses DirectComposition; the " +
                  d.backend + " backend is Linux-only.";
    }
    return d;
}

// The endpoint decision: the body is read the Linux way
// (display_backend_from_body) and then decided exactly.
inline DisplayBackendDecision display_backend_windows_decision(
    const std::string& body) {
    return display_backend_windows_decision_for_value(
        display_backend_from_body(body));
}

}  // namespace lsm::runtime
