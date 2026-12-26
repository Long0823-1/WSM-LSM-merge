// Parity item 95: the VM list / VM settings run
// state follows the Linux contract on both OSes --
// a running VM without its desktop window is
// "running_headless" (Manager: "Running headless
// (rootless apps)"), with the desktop window it
// is "running", otherwise "stopped". Linux JSON
// bytes are pinned verbatim.
#include "lsm/vm_list_answers.hpp"

#include <cassert>
#include <iostream>
#include <string>
#include <vector>

int main() {
    using namespace lsm::runtime;

    // State decision, Linux verbatim.
    assert(vm_run_state(true, true) ==
           "running_headless");
    assert(vm_run_state(true, false) == "running");
    assert(vm_run_state(false, true) == "stopped");
    assert(vm_run_state(false, false) == "stopped");

    // Empty list: Linux bytes verbatim.
    assert(vm_list_json("lsm-default", {}) ==
           "{\"ok\":true,\"current\":\"lsm-default\","
           "\"vms\":[]}");

    // Entries in the order given (Linux directory
    // order; Windows sorts before calling), with
    // escaping.
    std::vector<VmListEntry> entries;
    entries.push_back({"tahoe\"1", true, true, true});
    entries.push_back({"other", false, true, false});
    entries.push_back({"idle", false, false, false});
    assert(vm_list_json("tahoe\"1", entries) ==
           "{\"ok\":true,\"current\":\"tahoe\\\"1\","
           "\"vms\":["
           "{\"name\":\"tahoe\\\"1\",\"current\":true,"
           "\"state\":\"running_headless\"},"
           "{\"name\":\"other\",\"current\":false,"
           "\"state\":\"running\"},"
           "{\"name\":\"idle\",\"current\":false,"
           "\"state\":\"stopped\"}]}");

    std::cout << "lsm_vm_list_answers_tests ok\n";
    return 0;
}
