// Parity item 133: the setup
// progress and window list
// routes (with their aliases)
// are path-only on Linux too.
//
// Parity item 131: the daemon
// route methods. The Linux
// daemon matches its read
// routes on the path alone
// (any method reads) and its
// settings/share routes write
// on POST and read for every
// other method; the Windows
// daemon required GET for
// all of them, so the same
// request was a 404 unknown
// route there. Both daemons
// now classify through the
// shared header, pinned here.
#include "lsm/daemon_route_methods.hpp"

#include <cassert>
#include <iostream>
#include <string>

int main() {
    using namespace lsm::runtime;

    // The path-only read routes
    // read with any method.
    const char* any_method[] = {
        "/api/health",
        "/api/system",
        "/api/system/storage",
        "/api/setup/plan",
        "/api/guest/permissions",
        "/api/vms",
        "/api/vm/status",
        "/api/vm/log",
        "/api/vm/cmdline",
        "/api/apps/install/status",
        "/api/update/status",
        "/api/usb/devices",
        "/api/smbios/models",
        "/api/smbios/generate",
        "/api/smbios/show",
        "/api/smbios/esp-show",
        "/api/disk/inspect",
        "/api/stream/status",
        "/api/setup/progress",
        "/api/provision/status",
        "/api/windows",
        "/api/stream/windows",
    };
    for (const char* path : any_method) {
        assert(daemon_route_any_method(path));
        assert(!daemon_route_read_fallback(path));
        for (const char* method :
             {"GET", "POST", "PUT", "DELETE",
              "HEAD", "PATCH"})
            assert(daemon_route_reads_with_method(
                path, method));
    }

    // The settings/share routes
    // read for every non-POST
    // method; POST is the write.
    const char* read_fallback[] = {
        "/api/settings/resources",
        "/api/settings/display-mode",
        "/api/settings/display-backend",
        "/api/settings/display-scale",
        "/api/settings/ui-scale",
        "/api/settings/idle-shutdown",
        "/api/settings/auto-start",
        "/api/share",
    };
    for (const char* path : read_fallback) {
        assert(daemon_route_read_fallback(path));
        assert(!daemon_route_any_method(path));
        for (const char* method :
             {"GET", "PUT", "DELETE", "HEAD",
              "PATCH"})
            assert(daemon_route_reads_with_method(
                path, method));
        assert(!daemon_route_reads_with_method(
            path, "POST"));
    }

    // Method-specific routes keep
    // requiring GET to read: the
    // runtime command routes
    // (item 114), the per-VM apps
    // routes, and unknown paths.
    for (const char* path :
         {"/api/runtime/doctor",
          "/api/reims/show", "/api/apps",
          "/api/apps/status",
          "/api/vm/settings", "/api/nope"}) {
        assert(!daemon_route_any_method(path));
        assert(!daemon_route_read_fallback(path));
        assert(daemon_route_reads_with_method(
            path, "GET"));
        assert(!daemon_route_reads_with_method(
            path, "POST"));
        assert(!daemon_route_reads_with_method(
            path, "PUT"));
    }

    std::cout << "daemon route methods ok\n";
    return 0;
}
