#pragma once
// Parity item 131: the daemon
// route methods. On Linux a
// group of read routes is
// matched on the path alone:
// any method (OPTIONS is
// answered 204 before routing
// on both daemons) reads
// health, system, setup plan,
// guest permissions, the VM
// list/status/log/cmdline,
// the app install status, the
// update status, USB devices,
// the SMBIOS models/generate/
// show/esp-show answers, disk
// inspect and stream status.
// A second group -- the
// settings routes and share --
// writes on POST and answers
// its read answer for every
// other method. The Windows
// daemon required GET for all
// of them, so the same
// request with another method
// (a script probing health
// with POST, a PUT reading a
// setting back) was a 404
// unknown route on Windows
// and the read answer on
// Linux. Both daemons now
// classify the routes here
// (the Linux path list
// verbatim); each keeps its
// own handlers, answers and
// status codes, and the
// method-specific routes
// (including the runtime
// command GET requirement,
// item 114) are unchanged.
#include <string>

namespace lsm::runtime {

// The Linux path-only read
// routes, verbatim.
inline bool daemon_route_any_method(
    const std::string& path) {
    return path == "/api/health" ||
           path == "/api/system" ||
           path == "/api/system/storage" ||
           path == "/api/setup/plan" ||
           path == "/api/guest/permissions" ||
           path == "/api/vms" ||
           path == "/api/vm/status" ||
           path == "/api/vm/log" ||
           path == "/api/vm/cmdline" ||
           path == "/api/apps/install/status" ||
           path == "/api/update/status" ||
           path == "/api/usb/devices" ||
           path == "/api/smbios/models" ||
           path == "/api/smbios/generate" ||
           path == "/api/smbios/show" ||
           path == "/api/smbios/esp-show" ||
           path == "/api/disk/inspect" ||
           path == "/api/stream/status";
}

// The Linux routes that write
// on POST and answer their
// read answer for every other
// method, verbatim.
inline bool daemon_route_read_fallback(
    const std::string& path) {
    return path == "/api/settings/resources" ||
           path == "/api/settings/display-mode" ||
           path == "/api/settings/display-backend" ||
           path == "/api/settings/display-scale" ||
           path == "/api/settings/ui-scale" ||
           path == "/api/settings/idle-shutdown" ||
           path == "/api/settings/auto-start" ||
           path == "/api/share";
}

// Whether this method takes
// the route's read answer, as
// on Linux: any method for a
// path-only route, every
// non-POST method for a
// read-fallback route, GET
// for anything else.
inline bool daemon_route_reads_with_method(
    const std::string& path,
    const std::string& method) {
    if (daemon_route_any_method(path))
        return true;
    if (daemon_route_read_fallback(path))
        return method != "POST";
    return method == "GET";
}

}  // namespace lsm::runtime
