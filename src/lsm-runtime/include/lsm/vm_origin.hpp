#pragma once
#include <string>

namespace lsm::runtime {

// Parity item 79: where a VM came from ("fresh" install vs
// "imported" disk/VM), as reported in the per-VM settings JSON
// (`import.origin`/`import.phase`) that drives the Manager's
// session note. Linux records the origin on every import route
// (mark_imported_install) and reports the recorded state for the
// current VM; Windows recorded nothing on any import route and
// hardcoded origin "unknown", so the Manager always showed
// "Origin unknown" and never the imported-disk guidance (agent
// ISO / guest-session enable; fresh-install automation does not
// overwrite the existing account) or the fresh-install note.
//
// The recorded state is per-VM on Windows (fresh installs already
// save fresh-install-<vm>.state). The legacy unscoped state file
// is only attributed to the current VM, exactly as Linux reports
// it, so another VM's origin is never inherited.
struct VmOriginReport {
    std::string origin = "unknown";
    std::string phase;
};

inline VmOriginReport vm_origin_report(const std::string& per_vm_origin,
                                       const std::string& per_vm_phase,
                                       const std::string& legacy_origin,
                                       const std::string& legacy_phase,
                                       bool is_current) {
    if (!per_vm_origin.empty()) return {per_vm_origin, per_vm_phase};
    if (is_current && !legacy_origin.empty())
        return {legacy_origin, legacy_phase};
    return {};
}

// Linux rule (mark_imported_install): an in-progress fresh
// install is never re-marked imported; anything else (no state,
// a finished fresh install, an earlier import) may be.
inline bool mark_imported_allowed(const std::string& origin,
                                  const std::string& phase) {
    return !(origin == "fresh" && phase != "ready");
}

}  // namespace lsm::runtime
