// Parity item 113: the daemon
// GET /api/setup/plan answer
// follows the Linux contract on
// both OSes: both readiness
// spellings (whpx_ready and
// kvm_ready, the same value),
// then macos_name, sizes, drive,
// storage_path, minutes,
// vm_name, resources,
// display_mode and storage, with
// the Linux escaping.
#include "lsm/setup_plan_answers.hpp"

#include <cassert>
#include <iostream>
#include <string>

namespace {
using lsm::runtime::SetupPlanAnswer;
using lsm::runtime::setup_plan_json;
using lsm::runtime::setup_plan_json_escape;

void expect(const std::string& got,
            const std::string& want,
            const char* what) {
    if (got != want) {
        std::cerr << what << ": got ["
                  << got << "] want ["
                  << want << "]\n";
        assert(false);
    }
}
}  // namespace

int main() {
    // The Linux escaping, verbatim:
    // quote, backslash, newline and
    // carriage return escape; a tab
    // and other control characters
    // stay raw (the old Windows
    // reader dropped them and
    // escaped the tab).
    expect(setup_plan_json_escape(
               "a\"b\\c\nd\re\tf\x01g"),
           "a\\\"b\\\\c\\nd\\re\tf\x01g",
           "escape");
    expect(setup_plan_json_escape(""),
           "", "escape empty");

    // The Linux answer, byte for
    // byte: no drive kind, no fast
    // drive, both readiness
    // spellings carrying the same
    // value.
    SetupPlanAnswer linux;
    linux.reuse_installer = true;
    linux.hypervisor_ready = true;
    linux.macos_name = "macOS Tahoe";
    linux.download_bytes = 19700000000ULL;
    linux.disk_needed_bytes =
        75161927680ULL;
    linux.free_bytes = 133800000000ULL;
    linux.drive = "/home/user/lsm";
    linux.storage_path = "/home/user/lsm";
    linux.minutes = 60;
    linux.vm_name = "tahoe";
    linux.cpus = 6;
    linux.memory_mib = 8192;
    linux.display_mode = "window";
    linux.storage_json =
        "{\"ok\":true}";
    expect(
        setup_plan_json(linux),
        "{\"ok\":true,\"error\":\"\","
        "\"assets_error\":\"\","
        "\"platform\":\"\","
        "\"reuse_installer\":true,"
        "\"whpx_ready\":true,"
        "\"kvm_ready\":true,"
        // Parity item 230: Linux
        // answers the ready
        // default, unprobed.
        "\"vulkan_ready\":true,"
        "\"vulkan_api\":\"\","
        "\"gpu_name\":\"\","
        "\"macos_name\":\"macOS Tahoe\","
        "\"download_bytes\":19700000000,"
        "\"disk_needed_bytes\":"
        "75161927680,"
        "\"free_bytes\":133800000000,"
        "\"drive\":\"/home/user/lsm\","
        "\"drive_kind\":\"\","
        "\"fast_drive\":\"\","
        "\"fast_drive_kind\":\"\","
        "\"fast_drive_free\":0,"
        "\"storage_path\":"
        "\"/home/user/lsm\","
        "\"minutes\":60,"
        "\"vm_name\":\"tahoe\","
        "\"cpus\":6,"
        "\"memory_mib\":8192,"
        "\"display_mode\":\"window\","
        "\"recorded_settings\":null,"
        "\"storage\":{\"ok\":true}}",
        "linux plan");

    // Not ready: both spellings go
    // false together; the Windows
    // real drive_kind/fast_drive
    // values ride in the same
    // fields, and a backslash path
    // escapes the Linux way.
    SetupPlanAnswer win;
    // Parity item 239: missing assets block at review;
    // platform drives UI wording; recorded non-secret
    // settings seed a resume.
    win.ok = false;
    win.error = "Required setup files are missing (x).";
    win.assets_error = win.error;
    win.platform = "windows";
    win.has_recorded_settings = true;
    win.recorded_username = "taro";
    win.recorded_display_name = "Taro Yamada";
    win.recorded_language = "ja-JP";
    win.recorded_region = "JP";
    win.recorded_keyboard = "com.apple.keylayout.Japanese";
    win.recorded_timezone = "Asia/Tokyo";
    win.hypervisor_ready = false;
    // Parity item 230: a probed
    // Vulkan 1.1 GPU answers not
    // ready, with the version and
    // name the review screen
    // shows.
    win.vulkan_ready = false;
    win.vulkan_api = "1.1.95";
    win.gpu_name = "Intel UHD Graphics 620";
    win.macos_name = "macOS Tahoe";
    win.drive = "C:\\";
    win.drive_kind = "hdd";
    win.fast_drive = "D:\\";
    win.fast_drive_kind = "nvme";
    win.fast_drive_free = 500000000000ULL;
    win.storage_path =
        "C:\\Users\\u\\WSM";
    win.minutes = 45;
    win.vm_name = "wsm-default";
    win.cpus = 4;
    win.memory_mib = 8192;
    win.display_mode = "desktop";
    win.storage_json = "{}";
    expect(
        setup_plan_json(win),
        "{\"ok\":false,"
        "\"error\":\"Required setup "
        "files are missing (x).\","
        "\"assets_error\":\"Required "
        "setup files are missing (x).\","
        "\"platform\":\"windows\","
        "\"reuse_installer\":false,"
        "\"whpx_ready\":false,"
        "\"kvm_ready\":false,"
        "\"vulkan_ready\":false,"
        "\"vulkan_api\":\"1.1.95\","
        "\"gpu_name\":\"Intel UHD "
        "Graphics 620\","
        "\"macos_name\":\"macOS Tahoe\","
        "\"download_bytes\":0,"
        "\"disk_needed_bytes\":0,"
        "\"free_bytes\":0,"
        "\"drive\":\"C:\\\\\","
        "\"drive_kind\":\"hdd\","
        "\"fast_drive\":\"D:\\\\\","
        "\"fast_drive_kind\":\"nvme\","
        "\"fast_drive_free\":"
        "500000000000,"
        "\"storage_path\":"
        "\"C:\\\\Users\\\\u\\\\WSM\","
        "\"minutes\":45,"
        "\"vm_name\":\"wsm-default\","
        "\"cpus\":4,"
        "\"memory_mib\":8192,"
        "\"display_mode\":\"desktop\","
        "\"recorded_settings\":{"
        "\"username\":\"taro\","
        "\"display_name\":\"Taro Yamada\","
        "\"language\":\"ja-JP\","
        "\"region\":\"JP\","
        "\"keyboard\":\"com.apple."
        "keylayout.Japanese\","
        "\"timezone\":\"Asia/Tokyo\"},"
        "\"storage\":{}}",
        "windows plan");

    // A quote/newline in a name
    // escapes; display_mode is
    // interpolated as-is, as on
    // both daemons before.
    SetupPlanAnswer odd;
    odd.vm_name = "a\"b\nc";
    odd.display_mode = "window";
    odd.storage_json = "{}";
    const std::string got =
        setup_plan_json(odd);
    assert(got.find(
               "\"vm_name\":\"a\\\"b\\nc\"") !=
           std::string::npos);
    assert(got.find("\"kvm_ready\":"
                    "false") !=
           std::string::npos);

    std::cout
        << "setup plan answers ok\n";
    return 0;
}
