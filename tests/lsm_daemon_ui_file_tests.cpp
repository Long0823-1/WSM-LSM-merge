// Parity item 112: the daemon
// /ui/ static-file serving follows
// the Linux contract on both OSes:
// one flat UI-folder file, ".." or
// "/" in the name is the 400 "bad
// ui path", types come from the
// .css/.js/.png extension rule
// (everything else, .svg/.webp
// included, is octet-stream), and
// a missing or empty file is the
// 404 text/plain "UI file not
// found: <name>".
#include "lsm/daemon_ui_file.hpp"

#include <cassert>
#include <iostream>
#include <string>

namespace {
using lsm::runtime::daemon_ui_bad_path_json;
using lsm::runtime::daemon_ui_file;
using lsm::runtime::daemon_ui_is_file_path;
using lsm::runtime::daemon_ui_not_found_body;

void expect(const std::string& got,
            const std::string& want,
            const char* what) {
    if (got != want) {
        std::cerr << what << ": got [" << got
                  << "] want [" << want << "]\n";
        assert(false);
    }
}

void expect_file(const std::string& path,
                 const std::string& name,
                 const std::string& type) {
    const auto ui = daemon_ui_file(path);
    assert(!ui.bad);
    expect(ui.name, name, "name");
    expect(ui.content_type, type,
           "content type");
}
}  // namespace

int main() {
    // Only the /ui/ prefix is the
    // static-file route.
    assert(daemon_ui_is_file_path("/ui/"));
    assert(daemon_ui_is_file_path(
        "/ui/app.js"));
    assert(!daemon_ui_is_file_path("/ui"));
    assert(!daemon_ui_is_file_path(
        "/api/health"));
    assert(!daemon_ui_is_file_path("/"));

    // The Manager's real assets and
    // their Linux types.
    expect_file("/ui/styles.css",
                "styles.css",
                "text/css; charset=utf-8");
    expect_file("/ui/app.js", "app.js",
                "application/javascript; "
                "charset=utf-8");
    expect_file("/ui/setup.js", "setup.js",
                "application/javascript; "
                "charset=utf-8");
    expect_file("/ui/lsm.png", "lsm.png",
                "image/png");

    // Everything else is
    // octet-stream: .svg/.webp (the
    // old Windows image types),
    // .html, unknown and missing
    // extensions, an upper-case
    // extension, and a leading-dot
    // name (no extension, as
    // std::filesystem reports it).
    expect_file("/ui/logo.svg", "logo.svg",
                "application/octet-stream");
    expect_file("/ui/logo.webp",
                "logo.webp",
                "application/octet-stream");
    expect_file("/ui/index.html",
                "index.html",
                "application/octet-stream");
    expect_file("/ui/data.bin", "data.bin",
                "application/octet-stream");
    expect_file("/ui/README", "README",
                "application/octet-stream");
    expect_file("/ui/STYLES.CSS",
                "STYLES.CSS",
                "application/octet-stream");
    expect_file("/ui/.css", ".css",
                "application/octet-stream");
    expect_file("/ui/", "",
                "application/octet-stream");
    expect(daemon_ui_file("/ui/app.js")
               .extension,
           ".js", "extension");
    expect(daemon_ui_file("/ui/.css")
               .extension,
           "", "leading-dot extension");

    // Nested and parent names are
    // the Linux 400, byte for byte.
    assert(daemon_ui_file("/ui/sub/app.js")
               .bad);
    assert(daemon_ui_file("/ui/../secret")
               .bad);
    assert(daemon_ui_file("/ui/a..b").bad);
    assert(daemon_ui_file("/ui/..").bad);
    assert(lsm::runtime::
               kDaemonUiBadPathCode == 400);
    expect(daemon_ui_bad_path_json(),
           "{\"ok\":false,\"error\":"
           "\"bad ui path\"}",
           "bad path body");

    // A missing or empty file is
    // the Linux 404, byte for byte.
    assert(lsm::runtime::
               kDaemonUiNotFoundCode == 404);
    expect(lsm::runtime::
               kDaemonUiNotFoundType,
           "text/plain", "not found type");
    expect(daemon_ui_not_found_body(
               "app.js"),
           "UI file not found: app.js",
           "not found body");
    expect(daemon_ui_not_found_body(""),
           "UI file not found: ",
           "empty name body");
    std::cout << "daemon ui file tests ok\n";
    return 0;
}
