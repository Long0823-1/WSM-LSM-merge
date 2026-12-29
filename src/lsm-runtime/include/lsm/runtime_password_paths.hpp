#pragma once
#include "lsm/internal_save_answers.hpp"
#include "lsm/secret_file.hpp"
#include "lsm/served_vm.hpp"

#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>

namespace lsm::runtime {

// Parity item 62: the saved guest-account password was one file
// shared by every VM, <root>\runtime\config\guest\password (plus
// its password.pending transaction), even though the Manager
// password session already targets the served VM's account and
// ssh_port (item 56) and the guest account itself is recorded
// per-VM (guest-ssh-<vm>.conf). Changing the password while one
// VM was served overwrote the saved password of every other VM:
// the Manager then showed a password the other guest does not
// accept, its keychain step used the wrong old password, and an
// interrupted change's pending file was reconciled against
// whichever VM happened to be served next (deleting the record
// of a change the first guest had accepted). A custom-account
// fresh install likewise deleted the shared file, taking another
// VM's saved password with it. The saved password is per-VM now:
// password-<vm> / password-<vm>.pending beside the shared SSH
// key. The legacy shared files are copied once to the VM that
// first claims them (daemon start, provisioner payload, or a
// Manager password read/change) and that VM is recorded in
// .password-legacy-owner, so a VM served later never inherits
// another VM's password -- it simply has none saved, and a
// change still works through the passwordless-sudo reset.
// Header-only so the daemon, provisioner and Manager (which does
// not link lsm-appman) share one implementation; pure
// path/decision arithmetic is pinned by both OSes' tests. Linux
// behaviour/strings unchanged.
inline std::string runtime_password_dir(const std::string& root) {
    if (root.empty()) return {};
    return root + "\\runtime\\config\\guest";
}

// Empty when the VM name could escape the guest directory:
// callers must not read, write or delete through an empty result.
inline std::string runtime_password_path(const std::string& root,
                                         const std::string& vm_name) {
    if (root.empty() || !served_vm_name_valid(vm_name)) return {};
    return runtime_password_dir(root) + "\\password-" + vm_name;
}

inline std::string runtime_password_pending_path(
    const std::string& root, const std::string& vm_name) {
    const std::string path = runtime_password_path(root, vm_name);
    return path.empty() ? path : path + ".pending";
}

inline std::string legacy_runtime_password_path(
    const std::string& root) {
    if (root.empty()) return {};
    return runtime_password_dir(root) + "\\password";
}

inline std::string legacy_runtime_password_pending_path(
    const std::string& root) {
    if (root.empty()) return {};
    return runtime_password_dir(root) + "\\password.pending";
}

inline std::string legacy_runtime_password_owner_path(
    const std::string& root) {
    if (root.empty()) return {};
    return runtime_password_dir(root) + "\\.password-legacy-owner";
}

// The legacy files may be claimed by a VM only while no other VM
// is recorded as their owner. A recorded name that is not this
// VM -- valid or not -- means the password was already assigned
// (or the marker is not ours to reinterpret): never inherit it.
inline bool runtime_password_legacy_claimable(
    const std::string& recorded_owner, const std::string& vm_name) {
    if (!served_vm_name_valid(vm_name)) return false;
    return recorded_owner.empty() || recorded_owner == vm_name;
}

// Copy a legacy file only into a VM that has no per-VM file of
// its own yet; an existing password-<vm> is newer truth and is
// never overwritten by the shared file.
inline bool runtime_password_should_migrate(
    bool per_vm_exists, bool legacy_exists,
    const std::string& recorded_owner, const std::string& vm_name) {
    return !per_vm_exists && legacy_exists &&
           runtime_password_legacy_claimable(recorded_owner, vm_name);
}

// Deleting a VM removes the legacy shared files only when that
// VM owns them: the recorded claim, or -- for legacy files no
// start has claimed yet -- the legacy app-library owner, the
// same condition that already removes legacy hidden-apps.txt
// (item 19). Deleting any other VM leaves them for their owner.
inline bool runtime_password_legacy_removable(
    const std::string& recorded_owner,
    const std::string& legacy_library_owner,
    const std::string& deleted_vm) {
    if (!served_vm_name_valid(deleted_vm)) return false;
    if (!recorded_owner.empty()) return recorded_owner == deleted_vm;
    return legacy_library_owner == deleted_vm;
}

inline std::string legacy_runtime_password_owner(
    const std::string& root) {
    std::ifstream f(legacy_runtime_password_owner_path(root));
    std::string recorded;
    std::getline(f, recorded);
    while (!recorded.empty() &&
           (recorded.back() == '\r' || recorded.back() == '\n' ||
            recorded.back() == ' '))
        recorded.pop_back();
    return recorded;
}

// Copy the legacy shared password (and an interrupted change's
// pending file) to this VM once and record it as the owner, so
// no later VM inherits them. Claim even when the per-VM file
// already existed (or a copy failed and this same VM retries on
// its next start): the legacy password is this VM's.
inline void migrate_legacy_runtime_password(const std::string& root,
                                            const std::string& vm_name) {
    const std::string per_vm = runtime_password_path(root, vm_name);
    if (per_vm.empty()) return;
    const std::string legacy = legacy_runtime_password_path(root);
    const std::string legacy_pending =
        legacy_runtime_password_pending_path(root);
    std::error_code ec;
    const bool legacy_exists =
        std::filesystem::is_regular_file(legacy, ec);
    ec.clear();
    const bool legacy_pending_exists =
        std::filesystem::is_regular_file(legacy_pending, ec);
    if (!legacy_exists && !legacy_pending_exists) return;
    const std::string recorded = legacy_runtime_password_owner(root);
    if (!runtime_password_legacy_claimable(recorded, vm_name)) return;
    const std::string per_vm_pending =
        runtime_password_pending_path(root, vm_name);
    ec.clear();
    if (runtime_password_should_migrate(
            std::filesystem::exists(per_vm, ec), legacy_exists,
            recorded, vm_name)) {
        ec.clear();
        std::filesystem::copy_file(legacy, per_vm, ec);
        // Parity item 255: a copy or claim that never landed
        // is logged naming the VM (never the password); the
        // claim below still records this VM as owner so no
        // later VM inherits the legacy password.
        const std::string log = legacy_record_copy_log(
            "saved password", vm_name, !ec);
        if (!log.empty())
            std::cerr << "[lsm] " << log << "\n";
        // Parity item 260: the copy is a
        // secret; tighten and verify it
        // instead of inheriting ACLs.
        if (!ec) {
            const std::string perm_log =
                secret_permissions_log(
                    "saved password of " + vm_name,
                    tighten_secret_path(per_vm, 0600));
            if (!perm_log.empty())
                std::cerr << "[lsm] " << perm_log << "\n";
        }
    }
    ec.clear();
    if (runtime_password_should_migrate(
            std::filesystem::exists(per_vm_pending, ec),
            legacy_pending_exists, recorded, vm_name)) {
        ec.clear();
        std::filesystem::copy_file(legacy_pending, per_vm_pending, ec);
        const std::string log = legacy_record_copy_log(
            "pending saved password", vm_name, !ec);
        if (!log.empty())
            std::cerr << "[lsm] " << log << "\n";
        if (!ec) {
            const std::string perm_log =
                secret_permissions_log(
                    "pending saved password of " + vm_name,
                    tighten_secret_path(per_vm_pending, 0600));
            if (!perm_log.empty())
                std::cerr << "[lsm] " << perm_log << "\n";
        }
    }
    if (recorded.empty()) {
        {
            std::ofstream owner(
                legacy_runtime_password_owner_path(root),
                std::ios::trunc);
            owner << vm_name << "\n";
            owner.close();
        }
        const std::string log = legacy_owner_claim_log(
            "saved password", vm_name,
            internal_save_readback_matches(
                vm_name, legacy_runtime_password_owner(root)));
        if (!log.empty())
            std::cerr << "[lsm] " << log << "\n";
    }
}

}  // namespace lsm::runtime
