// Parity item 203: the Windows-only CLI commands
// relink-shortcuts / qmp-dump / snap-manager exit 1 when
// their work failed instead of claiming success with
// exit 0. Linux has no counterpart commands;
// behaviour/strings unchanged.
#include "lsm/windows_cli_exit.hpp"

#include <cassert>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>
#include <vector>

int main() {
    using namespace lsm::runtime;

    // relink-shortcuts: no FAILED line is success (an empty
    // registry included); any FAILED is exit 1.
    assert(relink_shortcuts_exit_code(0) == 0);
    assert(relink_shortcuts_exit_code(1) == 1);
    assert(relink_shortcuts_exit_code(7) == 1);

    // The checked write round-trips every chunk in order.
    std::error_code ec;
    std::filesystem::path dir =
        std::filesystem::temp_directory_path(ec) /
        "lsm-windows-cli-exit-tests";
    std::filesystem::create_directories(dir, ec);
    assert(!ec);
    std::string head = "BM";
    std::vector<uint8_t> body = {1, 2, 3, 4};
    std::filesystem::path out = dir / "capture.bmp";
    assert(cli_write_binary_file(
        out.string(),
        {{head.data(), head.size()},
         {body.data(), body.size()}}));
    std::ifstream in(out, std::ios::binary);
    std::string got((std::istreambuf_iterator<char>(in)),
                    std::istreambuf_iterator<char>());
    assert(got.size() == 6);
    assert(got.compare(0, 2, "BM") == 0);
    assert(static_cast<uint8_t>(got[2]) == 1);
    assert(static_cast<uint8_t>(got[5]) == 4);

    // An unwritable path is a failure, not a success line:
    // a missing folder, and a directory as the file.
    assert(!cli_write_binary_file(
        (dir / "no-such-folder" / "capture.bmp").string(),
        {{head.data(), head.size()}}));
    assert(!cli_write_binary_file(
        dir.string(), {{head.data(), head.size()}}));
    std::filesystem::remove_all(dir, ec);

    assert(cli_output_write_failure_message(
               "QMP screendump failed", "C:\\x\\dump.bmp") ==
           "QMP screendump failed: could not write "
           "C:\\x\\dump.bmp\n");
    assert(cli_output_write_failure_message(
               "WSM window capture failed", "snap.bmp") ==
           "WSM window capture failed: could not write "
           "snap.bmp\n");

    // snap-manager geometry is refused before the pixel
    // buffer is sized from it.
    assert(snap_manager_geometry_ok(1920, 1080));
    assert(!snap_manager_geometry_ok(0, 1080));
    assert(!snap_manager_geometry_ok(1920, 0));
    assert(!snap_manager_geometry_ok(-32000, -32000));

    // The capture needs BitBlt and every scan line.
    assert(snap_manager_capture_ok(1080, true, 1080));
    assert(!snap_manager_capture_ok(1080, false, 1080));
    assert(!snap_manager_capture_ok(1080, true, 0));
    assert(!snap_manager_capture_ok(1080, true, 1079));

    std::cout << "lsm_windows_cli_exit_tests ok\n";
    return 0;
}
