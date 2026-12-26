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

// Normalise a POST body the way the sibling display-mode/scale
// endpoints do: the Linux CLI posts the bare value, the per-VM
// settings form posts key=value.
inline std::string display_backend_from_body(std::string body) {
    const std::string prefix = "rootless_backend=";
    if (body.rfind(prefix, 0) == 0) body = body.substr(prefix.size());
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
inline DisplayBackendDecision display_backend_windows_decision(
    const std::string& body) {
    DisplayBackendDecision d;
    d.backend = display_backend_from_body(body);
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

}  // namespace lsm::runtime
