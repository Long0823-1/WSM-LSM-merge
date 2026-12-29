#pragma once
#include "lsm/served_vm.hpp"

#include <string>

namespace lsm::runtime {

// Parity item 60: the Windows post-setup cleanup and the disk
// compact request were one marker each shared by every VM,
// <root>\runtime\config\setup-cleaned and
// <root>\runtime\config\compact-pending. The cleanup is the
// one-shot that removes the installer's 17 GB leftovers inside
// the served VM's guest plus the downloaded installer images on
// the host, so once it had run (or an adopted existing VM had
// armed the marker to skip it), a VM provisioned later never got
// its own cleanup. A compact asked for in Settings likewise
// belonged to whichever VM happened to be served when the idle
// tick consumed it: ask while one VM is served, select another
// and restart the daemon, and the other VM is shut down and
// compacted instead. Both markers are per-VM now
// (setup-cleaned-<vm>, compact-pending-<vm> for the pinned
// served VM, item 52). Each legacy shared marker is copied once
// to the VM served at first start after the upgrade -- the same
// claim recent-apps used (item 59) -- and that VM is recorded
// in a .<marker>-legacy-owner file, so a VM served later never
// inherits the claim. Pure path/decision arithmetic so both
// OSes' tests pin it; Linux behaviour/strings unchanged.
inline std::string post_setup_config_dir(const std::string& root) {
    if (root.empty()) return {};
    return root + "\\runtime\\config";
}

// Empty when the VM name could escape the config directory:
// callers must not read, write or delete through an empty result.
inline std::string setup_cleaned_path(const std::string& root,
                                      const std::string& vm_name) {
    if (root.empty() || !served_vm_name_valid(vm_name)) return {};
    return post_setup_config_dir(root) + "\\setup-cleaned-" + vm_name;
}

inline std::string legacy_setup_cleaned_path(const std::string& root) {
    if (root.empty()) return {};
    return post_setup_config_dir(root) + "\\setup-cleaned";
}

inline std::string legacy_setup_cleaned_owner_path(
    const std::string& root) {
    if (root.empty()) return {};
    return post_setup_config_dir(root) +
           "\\.setup-cleaned-legacy-owner";
}

inline std::string compact_pending_path(const std::string& root,
                                        const std::string& vm_name) {
    if (root.empty() || !served_vm_name_valid(vm_name)) return {};
    return post_setup_config_dir(root) + "\\compact-pending-" + vm_name;
}

inline std::string legacy_compact_pending_path(const std::string& root) {
    if (root.empty()) return {};
    return post_setup_config_dir(root) + "\\compact-pending";
}

inline std::string legacy_compact_pending_owner_path(
    const std::string& root) {
    if (root.empty()) return {};
    return post_setup_config_dir(root) +
           "\\.compact-pending-legacy-owner";
}

// A legacy marker may be claimed by the served VM only while no
// other VM is recorded as its owner. A recorded name that is not
// this VM -- valid or not -- means the marker was already
// assigned (or is not ours to reinterpret): never inherit it.
inline bool post_setup_legacy_claimable(const std::string& recorded_owner,
                                        const std::string& vm_name) {
    if (!served_vm_name_valid(vm_name)) return false;
    return recorded_owner.empty() || recorded_owner == vm_name;
}

// Copy a legacy marker only into a VM that has no per-VM marker
// of its own yet; an existing per-VM marker is newer truth and
// is never overwritten by the shared file.
inline bool post_setup_should_migrate(bool per_vm_exists,
                                      bool legacy_exists,
                                      const std::string& recorded_owner,
                                      const std::string& vm_name) {
    return !per_vm_exists && legacy_exists &&
           post_setup_legacy_claimable(recorded_owner, vm_name);
}

// Deleting a VM removes a legacy shared marker only when that
// VM owns it: the recorded claim, or -- for a marker no daemon
// has claimed yet -- the legacy app-library owner, the same
// condition that already removes legacy hidden-apps.txt
// (item 19). Deleting any other VM leaves the marker for its
// owner.
inline bool post_setup_legacy_removable(
    const std::string& recorded_owner,
    const std::string& legacy_library_owner,
    const std::string& deleted_vm) {
    if (!served_vm_name_valid(deleted_vm)) return false;
    if (!recorded_owner.empty()) return recorded_owner == deleted_vm;
    return legacy_library_owner == deleted_vm;
}

// Parity item 280: the cleanup's own work was discarded.
// A failed lsm-shrink.sh copy or guest run returned
// silently ("try again next start" with nothing in any
// log), so the installer's ~17 GB guest leftovers could
// stay forever indistinguishable from a cleaned VM; and
// installer images that failed to remove were skipped
// while the setup-cleaned marker was still written, so
// they were never retried and the marker claimed they
// were gone. Failures now log naming the VM (never a
// host/guest path or guest error text), and an
// incomplete installer-image removal writes no marker,
// so the next start retries. App prewarm was audited in
// the same pass and left alone: it only warms page cache
// in a detached guest job, keeps no state, and a miss
// just means a cold first launch -- intentional
// best-effort, unlike this one-shot cleanup.
inline std::string post_setup_guest_cleanup_log(
    const std::string& vm_name, bool script_copied,
    bool shrink_succeeded) {
    if (script_copied && shrink_succeeded) return "";
    if (!script_copied)
        return "could not copy the post-setup cleanup "
               "script into " +
               vm_name +
               "; its guest leftovers remain and cleanup "
               "retries at the next start";
    return "could not remove the guest leftovers in " +
           vm_name +
           "; cleanup retries at the next start";
}

// The setup-cleaned marker may only be written when the
// installer-image folder was scanned and every finished
// image in it was removed; anything else retries.
inline bool post_setup_installer_cleanup_complete(
    bool scan_ok, int failed_removals) {
    return scan_ok && failed_removals == 0;
}

inline std::string post_setup_installer_cleanup_log(
    const std::string& vm_name, bool scan_ok,
    int failed_removals) {
    if (post_setup_installer_cleanup_complete(
            scan_ok, failed_removals))
        return "";
    if (!scan_ok)
        return "could not scan the downloaded installer "
               "images after setting up " +
               vm_name +
               "; cleanup retries at the next start";
    return "could not remove " +
           std::to_string(failed_removals) +
           " downloaded installer image(s) after setting "
           "up " +
           vm_name +
           "; cleanup retries at the next start";
}

}  // namespace lsm::runtime
