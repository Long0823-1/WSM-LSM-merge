// parity item 80: Windows `lsm setup-progress [--watch]` gains
// the Linux human stage report and exit decision. It used to
// dump the raw progress JSON and look for "failed":true, which
// the provisioner progress JSON never emits (state:"failed"),
// so a failed fresh install exited 0. Linux behaviour/strings
// unchanged (the formatter is the Linux CLI's, extracted).
#include "lsm/setup_progress_cli.hpp"

#include <cassert>
#include <iostream>

int main() {
    using namespace lsm::runtime;

    // Running fresh install, exactly the Linux lines.
    const std::string running =
        "{\"state\":\"running\",\"stage\":\"macos-install\","
        "\"stage_index\":5,\"stage_count\":10,\"elapsed_sec\":125,"
        "\"title\":\"Installing macOS\",\"detail\":\"Copying\","
        "\"bytes_done\":2500000000,\"indeterminate\":true,"
        "\"busy\":true,\"running\":true}";
    assert(setup_progress_cli_format(running) ==
           "[####>.....] stage 5/10 macos-install (macos-install)"
           "  elapsed 2m 5s  state=running\n"
           "  Installing macOS \u2014 Copying"
           "  [2.5 GB measured]"
           "  (stage progress indeterminate)\n");
    assert(setup_progress_cli_exit_code(running, false) == 0);
    assert(setup_progress_cli_exit_code(running, true) == -1);

    // Failed provisioner job: no "failed":true anywhere, the
    // state alone decides, watched or not.
    const std::string failed =
        "{\"state\":\"failed\",\"stage\":\"first-boot\","
        "\"stage_index\":7,\"stage_count\":10,\"elapsed_sec\":61,"
        "\"title\":\"First boot\",\"detail\":\"\","
        "\"bytes_done\":0,\"indeterminate\":false,"
        "\"error\":\"guest did not answer\",\"resumable\":true,"
        "\"busy\":false,\"running\":false}";
    assert(setup_progress_cli_format(failed) ==
           "[######x...] stage 7/10 first-boot (first-boot)"
           "  elapsed 1m 1s  state=failed\n"
           "  First boot\n"
           "  error: guest did not answer\n"
           "  resumable: yes \u2014 re-enter settings in "
           "Manager/CLI to resume\n");
    assert(setup_progress_cli_exit_code(failed, false) == 1);
    assert(setup_progress_cli_exit_code(failed, true) == 1);

    // Failed import record (failed:true present) agrees, and a
    // non-resumable failure says so.
    const std::string failed_import =
        "{\"state\":\"failed\",\"failed\":true,\"stage\":\"preflight\","
        "\"stage_index\":1,\"stage_count\":10,\"elapsed_sec\":3,"
        "\"title\":\"Import\",\"error\":\"bad image\","
        "\"resumable\":false}";
    assert(setup_progress_cli_exit_code(failed_import, true) == 1);
    assert(setup_progress_cli_format(failed_import).find(
               "  resumable: no\n") != std::string::npos);

    // Ready fills the bar and drops the indeterminate note;
    // idle stops a watch too.
    const std::string ready =
        "{\"state\":\"ready\",\"stage\":\"done\",\"stage_index\":10,"
        "\"stage_count\":10,\"elapsed_sec\":3600,\"title\":\"Done\","
        "\"bytes_done\":12345678901,\"indeterminate\":true}";
    assert(setup_progress_cli_format(ready) ==
           "[##########] stage 10/10 done (done)"
           "  elapsed 60m 0s  state=ready\n"
           "  Done  [12.3457 GB measured]\n");
    assert(setup_progress_cli_exit_code(ready, true) == 0);
    const std::string idle = "{\"state\":\"idle\"}";
    assert(setup_progress_cli_format(idle) ==
           "[>.........] stage 1/10  (preflight)"
           "  elapsed 0m 0s  state=idle\n  \n");
    assert(setup_progress_cli_exit_code(idle, true) == 0);

    // Missing fields keep the Linux defaults; an unknown state
    // keeps a watch polling.
    assert(setup_progress_cli_exit_code("{}", true) == -1);
    assert(setup_progress_cli_exit_code("{}", false) == 0);
    assert(setup_progress_cli_state(running) == "running");

    // Parity item 150: the progress
    // guidance lines, byte for byte as
    // Linux prints them. Windows
    // pointed install/repair at the raw
    // "GET /api/setup/progress"
    // endpoint and named setup-progress
    // after setup instead of the
    // Manager setup page.
    assert(std::string(setup_started_message()) ==
           "Setup started. Progress: "
           "lsm manager --setup\n");
    assert(std::string(install_started_message()) ==
           "Install started in the background. "
           "Progress: lsm setup-progress --watch\n");
    assert(std::string(repair_running_message()) ==
           "Repair running; progress: "
           "lsm setup-progress --watch\n");

    std::cout << "lsm_setup_progress_cli_tests ok\n";
    return 0;
}
