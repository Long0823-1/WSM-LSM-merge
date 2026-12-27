// Parity item 117: the daemon
// VM settings answer
// (GET /api/vm/settings)
// follows the Linux contract
// on both OSes: name/current/
// state/running/headless,
// display mode, rootless
// backend/scale, guest
// performance, cpu pinning,
// guest resolution/refresh,
// scales, monitors,
// cpus/memory, disk, smbios,
// sip, agent ISO, guest
// session, import, delete
// inspection (running only
// when the inspection
// succeeded) and applies,
// with the Linux escaping.
#include "lsm/vm_settings_answers.hpp"

#include <cassert>
#include <iostream>
#include <string>

namespace {
using lsm::runtime::VmSettingsAnswer;
using lsm::runtime::vm_settings_json;
using lsm::runtime::
    vm_settings_json_escape;
using lsm::runtime::
    vm_settings_query_name;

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
    // The Linux escaping: quote,
    // backslash, newline and
    // carriage return escape; a
    // tab and another control
    // character stay raw.
    expect(vm_settings_json_escape(
               "a\"b\\c\nd\re\tf\x01g"),
           "a\\\"b\\\\c\\nd\\re\tf\x01g",
           "escape");

    VmSettingsAnswer a;
    a.name = "Tahoe\r\n\t\x01\"x\"";
    a.current = true;
    a.state = "running_headless";
    a.running = true;
    a.headless = true;
    a.display_mode = "window";
    a.rootless_backend = "auto";
    a.rootless_backend_active =
        "directcomposition";
    a.rootless_backend_note =
        "note\r\n\t";
    a.rootless_scale = "auto";
    a.guest_performance = "balanced";
    a.cpu_pinning = true;
    a.guest_resolution = "1920x1080";
    a.guest_resolution_auto = false;
    a.guest_refresh_rate = "60";
    a.host_scale = "1.5";
    a.effective_scale = "1.5";
    a.guest_density = "2";
    a.monitors_json =
        "[{\"name\":\"primary\"}]";
    a.cpus = 4;
    a.memory_mib = 8192;
    a.disk_path = "C:\\vm\\disk.qcow2";
    a.disk_ok = true;
    a.disk_virtual_bytes = 1000;
    a.disk_file_bytes = 500;
    a.disk_format = "qcow2";
    a.smbios_json = "{\"model\":\"x\"}";
    a.sip_json = "{\"ok\":true}";
    a.agent_iso_path = "/root/agent.iso";
    a.agent_iso_built = true;
    a.agent_iso_mounted = false;
    a.install_routes = {"iso: a",
                        "ssh: b"};
    a.guest_agent_connected = true;
    a.screen_recording = "granted";
    a.session_status =
        "logged-in session connected";
    a.import_origin = "imported";
    a.import_phase = "ready";
    a.import_files = {"a\tb", "c\r\nd"};
    a.delete_ok = true;
    a.delete_bytes = 12345;
    a.delete_running = true;
    a.delete_warnings = {"keep\r\n"};
    a.delete_error = "ignored";
    a.applies_display_mode =
        "next-start-or-desktop-open";
    a.applies_rootless_backend =
        "immediately";
    a.applies_rootless_scale =
        "immediately";
    a.applies_guest_performance =
        "immediately";
    a.applies_cpu_pinning =
        "immediately";

    // Byte for byte as on Linux.
    expect(
        vm_settings_json(a),
        "{\"ok\":true,"
        "\"name\":\"Tahoe\\r\\n\t\x01\\\"x\\\"\","
        "\"current\":true,"
        "\"state\":\"running_headless\","
        "\"running\":true,"
        "\"headless\":true,"
        "\"display_mode\":\"window\","
        "\"rootless_backend\":\"auto\","
        "\"rootless_backend_active\":"
        "\"directcomposition\","
        "\"rootless_backend_note\":"
        "\"note\\r\\n\t\","
        "\"rootless_scale\":\"auto\","
        "\"guest_performance\":\"balanced\","
        "\"cpu_pinning\":true,"
        "\"guest_resolution\":\"1920x1080\","
        "\"guest_resolution_auto\":false,"
        "\"guest_refresh_rate\":\"60\","
        "\"host_scale\":1.5,"
        "\"effective_scale\":1.5,"
        "\"guest_density\":2,"
        "\"monitors\":[{\"name\":\"primary\"}],"
        "\"cpus\":4,\"memory_mib\":8192,"
        "\"disk_path\":"
        "\"C:\\\\vm\\\\disk.qcow2\","
        "\"disk_virtual_bytes\":1000,"
        "\"disk_file_bytes\":500,"
        "\"disk_format\":\"qcow2\","
        "\"smbios\":{\"model\":\"x\"},"
        "\"sip\":{\"ok\":true},"
        "\"agent_iso\":{"
        "\"path\":\"/root/agent.iso\","
        "\"built\":true,\"mounted\":false,"
        "\"applies\":\"next-start\","
        "\"auto_run_in_macos\":false,"
        "\"install_routes\":"
        "[\"iso: a\",\"ssh: b\"]},"
        "\"guest\":{"
        "\"agent_connected\":true,"
        "\"screen_recording\":\"granted\","
        "\"session_status\":"
        "\"logged-in session connected\"},"
        "\"import\":{"
        "\"origin\":\"imported\","
        "\"phase\":\"ready\","
        "\"files\":[\"a\tb\",\"c\\r\\nd\"]},"
        "\"delete\":{\"bytes\":12345,"
        "\"running\":true,"
        "\"warnings\":[\"keep\\r\\n\"],"
        "\"error\":\"\"},"
        "\"applies\":{"
        "\"display_mode\":"
        "\"next-start-or-desktop-open\","
        "\"rootless_backend\":\"immediately\","
        "\"rootless_scale\":\"immediately\","
        "\"cpus\":\"next-start\","
        "\"memory_mib\":\"next-start\","
        "\"hdd\":\"stopped-only\","
        "\"smbios\":\"next-start\","
        "\"sip\":\"next-start\","
        "\"agent_iso\":\"next-start\","
        "\"guest_resolution\":\"next-start\","
        "\"guest_refresh_rate\":\"next-start\","
        "\"guest_performance\":\"immediately\","
        "\"cpu_pinning\":\"immediately\"}}",
        "settings");

    // A failed delete inspection
    // (and a failed disk
    // inspection) reads as on
    // Linux: bytes 0, running
    // false even when the VM is
    // running, no warnings, the
    // inspection error kept.
    a.disk_ok = false;
    a.delete_ok = false;
    a.delete_error = "inspect\r\nfailed";
    const std::string failed =
        vm_settings_json(a);
    expect(
        failed.substr(
            failed.find("\"disk_virtual")),
        "\"disk_virtual_bytes\":0,"
        "\"disk_file_bytes\":0,"
        "\"disk_format\":\"\","
        "\"smbios\":{\"model\":\"x\"},"
        "\"sip\":{\"ok\":true},"
        "\"agent_iso\":{"
        "\"path\":\"/root/agent.iso\","
        "\"built\":true,\"mounted\":false,"
        "\"applies\":\"next-start\","
        "\"auto_run_in_macos\":false,"
        "\"install_routes\":"
        "[\"iso: a\",\"ssh: b\"]},"
        "\"guest\":{"
        "\"agent_connected\":true,"
        "\"screen_recording\":\"granted\","
        "\"session_status\":"
        "\"logged-in session connected\"},"
        "\"import\":{"
        "\"origin\":\"imported\","
        "\"phase\":\"ready\","
        "\"files\":[\"a\tb\",\"c\\r\\nd\"]},"
        "\"delete\":{\"bytes\":0,"
        "\"running\":false,"
        "\"warnings\":[],"
        "\"error\":"
        "\"inspect\\r\\nfailed\"},"
        "\"applies\":{"
        "\"display_mode\":"
        "\"next-start-or-desktop-open\","
        "\"rootless_backend\":\"immediately\","
        "\"rootless_scale\":\"immediately\","
        "\"cpus\":\"next-start\","
        "\"memory_mib\":\"next-start\","
        "\"hdd\":\"stopped-only\","
        "\"smbios\":\"next-start\","
        "\"sip\":\"next-start\","
        "\"agent_iso\":\"next-start\","
        "\"guest_resolution\":\"next-start\","
        "\"guest_refresh_rate\":\"next-start\","
        "\"guest_performance\":\"immediately\","
        "\"cpu_pinning\":\"immediately\"}}",
        "failed inspections");

    // Parity item 171: ?name= alone
    // names the settings VM; ?vm=
    // is not read, and an absent or
    // empty name is the served VM.
    expect(vm_settings_query_name(
               "name=alpha", "served"),
           "alpha", "item 171 name");
    expect(vm_settings_query_name(
               "vm=other", "served"),
           "served", "item 171 vm ignored");
    expect(vm_settings_query_name(
               "name=&vm=other", "served"),
           "served",
           "item 171 empty name, vm ignored");
    expect(vm_settings_query_name(
               "vm=other&name=alpha",
               "served"),
           "alpha", "item 171 name wins");
    expect(vm_settings_query_name(
               "", "served"),
           "served", "item 171 no query");

    std::cout
        << "vm settings answers ok\n";
    return 0;
}
