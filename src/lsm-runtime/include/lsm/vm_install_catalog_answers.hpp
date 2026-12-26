#pragma once
// Parity item 115: the daemon
// VM install catalog answer
// (GET /api/vm/install/catalog).
// On Linux the answer carries
// ok, free_bytes, storage_path,
// existing_vms and the os
// catalog (id, label, version,
// support, installable,
// suggested_name,
// required_bytes, smbios, cpu,
// gpu, guest_agent, route, note,
// macrecovery_command and, for
// planned releases, the
// legacy_profile object) with
// the Linux escaping (quote,
// backslash, newline and
// carriage return; a tab or
// another control character
// stays raw). The Windows
// daemon built the same fields
// but escaped its strings its
// own way (a carriage return or
// a control character dropped,
// a tab escaped), so a storage
// path or VM name containing
// those bytes did not read back
// the same on Windows. Both
// daemons now build the answer
// here (the Linux bytes
// verbatim); each keeps its own
// Golden Gate required-bytes
// figure (the Linux root-aware
// one, the Windows env-aware
// one), passed in by the
// caller.
#include <cstdint>
#include <sstream>
#include <string>
#include <vector>

#include "lsm/vm_install.hpp"

namespace lsm::runtime {

// The Linux daemon's esc(),
// verbatim.
inline std::string
vm_install_catalog_json_escape(
    const std::string& s) {
    std::string o;
    for (char c : s) {
        if (c == '"' || c == '\\')
            o += '\\';
        if (c == '\n') o += "\\n";
        else if (c == '\r') o += "\\r";
        else o += c;
    }
    return o;
}

// The Linux answer, byte for
// byte for the same inputs.
// Tahoe and Golden Gate are
// installable; planned legacy
// releases stay catalog-only
// (support != Planned is the
// installable rule).
inline std::string
vm_install_catalog_json(
    uint64_t free_bytes,
    const std::string& storage_path,
    const std::vector<std::string>& existing,
    uint64_t goldengate_required) {
    std::ostringstream o;
    o << "{\"ok\":true,\"free_bytes\":"
      << free_bytes
      << ",\"storage_path\":\""
      << vm_install_catalog_json_escape(
             storage_path)
      << "\",\"existing_vms\":[";
    bool first = true;
    for (const auto& n : existing) {
        if (!first) o << ",";
        first = false;
        o << "\""
          << vm_install_catalog_json_escape(n)
          << "\"";
    }
    o << "],\"os\":[";
    first = true;
    for (const auto& os : vm_os_catalog()) {
        if (!first) o << ",";
        first = false;
        const std::string suggested =
            unique_vm_name(
                vm_os_default_name(os.kind),
                existing);
        o << "{\"id\":\"" << os.id
          << "\",\"label\":\""
          << vm_install_catalog_json_escape(
                 os.label)
          << "\",\"version\":\"" << os.version
          << "\",\"support\":\""
          << vm_os_support_id(os.support)
          << "\",\"installable\":"
          << (os.support != VmOsSupport::Planned
                  ? "true"
                  : "false")
          << ",\"suggested_name\":\""
          << vm_install_catalog_json_escape(
                 suggested)
          << "\",\"required_bytes\":"
          << (os.kind == VmOsKind::GoldenGate
                  ? goldengate_required
                  : vm_install_required_bytes(
                        os.kind))
          << ",\"smbios\":\""
          << vm_install_catalog_json_escape(
                 os.smbios)
          << "\",\"cpu\":\""
          << vm_install_catalog_json_escape(
                 os.cpu)
          << "\",\"gpu\":\""
          << vm_install_catalog_json_escape(
                 os.gpu)
          << "\",\"guest_agent\":\""
          << vm_install_catalog_json_escape(
                 os.guest_agent)
          << "\",\"route\":\""
          << vm_install_catalog_json_escape(
                 os.route)
          << "\",\"note\":\""
          << vm_install_catalog_json_escape(
                 os.note)
          << "\",\"macrecovery_command\":\""
          << vm_install_catalog_json_escape(
                 macrecovery_command(os.kind))
          << "\"";
        if (const auto* profile =
                vm_legacy_profile(os.kind)) {
            const auto plan =
                legacy_installer_plan(os.kind,
                                      ".");
            o << ",\"legacy_profile\":{"
                 "\"qemu_cpu\":\""
              << vm_install_catalog_json_escape(
                     profile->qemu_cpu)
              << "\",\"nic\":\""
              << vm_install_catalog_json_escape(
                     profile->nic_device)
              << "\",\"gpu\":\""
              << vm_install_catalog_json_escape(
                     profile->gpu_device)
              << "\",\"opencore\":\""
              << vm_install_catalog_json_escape(
                     profile->opencore)
              << "\",\"agent_mode\":\""
              << vm_install_catalog_json_escape(
                     profile->agent_mode)
              << "\",\"installer_url\":\""
              << vm_install_catalog_json_escape(
                     plan.ok ? plan.url : "")
              << "\",\"promotion_blockers\":"
              << legacy_promotion_blockers(
                     os.kind)
                     .size()
              << "}";
        }
        o << "}";
    }
    o << "]}";
    return o.str();
}

}  // namespace lsm::runtime
