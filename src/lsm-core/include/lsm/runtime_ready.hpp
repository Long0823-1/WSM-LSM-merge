#pragma once

#include <algorithm>
#include <cctype>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

namespace lsm::core {

// "Runtime ready" means macOS setup has finished for at least one VM,
// so the Manager opens its main UI instead of the setup wizard and the
// daemon may run its post-setup work (app scan, idle pause, window
// watching). Historically the only proof was the marker file
// runtime/config/runtime-ready.json, and the provisioner wrote it only
// for the lsm-default VM. A root whose only VM has another name (for
// example an imported or additionally provisioned "Tahoe") therefore
// looked unconfigured forever: the Manager showed the setup wizard
// even though a complete, running VM was right there.
//
// The marker is still written when provisioning finishes (for any VM
// name now), but readiness is also recognised from the VMs on disk,
// and adopt_existing_runtime() backfills the marker (and the
// selected-vm file, when it can do so without guessing) for roots
// created before this fix. A VM still being installed does not count:
// the provisioner leaves an "lsm-installing" file in its folder until
// setup completes, and such a VM is excluded below.

inline std::filesystem::path runtime_config_dir(const std::string& root) {
    return std::filesystem::path(root) / "runtime" / "config";
}

inline std::filesystem::path runtime_ready_marker(const std::string& root) {
    return runtime_config_dir(root) / "runtime-ready.json";
}

// Same name rules as the Windows VM-name validation in paths.hpp,
// kept platform-independent so this header can be unit-tested anywhere.
inline bool valid_runtime_vm_name(const std::string& s) {
    if (s.empty() || s.size() > 63 || s.front() == '-' || s.front() == '.')
        return false;
    if (s.find("..") != std::string::npos) return false;
    for (unsigned char c : s)
        if (!(std::isalnum(c) || c == '-' || c == '_' || c == '.'))
            return false;
    return true;
}

// Names of VMs that are fully present on disk: a reims-ctl vm.toml and
// its disk image, and no in-progress installation marker. Sorted.
inline std::vector<std::string> existing_runtime_vms(const std::string& root) {
    namespace fs = std::filesystem;
    std::vector<std::string> names;
    std::error_code ec;
    const fs::path vms = fs::path(root) / "runtime" / "reims-ctl" / "vms";
    for (const auto& e : fs::directory_iterator(vms, ec)) {
        std::error_code entry_ec;
        if (!e.is_directory(entry_ec)) continue;
        const std::string name = e.path().filename().string();
        if (!valid_runtime_vm_name(name)) continue;
        if (!fs::is_regular_file(e.path() / "vm.toml", entry_ec)) continue;
        if (!fs::is_regular_file(e.path() / "disk.qcow2", entry_ec)) continue;
        if (fs::exists(e.path() / "lsm-installing", entry_ec)) continue;
        names.push_back(name);
    }
    std::sort(names.begin(), names.end());
    return names;
}

// Global readiness (at least one VM finished): only for the Manager
// wizard-vs-main-UI choice. Anything that acts on a specific VM --
// warm boot, idle pause, app scan, the streamer, the disk profile,
// the provisioner snapshot -- must use runtime_ready_for_vm below
// for that VM (parity item 64); the global answer let another VM's
// finished setup stand in for a still-installing served VM.
inline bool runtime_ready(const std::string& root) {
    std::error_code ec;
    if (std::filesystem::exists(runtime_ready_marker(root), ec)) return true;
    return !existing_runtime_vms(root).empty();
}

// The VM recorded in the marker, or "" when there is no marker or it
// carries no (valid) vm field. The marker names the VM whose setup
// finished most recently; it is proof for that VM only, never for
// whichever VM happens to be provisioned or served next.
inline std::string runtime_ready_marker_vm(const std::string& root) {
    std::ifstream f(runtime_ready_marker(root));
    const std::string text((std::istreambuf_iterator<char>(f)),
                           std::istreambuf_iterator<char>());
    const std::string key = "\"vm\":\"";
    const size_t at = text.find(key);
    if (at == std::string::npos) return {};
    const size_t begin = at + key.size();
    const size_t end = text.find('"', begin);
    if (end == std::string::npos) return {};
    const std::string vm = text.substr(begin, end - begin);
    return valid_runtime_vm_name(vm) ? vm : std::string();
}

// Whether setup has finished for this VM (parity item 61). The
// provisioner used the shared marker's mere existence as that proof
// for lsm-default (and, in first-boot repair, for any VM), so a
// root where another VM finished first treated a still-installing
// lsm-default as already set up: the install I/O profile, the
// free-space preflight, the legacy-resume marker and the welcome
// restart were all skipped, and repair never ran its finish step
// for the VM it had just repaired. A VM still installing is never
// ready, even when an older marker names it (a reinstall); a
// complete VM on disk is ready even when the marker names another
// VM (imported/adopted, or finished before a later VM overwrote
// the marker); a legacy marker with no vm field was only ever
// written for lsm-default, so it counts for that VM alone.
inline bool runtime_ready_for_vm(const std::string& root,
                                 const std::string& vm) {
    namespace fs = std::filesystem;
    if (!valid_runtime_vm_name(vm)) return false;
    std::error_code ec;
    const fs::path dir =
        fs::path(root) / "runtime" / "reims-ctl" / "vms" / vm;
    if (fs::exists(dir / "lsm-installing", ec)) return false;
    const auto existing = existing_runtime_vms(root);
    if (std::find(existing.begin(), existing.end(), vm) != existing.end())
        return true;
    const std::string recorded = runtime_ready_marker_vm(root);
    if (!recorded.empty()) return recorded == vm;
    return vm == "lsm-default" &&
           fs::exists(runtime_ready_marker(root), ec);
}

inline bool write_runtime_ready_marker(const std::string& root,
                                       const std::string& vm) {
    namespace fs = std::filesystem;
    std::error_code ec;
    const fs::path marker = runtime_ready_marker(root);
    // Record the VM that just finished, replacing an earlier VM's
    // name: the marker is that VM's proof (runtime_ready_for_vm),
    // and an earlier VM stays recognised from its complete folder
    // on disk. Keeping the first name forever left every later
    // VM's finish unrecorded.
    if (runtime_ready_marker_vm(root) == vm) return true;
    fs::create_directories(marker.parent_path(), ec);
    if (ec) return false;
    std::string esc;
    for (char c : vm) {
        if (c == '"' || c == '\\') esc.push_back('\\');
        if (static_cast<unsigned char>(c) >= 0x20) esc.push_back(c);
    }
    std::ofstream out(marker, std::ios::trunc);
    out << "{\"runtime\":\"full\",\"vm\":\"" << esc << "\"}\n";
    out.close();
    // Parity item 256: read the marker back after close; the
    // pre-close stream state called a failed flush success.
    return static_cast<bool>(out) &&
           runtime_ready_marker_vm(root) == vm;
}

namespace runtime_ready_detail {

inline std::string read_selected_vm(const std::string& root) {
    std::ifstream f(runtime_config_dir(root) / "selected-vm");
    std::string s;
    if (!std::getline(f, s)) return {};
    const size_t b = s.find_first_not_of(" \t\r\n");
    if (b == std::string::npos) return {};
    const size_t e = s.find_last_not_of(" \t\r\n");
    return s.substr(b, e - b + 1);
}

inline bool contains(const std::vector<std::string>& names,
                     const std::string& name) {
    return std::find(names.begin(), names.end(), name) != names.end();
}

// Point selected-vm at `vm` only when nothing valid is selected and
// the compatibility default VM does not exist, so an existing choice
// (or a real lsm-default) is never overridden. True when the
// selection is intentionally left alone or the write reads back
// (parity item 256); false only when a needed write did not land.
inline bool ensure_selected_vm(const std::string& root, const std::string& vm,
                               const std::vector<std::string>& existing) {
    if (!valid_runtime_vm_name(vm) || vm == "lsm-default") return true;
    if (contains(existing, "lsm-default")) return true;
    const std::string selected = read_selected_vm(root);
    if (valid_runtime_vm_name(selected) && contains(existing, selected))
        return true;
    std::error_code ec;
    std::filesystem::create_directories(runtime_config_dir(root), ec);
    if (ec) return false;
    std::ofstream out(runtime_config_dir(root) / "selected-vm", std::ios::trunc);
    out << vm << "\n";
    out.close();
    return static_cast<bool>(out) && read_selected_vm(root) == vm;
}

}  // namespace runtime_ready_detail

// Provisioning of `vm` has finished: record readiness for any VM name
// (not just lsm-default) and select it when it is the only usable VM.
inline bool mark_runtime_ready(const std::string& root, const std::string& vm) {
    const auto existing = existing_runtime_vms(root);
    const bool selected =
        runtime_ready_detail::ensure_selected_vm(root, vm, existing);
    const bool marked = write_runtime_ready_marker(root, vm);
    return selected && marked;
}

// Backfill readiness for a root that already holds a complete VM but
// no marker (created by an older build, an import, or by hand).
// Returns the VM recorded in the marker, or "" when there was nothing
// to adopt. Post-setup cleanup is explicitly skipped for adopted VMs:
// deleting their installer images or compacting their disk was never
// asked for, unlike a VM this build just provisioned.
inline std::string adopt_existing_runtime(const std::string& root) {
    namespace fs = std::filesystem;
    std::error_code ec;
    if (fs::exists(runtime_ready_marker(root), ec)) return {};
    const auto existing = existing_runtime_vms(root);
    if (existing.empty()) return {};
    std::string chosen = existing.front();
    const std::string selected = runtime_ready_detail::read_selected_vm(root);
    if (valid_runtime_vm_name(selected) &&
        runtime_ready_detail::contains(existing, selected))
        chosen = selected;
    else if (runtime_ready_detail::contains(existing, "lsm-default"))
        chosen = "lsm-default";
    else if (existing.size() == 1)
        runtime_ready_detail::ensure_selected_vm(root, chosen, existing);
    // setup-cleaned-<vm> first: if the marker landed without it,
    // the post-setup cleanup could delete this VM's installer
    // images. The marker is the adopted VM's own (parity
    // item 60): arming the old shared setup-cleaned would also
    // skip the cleanup of a VM provisioned later.
    const fs::path cleaned =
        runtime_config_dir(root) / ("setup-cleaned-" + chosen);
    if (!fs::exists(cleaned, ec)) {
        fs::create_directories(cleaned.parent_path(), ec);
        const std::string note = "adopted existing VM " + chosen +
                                 "; post-setup cleanup skipped\n";
        std::ofstream out(cleaned, std::ios::trunc);
        out << note;
        out.close();
        // Parity item 256: the cleaned marker must verifiably
        // land before the ready marker below, or the cleanup it
        // arms against could still run.
        std::ifstream back(cleaned);
        const std::string landed(
            (std::istreambuf_iterator<char>(back)),
            std::istreambuf_iterator<char>());
        if (!out || landed != note) return {};
    }
    if (!write_runtime_ready_marker(root, chosen)) return {};
    return chosen;
}

}  // namespace lsm::core
