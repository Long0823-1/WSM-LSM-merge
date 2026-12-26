#pragma once
// Parity item 112: the daemon's
// /ui/ static-file serving. On
// Linux GET /ui/<name> serves one
// flat file of the Manager UI
// folder: a name containing ".."
// or "/" is a 400 "bad ui path",
// the type comes from the
// extension (.css/.js/.png, else
// application/octet-stream), and
// a missing or empty file is a
// 404 text/plain "UI file not
// found: <name>". The Windows
// daemon served nested paths
// under the UI folder, typed
// .svg/.webp as images, answered
// a missing file with the
// unknown-route JSON, and
// answered a missing or empty
// setup.js/styles.css/app.js
// with 200 and an empty body, so
// a broken install looked like a
// blank Manager instead of a
// missing file. Both daemons now
// decide the name, type and error
// answers here (the Linux rules,
// verbatim); Windows keeps its
// WSM branding rewrite of .js/
// .html bodies and its HTML page
// for a missing index/setup.
#include <string>

namespace lsm::runtime {

inline constexpr int
    kDaemonUiBadPathCode = 400;
inline constexpr int
    kDaemonUiNotFoundCode = 404;
// The Linux missing-file type,
// verbatim.
inline constexpr const char*
    kDaemonUiNotFoundType = "text/plain";

// True for the Linux static-file
// route: GET is checked by the
// caller, the path must start
// with "/ui/".
inline bool daemon_ui_is_file_path(
    const std::string& path) {
    return path.rfind("/ui/", 0) == 0;
}

// The Linux 400 body, byte for
// byte (its err_json of "bad ui
// path").
inline std::string
daemon_ui_bad_path_json() {
    return "{\"ok\":false,\"error\":"
           "\"bad ui path\"}";
}

// The Linux 404 body, byte for
// byte.
inline std::string
daemon_ui_not_found_body(
    const std::string& name) {
    return "UI file not found: " + name;
}

struct DaemonUiFile {
    bool bad = false;
    std::string name;
    std::string extension;
    std::string content_type;
};

// The Linux decision, verbatim:
// the name is everything after
// "/ui/", ".." or "/" in it is
// bad, and the type is chosen by
// the extension exactly as
// std::filesystem::path(name)
// .extension() reports it (a
// leading-dot name has none).
inline DaemonUiFile daemon_ui_file(
    const std::string& path) {
    DaemonUiFile out;
    out.name = path.substr(4);
    out.bad =
        out.name.find("..") !=
            std::string::npos ||
        out.name.find('/') !=
            std::string::npos;
    const auto dot = out.name.rfind('.');
    if (dot != std::string::npos &&
        dot != 0)
        out.extension = out.name.substr(dot);
    out.content_type =
        out.extension == ".css"
            ? "text/css; charset=utf-8"
        : out.extension == ".js"
            ? "application/javascript; "
              "charset=utf-8"
        : out.extension == ".png"
            ? "image/png"
            : "application/octet-stream";
    return out;
}

}  // namespace lsm::runtime
