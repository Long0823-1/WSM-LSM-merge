// Parity item 97: GET /api/provision/status is
// the Linux alias of GET /api/setup/progress;
// the Manager status pill reads running /
// stage_index / stage_total / stage_name /
// title from it. Windows answered the alias
// from its legacy provision state instead, so
// the installing stage never showed. The
// endpoint classification and the Windows
// legacy fields appended after the Linux
// fields are pinned here.
#include "lsm/provision_status_answers.hpp"

#include <cassert>
#include <iostream>
#include <string>

int main() {
    using namespace lsm::runtime;

    assert(setup_progress_endpoint(
        "/api/setup/progress"));
    assert(setup_progress_endpoint(
        "/api/provision/status"));
    assert(!setup_progress_endpoint(
        "/api/provision/start"));
    assert(!setup_progress_endpoint(
        "/api/setup/plan"));
    assert(!setup_progress_endpoint(""));

    // Legacy fields after the Linux fields; the
    // Linux answer keeps its bytes and order.
    LegacyProvisionStatus legacy;
    legacy.running = true;
    legacy.stage = "Saving \"template\"\r\n";
    legacy.percent = 80;
    legacy.exit_code = 0;
    legacy.reims_ctl_ready = true;
    legacy.qemu_ready = false;
    legacy.logs = {"copying\\disk", "done\tok"};
    const std::string progress =
        "{\"state\":\"installing\",\"running\":true,"
        "\"stage_index\":5,\"stage_total\":10,"
        "\"stage_name\":\"macos-install\","
        "\"vm_exists\":true}";
    assert(provision_status_with_legacy(progress,
                                        legacy) ==
           "{\"state\":\"installing\",\"running\":true,"
           "\"stage_index\":5,\"stage_total\":10,"
           "\"stage_name\":\"macos-install\","
           "\"vm_exists\":true,"
           "\"legacy_running\":true,"
           "\"legacy_stage\":\"Saving \\\"template\\\"\\n\","
           "\"legacy_percent\":80,\"exit_code\":0,"
           "\"reims_ctl_ready\":true,"
           "\"qemu_ready\":false,"
           "\"logs\":[\"copying\\\\disk\",\"done\\tok\"]}");

    // Idle legacy job, empty logs.
    LegacyProvisionStatus idle;
    assert(provision_status_legacy_extra(idle) ==
           ",\"legacy_running\":false,"
           "\"legacy_stage\":\"idle\","
           "\"legacy_percent\":0,\"exit_code\":0,"
           "\"reims_ctl_ready\":false,"
           "\"qemu_ready\":false,\"logs\":[]");

    // A non-object answer is left alone.
    assert(provision_status_with_legacy("[]",
                                        legacy) ==
           "[]");
    assert(provision_status_with_legacy("",
                                        legacy)
               .empty());

    std::cout
        << "lsm_provision_status_answers_tests ok\n";
    return 0;
}
