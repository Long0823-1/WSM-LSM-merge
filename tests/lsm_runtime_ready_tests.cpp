// Parity item 61: runtime-ready.json is shared by every VM, but
// it is proof of finished setup for the VM it names only. The
// provisioner used its mere existence for lsm-default (and, in
// first-boot repair, for any VM), so a VM still installing after
// another VM finished first was treated as already set up.
#include "lsm/runtime_ready.hpp"

#include <cassert>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>

namespace fs = std::filesystem;

static void make_vm(const fs::path& root, const std::string& name,
                    bool installing) {
    const fs::path dir = root / "runtime" / "reims-ctl" / "vms" / name;
    fs::create_directories(dir);
    std::ofstream(dir / "vm.toml") << "name = \"" << name << "\"\n";
    std::ofstream(dir / "disk.qcow2") << "qcow2";
    if (installing) std::ofstream(dir / "lsm-installing") << "x\n";
}

static void write_marker(const fs::path& root, const std::string& text) {
    const fs::path dir = root / "runtime" / "config";
    fs::create_directories(dir);
    std::ofstream(dir / "runtime-ready.json") << text;
}

static std::string read_marker(const fs::path& root) {
    std::ifstream f(root / "runtime" / "config" / "runtime-ready.json");
    return std::string(std::istreambuf_iterator<char>(f),
                       std::istreambuf_iterator<char>());
}

int main() {
    using namespace lsm::core;
    const fs::path tmp =
        fs::temp_directory_path() / "lsm-runtime-ready-tests";
    fs::remove_all(tmp);
    fs::create_directories(tmp);

    // Another VM finished first: its marker is not proof for a
    // still-installing (or absent) lsm-default, nor for any other
    // VM, while the named complete VM stays ready.
    const fs::path other = tmp / "other-first";
    make_vm(other, "Tahoe", false);
    make_vm(other, "lsm-default", true);
    write_marker(other, "{\"runtime\":\"full\",\"vm\":\"Tahoe\"}\n");
    assert(runtime_ready(other.string()));
    assert(runtime_ready_marker_vm(other.string()) == "Tahoe");
    assert(runtime_ready_for_vm(other.string(), "Tahoe"));
    assert(!runtime_ready_for_vm(other.string(), "lsm-default"));
    assert(!runtime_ready_for_vm(other.string(), "GoldenGate"));
    assert(!runtime_ready_for_vm(other.string(), "../escape"));
    assert(!runtime_ready_for_vm(other.string(), ""));

    // A complete VM on disk is ready even when the marker names
    // another VM (finished earlier, imported, or adopted), and
    // with no marker at all.
    const fs::path complete = tmp / "complete";
    make_vm(complete, "Alpha", false);
    make_vm(complete, "Beta", false);
    write_marker(complete, "{\"runtime\":\"full\",\"vm\":\"Beta\"}\n");
    assert(runtime_ready_for_vm(complete.string(), "Alpha"));
    assert(runtime_ready_for_vm(complete.string(), "Beta"));
    fs::remove(complete / "runtime" / "config" / "runtime-ready.json");
    assert(runtime_ready_marker_vm(complete.string()).empty());
    assert(runtime_ready_for_vm(complete.string(), "Alpha"));
    assert(!runtime_ready_for_vm(complete.string(), "Gamma"));

    // A reinstall is not ready even when an older marker names
    // the same VM: the installing marker vetoes it.
    const fs::path reinstall = tmp / "reinstall";
    make_vm(reinstall, "lsm-default", true);
    write_marker(reinstall,
                 "{\"runtime\":\"full\",\"vm\":\"lsm-default\"}\n");
    assert(!runtime_ready_for_vm(reinstall.string(), "lsm-default"));

    // A legacy marker with no vm field was only ever written for
    // lsm-default, so it counts for that VM alone.
    const fs::path legacy = tmp / "legacy";
    fs::create_directories(legacy);
    write_marker(legacy, "{\"runtime\":\"full\"}\n");
    assert(runtime_ready_marker_vm(legacy.string()).empty());
    assert(runtime_ready_for_vm(legacy.string(), "lsm-default"));
    assert(!runtime_ready_for_vm(legacy.string(), "Tahoe"));

    // Finishing a later VM records that VM in the marker instead
    // of keeping the first VM's name forever; the earlier VM
    // stays ready from its complete folder.
    const fs::path later = tmp / "later-finish";
    make_vm(later, "Tahoe", false);
    make_vm(later, "lsm-default", false);
    write_marker(later, "{\"runtime\":\"full\",\"vm\":\"Tahoe\"}\n");
    assert(mark_runtime_ready(later.string(), "lsm-default"));
    assert(read_marker(later).find("\"vm\":\"lsm-default\"") !=
           std::string::npos);
    assert(runtime_ready_for_vm(later.string(), "lsm-default"));
    assert(runtime_ready_for_vm(later.string(), "Tahoe"));
    // Recording the same VM again is a no-op success.
    assert(mark_runtime_ready(later.string(), "lsm-default"));
    assert(runtime_ready_marker_vm(later.string()) == "lsm-default");
    if (read_marker(later).empty()) return 1;

    // Parity item 64: the served-VM gates (warm boot, idle pause,
    // app scan, streamer, disk profile, provisioner snapshot) ask
    // about the served VM, not the root. A root whose other VM is
    // complete is globally ready, yet a served VM that is absent
    // or still installing is not ready -- and becomes ready only
    // when its own installing marker goes away.
    const fs::path served = tmp / "served-gate";
    make_vm(served, "Tahoe", false);
    write_marker(served, "{\"runtime\":\"full\",\"vm\":\"Tahoe\"}\n");
    assert(runtime_ready(served.string()));
    assert(!runtime_ready_for_vm(served.string(), "lsm-default"));
    make_vm(served, "lsm-default", true);
    assert(runtime_ready(served.string()));
    assert(!runtime_ready_for_vm(served.string(), "lsm-default"));
    fs::remove(served / "runtime" / "reims-ctl" / "vms" /
               "lsm-default" / "lsm-installing");
    assert(runtime_ready_for_vm(served.string(), "lsm-default"));

    fs::remove_all(tmp);
    std::cout << "runtime-ready per-VM tests passed\n";
    return 0;
}
