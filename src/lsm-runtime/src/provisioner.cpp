#include "lsm/child_processes.hpp"
#include "lsm/provisioner.hpp"
#include "lsm/host_probe.hpp"
#include "lsm/intel_igpu_preset.hpp"
#include "lsm/installer_repair.hpp"
#include "lsm/qmp_unix.hpp"
#include "lsm/setup_assistant.hpp"
#include "lsm/ssh_private_key.hpp"
#include "lsm/setup_memory.hpp"
#include "lsm/qemu_extra_args.hpp"
#include "lsm/guest_app_path.hpp"
#include "lsm/runtime_storage.hpp"
#include "lsm/recovery_script.hpp"
#include "lsm/setup_resume.hpp"
#include "lsm/ssh_tools.hpp"
#include "lsm/vm_health.hpp"
#include "lsm/ssh_port.hpp"
#include "lsm/provisioner_target.hpp"
#include "lsm/served_vm.hpp"
#include "lsm/drive_kind.hpp"
#include "lsm/runtime_ready.hpp"
#include "lsm/internal_save_answers.hpp"
#include "lsm/payload_write_answers.hpp"
#include "lsm/guest_ssh_save_answers.hpp"
#include "lsm/secret_file.hpp"
#include "lsm/runtime_password_paths.hpp"
#include "lsm/setup_lock.hpp"
#include "lsm/app_registry.hpp"
#include "lsm/guest_app_sync.hpp"
#include "lsm/guest_user.hpp"
#include "lsm/guest_script_windows.hpp"
#include "lsm/recovery_screen_wake.hpp"
#include "lsm/reims_create_args.hpp"
#include "lsm/setup_options.hpp"
#include "lsm/picker_autoboot.hpp"
#include "lsm/install_progress.hpp"
#include "lsm/setup_progress_answers.hpp"
#include "lsm/diagnostic_output.hpp"
#include "lsm/smbios.hpp"
#include "lsm/vm_install_answers.hpp"
#include "lsm/recovery_screen.hpp"
#include "lsm/fresh_install_assets.hpp"
#include "lsm/paths.hpp"

#include <algorithm>
#include <cctype>
#include <cstring>
#include <ctime>

#include <windows.h>

#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <initializer_list>
#include <iostream>
#include <iterator>
#include <random>
#include <sstream>

namespace fs = std::filesystem;

namespace lsm::runtime {
namespace {

std::string esc(const std::string& s) {
    std::string o;
    for (char c : s) {
        if (c == '"' || c == '\\') { o.push_back('\\'); o.push_back(c); }
        else if (c == '\n') o += "\\n";
        else if (static_cast<unsigned char>(c) >= 0x20) o.push_back(c);
    }
    return o;
}

// Colour-coded result channel. Recovery has no network and no shared disk, so a command's
// outcome is reported by painting Terminal's window green (success) or red (failure), which
// the host reads from a QMP screendump. Robust across fonts, languages and resolutions.
// Typed before every Recovery command (Terminal may have been reopened), so kept short: each
// character is a keystroke through the virtual USB keyboard.
constexpr const char* kColourFns =
    "F(){ printf \"\\033[$1m\\033[2J\\033[3J\\033[H\";i=0;while [ $i -lt 40 ];do printf '%130s\\n' '';i=$((i+1));done;printf '\\033[0m';};"
    "G(){ F 42;};R(){ F 41;};";

using Verdict = RecoveryVerdict;
std::string read_all(const std::string& path);

// Guest provisioning scripts live in the installed payload under
// share\lsm\guest, not only in a source checkout's
// src\lsm-guest\provision; search the same candidates in the same
// order as Linux (lsm/guest_script_windows.hpp, shared with the
// daemon/streamer/app installer since parity item 55).
fs::path find_guest_script_path(const std::string& root, const char* script_name) {
    return find_guest_script_windows(root, script_name);
}

// Wake a slept Recovery display: pointer move (no click), then
// Shift (types nothing), as in wait_verdict / step_wait_first_boot.
void wake_recovery_screen(const std::string& vm_dir) {
    lsm::core::QmpUnixClient q(vm_dir + "\\qmp.sock");
    std::string response;
    q.execute(recovery_wake_pointer_event_cmd(), response);
    q.send_key_qcode("shift");
}

} // namespace

namespace {
// Same ProvState -> 10-stage mapping as Linux (provisioner_linux.cpp
// stage_for). The setup UI renders stage_index/stage_name only, so a
// Windows job that never advances them sits at "Stage 1/10 Checking
// this computer" for the whole install (user report 2026-12-26,
// while the guest was already copying the installer).
void stage_for(ProvState s, const std::string& title,
               std::string& stage, int& index) {
    switch (s) {
        case ProvState::Idle: case ProvState::Preparing:
            stage = "preflight"; index = 1; break;
        case ProvState::Downloading: stage = "download"; index = 2; break;
        case ProvState::CreatingRuntime: stage = "vm-create"; index = 3; break;
        case ProvState::BootingRecovery: case ProvState::PreparingDisk:
        case ProvState::CopyingInstaller:
            stage = "installer-prep"; index = 4; break;
        case ProvState::Installing: stage = "macos-install"; index = 5; break;
        case ProvState::FirstBoot:
            if (title.find("account") != std::string::npos) {
                stage = "offline-provisioning"; index = 6;
            } else if (title.find("Checking") != std::string::npos) {
                stage = "desktop-check"; index = 8;
            } else { stage = "first-boot"; index = 7; }
            break;
        case ProvState::Finishing: stage = "guest-sync"; index = 9; break;
        case ProvState::Ready: stage = "done"; index = 10; break;
        case ProvState::Failed: break;  // keep the stage that failed
    }
}
}  // namespace

const char* prov_state_name(ProvState s) {
    // Linux contract (parity item 188): the
    // shared spellings ("preparing-disk" /
    // "first-boot", unknown reads "idle")
    // instead of "disk" / "first_boot" /
    // "unknown". The provision log tags
    // follow; setup_resume accepts both
    // spellings for older logs.
    return setup_progress_state_name(
        static_cast<int>(s));
}

Provisioner::Provisioner(std::string root) : root_(std::move(root)) {
    vm_dir_ = root_ + "\\runtime\\reims-ctl\\vms\\lsm-default";
    reims_ctl_ = root_ + "\\cache\\cargo\\bin\\reims-ctl.exe";
    qemu_img_ = root_ + "\\runtime\\reims-ctl\\qemu\\current\\bin\\qemu-img.exe";
    share_dir_ = root_ + "\\fs";
    refresh_initial_snapshot();
}

// Linux contract (parity item 191): the
// initial snapshot is recomputed from
// disk -- a fresh install that did not
// reach phase "ready" restores as
// failed/resumable with its recorded
// error, stage, resume_hint and start
// epochs, instead of coming back idle
// after a daemon restart. Windows
// keeps its own ready proof (the disk
// pair without the lsm-installing
// marker, or runtime_ready_for_vm),
// so an interrupted legacy install is
// not suddenly ready.
void Provisioner::refresh_initial_snapshot() {
    if (running_.load()) return;
    std::error_code ec;
    const bool disk_pair =
        fs::exists(fs::path(vm_dir_) / "disk.qcow2", ec) &&
        fs::exists(fs::path(vm_dir_) / "opencore.qcow2", ec);
    const bool installing =
        fs::exists(fs::path(vm_dir_) / "lsm-installing", ec);
    const bool ready_proof =
        (disk_pair && !installing) ||
        lsm::core::runtime_ready_for_vm(root_, vm_);
    FreshInstallState st;
    std::lock_guard<std::mutex> l(mu_);
    const bool have =
        disk_pair && load_fresh_install_state(root_, vm_, st);
    const auto init = setup_initial_snapshot(
        disk_pair, ready_proof, have, st.origin, st.phase,
        st.last_error, st.os_kind, st.stage_index,
        st.stage_name, st.resume_hint, st.started_at,
        st.stage_started_at, snap_.os_kind, snap_.resume_hint,
        "Enter your macOS account and locale settings to "
        "install");
    snap_.state = static_cast<ProvState>(init.state);
    snap_.percent = init.percent;
    snap_.title = init.title;
    snap_.detail = init.detail;
    snap_.error = init.error;
    snap_.stage = init.stage;
    snap_.stage_index = init.stage_index;
    snap_.stage_percent = init.stage_percent;
    snap_.os_kind = init.os_kind;
    snap_.resume_hint = init.resume_hint;
    snap_.resumable = init.resumable;
    if (init.clear_locks) {
        snap_.input_locked = false;
        snap_.qemu_visible = false;
    }
    snap_.started_epoch = init.started_epoch;
    snap_.stage_started_epoch = init.stage_started_epoch;
}

Provisioner::~Provisioner() { if (worker_.joinable()) worker_.detach(); }

// Parity item 48: the daemon re-points the provisioner at the
// served VM (env/selected-vm), like Linux build_cfg's
// set_vm_name(current). Without this the Windows provisioner
// stayed on its constructor's hardcoded lsm-default, so the main
// setup path created/resumed that VM whatever was selected. A
// no-op while a job runs: the job keeps its target.
void Provisioner::set_vm_name(std::string vm) {
    // Pin the daemon's served VM even when the re-point itself is a
    // no-op (unchanged name): restore_served_target returns here.
    if (!running_.load() && !vm.empty()) served_vm_ = vm;
    if (!provisioner_repoint_allowed(running_.load(), vm_, vm)) return;
    const ProvisionerTarget t =
        provisioner_target(root_, vm, runtime_ssh_port(root_, vm), '\\');
    vm_ = t.vm; vm_dir_ = t.vm_dir; ssh_port_ = t.ssh_port;
    // Linux contract (parity item 191):
    // re-pointing recomputes the initial
    // snapshot from the newly served VM,
    // restoring its failed/resumable
    // record instead of keeping the
    // previous VM's snapshot.
    refresh_initial_snapshot();
}

void Provisioner::restore_served_target() {
    const std::string vm = served_vm_restore(served_vm_, vm_);
    const ProvisionerTarget t =
        provisioner_target(root_, vm, runtime_ssh_port(root_, vm), '\\');
    vm_ = t.vm; vm_dir_ = t.vm_dir; ssh_port_ = t.ssh_port;
}

void Provisioner::log(const std::string& line) const {
    fs::create_directories(root_ + "\\logs");
    std::ofstream f(root_ + "\\logs\\provision.log", std::ios::app);
    SYSTEMTIME st; GetLocalTime(&st);
    char ts[32]; snprintf(ts, sizeof(ts), "%02d:%02d:%02d ", st.wHour, st.wMinute, st.wSecond);
    f << ts << line << "\n";
}

void Provisioner::set(ProvState s, double pct, const std::string& title, const std::string& detail) {
    std::lock_guard<std::mutex> l(mu_);
    std::string stage = snap_.stage; int index = snap_.stage_index;
    stage_for(s, title, stage, index);
    if (stage != snap_.stage) {
        snap_.stage = stage; snap_.stage_index = index;
        snap_.stage_started_epoch = static_cast<int64_t>(std::time(nullptr));
        snap_.bytes_done = 0; snap_.bytes_total = 0;
    }
    snap_.state = s; snap_.title = title; snap_.detail = detail;
    // Linux contract (parity item 188): no
    // fabricated percentages -- only Ready
    // is a measured 100%, the caller's
    // guessed percent is ignored.
    snap_.percent = setup_progress_state_percent(
        s == ProvState::Ready);
    snap_.stage_percent = setup_progress_state_percent(
        s == ProvState::Ready);
    (void)pct;
    if (s != ProvState::Failed) {
        snap_.error.clear(); snap_.resumable = false;
        snap_.resume_hint.clear();
    }
    const bool qemu_stage = index >= 4 && index < 10;
    snap_.qemu_visible = qemu_stage && s != ProvState::Failed && s != ProvState::Ready;
    snap_.input_locked = snap_.qemu_visible;
    log(std::string("[") + prov_state_name(s) + "] " + title + (detail.empty() ? "" : " — " + detail));
}

std::string Provisioner::guest_user() const {
    if (has_fresh_settings_ && valid_guest_username(fresh_settings_.username))
        return fresh_settings_.username;
    return resolve_guest_user(root_, vm_);
}

void Provisioner::record_setup_result(bool ready, const std::string& why) {
    if (!has_fresh_settings_) return;
    const std::string user = fresh_settings_.username;
    if (ready && valid_guest_username(user)) {
        // Later SSH routes (apps sync, streamer, password change) find
        // the account here; scoped to this VM like Linux. Parity
        // item 266: a save that did not persist logs naming the VM
        // instead of finishing ready over a missing/stale route.
        {
            const std::string ssh_log =
                guest_ssh_config_persist_log(
                    vm_,
                    save_guest_ssh_config(
                        root_, vm_, user + "@127.0.0.1",
                        fresh_install_ssh_key_path(root_),
                        user));
            if (!ssh_log.empty()) log(ssh_log);
        }
        {
            // The saved generated password belonged to the historical
            // fixed account. A custom account's password is the user's
            // own and is never stored, so a stale file would only make
            // the Manager show a password macOS does not accept. The
            // saved password is per-VM (parity item 62), so this
            // removes only this VM's -- an additional VM's custom
            // install no longer deletes another VM's saved password.
            // The legacy shared files go too, but only when this VM
            // is their recorded owner.
            // Parity item 258: verify each
            // removal landed; a stale saved
            // password that stayed is shown
            // by the Manager for an account
            // whose password is the user's
            // own. Log naming the records,
            // never a password value.
            std::vector<std::string> leftovers;
            const auto remove_checked =
                [&](const char* label,
                    const std::string& path) {
                    if (path.empty()) return;
                    std::error_code ec;
                    fs::remove(path, ec);
                    std::error_code xec;
                    if (fs::exists(path, xec) || xec)
                        leftovers.push_back(label);
                };
            const std::string saved =
                runtime_password_path(root_, vm_);
            if (!saved.empty()) {
                remove_checked("saved password", saved);
                remove_checked(
                    "pending password record",
                    runtime_password_pending_path(root_,
                                                  vm_));
            }
            if (legacy_runtime_password_owner(root_) == vm_) {
                remove_checked(
                    "legacy saved password",
                    legacy_runtime_password_path(root_));
                remove_checked(
                    "legacy pending password record",
                    legacy_runtime_password_pending_path(
                        root_));
                remove_checked(
                    "legacy saved-password owner",
                    legacy_runtime_password_owner_path(
                        root_));
            }
            { const std::string stale_log =
                  stale_saved_password_clear_log(
                      vm_, leftovers);
              if (!stale_log.empty()) log(stale_log); }
        }
    }
    FreshInstallState state;
    state.origin = "fresh";
    state.phase = ready ? "ready" : "failed";
    state.settings = fresh_settings_;
    state.settings.password.clear();  // never persisted
    state.last_error = ready ? "" : why;
    state.os_kind = "tahoe";
    {
        auto snap = snapshot();
        state.stage_index = snap.stage_index;
        state.stage_name = snap.stage;
        state.current_activity = snap.detail;
        // Linux contract (parity item 191):
        // the failure's resume_hint is
        // persisted with the job so a
        // daemon restart restores it.
        state.resume_hint = ready ? "" : snap.resume_hint;
        state.started_at = snap.started_epoch;
        state.stage_started_at = snap.stage_started_epoch;
    }
    std::string err;
    save_fresh_install_state(root_, vm_, state, err);
    fresh_settings_.wipe_password();
}

bool Provisioner::restore_applied_csr(const char* why, bool stop_first) {
    TemporaryCsrState st;
    if (!load_temporary_csr_state(root_, vm_, st) || !st.temporary)
        return true;
    if (stop_first && vm_running()) {
        reims("stop " + vm_ + " --force");
        for (int i = 0; i < 30 && vm_running(); ++i) Sleep(1000);
    }
    std::string e;
    bool restored = false;
    const bool ok = restore_temporary_csr(root_, vm_, e, restored);
    log(std::string("temporary csr restore (") + why + "): " +
        (ok ? (restored ? "restored" : "kept by explicit choice")
            : "FAILED " + e));
    return ok;
}

void Provisioner::fail(const std::string& why) {
    // A failed setup must not leave temporary csr/boot-args applied,
    // exactly as the Linux provisioner's finish_fail restores them.
    if (csr_applied_ && csr_options_.temporary) {
        restore_applied_csr("setup failed", true);
        csr_applied_ = false;
    }
    {
        std::lock_guard<std::mutex> l(mu_);
        // Linux contract (parity item 191):
        // the failure snapshot carries the
        // Linux title, the error as detail,
        // and a resume_hint for the stage
        // that failed.
        const auto f = setup_progress_failure(
            why, snap_.os_kind, snap_.stage,
            snap_.resume_hint);
        snap_.state = ProvState::Failed; snap_.error = f.error;
        snap_.title = f.title; snap_.detail = f.detail;
        snap_.resume_hint = f.resume_hint;
        // Linux contract (parity item 188): a
        // failure reports -1/-1, not the last
        // guessed percent.
        snap_.percent = -1; snap_.stage_percent = -1;
        snap_.input_locked = false; snap_.qemu_visible = false;
        snap_.resumable = true;
    }
    log("[failed] " + why);
    // The job is over: the account password and any payload copy of it
    // must not outlive it. A retry re-enters the settings (the state
    // file keeps the non-secret fields and the failure reason).
    erase_fresh_install_payload(root_);
    record_setup_result(false, why);
    fresh_settings_.wipe_password();
}

ProvSnapshot Provisioner::snapshot() const { std::lock_guard<std::mutex> l(mu_); return snap_; }

std::string Provisioner::to_json() const {
    // Full progress contract, same fields as Linux: the setup UI
    // renders stage_index/stage_name/current_activity/bytes and
    // defaults to stage 1 when they are absent.
    auto s = snapshot();
    if (s.state == ProvState::Ready) {
        s.stage = "done"; s.stage_index = 10; s.stage_percent = 100;
        s.percent = 100; s.input_locked = false; s.qemu_visible = false;
        s.resume_hint.clear();
    }
    // Linux contract (parity item 188): the
    // bytes are measured at read time --
    // the largest in-progress installer
    // (.part), else from stage 4 the
    // allocated disk.qcow2 -- with the
    // stage-2 installer total, and the
    // answer percent is the measured stage
    // percent when one exists.
    const uint64_t bytes =
        setup_progress_measured_bytes(
            (fs::path(root_) / "runtime" /
             "reims-ctl" / "installers").string(),
            vm_dir_, s.stage_index);
    const uint64_t bytes_total =
        setup_progress_bytes_total(
            s.bytes_total, s.stage_index, bytes);
    if (s.stage_percent < 0)
        s.stage_percent = measured_stage_percent(
            s.stage_index, bytes, bytes_total);
    s.percent = setup_progress_answer_percent(
        s.percent, s.stage_percent);
    const int64_t now = static_cast<int64_t>(std::time(nullptr));
    const int64_t elapsed = s.started_epoch
        ? std::max<int64_t>(0, now - s.started_epoch) : 0;
    const int64_t stage_elapsed = s.stage_started_epoch
        ? std::max<int64_t>(0, now - s.stage_started_epoch) : 0;
    std::error_code ec;
    const bool job_vm_exists = fs::exists(
        fs::path(vm_dir_) / "disk.qcow2", ec);
    // Linux contract (parity item 96): the shared
    // setup-progress answer, including
    // csr_pending_restore (the Manager's temporary
    // SIP relaxation notice), origin/phase and
    // vm_exists as any VM with a disk, instead of
    // omitting them and reporting the job VM only.
    FreshInstallState st;
    const bool have = load_fresh_install_state(root_, vm_, st);
    SetupProgressAnswer a;
    a.state = prov_state_name(s.state);
    a.percent = s.percent;
    a.stage = s.stage;
    a.stage_index = s.stage_index;
    a.stage_count = s.stage_count;
    a.stage_total = kInstallStageTotal;
    a.stage_percent = s.stage_percent;
    a.bytes_done = bytes;
    a.bytes_total = bytes_total;
    a.detail = s.detail;
    a.resume_hint = s.resume_hint;
    a.input_locked = s.input_locked;
    a.qemu_visible = s.qemu_visible;
    a.os_kind = s.os_kind;
    a.elapsed_sec = elapsed;
    a.stage_elapsed_sec = stage_elapsed;
    a.started_epoch = s.started_epoch;
    a.stage_started_at = s.stage_started_epoch;
    a.resumable = s.resumable;
    a.title = s.title;
    a.error = s.error;
    a.busy = running_.load();
    a.vm_exists = job_vm_exists ||
        any_vm_installed(fs::path(root_));
    a.job_vm_exists = job_vm_exists;
    a.platform = "windows";
    a.reims_ctl = reims_ctl_;
    a.vm_dir = vm_dir_;
    a.origin = have ? st.origin : "";
    a.phase = have ? st.phase : "";
    a.vm_name = vm_;
    {
        TemporaryCsrState c;
        a.csr_pending_restore =
            load_temporary_csr_state(root_, c) &&
            c.temporary;
    }
    a.escape_cr = true;
    return setup_progress_json(a);
}

// ---------------------------------------------------------------- discovery

ProvPlan Provisioner::plan() const {
    ProvPlan p;
    {
        // Required-asset preflight (parity item 235, audit
        // A2/A5): stop before the macOS download when the guest
        // payload is incomplete, naming every missing file,
        // instead of discovering it at Stage 4/10 or after the
        // install. The stage-installer script rides the same
        // search and is checked with them.
        std::vector<std::string> missing =
            missing_required_fresh_install_assets(root_);
        if (find_guest_script_path(root_, "lsm-stage-installer.sh")
                .empty())
            missing.emplace_back("lsm-stage-installer.sh");
        if (!missing.empty()) {
            // plan() is const (discovery); the caller fails setup
            // with this before any download (run() checks it).
            p.assets_error =
                "Required setup files are missing (" +
                join_asset_names(missing) +
                "). Repair the WSM installation, then try again. "
                "Nothing was downloaded or changed.";
            // Keep discovering: the plan answer stays accurate
            // while run() refuses to start.
        }
    }
    const auto whpx = lsm::core::probe_whpx(true);
    p.whpx_ready = whpx.hypervisor_present && whpx.partition_create_verified;
    const auto gpu = lsm::core::probe_primary_gpu();
    p.vulkan_ready = lsm::core::gpu_vulkan_ready(gpu);
    p.vulkan_api = lsm::core::vulkan_api_string(gpu);
    p.gpu_name = gpu.name;
    std::error_code ec;
    fs::path inst = fs::path(root_) / "runtime" / "reims-ctl" / "installers";
    // Installer reuse (parity item 235, audit A9/A10): a complete
    // offline installer image is 13-20 GB with a parseable
    // macOS-<Name>-<version>-offline-installer.img name and no
    // sibling .part still downloading it. The old test took the
    // first >10 GB file in directory order -- a truncated or older
    // image could win over the complete current one. Pick the
    // highest version among complete candidates; remember the
    // largest partial so the capacity plan is resumable-based
    // (only the bytes still to download count).
    auto installer_version = [](const std::string& n,
                                std::string& name_out) {
        // macOS-Tahoe-26.2-offline-installer.img -> {26,2}
        std::vector<long> ver;
        name_out.clear();
        if (n.rfind("macOS-", 0) != 0) return ver;
        const std::string rest = n.substr(6);
        const auto dash = rest.find('-');
        if (dash == std::string::npos) return ver;
        const std::string tail = rest.substr(dash + 1);
        const std::string suffix = "-offline-installer.img";
        if (tail.size() <= suffix.size() ||
            tail.compare(tail.size() - suffix.size(), suffix.size(),
                         suffix) != 0)
            return ver;
        const std::string v =
            tail.substr(0, tail.size() - suffix.size());
        size_t pos = 0;
        while (pos < v.size()) {
            const auto dot = v.find('.', pos);
            const std::string part = v.substr(
                pos, dot == std::string::npos ? dot : dot - pos);
            if (part.empty() ||
                part.find_first_not_of("0123456789") !=
                    std::string::npos)
                return std::vector<long>{};
            ver.push_back(std::stol(part));
            if (dot == std::string::npos) break;
            pos = dot + 1;
        }
        if (!ver.empty())
            name_out = "macOS " + rest.substr(0, dash) + " " + v;
        return ver;
    };
    constexpr uint64_t kCompleteInstallerMin = 13ull * 1000 * 1000 * 1000;
    uint64_t partial_bytes = 0;
    std::vector<long> best_version;
    auto consider_installer = [&](const fs::path& path) {
        const std::string n = path.filename().string();
        if (n.find("-offline-installer.img") == std::string::npos)
            return;
        std::error_code fec;
        const uint64_t size = fs::file_size(path, fec);
        if (fec) return;
        if (n.find(".part") != std::string::npos) {
            partial_bytes = std::max(partial_bytes, size);
            return;
        }
        std::string macos_name;
        const auto ver = installer_version(n, macos_name);
        if (ver.empty() || size < kCompleteInstallerMin) return;
        // A sibling .part means this image is still being written.
        if (fs::exists(path.string() + ".part", fec)) return;
        if (!p.reuse_installer || ver > best_version) {
            p.reuse_installer = true;
            p.installer_path = path.string();
            p.macos_name = macos_name;
            best_version = ver;
        }
    };
    for (auto& e : fs::directory_iterator(inst, ec))
        if (e.is_regular_file(ec)) consider_installer(e.path());
    if (!p.reuse_installer) {
        std::ifstream cfg(root_ + "\\runtime\\config\\installer-path.txt", std::ios::binary);
        std::string line;
        std::getline(cfg, line);
        while (!line.empty() && (line.back() == '\r' || line.back() == ' ')) line.pop_back();
        if (!line.empty()) consider_installer(fs::u8path(line));
    }
    // Resumable capacity (audit A10): only the download bytes not
    // already on disk (.part) and the disk growth not already
    // allocated count against free space.
    constexpr uint64_t kInstallerBytes = 19700000000ull;
    constexpr uint64_t kDiskPeakBytes = 40000000000ull;
    p.download_bytes = p.reuse_installer
        ? 0
        : (partial_bytes < kInstallerBytes
               ? kInstallerBytes - partial_bytes : 0);
    const uint64_t have_disk = disk_bytes();
    p.disk_needed_bytes = p.download_bytes +
        (have_disk < kDiskPeakBytes ? kDiskPeakBytes - have_disk : 0);
    const auto storage = runtime_storage_path(root_);
    p.drive = storage.root_name().string();
    ULARGE_INTEGER freeb{};
    if (GetDiskFreeSpaceExW(storage.c_str(), &freeb, nullptr, nullptr)) p.free_bytes = freeb.QuadPart;
    p.minutes = p.reuse_installer ? 45 : 75;
    p.drive_kind = drive_kind(p.drive);
    if (p.drive_kind == "hdd" || p.drive_kind == "usb") {
        p.minutes = p.reuse_installer ? 100 : 130;   // measured: 80 min for the 92 % step alone on USB
        p.fast_drive = faster_drive_with_space(p.drive, p.disk_needed_bytes + 5000000000ull, &p.fast_drive_kind, &p.fast_drive_free);
    }
    return p;
}

// ---------------------------------------------------------------- process helpers

int Provisioner::reims(const std::string& args, std::string* out) const {
    // Normal-start auto-boot guard (parity item 67), as on
    // Linux: a picker left at the offline-repair temporary
    // value (ShowPicker=true, Timeout=0) waits forever, so a
    // plain start would sit at the OpenCore picker instead of
    // booting macOS. Restore it before starting. Skipped while
    // setup/repair is running: those flows show the picker on
    // purpose and restore it themselves. The target is parsed
    // from the arguments, not vm_: the daemon starts other
    // VMs through here too.
    if (picker_autoboot_should_run(args, running_.load())) {
        const std::string target = picker_autoboot_start_target(args);
        std::string detail, perr;
        if (opencore_ensure_autoboot(root_, target, detail, perr)) {
            if (!detail.empty()) log(detail);
        } else {
            log("OpenCore picker auto-boot check failed for " + target +
                ": " + perr +
                " (starting anyway; the picker may need a manual Return)");
        }
    }
    // Before any start: another program on the SSH port would make QEMU's forward fail (setup
    // then waited 20 minutes at 96% for a sign-in that could never connect).
    if (args.rfind("start ", 0) == 0 && !vm_running()) {
        const int current = runtime_ssh_port(root_, vm_);
        if (!tcp_port_free(current)) {
            const int next = pick_free_ssh_port(current);
            if (next > 0 && next != current && reims("set " + vm_ + " --ssh-port " + std::to_string(next)) == 0)
                log("SSH port " + std::to_string(current) + " is used by another program; using " + std::to_string(next));
        }
    }
    std::string cmd = "\"" + reims_ctl_ + "\" " + args;
    SECURITY_ATTRIBUTES sa{sizeof(sa), nullptr, TRUE};
    HANDLE rd = nullptr, wr = nullptr;
    CreatePipe(&rd, &wr, &sa, 0);
    SetHandleInformation(rd, HANDLE_FLAG_INHERIT, 0);
    STARTUPINFOA si{}; si.cb = sizeof(si);
    si.dwFlags = STARTF_USESTDHANDLES | STARTF_USESHOWWINDOW; si.wShowWindow = SW_HIDE;
    // An empty input: with lsmd's own (a background service has none worth reading) the macOS
    // download in `reims-ctl create` waited on it forever and setup stuck at 2 %.
    HANDLE nul = CreateFileA("NUL", GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, &sa, OPEN_EXISTING, 0, nullptr);
    si.hStdOutput = wr; si.hStdError = wr; si.hStdInput = nul;
    PROCESS_INFORMATION pi{};
    // reims-ctl keeps its VMs and downloads under XDG_DATA_HOME;
    // QEMU must never open a visible window. The overrides go in a
    // child-only environment block (parity item 235, audit A11):
    // SetEnvironmentVariable mutated lsmd's own environment, so a
    // concurrent root switch / second provisioner inherited the
    // first job's XDG homes.
    std::string env_block;
    {
        const std::string env_data = root_ + "\\runtime";
        const std::string env_cache = root_ + "\\cache";
        auto is_override = [](const std::string& entry) {
            auto eq = entry.find('=');
            if (eq == std::string::npos || eq == 0) return false;
            std::string key = entry.substr(0, eq);
            for (char& c : key)
                c = static_cast<char>(std::toupper(
                    static_cast<unsigned char>(c)));
            return key == "XDG_DATA_HOME" || key == "XDG_CACHE_HOME";
        };
        // The block must come from the Win32 environment, not the
        // CRT's _environ copy: lsmd sets REIMS_CTL_CONFIG_DIR (the
        // isolated reims-ctl registry holding this root's VM) with
        // SetEnvironmentVariableA, which never updates _environ.
        // Building the block from _environ dropped it, so every
        // reims-ctl child talked to the shared registry and Stage
        // 7 failed with "no VM named lsm-default" after macOS had
        // installed (DESKTOP-AQUBLRL, 2026-12-28). Resolve
        // GetEnvironmentStringsA dynamically; the SDK headers this
        // build uses do not declare it.
        using GetEnvStringsFn = char* (WINAPI*)();
        using FreeEnvStringsFn = BOOL (WINAPI*)(char*);
        const HMODULE kernel32 = GetModuleHandleA("kernel32.dll");
        const auto get_env_strings = kernel32
            ? reinterpret_cast<GetEnvStringsFn>(GetProcAddress(
                  kernel32, "GetEnvironmentStringsA"))
            : nullptr;
        const auto free_env_strings = kernel32
            ? reinterpret_cast<FreeEnvStringsFn>(GetProcAddress(
                  kernel32, "FreeEnvironmentStringsA"))
            : nullptr;
        if (get_env_strings) {
            if (char* block = get_env_strings()) {
                for (const char* p = block; *p; p += std::strlen(p) + 1) {
                    std::string entry(p);
                    if (is_override(entry)) continue;
                    env_block += entry;
                    env_block.push_back('\0');
                }
                if (free_env_strings) free_env_strings(block);
            }
        }
        if (env_block.empty()) {
            for (char** e = _environ; e && *e; ++e) {
                std::string entry(*e);
                if (is_override(entry)) continue;
                env_block += entry;
                env_block.push_back('\0');
            }
        }
        env_block += "XDG_DATA_HOME=" + env_data;
        env_block.push_back('\0');
        env_block += "XDG_CACHE_HOME=" + env_cache;
        env_block.push_back('\0');
        env_block.push_back('\0');
    }
    std::vector<char> buf(cmd.begin(), cmd.end()); buf.push_back(0);
    BOOL started = lsm::runtime::create_owned_process_a(nullptr, buf.data(), nullptr, nullptr, TRUE, CREATE_NO_WINDOW, env_block.data(), root_.c_str(), &si, &pi);
    if (nul != INVALID_HANDLE_VALUE) CloseHandle(nul);
    if (!started) {
        CloseHandle(rd); CloseHandle(wr);
        log("could not start the LSM runtime control: " + std::to_string(GetLastError()));
        return -1;
    }
    CloseHandle(wr);
    // Bounded wait (audit A11): a hung reims-ctl used to block the
    // setup worker forever on ReadFile. create carries the macOS
    // download (hours on a slow line); every other verb is a local
    // operation that must answer in minutes.
    const bool is_create = args.rfind("create ", 0) == 0;
    const auto deadline = std::chrono::steady_clock::now() +
        std::chrono::seconds(is_create ? 4 * 3600 : 600);
    std::string acc;
    bool timed_out = false;
    for (;;) {
        DWORD avail = 0;
        if (PeekNamedPipe(rd, nullptr, 0, nullptr, &avail, nullptr) &&
            avail > 0) {
            char chunk[4096]; DWORD n = 0;
            const DWORD want = std::min<DWORD>(avail, sizeof(chunk));
            if (ReadFile(rd, chunk, want, &n, nullptr) && n) {
                acc.append(chunk, n);
                // Surface download progress lines ("... 41% ...")
                // to the wizard.
                auto pct = acc.rfind('%');
                if (pct != std::string::npos && pct >= 2) {
                    size_t b = pct;
                    while (b > 0 && (isdigit(static_cast<unsigned char>(acc[b - 1])) || acc[b - 1] == '.')) --b;
                    if (b < pct) {
                        double v = atof(acc.substr(b, pct - b).c_str());
                        std::lock_guard<std::mutex> l(mu_);
                        // reims-ctl reports percentages for
                        // individual download/verification steps,
                        // not the total installer. They can
                        // legitimately return to zero.
                        if (snap_.state == ProvState::Downloading && v >= 0 && v <= 100) {
                            snap_.detail = "Current download step: " + acc.substr(b, pct - b) +
                                "% (the download has several steps)";
                        }
                    }
                }
                continue;
            }
        }
        if (WaitForSingleObject(pi.hProcess, 100) == WAIT_OBJECT_0) {
            // Drain whatever the child wrote before exiting.
            DWORD avail2 = 0;
            while (PeekNamedPipe(rd, nullptr, 0, nullptr, &avail2,
                                 nullptr) && avail2 > 0) {
                char chunk[4096]; DWORD n = 0;
                const DWORD want =
                    std::min<DWORD>(avail2, sizeof(chunk));
                if (!ReadFile(rd, chunk, want, &n, nullptr) || !n)
                    break;
                acc.append(chunk, n);
            }
            break;
        }
        if (std::chrono::steady_clock::now() >= deadline) {
            timed_out = true;
            TerminateProcess(pi.hProcess, 255);
            WaitForSingleObject(pi.hProcess, 10000);
            break;
        }
    }
    CloseHandle(rd);
    DWORD code = 1; GetExitCodeProcess(pi.hProcess, &code);
    CloseHandle(pi.hProcess); CloseHandle(pi.hThread);
    if (timed_out) {
        log("lsm-runtime " + args + " timed out after " +
            std::to_string(is_create ? 4 * 3600 : 600) +
            " s and was stopped\n" +
            acc.substr(acc.size() > 4000 ? acc.size() - 4000 : 0));
        if (out) *out = acc;
        return -2;
    }
    log("lsm-runtime " + args + " -> " + std::to_string(code) + "\n" + acc.substr(acc.size() > 4000 ? acc.size() - 4000 : 0));
    if (out) *out = acc;
    return static_cast<int>(code);
}

bool Provisioner::vm_running() const {
    std::string resp;
    return lsm::core::QmpUnixClient(vm_dir_ + "\\qmp.sock").execute("{\"execute\":\"query-status\"}", resp, 1500);
}

bool Provisioner::recover_paused_setup_vm() {
    std::string response;
    if (!lsm::core::QmpUnixClient(vm_dir_ + "\\qmp.sock").execute("{\"execute\":\"query-status\"}", response, 1500)) return false;
    const auto state = qmp_status_name(response);
    if (!unexpected_setup_stop(state)) return false;
    if (state == "io-error") {
        // Nearly always a full drive on Windows: say so, with numbers.
        if (out_of_space(4ull * 1000 * 1000 * 1000)) return true;
        fail("The macOS disk reported an I/O error. Check free space and save a diagnostic report before retrying.");
        return true;
    }
    if (++setup_crash_restarts_ > 6) {
        fail("The macOS runtime repeatedly stopped during setup. Your installer and disk are preserved; save a diagnostic report.");
        return true;
    }
    log("setup runtime stopped (" + state + "); restarting the existing disk, attempt " + std::to_string(setup_crash_restarts_));
    if (reims("stop " + vm_ + " --force") != 0 || reims("start " + vm_) != 0)
        fail("LSM couldn't restart the stopped macOS runtime. Your installer and disk are preserved.");
    return true;
}

// Free bytes where the runtime's disk lives (a junction may point at another drive).
uint64_t Provisioner::runtime_free_bytes() const {
    ULARGE_INTEGER freeb{};
    std::wstring dir = fs::path(vm_dir_).wstring();
    std::error_code ec;
    if (!fs::exists(vm_dir_, ec)) dir = runtime_storage_path(root_).wstring();
    if (GetDiskFreeSpaceExW(dir.c_str(), &freeb, nullptr, nullptr)) return freeb.QuadPart;
    return UINT64_MAX;
}

// Issue #117: setup carried on with a nearly full drive; QEMU then paused the disk (ENOSPC) and
// the wizard sat at the same percentage with no explanation. Stop with a clear message instead.
bool Provisioner::out_of_space(uint64_t reserve_bytes) {
    const uint64_t free_now = runtime_free_bytes();
    if (free_now == UINT64_MAX || free_now >= reserve_bytes) return false;
    const auto drive = runtime_storage_path(root_).root_name().string();
    char gb[32]; snprintf(gb, sizeof(gb), "%.1f", static_cast<double>(free_now) / 1e9);
    char need[32]; snprintf(need, sizeof(need), "%.0f", static_cast<double>(reserve_bytes) / 1e9);
    fail("The drive " + drive + " is almost full (" + gb + " GB free). Free at least " + need +
         " GB, then open LSM to continue setup. Everything downloaded so far is kept.");
    return true;
}

uint64_t Provisioner::disk_bytes() const {
    std::error_code ec; auto s = fs::file_size(vm_dir_ + "\\disk.qcow2", ec); return ec ? 0 : s;
}

bool Provisioner::screen_dump(std::vector<uint8_t>& rgb, int& w, int& h) const {
    std::string ppm = root_ + "\\cache\\tmp\\prov_screen.ppm", err;
    fs::create_directories(root_ + "\\cache\\tmp");
    if (!lsm::core::QmpUnixClient(vm_dir_ + "\\qmp.sock").capture_screendump_ppm(ppm, err)) return false;
    std::ifstream f(ppm, std::ios::binary);
    std::string magic; int maxv = 0;
    f >> magic >> w >> h >> maxv; f.get();
    if (magic != "P6" || w <= 0 || h <= 0) return false;
    rgb.resize(static_cast<size_t>(w) * h * 3);
    f.read(reinterpret_cast<char*>(rgb.data()), rgb.size());
    return static_cast<size_t>(f.gcount()) == rgb.size();
}

double Provisioner::screen_fraction_nonblack() const {
    std::vector<uint8_t> px; int w = 0, h = 0;
    if (!screen_dump(px, w, h)) return -1;
    size_t lit = 0, total = static_cast<size_t>(w) * h;
    for (size_t i = 0; i < total; i += 7) if (px[i * 3] + px[i * 3 + 1] + px[i * 3 + 2] > 60) ++lit;
    return static_cast<double>(lit) / (total / 7.0);
}

static Verdict read_verdict(const std::vector<uint8_t>& px, int w, int h) {
    return recovery_verdict_from_pixels(px, w, h);
}

bool Provisioner::guest_shell(const std::string& cmd, const std::string& failure_log) {
    lsm::core::QmpUnixClient q(vm_dir_ + "\\qmp.sock");
    // Paint neutral first so a stale green from a previous command can't be misread.
    const std::string failure = failure_log.empty() ? "R" :
        "{ R; printf '\\033[H'; tail -n 20 '" + failure_log + "'; }";
    std::string line = std::string(kColourFns) + " printf '\\033[0m'; printf '\\033[2J\\033[3J\\033[H';\n( " + cmd + "\n) && G || " + failure;
    log("guest$ " + cmd);
    // Keystrokes reach the guest after type_ascii_text returns, so the previous command's green
    // could still be on screen when the next verdict is read, and pass a command that hadn't
    // even run yet. Clear to neutral first and wait until the screen really shows no verdict.
    // (The leading empty line also absorbs a keystroke lost while Terminal's window comes up.)
    if (!q.type_ascii_text("\nprintf '\\033[0m\\033[2J\\033[3J\\033[H'\n")) {
        log("failed to send Recovery Terminal reset command");
        return false;
    }
    bool cleared = false;
    for (int i = 0; i < 60; ++i) {
        std::vector<uint8_t> px; int w = 0, h = 0;
        if (screen_dump(px, w, h) && read_verdict(px, w, h) == Verdict::None) {
            cleared = true;
            break;
        }
        Sleep(1000);
    }
    if (!cleared) {
        // Audit A6: the previous verdict never cleared, so the
        // screen cannot prove this command's result -- typing
        // anyway let a stale green pass a command that had not run.
        log("Recovery Terminal screen did not clear; not typing the command");
        return false;
    }
    if (!q.type_ascii_text(line + "\n")) {
        log("failed to send Recovery Terminal command");
        return false;
    }
    return true;
}

// Waits for the colour verdict of the last guest_shell command.
static Verdict wait_verdict(Provisioner* self, const std::function<bool(std::vector<uint8_t>&, int&, int&)>& dump,
                            int timeout_s, const std::function<void(int)>& tick) {
    int last_wake = -60;
    int red_frames = 0;
    for (int t = 0; t < timeout_s; t += 3) {
        std::vector<uint8_t> px; int w = 0, h = 0;
        if (dump(px, w, h)) {
            auto v = read_verdict(px, w, h);
            if (v == Verdict::Green) return v;
            // Audit A6: a red verdict must hold for two consecutive
            // frames. A single red-heavy frame (a transition, a
            // Setup Assistant card) must not fail a command that is
            // still running.
            if (v == Verdict::Red) {
                if (++red_frames >= 2) return v;
            } else {
                red_frames = 0;
            }
            // Recovery turns the display off after ~10 idle minutes, which hides the verdict of a
            // long command (the installer copy from a hard disk or USB drive takes longer). Wake
            // it the way step_wait_first_boot does: move the pointer, then Shift (types nothing).
            size_t lit = 0, n = 0;
            for (int y = 0; y < h; y += 8)
                for (int x = 0; x < w; x += 8, ++n) {
                    const uint8_t* p = &px[(static_cast<size_t>(y) * w + x) * 3];
                    if (p[0] > 16 || p[1] > 16 || p[2] > 16) ++lit;
                }
            if (n && lit * 20 <= n && t - last_wake >= 30) {
                last_wake = t;
                wake_recovery_screen(self->vm_dir());
                Sleep(1500);
                continue;   // re-read the woken screen at once
            }
        }
        if (tick) tick(t);
        Sleep(3000);
    }
    return Verdict::None;
}

bool Provisioner::wait_for_marker(const std::string&, int, const std::function<void(int)>&) { return false; }

// Recovery's menu bar is at the top; Utilities > Terminal is the third item of the Utilities menu.
// Positions are fractions of the guest display, so they hold at any resolution. Each attempt is
// verified through the colour channel before anything destructive runs.
// Terminal's window: its slate background (about 38,44,56) over a real part of the screen.
// Recovery itself is neutral grey and Apple's setup screens don't use this colour, so nothing is
// ever typed into the installer's or Recovery's own windows.
bool Provisioner::terminal_visible() const {
    std::vector<uint8_t> px; int w = 0, h = 0;
    if (!screen_dump(px, w, h)) return false;
    // Shared judgement (recovery_screen.hpp): slate window, or a
    // previous command's verdict still painting the whole Terminal
    // (the resume case where slate alone read false forever).
    return recovery_terminal_visible(px, w, h);
}

// Recovery (the installer's, or the installed disk's): Utilities > Terminal by its shortcut
// (Shift+Cmd+T, any resolution), else through the menu. Verified twice: Terminal's window on
// screen before anything is typed, then a command's green verdict.
bool Provisioner::open_recovery_terminal(
        std::chrono::steady_clock::time_point deadline) {
    auto dump = [this](std::vector<uint8_t>& p, int& w, int& h) { return screen_dump(p, w, h); };
    // Audit A1/A12/A13: retry until the boot deadline (600 s from
    // boot start, shared with step_boot_recovery's settle wait)
    // instead of a fixed four attempts that a slow Recovery boot
    // outlasted; rebuild the QMP client every attempt and prove it
    // answers before sending keys (a client built while QEMU was
    // down resolves a stale socket and its keys silently go
    // nowhere); handle the Language picker here too; and cycle
    // menu click points, verifying Terminal before typing.
    for (int attempt = 0;
         std::chrono::steady_clock::now() < deadline; ++attempt) {
        lsm::core::QmpUnixClient q(vm_dir_ + "\\qmp.sock");
        for (int i = 0; i < 20; ++i) {
            std::string r;
            if (q.execute("{\"execute\":\"query-status\"}", r, 500)) break;
            Sleep(500);
            q = lsm::core::QmpUnixClient(vm_dir_ + "\\qmp.sock");
        }
        // Language picker first: it has no menu bar, so the
        // shortcut/menu below can never work until the preselected
        // language is confirmed.
        {
            std::vector<uint8_t> px; int w = 0, h = 0;
            if (screen_dump(px, w, h) &&
                recovery_language_picker_visible(px, w, h)) {
                log("Recovery Language picker detected; confirming preselected language");
                send_picker_key("Recovery Language Return", "ret");
                Sleep(10000);
                continue;
            }
        }
        if (!terminal_visible()) {
            q.send_key_qcode("esc");
            Sleep(800);
            if (!q.send_key_combo({"shift", "meta_l", "t"}, 100)) log("couldn't send Recovery Terminal shortcut");
            Sleep(6000);
        }
        if (!terminal_visible()) {
            const auto* pts = recovery_menu_points(attempt);
            q.send_mouse_click(static_cast<int>(pts->menu_x * 32767),
                               static_cast<int>(pts->menu_y * 32767));
            Sleep(1200);
            q.send_mouse_click(static_cast<int>(pts->item_x * 32767),
                               static_cast<int>(pts->item_y * 32767));
            Sleep(5000);
        }
        if (terminal_visible()) {
            // A previous interrupted command may have left Bash at
            // a continuation prompt; Ctrl-C, then the colour
            // channel proves Terminal really takes commands (this
            // also clears a stale verdict left covering it).
            q.send_key_combo({"ctrl", "c"}, 100);
            Sleep(3000);
            if (guest_shell("true") && wait_verdict(this, dump, 30, nullptr) == Verdict::Green) return true;
        }
        log("Terminal not confirmed, retrying (attempt " +
            std::to_string(attempt + 1) + ")");
        q.send_key_qcode("esc");
        Sleep(5000);
    }
    log("Recovery Terminal not confirmed before the boot deadline");
    return false;
}

// ---------------------------------------------------------------- steps

bool Provisioner::step_create_runtime() {
    if (fs::exists(vm_dir_ + "\\vm.toml")) {
        // Existing-VM reuse verification (parity item 235, audit
        // A3/A9): the old code trusted vm.toml's existence alone,
        // so a half-created VM (missing/truncated disk or OpenCore,
        // undersized memory/cpus from an older build, a taken SSH
        // port, no REIMS_VGPU_WINDOW) failed hours later with no
        // named cause. Verify the pair, correct resources upward
        // to the Linux recommendation (never below a size the user
        // chose), and name anything unusable now.
        std::error_code ec;
        const auto disk_size = fs::file_size(vm_dir_ + "\\disk.qcow2", ec);
        const bool disk_ok = !ec && disk_size > 0;
        ec.clear();
        const auto oc_size = fs::file_size(vm_dir_ + "\\opencore.qcow2", ec);
        const bool oc_ok = !ec && oc_size > 0;
        if (!disk_ok || !oc_ok) {
            fail(std::string("The existing macOS runtime is incomplete (") +
                 (!disk_ok ? "disk.qcow2 is missing or empty" : "") +
                 (!disk_ok && !oc_ok ? "; " : "") +
                 (!oc_ok ? "opencore.qcow2 is missing or empty" : "") +
                 "). Save a diagnostic report; the VM folder was kept.");
            return false;
        }
        const std::string toml = read_all(vm_dir_ + "\\vm.toml");
        auto toml_ll = [&](const char* key, long long fallback) {
            std::istringstream lines(toml);
            for (std::string line; std::getline(lines, line);) {
                const auto eq = line.find('=');
                if (eq == std::string::npos) continue;
                std::string k = line.substr(0, eq);
                const auto b = k.find_first_not_of(" \t");
                if (b == std::string::npos) continue;
                k = k.substr(b, k.find_last_not_of(" \t") - b + 1);
                if (k != key) continue;
                long long v = 0;
                std::istringstream value(line.substr(eq + 1));
                if (value >> v) return v;
            }
            return fallback;
        };
        uint32_t want_cpus = 6, want_ram = 8192;
        lsm::core::compute_recommended_guest_resources(want_cpus,
                                                       want_ram);
        const long long have_cpus = toml_ll("cpus", 0);
        const long long have_ram = toml_ll("memory_mib", 0);
        const long long have_ssh = toml_ll("ssh_port", 0);
        log("reusing existing runtime definition: disk=" +
            std::to_string(disk_size) + " opencore=" +
            std::to_string(oc_size) + " cpus=" +
            std::to_string(have_cpus) + " memory_mib=" +
            std::to_string(have_ram) + " ssh_port=" +
            std::to_string(have_ssh) + " network=" +
            (toml.find("network") != std::string::npos ? "set" : "unset") +
            " audio=" +
            (toml.find("audio") != std::string::npos ? "set" : "unset"));
        // Missing installer image repair (parity item 247,
        // installer_repair.hpp): a never-installed VM whose
        // configured installer image was removed from the shared
        // installers folder can never boot -- reims-ctl refuses
        // the start and Stage 4/10 failed on every retry (G83
        // lsm-default, 2026-12-29). Fetch the image again and
        // insert it into this VM, preserving its disk, OpenCore
        // identity and settings. Only `create` downloads an
        // installer, so the fetch is a throwaway VM whose create
        // lands the image in the shared folder; it is deleted
        // again right after the insert.
        {
            const std::string configured =
                vm_toml_installer_path(toml);
            std::error_code iec;
            const bool installer_exists =
                !configured.empty() &&
                fs::exists(fs::u8path(configured), iec);
            if (installer_repair_needed(
                    disk_size, !configured.empty(), installer_exists,
                    lsm::core::runtime_ready_for_vm(root_, vm_),
                    fs::exists(vm_dir_ + "\\lsm-installing"))) {
                log("installer image missing for never-installed VM "
                    "(configured=" +
                    (configured.empty() ? std::string("(none)")
                                        : configured) +
                    "); repairing before boot");
                set(ProvState::Downloading, 2,
                    "Downloading macOS from Apple",
                    "The installer image this VM was created with "
                    "is missing; downloading it again");
                auto p = plan();
                std::string image =
                    p.reuse_installer ? p.installer_path : "";
                std::string fetch_vm;
                if (image.empty()) {
                    for (int i = 0;; ++i) {
                        fetch_vm = "lsm-installer-fetch" +
                            (i ? "-" + std::to_string(i + 1) : "");
                        std::error_code fec;
                        if (!fs::exists(root_ +
                                "\\runtime\\reims-ctl\\vms\\" +
                                fetch_vm, fec))
                            break;
                    }
                    std::string create_output;
                    const int rc = reims(
                        "create " + fetch_vm +
                        " --macos tahoe --offline --network false "
                        "--audio false", &create_output);
                    if (rc != 0) {
                        fail("macOS couldn't be downloaded to repair "
                             "this VM's missing installer image. "
                             "Save a diagnostic report to check what "
                             "went wrong, then try again.");
                        return false;
                    }
                    p = plan();
                    image = p.reuse_installer ? p.installer_path : "";
                }
                const bool inserted =
                    !image.empty() &&
                    reims("insert " + vm_ + " \"" + image + "\"") == 0;
                if (!fetch_vm.empty()) reims("delete " + fetch_vm);
                if (!inserted) {
                    fail("The downloaded macOS installer couldn't be "
                         "attached to this VM. Save a diagnostic "
                         "report to check what went wrong, then try "
                         "again.");
                    return false;
                }
                log("installer image repaired: " + image);
            }
        }
        if (!vm_running() &&
            !lsm::core::runtime_ready_for_vm(root_, vm_)) {
            if (have_ram > 0 && have_ram < want_ram)
                reims("set " + vm_ + " --memory " +
                      std::to_string(want_ram) + "M");
            if (have_cpus > 0 && have_cpus < want_cpus)
                reims("set " + vm_ + " --cpus " +
                      std::to_string(want_cpus));
            if (toml.find("REIMS_VGPU_WINDOW") == std::string::npos)
                reims("set " + vm_ + " --env REIMS_VGPU_WINDOW=1");
            if (have_ssh > 0 && !tcp_port_free(static_cast<int>(have_ssh))) {
                const int next =
                    pick_free_ssh_port(static_cast<int>(have_ssh));
                if (next > 0 && next != have_ssh &&
                    reims("set " + vm_ + " --ssh-port " +
                          std::to_string(next)) == 0) {
                    ssh_port_ = next;
                    log("SSH port " + std::to_string(have_ssh) +
                        " is used by another program; using " +
                        std::to_string(next));
                }
            }
        }
        return true;
    }
    auto p = plan();
    set(p.reuse_installer ? ProvState::CreatingRuntime : ProvState::Downloading, 2,
        p.reuse_installer ? "Preparing macOS" : "Downloading macOS from Apple",
        p.reuse_installer ? "Using the installer already on this PC" : "About 19.7 GB");
    // reims-util reuses a complete installer image in the downloads folder and resumes a partial one.
    std::string create_output;
    // The first macOS boot can speak Setup Assistant prompts before the account exists.
    // Keep only this VM silent during installation; enable its audio after offline setup.
    // Guest resources are the Linux recommendation (parity item
    // 235, audit A3): RAM ~1/3 of host clamped to [4,12] GiB and
    // vCPUs 6/4/2 by host threads, through the same
    // compute_recommended_guest_resources the Linux provisioner
    // uses. Windows used to create 8 GiB/8 vCPU on large hosts and
    // 5 GiB/4 on small ones, then step_finish shrank memory back.
    uint32_t setup_cpus_u = 6, install_mib_u = 8192;
    lsm::core::compute_recommended_guest_resources(setup_cpus_u,
                                                   install_mib_u);
    // Intel iGPU comfort preset, auto-applied from the first
    // install (lsm/intel_igpu_preset.hpp): when the probed GPU is
    // an Intel integrated GPU, the new VM is created with the
    // preset CPU/memory and, right after creation below, its
    // resolution/refresh/visual-effects values, so a UHD/Iris PC
    // is comfortable without the user finding the settings first.
    // Existing VMs are never retuned here; the Manager preset
    // button applies the same values on request.
    const auto igpu = lsm::core::probe_primary_gpu();
    const bool intel_igpu = lsm::runtime::intel_igpu_detected(
        igpu.name, igpu.vendor_id, igpu.is_discrete);
    IntelIgpuPreset igpu_preset;
    if (intel_igpu) {
        SYSTEM_INFO si{};
        GetSystemInfo(&si);
        MEMORYSTATUSEX ms{};
        ms.dwLength = sizeof(ms);
        const long long host_ram_mib =
            GlobalMemoryStatusEx(&ms)
                ? static_cast<long long>(ms.ullTotalPhys / (1024ULL * 1024ULL))
                : 0;
        igpu_preset = lsm::runtime::intel_igpu_preset(
            static_cast<long>(si.dwNumberOfProcessors), host_ram_mib);
        setup_cpus_u = static_cast<uint32_t>(igpu_preset.cpus);
        install_mib_u = static_cast<uint32_t>(igpu_preset.memory_mib);
        log("Intel iGPU preset for fresh install: gpu=\"" + igpu.name +
            "\" cpus=" + std::to_string(igpu_preset.cpus) +
            " memory_mib=" + std::to_string(igpu_preset.memory_mib) +
            " resolution=" + igpu_preset.guest_resolution +
            " refresh=" + igpu_preset.guest_refresh_rate);
    }
    const std::string memory_arg = std::to_string(install_mib_u) + "M";
    // Use the discovered image explicitly: a newer Apple catalog must not turn a
    // reusable local installer into another full macOS download.
    const std::string source = p.reuse_installer
        ? " --installer \"" + p.installer_path + "\""
        : " --macos tahoe --offline";
    const int setup_cpus = static_cast<int>(setup_cpus_u);
    // Prefer this VM's configured/allocated forward (vm.toml via
    // set_vm_name, or the additional-VM allocation); move only when
    // another program already holds it (parity item 48: this used
    // to re-pick from 2222 for lsm-default, ignoring vm.toml).
    ssh_port_ = pick_free_ssh_port(ssh_port_);
    const int ssh_port = ssh_port_;
    // Installer language follows the chosen locale, as on Linux
    // (--prev-lang <language>:0); absent settings keep the default.
    // The pinned reims-ctl dropped --prev-lang, so probe its help
    // first: passing it blind failed Stage 2/10 on a clean PC
    // before any download (DESKTOP-AQUBLRL, 2026-12-28).
    std::string create_help;
    reims("create --help", &create_help);
    const std::string prev_lang = has_fresh_settings_
        ? reims_create_prev_lang_arg(create_help, fresh_settings_.language)
        : "";
    int rc = reims("create " + vm_ + "" + source + prev_lang + " --memory " + memory_arg + " --cpus " + std::to_string(setup_cpus) +
                   " --ssh-port " + std::to_string(ssh_port > 0 ? ssh_port : kDefaultSshPort) + " --network false --audio false", &create_output);
    if (rc != 0) {
        if (create_output.find("a VM named " + vm_ + " already exists") != std::string::npos)
            fail("A LSM runtime with this name is already registered elsewhere. Save a diagnostic report so the existing runtime can be located safely.");
        else
            fail("macOS couldn't be prepared. Save a diagnostic report to check what went wrong, then try again.");
        return false;
    }
    reims("set " + vm_ + " --env REIMS_VGPU_WINDOW=1");
    if (intel_igpu) {
        // Rest of the preset (see above). Best-effort like the
        // REIMS_VGPU_WINDOW set: a failed tuning write must not
        // fail the install, and every value stays changeable in
        // VM Settings afterwards.
        reims("set " + vm_ + " --refresh-rate " +
              igpu_preset.guest_refresh_rate);
        reims("set " + vm_ + " --env LSM_AUTO_RESOLUTION=0");
        // Fixed framebuffer size in vm.toml [display], the same
        // place the settings endpoint writes it.
        const std::string toml_path = vm_dir_ + "\\vm.toml";
        std::string toml = read_all(toml_path);
        if (!toml.empty() &&
            toml.find("resolution") == std::string::npos) {
            std::ofstream out(toml_path, std::ios::binary | std::ios::app);
            out << "\n[display]\nresolution = \""
                << igpu_preset.guest_resolution << "\"\n";
        }
        // Visual effects: only when the user has not chosen a
        // mode for this VM yet (fresh VM: normally absent).
        const std::string settings_path = vm_dir_ + "\\lsm-settings.conf";
        if (read_all(settings_path).find("guest_performance=") ==
            std::string::npos) {
            std::ofstream out(settings_path,
                              std::ios::binary | std::ios::app);
            out << "guest_performance=" << igpu_preset.guest_performance
                << "\n";
        }
        // CPU pinning is a global setting: seed it from the
        // preset only when no explicit choice exists yet.
        const std::string pinning_path =
            root_ + "\\runtime\\config\\cpu-pinning";
        std::error_code pin_ec;
        if (!fs::exists(pinning_path, pin_ec)) {
            fs::create_directories(root_ + "\\runtime\\config", pin_ec);
            std::ofstream out(pinning_path,
                              std::ios::binary | std::ios::trunc);
            out << (igpu_preset.cpu_pinning ? "on\n" : "off\n");
        }
    }
    // Keep the entire 128 GiB qcow2 L2 metadata table (16 MiB) in RAM during installation so
    // macOS's ~200 GB of install I/O never thrashes NTFS with metadata seeks.
    apply_install_io_profile();
    return true;
}

// While macOS installs: keep the qcow2 L2 table in memory and let Windows cache the writes
// without a flush for every fsync of the installer (each flush is a full disk cache flush on
// Windows: minutes of the 92 % step on SSDs, far more on hard disks). Install data is
// disposable: a host crash meanwhile means setup runs again, exactly as before. First boot
// (96 %) replaces these options with the runtime's own, which flush normally.
void Provisioner::apply_install_io_profile() {
    // Only this VM's own finished setup skips the install profile
    // (parity item 61): the shared runtime-ready marker may name
    // another VM that finished first.
    if (lsm::core::runtime_ready_for_vm(root_, vm_) || vm_running()) return;
    const std::string toml = read_all(vm_dir_ + "\\vm.toml");
    if (toml.find("lsmpayload") != std::string::npos || toml.find("lsm-cap.sock") != std::string::npos) return;
    if (toml.find("cache.no-flush=on") != std::string::npos) return;
    reims("set " + vm_ + " --extra-args \"-set drive.disk.l2-cache-size=32M -set drive.disk.cache.no-flush=on\"");
}

bool Provisioner::step_boot_recovery(bool* setup_detected) {
    if (setup_detected) *setup_detected = false;
    set(ProvState::BootingRecovery, 42, "Starting the macOS installer");
    apply_install_io_profile();
    // One 600 s deadline from boot start covers the settle wait
    // AND the Terminal attempts (parity item 235, audit A1).
    const auto boot_deadline = std::chrono::steady_clock::now() +
                               std::chrono::seconds(600);
    if (!vm_running() && reims("start " + vm_) != 0) { fail("The macOS installer didn't start."); return false; }
    // Wait for a settled UI with the same judgement
    // boot_into_recovery uses (recovery_screen.hpp). The old wait
    // left as soon as >2% of the screen was lit -- the Apple logo
    // and progress bar -- then burned four fixed Terminal attempts
    // against a Recovery that had not finished booting. On a retry
    // of an already-installed macOS, sshd answering also ends the
    // wait (detect_installed_macos below sorts out which).
    int last_wake = -60;
    RecoverySettled settled;
    bool ssh_answered = false;
    // The settle wait itself caps at 420 s so the Terminal
    // attempts always keep the last 180 s of the deadline, even
    // on a screen that never quite settles.
    const auto settle_deadline = boot_deadline -
                                 std::chrono::seconds(180);
    for (int t = 0;
         std::chrono::steady_clock::now() < settle_deadline; t += 5) {
        if (recover_paused_setup_vm()) {
            if (snapshot().state == ProvState::Failed) return false;
            Sleep(5000); continue;
        }
        if (t > 0 && t % 15 == 0 && ssh_ok(5000, false)) {
            ssh_answered = true;
            break;
        }
        std::vector<uint8_t> frame; int fw = 0, fh = 0;
        const bool captured = screen_dump(frame, fw, fh);
        if (captured &&
            recovery_language_picker_visible(frame, fw, fh)) {
            // No menu bar on the Language picker; confirm the
            // preselected language, then keep waiting for the main
            // Recovery UI to settle (audit A1/A7).
            log("Recovery Language picker detected; confirming preselected language");
            send_picker_key("Recovery Language Return", "ret");
            settled.reset();
            Sleep(10000);
            continue;
        }
        if (captured && terminal_visible()) break;  // resumed Terminal
        const uint64_t sig =
            captured ? recovery_ui_signature(frame, fw, fh) : 0;
        if (settled.feed(sig)) break;
        // Recovery sleeps its display after ~10 idle minutes; on a
        // resumed install the screen can already be dark when this
        // wait starts and then never lights up on its own (G83
        // 2026-12-25: lit stayed 0.0 until a manual wake). Wake it
        // periodically, as wait_verdict does.
        const double lit = captured ? screen_fraction_nonblack() : -1;
        if (recovery_wake_due(lit, t, last_wake)) {
            last_wake = t;
            wake_recovery_screen(vm_dir_);
            settled.reset();
        }
        Sleep(5000);
    }
    (void)ssh_answered;
    // If macOS is already installed on the disk, booting without Cmd+R lands on Setup Assistant
    // (e.g. Country) or the already-configured desktop/MiniBuddy (SSH reachable). Detect both
    // before open_recovery_terminal(), because sending Esc on Setup Assistant opens VoiceOver
    // Tutorial and makes Recovery Terminal retries fail.
    auto detect_installed_macos = [&](const char* phase) {
        if (ssh_ok(8000, false)) {
            log(std::string("booting recovery (") + phase + "): installed macOS account is already reachable; preserving disk and continuing sign-in");
            clear_installing_marker();
            if (setup_detected) *setup_detected = true;
            return true;
        }
        std::vector<uint8_t> frame; int fw = 0, fh = 0;
        if (screen_dump(frame, fw, fh)) {
            const auto first = recognize_setup_assistant(frame.data(), fw, fh);
            if (first.step != SetupAssistantStep::Unknown) {
                Sleep(2000);
                std::vector<uint8_t> confirm; int cw = 0, ch = 0;
                if (screen_dump(confirm, cw, ch) &&
                    recognize_setup_assistant(confirm.data(), cw, ch).step == first.step) {
                    log(std::string("booting recovery (") + phase + "): installed macOS Setup Assistant detected; preserving disk and continuing account setup");
                    clear_installing_marker();
                    if (setup_detected) *setup_detected = true;
                    return true;
                }
            }
        }
        return false;
    };
    if (detect_installed_macos("pre-terminal")) return true;
    if (!open_recovery_terminal(boot_deadline)) {
        // An already-installed macOS can finish booting while Recovery Terminal retries run.
        if (detect_installed_macos("post-terminal")) return true;
        fail("LSM couldn't take control of the macOS installer within 10 minutes of boot.");
        return false;
    }
    return true;
}

bool Provisioner::step_install() {
    auto dump = [this](std::vector<uint8_t>& p, int& w, int& h) { return screen_dump(p, w, h); };
    auto verdict = [this, &dump](int timeout, const char* step, const std::function<void(int)>& tick) {
        const auto result = wait_verdict(this, dump, timeout, tick);
        log(std::string(step) + " verdict: " + (result == Verdict::Green ? "success" : result == Verdict::Red ? "command failed" : "no verdict before timeout"));
        if (result != Verdict::Green) {
            std::error_code ec;
            fs::copy_file(root_ + "\\cache\\tmp\\prov_screen.ppm", root_ + "\\logs\\installer-error-screen.ppm",
                          fs::copy_options::overwrite_existing, ec);
        }
        return result;
    };
    // Inspect structured diskutil data, not human-readable labels which vary across macOS
    // versions. The exact mount point and writable flag both have to match.
    const std::string pick_target =
        "V=; for c in '/Volumes/Macintosh HD' /Volumes/MacintoshHD; do "
        "I=$(diskutil info -plist \"$c\" 2>/dev/null) || continue; "
        "M=$(printf '%s' \"$I\" | plutil -extract MountPoint raw -o - - 2>/dev/null); "
        "W=$(printf '%s' \"$I\" | plutil -extract WritableVolume raw -o - - 2>/dev/null); "
        "[ \"$M\" = \"$c\" ] && [ \"$W\" = true ] && V=$c; done; [ -n \"$V\" ]";
    set(ProvState::PreparingDisk, 46, "Preparing the disk");
    // The system disk is the internal physical disk that holds neither OpenCore nor the installer.
    // If it already carries "Macintosh HD" with the Install app (an interrupted earlier run), keep it.
    if (!guest_shell(
        "if ( " + pick_target + " ); then true; "
        "elif [ -e '/Volumes/Macintosh HD' ] || [ -e /Volumes/MacintoshHD ]; then false; else "
        "T=; for d in $(diskutil list internal physical | grep '^/dev/disk' | cut -d' ' -f1); do "
        "diskutil list $d | grep -qE 'OPENCORE|Installer|RECOVERY' || T=$d; done; "
        "[ -n \"$T\" ] && diskutil eraseDisk APFS 'Macintosh HD' GPT $T; fi")) {
        fail("LSM couldn't send the disk preparation command. Save a diagnostic report."); return false;
    }
    if (verdict(180, "disk preparation", nullptr) != Verdict::Green) { fail("The disk for macOS couldn't be prepared."); return false; }

    // Resolve the verified target: a mounted, writable volume (never a bare directory on the
    // read-only Recovery root, which is what made the old script fail with //Install.XXXX).
    if (!guest_shell(pick_target)) { fail("LSM couldn't check the prepared disk. Save a diagnostic report."); return false; }
    if (verdict(60, "disk selection", nullptr) != Verdict::Green) { fail("The prepared disk wasn't available to the installer."); return false; }

    set(ProvState::CopyingInstaller, 50, "Copying the installer", "This takes a few minutes");
    const fs::path stage_path = find_guest_script_path(root_, "lsm-stage-installer.sh");
    auto stage_script = stage_path.empty() ? std::string() : read_all(stage_path.string());
    stage_script.erase(std::remove(stage_script.begin(), stage_script.end(), '\r'), stage_script.end());
    if (stage_script.empty()) { fail("The installer preparation script is missing. Repair the WSM installation."); return false; }
    if (!guest_shell("(\n" + pick_target + " &&\n" + recovery_script_transfer(stage_script, "/tmp/lsm-stage-installer.sh") +
                " &&\nsh /tmp/lsm-stage-installer.sh \"$V\"\n) > /tmp/lsm-copy.log 2>&1",
                "/tmp/lsm-copy.log")) {
        fail("LSM couldn't send the installer copy command. Save a diagnostic report."); return false;
    }
    if (verdict(7200, "installer copy", [this](int t) {
            std::lock_guard<std::mutex> l(mu_);
            snap_.detail = "Preparing the local installer; " + std::to_string(t / 60) + " min elapsed. Your downloaded installer is kept.";
        }) != Verdict::Green) {
        fail("The macOS installer couldn't be copied to the disk."); return false;
    }

    // License acceptance was given explicitly by the user in the setup wizard (recorded in
    // runtime\config\license-acceptance.json) before begin() could be called.
    set(ProvState::Installing, 58, "Installing macOS", "Your PC can be used normally meanwhile");
    // The stage script names the app it verified (on the target, or on the installer disk
    // when nothing had to be copied); an older script leaves only the target's app.
    if (!guest_shell(pick_target + " && A=$(cat /tmp/lsm-installer-app 2>/dev/null); "
                "[ -x \"$A/Contents/Resources/startosinstall\" ] || A=$(ls -d \"$V\"/Applications/Install\\ macOS*.app | head -1); "
                // startosinstall restarts the VM when it succeeds. If it refuses the no-copy app on
                // the installer disk, stage the normal copy onto the target and run that one.
                "[ -n \"$A\" ] && { \"$A/Contents/Resources/startosinstall\" --agreetolicense --volume \"$V\" || "
                "{ case \"$A\" in \"$V\"/*) false;; esac && echo 'No-copy installer refused; copying it' && "
                "LSM_STAGE_COPY=1 sh /tmp/lsm-stage-installer.sh \"$V\" && A=$(cat /tmp/lsm-installer-app) && "
                "\"$A/Contents/Resources/startosinstall\" --agreetolicense --volume \"$V\"; }; } > /tmp/lsm-install.log 2>&1",
                "/tmp/lsm-install.log")) {
        fail("LSM couldn't start the macOS installation command. Save a diagnostic report."); return false;
    }
    {
        // Parity item 258: the resume
        // checkpoint closes and reads back;
        // a write that never landed logs
        // naming the VM instead of a restart
        // redoing disk preparation blind.
        const std::string checkpoint =
            vm_dir_ + "\\lsm-installing";
        const std::string content =
            "startosinstall launched\n";
        bool persisted = false;
        {
            std::ofstream f(checkpoint, std::ios::binary);
            f << content;
            f.close();
            persisted = static_cast<bool>(f);
        }
        if (persisted) {
            std::ifstream back(checkpoint,
                               std::ios::binary);
            const std::string read_back(
                (std::istreambuf_iterator<char>(back)),
                std::istreambuf_iterator<char>());
            persisted = back && read_back == content;
        }
        const std::string checkpoint_log =
            install_checkpoint_persist_log(vm_,
                                           persisted);
        if (!checkpoint_log.empty())
            log(checkpoint_log);
    }
    // Confirm the launch (parity item 235, audit A6): the old code
    // returned at once, so a startosinstall that refused (red
    // verdict) was only noticed by step_wait_first_boot's screen
    // heuristic, and a hung one burned the 4-hour install wait.
    // Success restarts the VM before the green verdict can paint,
    // so confirmation is: green verdict, OR the screen going dark
    // / the VM stopping after having been lit (the restart), with
    // a two-frame red verdict failing fast and naming the step.
    {
        int red_frames = 0;
        bool saw_lit = false;
        for (int t = 0; t < 2 * 3600; t += 5) {
            if (!vm_running()) {
                log("startosinstall launch confirmed: runtime restarted");
                return true;
            }
            std::vector<uint8_t> frame; int fw = 0, fh = 0;
            if (screen_dump(frame, fw, fh)) {
                const auto v = read_verdict(frame, fw, fh);
                if (v == Verdict::Green) {
                    log("startosinstall verdict: success");
                    return true;
                }
                if (v == Verdict::Red) {
                    if (++red_frames >= 2) {
                        std::error_code ec;
                        clear_installing_marker();
                        fs::create_directories(root_ + "\\logs", ec);
                        fs::copy_file(root_ + "\\cache\\tmp\\prov_screen.ppm",
                                      root_ + "\\logs\\installer-error-screen.ppm",
                                      fs::copy_options::overwrite_existing, ec);
                        fail("The macOS installer refused to start. Save a diagnostic report.");
                        return false;
                    }
                } else {
                    red_frames = 0;
                }
                const double lit = screen_fraction_nonblack();
                if (lit > 0.05) saw_lit = true;
                else if (saw_lit && lit >= 0 && lit <= 0.05 && t >= 30) {
                    log("startosinstall launch confirmed: screen darkened for restart");
                    return true;
                }
            }
            if (t % 60 == 0) {
                std::lock_guard<std::mutex> l(mu_);
                snap_.detail = "macOS installer is preparing; " +
                               std::to_string(t / 60) + " min elapsed.";
            }
            Sleep(5000);
        }
        fail("The macOS installer did not confirm its start within 2 hours. Save a diagnostic report.");
        return false;
    }
}

bool Provisioner::step_wait_first_boot() {
    // startosinstall prepares, then restarts into the installer, which restarts several more
    // times. Progress is tracked by the disk's growth; completion is the first macOS boot that
    // stays up with the disk quiet.
    // On a resumed install the disk may already hold most or all of macOS (> 20 GiB). Anchor
    // growth to at most the ~20 GiB post-copy baseline so progress does not stay pinned at 58%.
    constexpr uint64_t kPostCopyBaseline = 20ull * 1024 * 1024 * 1024;
    const uint64_t start = std::min(disk_bytes(), kPostCopyBaseline);
    const auto began = std::chrono::steady_clock::now();
    int last_detail_minute = -1;
    int last_wake = -60;
    bool first_poll = true;
    int red_frames = 0;  // audit A6: red must hold two frames
    bool saw_dark = false;          // a restart (dark boot screen) happened since the install began
    int card_since = -1;            // a Setup Assistant card has been on screen since
    int quiet_since = -1;           // the disk image has grown negligibly since
    uint64_t quiet_anchor = disk_bytes();
    for (int t = 0; t < 4 * 3600;) {
        if (!first_poll) {
            const int interval = t < 180 ? 5 : 10;
            Sleep(interval * 1000);
        }
        first_poll = false;
        t = static_cast<int>(std::chrono::duration_cast<std::chrono::seconds>(std::chrono::steady_clock::now() - began).count());
        if (t / 60 != last_detail_minute) {
            last_detail_minute = t / 60;
            std::lock_guard<std::mutex> l(mu_);
            snap_.detail = "macOS is installing and may restart several times. Waiting for initial setup; " +
                           std::to_string(t / 60) + " min elapsed.";
        }
        if (!vm_running()) {  // the guest powered off rather than restarting: start it again
            log("runtime stopped during install; starting it again");
            reims("start " + vm_);
            continue;
        }
        if (recover_paused_setup_vm()) {
            if (snapshot().state == ProvState::Failed) return false;
            continue;
        }
        if (out_of_space(2ull * 1000 * 1000 * 1000)) return false;
        // Recognize a stable first-boot Setup Assistant screen before the Recovery error-color
        // heuristic. Country/Welcome screens can contain enough red pixels to look like the
        // synthetic failure verdict; a confirmed known setup screen is stronger evidence.
        std::vector<uint8_t> frame; int frame_w = 0, frame_h = 0;
        const bool captured = screen_dump(frame, frame_w, frame_h);
        const auto setup_screen = captured ? recognize_setup_assistant(frame.data(), frame_w, frame_h) : SetupAssistantAction{};
        if (captured) {
            const uint64_t size_now = disk_bytes();
            if (!setup_disk_quiet(size_now > quiet_anchor ? size_now - quiet_anchor : 0)) {
                quiet_anchor = size_now; quiet_since = t;
            } else if (quiet_since < 0) { quiet_anchor = size_now; quiet_since = t; }
            size_t lit = 0, total = 0;
            for (size_t i = 0; i + 2 < frame.size(); i += 3 * 97) { ++total; if (frame[i] + frame[i + 1] + frame[i + 2] > 60) ++lit; }
            if (total && lit * 20 < total) saw_dark = true;          // < 5 % lit: boot or install screen
            const bool card = setup_screen.step == SetupAssistantStep::Unknown &&
                              setup_assistant_card_visible(frame.data(), frame_w, frame_h);
            if (!card) card_since = -1;
            else if (card_since < 0) card_since = t;
            if (card && saw_dark && t >= 8 * 60 && t - card_since >= 90 && quiet_since >= 0 && t - quiet_since >= 120) {
                log("macOS initial setup detected (unrecognised Setup Assistant screen, disk quiet); starting LSM account setup");
                clear_installing_marker();
                return true;
            }
        }
        if (captured && setup_screen.step != SetupAssistantStep::Unknown) {
            Sleep(2000);
            std::vector<uint8_t> confirmation; int cw = 0, ch = 0;
            if (screen_dump(confirmation, cw, ch) &&
                recognize_setup_assistant(confirmation.data(), cw, ch).step == setup_screen.step) {
                log("macOS initial setup detected; starting LSM account setup");
                clear_installing_marker();
                return true;
            }
        }
        // Recovery paints a red verdict when startosinstall fails. A lit red screen is not a
        // successful first boot; keep the screen for diagnostics and stop instead of claiming 95%.
        const auto screen_verdict = captured ? read_verdict(frame, frame_w, frame_h) : Verdict::None;
        if (captured && screen_verdict == Verdict::None) {
            std::error_code ec;
            fs::create_directories(root_ + "\\logs", ec);
            fs::copy_file(root_ + "\\cache\\tmp\\prov_screen.ppm", root_ + "\\logs\\last-installer-screen.ppm",
                          fs::copy_options::overwrite_existing, ec);
        }
        if (captured && screen_verdict != Verdict::Red) red_frames = 0;
        if (captured && screen_verdict == Verdict::Red &&
            ++red_frames >= 2) {
            std::error_code ec;
            clear_installing_marker();
            fs::create_directories(root_ + "\\logs", ec);
            fs::copy_file(root_ + "\\cache\\tmp\\prov_screen.ppm", root_ + "\\logs\\installer-error-screen.ppm",
                          fs::copy_options::overwrite_existing, ec);
            fail("The macOS installer reported an error before first boot. Save a diagnostic report.");
            return false;
        }
        // No percent is derived from disk growth
        // (parity item 188): progress reports the
        // measured bytes alone, as on Linux.
        (void)start;
        // A quiet qcow2 may still be actively written within already allocated blocks. Recovery
        // Terminal remaining on screen means startosinstall has not reached first boot yet.
        // File size and a lit screen do not prove installation has completed. Wake a sleeping
        // display and wait for a positively recognised initial setup screen instead.
        if (captured && t - last_wake >= 60 && screen_fraction_nonblack() <= 0.05) {
            last_wake = t;
            // Some Tahoe screens ignore Shift alone while asleep. Move the pointer without
            // clicking anything, then wake the keyboard, as confirmed in issue #42.
            wake_recovery_screen(vm_dir_);
        }
    }
    fail("Installing macOS took longer than 4 hours and was stopped.");
    return false;
}

// ---------------------------------------------------------------- first-boot setup
//
// After the install, macOS would stop at Setup Assistant with no account LSM can use. The
// fix runs offline, from the installed disk's own Recovery (no installer image needed, so it
// also works after the installer was cleaned up):
//   payload folder on Windows -> QEMU virtual FAT USB stick "LSMPAYLOAD"
//   reboot holding Cmd+R (tapped: OpenCore's KeySupport forgets keys that don't repeat)
//   Terminal via Shift+Cmd+T -> sh lsm-offline-setup.sh -> green/red verdict
//   normal boot -> auto-login -> SSH with the new key proves it.

namespace {

int run_quiet(const std::string& cmdline, DWORD timeout_ms) {
    STARTUPINFOA si{}; si.cb = sizeof(si);
    si.dwFlags = STARTF_USESHOWWINDOW; si.wShowWindow = SW_HIDE;
    PROCESS_INFORMATION pi{};
    std::string cl = cmdline;
    if (!lsm::runtime::create_owned_process_a(nullptr, cl.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr, nullptr, &si, &pi)) return -1;
    if (WaitForSingleObject(pi.hProcess, timeout_ms) != WAIT_OBJECT_0) TerminateProcess(pi.hProcess, 255);
    DWORD code = 255;
    GetExitCodeProcess(pi.hProcess, &code);
    CloseHandle(pi.hThread); CloseHandle(pi.hProcess);
    return static_cast<int>(code);
}

int run_quiet_capture(const std::string& cmdline, DWORD timeout_ms, std::string& out) {
    out.clear();
    SECURITY_ATTRIBUTES sa{sizeof(sa), nullptr, TRUE};
    HANDLE rd = nullptr, wr = nullptr;
    if (!CreatePipe(&rd, &wr, &sa, 0)) return -1;
    SetHandleInformation(rd, HANDLE_FLAG_INHERIT, 0);
    HANDLE nul = CreateFileA("NUL", GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, &sa, OPEN_EXISTING, 0, nullptr);
    STARTUPINFOA si{}; si.cb = sizeof(si);
    si.dwFlags = STARTF_USESHOWWINDOW | STARTF_USESTDHANDLES;
    si.wShowWindow = SW_HIDE;
    si.hStdInput = nul; si.hStdOutput = wr; si.hStdError = wr;
    PROCESS_INFORMATION pi{};
    std::string cl = cmdline;
    BOOL started = lsm::runtime::create_owned_process_a(nullptr, cl.data(), nullptr, nullptr, TRUE, CREATE_NO_WINDOW, nullptr, nullptr, &si, &pi);
    if (nul != INVALID_HANDLE_VALUE) CloseHandle(nul);
    CloseHandle(wr);
    if (!started) { CloseHandle(rd); return -1; }
    if (WaitForSingleObject(pi.hProcess, timeout_ms) != WAIT_OBJECT_0) TerminateProcess(pi.hProcess, 255);
    DWORD avail = 0;
    while (PeekNamedPipe(rd, nullptr, 0, nullptr, &avail, nullptr) && avail > 0 && out.size() < 512) {
        char buf[256];
        DWORD got = 0;
        const DWORD want = std::min<DWORD>(avail, sizeof(buf));
        if (!ReadFile(rd, buf, want, &got, nullptr) || got == 0) break;
        out.append(buf, got);
    }
    DWORD code = 255;
    GetExitCodeProcess(pi.hProcess, &code);
    CloseHandle(rd);
    CloseHandle(pi.hThread); CloseHandle(pi.hProcess);
    while (!out.empty() && (out.back() == '\r' || out.back() == '\n' || out.back() == ' ')) out.pop_back();
    return static_cast<int>(code);
}

std::string read_all(const std::string& path) {
    std::ifstream f(path, std::ios::binary);
    return std::string((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
}

// /etc/kcpassword: the auto-login password, NUL-terminated, padded to 12 bytes, XORed with
// Apple's fixed key.
std::string kcpassword(const std::string& pw) {
    static const unsigned char key[] = {0x7D, 0x89, 0x52, 0x23, 0xD2, 0xBC, 0xDD, 0xEA, 0xA3, 0xB9, 0x1F};
    std::string b = pw + '\0';
    while (b.size() % 12) b.push_back('\0');
    for (size_t i = 0; i < b.size(); ++i) b[i] = static_cast<char>(static_cast<unsigned char>(b[i]) ^ key[i % sizeof(key)]);
    return b;
}

} // namespace

bool Provisioner::make_payload(std::string& dir, std::string& err) {
    if (!ssh_tools_available()) { err = ssh_tools_missing_message(); return false; }
    // Parity item 264: a payload write counts only when the
    // stream is good after close and the file reads back
    // byte-for-byte; tightening (item 260) an empty file
    // succeeds, so it cannot stand in for the write landing.
    // Contents are never logged or put in the error.
    auto write_payload_file = [](const std::string& path,
                                 const std::string& data) {
        bool good = false;
        {
            std::ofstream out(path, std::ios::binary | std::ios::trunc);
            out.write(data.data(),
                      static_cast<std::streamsize>(data.size()));
            out.close();
            good = static_cast<bool>(out);
        }
        return payload_write_landed(good, read_all(path) == data);
    };
    const std::string guest = root_ + "\\runtime\\config\\guest";
    const std::string key = guest + "\\id_ed25519";
    // The saved password is per-VM (parity item 62): claim the
    // legacy shared file for this VM first, then reuse or mint
    // this VM's own -- a legacy payload for another VM must not
    // reset its account to this VM's password, or vice versa.
    migrate_legacy_runtime_password(root_, vm_);
    const std::string pwfile = runtime_password_path(root_, vm_);
    if (pwfile.empty()) { err = "WSM's setup files are missing. Reinstall WSM."; return false; }
    std::error_code ec;
    fs::create_directories(guest, ec);
    // The runtime's SSH key: made once, on this PC, never shipped.
    if (!fs::exists(key, ec)) {
        int rc = run_quiet(ssh_tool_command("ssh-keygen") + " -q -t ed25519 -N \"\" -C lsm-runtime -f \"" + key + "\"", 60000);
        if (rc != 0 || !fs::exists(key + ".pub", ec)) { err = "Windows' OpenSSH client (ssh-keygen) isn't available."; return false; }
    } else if (!fs::exists(key + ".pub", ec)) {
        // prepare_fresh_install_payload needs the public half; derive
        // it instead of letting ssh-keygen prompt to overwrite the key.
        std::string pub;
        if (run_quiet_capture(ssh_tool_command("ssh-keygen") + " -y -f \"" + key + "\"", 60000, pub) != 0 || pub.empty()) {
            err = "Windows' OpenSSH client (ssh-keygen) isn't available."; return false;
        }
        if (!write_payload_file(key + ".pub", pub + " lsm-runtime\n")) {
            err = payload_write_error("id_ed25519.pub");
            return false;
        }
    }
    // OpenSSH refuses a private key other accounts can read.
    if (ssh_private_key_path(root_).empty()) { err = "LSM couldn't protect its private SSH key."; return false; }
    if (has_fresh_settings_) {
        // User-chosen account/locale, exactly as Linux: the shared
        // payload writer emits settings/password/kcpassword/
        // authorized_keys plus the guest scripts, and the guest-side
        // lsm-offline-setup.sh applies them. The password exists in
        // this payload only until step_first_boot_setup erases it;
        // it is never written to state, settings or logs.
        if (!prepare_fresh_install_payload(root_, fresh_settings_, dir, err))
            return false;
        return true;
    }
    {
        // No settings in memory (legacy fixed-account setup or repair).
        // If this VM was fresh-installed with a chosen account, the
        // fixed payload would create/reset the wrong account with
        // default locale; refuse and ask for the settings instead.
        FreshInstallState state;
        if (load_fresh_install_state(root_, vm_, state) &&
            state.origin == "fresh" && !state.settings.username.empty() &&
            fs::exists(fresh_install_state_path(root_, vm_), ec)) {
            err = "This macOS uses the account '" + state.settings.username +
                  "' chosen at install. Re-enter your macOS account and "
                  "locale settings to continue setup; the password is not stored.";
            return false;
        }
    }
    // The runtime account's password (only for auto-login; LSM itself logs in with the key).
    std::string pw = read_all(pwfile);
    while (!pw.empty() && (pw.back() == '\n' || pw.back() == '\r' || pw.back() == ' ')) pw.pop_back();
    const bool pw_generated = pw.empty();
    if (pw_generated) {
        static const char cs[] = "ABCDEFGHJKLMNPQRSTUVWXYZabcdefghijkmnpqrstuvwxyz23456789";
        std::random_device rd;   // MSVC: rand_s, a CSPRNG
        for (int i = 0; i < 20; ++i) pw.push_back(cs[rd() % (sizeof(cs) - 1)]);
        if (!write_payload_file(pwfile, pw)) {
            std::error_code rec;
            fs::remove(pwfile, rec);
            err = payload_write_error("saved password");
            return false;
        }
    }
    // Parity item 260: the saved
    // password and the legacy payload
    // relied on inherited ACLs; verify
    // each is restricted to this
    // account, and erase the plaintext
    // payload instead of claiming
    // success when it cannot be.
    if (!tighten_secret_path(pwfile, 0600)) {
        if (pw_generated) fs::remove(pwfile, ec);
        err = secret_permissions_error("saved password");
        return false;
    }
    dir = root_ + "\\cache\\tmp\\lsm-payload";
    fs::remove_all(dir, ec);
    fs::create_directories(dir, ec);
    if (!tighten_secret_path(dir, 0700, true)) {
        fs::remove_all(dir, ec);
        err = secret_permissions_error("offline payload folder");
        return false;
    }
    const std::string pub = read_all(key + ".pub");
    const std::string kc = kcpassword(pw);
    const struct { const char* name; const std::string* data; }
        payload_files[] = {{"authorized_keys", &pub},
                           {"password", &pw},
                           {"kcpassword", &kc}};
    for (const auto& f : payload_files) {
        if (f.data->empty() ||
            !write_payload_file(dir + "\\" + f.name, *f.data)) {
            fs::remove_all(dir, ec);
            err = payload_write_error(f.name);
            return false;
        }
    }
    if (!tighten_secret_path(dir + "\\password", 0600) ||
        !tighten_secret_path(dir + "\\kcpassword", 0600)) {
        fs::remove_all(dir, ec);
        err = secret_permissions_error("offline payload password");
        return false;
    }
    // Legacy payload carries the same asset set as a fresh
    // install (parity item 235, audit B-D10): it used to ship only
    // lsm-offline-setup.sh, so the fixed-account install never got
    // a guest agent, session policy or ARM64 preparer. Required
    // assets are enforced and named when missing.
    if (!copy_fresh_install_assets(root_, dir, err)) return false;
    return true;
}

// While setup drives the runtime, nothing else may start it
// (RuntimeHost checks this marker). The marker records this
// process as its owner (parity item 63), so if the daemon dies
// mid-setup the stale marker is recognised and cleared instead
// of blocking every later start forever.
Provisioner::SetupLock::SetupLock(const std::string& root,
                                  const std::string& vm)
    : root_(root) {
    // Parity item 258: a lock that did not
    // persist logs naming the VM instead of
    // setup driving the runtime unmarked.
    const std::string lock_log = setup_lock_persist_log(
        vm, write_setup_lock(root_, vm));
    if (!lock_log.empty())
        std::cerr << "[lsmd] " << lock_log << "\n";
}
Provisioner::SetupLock::~SetupLock() {
    const std::string lock_log =
        setup_lock_clear_log(remove_own_setup_lock(root_));
    if (!lock_log.empty())
        std::cerr << "[lsmd] " << lock_log << "\n";
}

void Provisioner::clear_installing_marker() {
    const std::string marker = vm_dir_ + "\\lsm-installing";
    std::error_code ec;
    fs::remove(marker, ec);
    std::error_code xec;
    const bool cleared = !fs::exists(marker, xec) && !xec;
    const std::string marker_log =
        install_checkpoint_clear_log(vm_, cleared);
    if (!marker_log.empty()) log(marker_log);
}

// Power off, wait until that QEMU is really gone (it holds the SSH port and the disk for a
// moment after the stop), then start; a start that fails is retried.
bool Provisioner::restart_vm() {
    reims("stop " + vm_ + " --force");
    for (int i = 0; i < 30 && vm_running(); ++i) Sleep(1000);
    Sleep(3000);
    for (int t = 0; t < 4; ++t) {
        if (reims("start " + vm_) == 0) return true;
        log("start failed, retrying");
        reims("stop " + vm_ + " --force");
        Sleep(5000);
    }
    return false;
}


// OpenCore picker detection from a screendump, shared with Linux
// (provisioner_linux.cpp): almost entirely black with a large
// neutral-gray selection rectangle in the centre band. The lit
// bound is 10%, not 5%: at the 1200x680 frame the Windows runtime
// dumps, the four picker icons alone measure 6.1-6.3% lit (G83
// fresh install 2026-12-26, picker never detected, Recovery never
// selected); at 1920x1080 the same picker is under 5%. The gray
// bound scales with the sampled area for the same reason (360-385
// samples at 1200x680, against the old fixed 300 floor), and its
// floor is 1% of samples, not 2%: at the 880x496 headless setup
// frame the selection rectangle measures only 82 of 6820 samples
// (1.20%, lit 2.6%, cx 0.457; DESKTOP-AQUBLRL Tahoe Stage 7,
// 2026-12-28), so the 2% floor never detected that picker and
// Recovery selection retried forever. 1% still excludes the
// look-alikes: a black screen has no gray, the Apple-logo screen's
// white logo sits above the 80-180 gray band and its thin progress
// bar is well under 1% of samples, and any normal UI is lit far
// past the 10% bound. Pinned by the 880x496 synthetic cases in
// tests/lsm_linux_tests.cpp.
bool picker_selection_centroid_from_pixels(const std::vector<uint8_t>& px,
                                           int w, int h, double& cx) {
    if (w < 100 || h < 100 || px.size() < static_cast<size_t>(w) * h * 3) return false;
    size_t lit = 0, n = 0, gray = 0;
    double sx = 0;
    for (int y = 0; y < h; y += 8)
        for (int x = 0; x < w; x += 8, ++n) {
            const uint8_t* q = &px[(static_cast<size_t>(y) * w + x) * 3];
            if (q[0] + q[1] + q[2] > 60) ++lit;
            if (x >= w / 4 && x < 3 * w / 4 && y >= h / 3 && y < 2 * h / 3 &&
                q[0] >= 80 && q[0] <= 180 && std::abs(q[0] - q[1]) < 18 &&
                std::abs(q[1] - q[2]) < 18) { ++gray; sx += x; }
        }
    if (!n || lit * 10 >= n || gray * 100 < n) return false;
    cx = sx / static_cast<double>(gray) / w;
    return true;
}

bool Provisioner::picker_selection_centroid(double& cx) const {
    std::vector<uint8_t> px; int w = 0, h = 0;
    return screen_dump(px, w, h) && picker_selection_centroid_from_pixels(px, w, h, cx);
}

// Picker/language key with diagnostics, mirroring Linux: send-key first,
// input-send-event fallback with modifiers released before and after.
bool Provisioner::send_picker_key(const char* label, const char* qcode) const {
    lsm::core::QmpUnixClient q(vm_dir_ + "\\qmp.sock");
    std::string resp;
    bool sent = q.send_key_qcode(qcode, resp);
    log(std::string(label) + " send-key " + (sent ? "ok" : "FAILED") +
        " socket=" + q.socket_path() + " resp=" + (resp.empty() ? "(empty)" : resp));
    if (sent) return true;
    auto release_modifiers = [&](const char* when) {
        std::string r;
        bool ok = q.execute(lsm::core::build_input_key_event_cmd(
            {{"shift", false}, {"shift_r", false}, {"ctrl", false}, {"ctrl_r", false},
             {"alt", false}, {"alt_r", false}, {"meta_l", false}, {"meta_r", false}}), r, 1000);
        log(std::string(label) + " fallback modifier release (" + when + ") " +
            (ok ? "ok" : "FAILED") + " resp=" + (r.empty() ? "(empty)" : r));
        return ok;
    };
    release_modifiers("before");
    std::string down_resp, up_resp;
    bool down = q.execute(lsm::core::build_input_key_event_cmd({{qcode, true}}), down_resp, 1000);
    Sleep(200);
    bool up = q.execute(lsm::core::build_input_key_event_cmd({{qcode, false}}), up_resp, 1000);
    if (!up) { std::string r; q.execute(lsm::core::build_input_key_event_cmd({{qcode, false}}), r, 1000); }
    release_modifiers("after");
    log(std::string(label) + " fallback input-send-event down=" + (down ? "ok" : "FAILED") +
        " up=" + (up ? "ok" : "FAILED") + " socket=" + q.socket_path());
    return down && up;
}

// Show the OpenCore picker with Timeout=0 (no auto-boot) for a Recovery
// boot, mirroring Linux: Cmd+R alone repeatedly misses (measured Tahoe
// 2026-12-07 on Linux; G83 fresh install 2026-12-26 on Windows, where
// the hotkey-only port sat at Setup Assistant through all four
// attempts) and the normal system boots instead. Original values are
// persisted before the edit and restored on every exit path. Best
// effort: a picker edit failure still tries the plain hotkey path.
// The VM must be stopped.
void Provisioner::show_recovery_picker(RecoveryPicker& picker) {
    std::string oc = vm_dir_ + "\\opencore.qcow2";
    std::string perr;
    if (fs::exists(oc) && opencore_read_picker_qcow2(oc, picker.orig_show, picker.orig_timeout, perr)) {
        std::string state = opencore_picker_state_path(root_, vm_);
        if (opencore_picker_is_temporary(picker.orig_show, picker.orig_timeout)) {
            bool saved_show = false; int saved_timeout = 5;
            if (opencore_picker_state_load(state, saved_show, saved_timeout) &&
                !opencore_picker_is_temporary(saved_show, saved_timeout)) {
                picker.orig_show = saved_show;
                picker.orig_timeout = saved_timeout;
            } else {
                picker.orig_show = false;
                picker.orig_timeout = 5;
            }
            picker.changed = true;
            std::string serr;
            if (!opencore_picker_state_save(state, picker.orig_show, picker.orig_timeout, serr))
                log("OpenCore picker state save failed: " + serr);
            log("OpenCore picker already at repair-temporary ShowPicker=true Timeout=0; will restore afterwards");
        } else {
            std::string serr;
            if (!opencore_picker_state_save(state, picker.orig_show, picker.orig_timeout, serr))
                log("OpenCore picker state save failed: " + serr);
            std::string backup;
            if (opencore_set_picker_qcow2(oc, true, 0, backup, perr)) {
                picker.changed = true;
                log("OpenCore picker temporarily shown (Timeout=0) for Recovery entry; original ShowPicker=" +
                    std::string(picker.orig_show ? "true" : "false") + " Timeout=" + std::to_string(picker.orig_timeout));
            } else {
                opencore_picker_state_clear(state);
                log("OpenCore picker edit failed, hotkey-only Recovery entry: " + perr);
            }
        }
    } else if (fs::exists(oc)) {
        log("OpenCore picker read failed, hotkey-only Recovery entry: " + perr);
    }
}

void Provisioner::restore_recovery_picker(RecoveryPicker& picker) {
    if (!picker.changed || vm_running()) return;
    std::string oc = vm_dir_ + "\\opencore.qcow2";
    std::string backup, perr;
    if (opencore_set_picker_qcow2(oc, picker.orig_show, picker.orig_timeout, backup, perr)) {
        picker.changed = false;
        opencore_picker_state_clear(opencore_picker_state_path(root_, vm_));
        log("OpenCore picker restored (ShowPicker=" +
            std::string(picker.orig_show ? "true" : "false") + " Timeout=" + std::to_string(picker.orig_timeout) + ")");
    } else {
        log("OpenCore picker restore FAILED: " + perr + " (picker stays visible; backup kept beside opencore.qcow2)");
    }
}

bool Provisioner::boot_into_recovery() {
    auto dump = [this](std::vector<uint8_t>& p, int& w, int& h) { return screen_dump(p, w, h); };
    for (int attempt = 0; attempt < 4; ++attempt) {   // the Cmd+R tap misses about half the time
        if (!restart_vm()) return false;
        // The QMP client resolves the runtime's hashed socket path in its
        // constructor, by asking each candidate socket for its VM name.
        // step_first_boot_setup force-stops the VM before calling here, so
        // a client built before the restart resolves nothing (every socket
        // file is stale) and keeps the nonexistent <vm>\qmp.sock forever:
        // Cmd+R and the Terminal shortcut then silently never reach the
        // guest, while screen_dump -- which builds a fresh client per call
        // -- happily shows the normal Setup Assistant boot as a "UI"
        // (G83 fresh install, 2026-12-26). Build the client only once the
        // restarted QEMU is there to answer query-name.
        // Rebuild until the socket actually answers: right after the start
        // the socket file can exist before QEMU accepts on it, and a client
        // built in that window resolves nothing just like one built while
        // the VM was stopped.
        lsm::core::QmpUnixClient q(vm_dir_ + "\\qmp.sock");
        for (int i = 0; i < 20; ++i) {
            std::string r;
            if (q.execute("{\"execute\":\"query-status\"}", r, 500)) break;
            Sleep(500);
            q = lsm::core::QmpUnixClient(vm_dir_ + "\\qmp.sock");
        }
        auto key_events = [&](bool down, std::initializer_list<const char*> keys) {
            std::string ev;
            for (const char* k : keys)
                ev += std::string(ev.empty() ? "" : ",") + "{\"type\":\"key\",\"data\":{\"down\":" + (down ? "true" : "false") +
                      ",\"key\":{\"type\":\"qcode\",\"data\":\"" + k + "\"}}}";
            std::string r;
            q.execute("{\"execute\":\"input-send-event\",\"arguments\":{\"events\":[" + ev + "]}}", r, 1000);
        };
        // Two entry routes, interleaved (mirrors Linux):
        //  1. Hold Cmd+R in long stretches for OpenCore's action hotkey;
        //     short taps can fall between PollAppleHotKeys samples.
        //  2. The caller temporarily shows the picker with Timeout=0;
        //     detect the picker screen and select the Recovery entry
        //     directly (Right, then Return). Cmd+R alone repeatedly
        //     sails past Recovery into Setup Assistant (Tahoe
        //     2026-12-07 Linux, G83 2026-12-26 Windows), while the
        //     picker shows installer Recovery / macOS / Recovery /
        //     Reset NVRAM and Right+Return reaches Recovery.
        log("boot_into_recovery attempt " + std::to_string(attempt + 1) +
            ": Cmd+R hold + OpenCore picker Recovery selection");
        bool picker_selected = false, picker_seen = false;
        auto release_cmd_r = [&]() {
            std::string r;
            q.execute(lsm::core::build_input_key_event_cmd(
                {{"r", false}, {"meta_l", false}, {"meta_r", false}}), r, 1000);
            Sleep(500);
        };
        auto t0 = std::chrono::steady_clock::now();
        while (std::chrono::steady_clock::now() - t0 < std::chrono::seconds(90)) {
            double cx = 0;
            if (picker_selection_centroid(cx)) {
                picker_seen = true;
                log("OpenCore picker detected (selection centroid x=" + std::to_string(cx) +
                    "); selecting Recovery entry");
                // A missed modifier release makes the picker see
                // Cmd+Right / Cmd+Return and ignore both; release
                // explicitly and stop Cmd+R once the picker is up.
                release_cmd_r();
                // Four entries (installer Recovery, macOS, Recovery,
                // Reset NVRAM): macOS reads 0.47, Recovery 0.50.
                if (cx < 0.49) {
                    for (int tries = 0; tries < 5 && !picker_selected; ++tries) {
                        send_picker_key("picker Right", "right");
                        Sleep(2000);
                        double cx2 = 0;
                        if (picker_selection_centroid(cx2) && cx2 > cx + 0.015) {
                            log("picker selection moved right (centroid x=" + std::to_string(cx2) + ")");
                            picker_selected = true;
                        } else {
                            log("picker selection did not move yet; retrying Right");
                        }
                    }
                } else {
                    picker_selected = true;
                }
                if (picker_selected) {
                    release_cmd_r();
                    send_picker_key("picker Return", "ret");
                    Sleep(5000);
                    break;
                }
            }
            if (picker_seen) { Sleep(2000); continue; }
            key_events(true, {"meta_l", "r"});
            Sleep(2000);
            key_events(false, {"r", "meta_l"});
            Sleep(250);
        }
        key_events(false, {"meta_l"});
        // Recovery takes ~60-100 s. Wait until the screen is lit and has stopped changing (the
        // boot progress bar moves; Recovery's options window sits still), then open Terminal by
        // its shortcut. Nothing is typed until a window has visibly appeared, so keystrokes can
        // never land in Recovery's options window (Enter there would start a restore flow).
        // Shared settled/language judgement (recovery_screen.hpp,
        // parity item 235 audit A1/A7): the Language picker is a
        // settled UI with no menu bar, so checking for it only
        // after the 300 s settle wait (the old code) sat on it for
        // five minutes. It is confirmed inside the loop as soon
        // as it appears, then the main UI settles normally.
        auto signature = [&](uint64_t& sig) {
            std::vector<uint8_t> px; int w = 0, h = 0;
            if (!screen_dump(px, w, h)) return false;
            sig = recovery_ui_signature(px, w, h);
            return true;
        };
        RecoverySettled settled;
        bool opened = false;
        bool picker_stuck = false;
        for (int t = 0; t < 300 && !opened; t += 5) {
            Sleep(5000);
            // Picker still up (Timeout=0, selection never landed): fail
            // this attempt fast instead of waiting out the settle window.
            double pcx = 0;
            if (picker_selection_centroid(pcx)) { picker_stuck = true; break; }
            {
                std::vector<uint8_t> px; int w = 0, h = 0;
                if (screen_dump(px, w, h) &&
                    recovery_language_picker_visible(px, w, h)) {
                    log("Recovery Language picker detected; confirming preselected language");
                    send_picker_key("Recovery Language Return", "ret");
                    settled.reset();
                    Sleep(10000);
                    continue;
                }
            }
            if (terminal_visible()) { opened = true; break; }
            uint64_t sig = 0;
            bool got = signature(sig);
            log("recovery wait " + std::to_string(t) + " s: " + (!got ? "no screen" : sig == 0 ? "not a UI yet" : "UI") +
                ", still " + std::to_string(settled.still));
            if (!got || !settled.feed(sig)) continue;
            for (int tries = 0; tries < 3 && !opened; ++tries) {
                uint64_t before = sig, after = 0;
                q.send_key_qcode("esc");
                Sleep(800);
                if (!q.send_key_combo({"shift", "meta_l", "t"}, 100)) log("couldn't send Recovery Terminal shortcut");
                Sleep(6000);
                signature(after);
                bool term = terminal_visible();
                log(std::string("terminal shortcut: screen ") + (after != before ? "changed" : "unchanged") + ", terminal " + (term ? "seen" : "not seen"));
                if (term) opened = true;
            }
            if (!opened) settled.reset();
        }
        if (picker_stuck) {
            log("OpenCore picker still shown; Recovery entry was not selected, retrying boot attempt");
            continue;
        }
        if (opened) {
            Sleep(3000);   // let Terminal finish opening before typing
            // Only Recovery has the payload stick next to a writable Data volume; normal macOS
            // has no root Terminal here at all, so this can't succeed by accident.
            guest_shell("ls /Volumes/*/lsm-offline-setup.sh >/dev/null");
            if (wait_verdict(this, dump, 60, nullptr) == Verdict::Green) return true;
        }
        log("Recovery Terminal not confirmed (attempt " + std::to_string(attempt + 1) + ")");
    }
    return false;
}

// Setup Assistant came back although offline setup marked it done (seen on Tahoe: Country,
// account and FileVault screens at first boot, then a 20-minute timeout). LSM's key and sudo
// already work at that point, so finish it from inside: the setup markers and MDM-style skip
// keys again, then end Setup Assistant and restart loginwindow, which auto-logs in.
bool Provisioner::skip_setup_assistant_via_ssh() const {
    const std::string key = ssh_private_key_path(root_);
    if (key.empty()) return false;
    const std::string user = guest_user();
    const std::string script =
        "D=/private/var/db; S=$D/ConfigurationProfiles/Settings\n"
        "touch $D/.AppleSetupDone $D/.AppleDiagnosticsSetupDone; chown root:wheel $D/.AppleSetupDone; chmod 644 $D/.AppleSetupDone\n"
        "rm -f $D/.AppleSetupTermsOfService $D/.AppleSetupResume\n"
        "mkdir -p $S; touch $S/.cloudConfigProfileInstalled $S/.cloudConfigRecordNotFound\n"
        "rm -f $S/.cloudConfigHasActivationRecord $S/.cloudConfigRecordFound\n"
        "defaults write /Library/Preferences/com.apple.loginwindow autoLoginUser " + user + "\n"
        "chmod 644 /Library/Preferences/com.apple.loginwindow.plist\n"
        "touch /Users/" + user + "/.skipbuddy; chown " + user + ":staff /Users/" + user + "/.skipbuddy\n"
        "pkill -x 'Setup Assistant'; pkill -x SetupAssistantSpringboard; sleep 2\n"
        "launchctl kickstart -k system/com.apple.loginwindow 2>/dev/null || pkill -x loginwindow\n"
        "exit 0\n";
    const std::string cmd = ssh_tool_command("ssh") + " -i \"" + key + "\"" +
        " -o IdentitiesOnly=yes -o BatchMode=yes -o StrictHostKeyChecking=no -o UserKnownHostsFile=NUL -o LogLevel=ERROR"
        " -o ConnectTimeout=8 -p " + std::to_string(runtime_ssh_port(root_, vm_)) +
        " " + user + "@127.0.0.1 \"printf %s " + guest_command_base64(script) + " | base64 -D | sudo -n /bin/sh\"";
    return run_quiet(cmd, 30000) == 0;
}

bool Provisioner::request_guest_restart() const {
    const std::string key = ssh_private_key_path(root_);
    if (key.empty()) return false;
    const std::string cmd = ssh_tool_command("ssh") + " -i \"" + key + "\"" +
        " -o IdentitiesOnly=yes -o BatchMode=yes -o StrictHostKeyChecking=no -o UserKnownHostsFile=NUL -o LogLevel=ERROR"
        " -o ConnectTimeout=8 -p " + std::to_string(runtime_ssh_port(root_, vm_)) +
        " " + guest_user() + "@127.0.0.1 \"sudo -n /sbin/shutdown -r now\"";
    return run_quiet(cmd, 15000) == 0;
}

bool Provisioner::ssh_ok(uint32_t timeout_ms, bool require_desktop) const {
    const std::string key = ssh_private_key_path(root_);
    if (key.empty()) return false;
    std::string cmd = ssh_tool_command("ssh") + " -i \"" + key + "\"" +
                      " -o IdentitiesOnly=yes -o BatchMode=yes -o StrictHostKeyChecking=no -o UserKnownHostsFile=NUL -o LogLevel=ERROR"
                      " -o ConnectTimeout=8 -p " + std::to_string(runtime_ssh_port(root_, vm_)) +
                      // sshd answers before anyone is signed in: ready means the install
                      // account owns the desktop (auto-login got past any first-run screen)
                      // and sudo needs no password.
                      " " + guest_user() + "@127.0.0.1 \"sudo -n true";
    if (require_desktop) cmd += " && [ \\\"$(stat -f %Su /dev/console)\\\" = " + guest_user() + " ] && "
                               "pgrep -x Finder >/dev/null && ! pgrep -x 'Setup Assistant' >/dev/null && "
                               "! pgrep -x SetupAssistantSpringboard >/dev/null";
    cmd += "\"";
    return run_quiet(cmd, timeout_ms) == 0;
}

bool Provisioner::ssh_signin_status(uint32_t timeout_ms, std::string& summary) const {
    const std::string key = ssh_private_key_path(root_);
    if (key.empty()) return false;
    const std::string cmd = ssh_tool_command("ssh") + " -i \"" + key + "\"" +
        " -o IdentitiesOnly=yes -o BatchMode=yes -o StrictHostKeyChecking=no -o UserKnownHostsFile=NUL -o LogLevel=ERROR"
        " -o ConnectTimeout=8 -p " + std::to_string(runtime_ssh_port(root_, vm_)) +
        " " + guest_user() + "@127.0.0.1 \"sudo -n true && echo console=$(stat -f %Su /dev/console) "
        "finder=$(pgrep -x Finder | wc -l | tr -d ' ') "
        "sa=$(pgrep -x 'Setup Assistant' | wc -l | tr -d ' ') "
        "sb=$(pgrep -x SetupAssistantSpringboard | wc -l | tr -d ' ') "
        "uau=$(pgrep -x UserAccountUpdater | wc -l | tr -d ' ')\"";
    return run_quiet_capture(cmd, timeout_ms, summary) == 0;
}

// Only act on an exactly recognised setup screen, never an arbitrary blue button.
bool Provisioner::click_blue_button(int* clicked_step) {
    std::vector<uint8_t> px; int w = 0, h = 0;
    if (!screen_dump(px, w, h)) return false;
    const auto first = recognize_setup_assistant(px.data(), w, h);
    if (!setup_action_clickable(first.step)) return false;
    Sleep(500);
    if (!screen_dump(px, w, h)) return false;
    const auto second = recognize_setup_assistant(px.data(), w, h);
    if (second.step != first.step || std::abs(second.x - first.x) > 128 || std::abs(second.y - first.y) > 128) return false;
    log("handling a recognised first-sign-in setup screen (step " + std::to_string(static_cast<int>(first.step)) + ")");
    if (clicked_step) *clicked_step = static_cast<int>(first.step);
    return lsm::core::QmpUnixClient(vm_dir_ + "\\qmp.sock").send_mouse_click(first.x, first.y);
}

bool Provisioner::step_first_boot_setup() {
    set(ProvState::FirstBoot, 93, "Setting up macOS for LSM",
        has_fresh_settings_ ? "Creating your account, language and locale"
                            : "Creating the runtime's account");
    if (ssh_ok(30000)) {
        log("first-boot setup: already reachable");
        fresh_settings_.wipe_password();  // account exists; not needed
        return true;
    }
    if (ssh_ok(10000, false)) {
        log("first-boot setup: account and key already work; resuming desktop setup without Recovery");
        fresh_settings_.wipe_password();  // account exists; not needed
        return wait_for_first_sign_in();
    }
    std::string dir, err;
    if (!make_payload(dir, err)) { fail(err); return false; }

    // The payload as a read-only FAT stick, only for this boot.
    // macOS is at the read-only Setup Assistant Country screen, which ignores ACPI shutdown;
    // force-stopping here avoids a 90 s ACPI timeout before Recovery starts.
    reims("stop " + vm_ + " --force");
    if (reims("set " + vm_ + " --extra-args \"" + payload_extra_args(dir) + "\"") != 0) {
        fail("LSM couldn't attach its setup files to Recovery. Save a diagnostic report.");
        return false;
    }
    // Cmd+R alone often misses and boots straight into Setup Assistant;
    // show the OpenCore picker (Timeout=0) so boot_into_recovery can
    // select the Recovery entry directly, as on Linux.
    for (int i = 0; i < 30 && vm_running(); ++i) Sleep(1000);
    RecoveryPicker picker;
    show_recovery_picker(picker);
    bool ok = boot_into_recovery();
    if (ok) {
        set(ProvState::FirstBoot, 95, "Setting up macOS for LSM", "Account, sign-in and remote access");
        auto dump = [this](std::vector<uint8_t>& p, int& w, int& h) {
            if (!screen_dump(p, w, h)) return false;
            if (read_verdict(p, w, h) == Verdict::None) {
                std::error_code ec;
                fs::create_directories(root_ + "\\logs", ec);
                fs::copy_file(root_ + "\\cache\\tmp\\prov_screen.ppm", root_ + "\\logs\\last-account-screen.ppm",
                              fs::copy_options::overwrite_existing, ec);
            }
            return true;
        };
        ok = guest_shell("P=$(dirname \"$(ls /Volumes/*/lsm-offline-setup.sh | head -1)\") && "
                         "{ sh \"$P/lsm-offline-setup.sh\" \"$P\" > /tmp/lsm-offline.log 2>&1 || "
                         "{ tail -n 16 /tmp/lsm-offline.log; sleep 15; false; }; }") &&
             // Audit A14: 300 s was too short for the offline
             // setup on a slow disk (account + agent + ARM64
             // staging); 900 s with elapsed progress, and the
             // verdict wait wakes a slept display itself.
             wait_verdict(this, dump, 900, [this](int t) {
                 if (t % 60 == 0) {
                     std::lock_guard<std::mutex> l(mu_);
                     snap_.detail =
                         "Account, sign-in and remote access; " +
                         std::to_string(t / 60) + " min elapsed.";
                 }
             }) == Verdict::Green;
        if (!ok) err = "macOS couldn't be set up for LSM.";
    } else {
        err = "LSM couldn't start macOS's recovery system to finish the setup.";
    }
    // Shut Recovery down from the inside, so what the script wrote is on the disk (a forced
    // power-off right after it lost the new key and auto-login), then a normal start without
    // the stick (RuntimeHost adds LSM's own options later).
    if (ok) {
        // macOS's sync only queues the writes; give them time, then let QEMU flush its image
        // (stop) and exit cleanly (quit). Killing QEMU loses the qcow2 index entries it still
        // holds in memory, and with them everything the script wrote.
        guest_shell("sync; sync");
        Sleep(10000);
        lsm::core::QmpUnixClient q(vm_dir_ + "\\qmp.sock");
        std::string r;
        q.execute("{\"execute\":\"stop\"}", r, 30000);
        q.execute("{\"execute\":\"quit\"}", r, 30000);
        for (int i = 0; i < 60 && vm_running(); ++i) Sleep(1000);
    }
    reims("stop " + vm_ + " --force");   // only if it's somehow still there
    for (int i = 0; i < 30 && vm_running(); ++i) Sleep(1000);
    restore_recovery_picker(picker);
    // Enable the fast runtime QEMU options immediately before 96% first boot (VNC frame push,
    // 32 MiB qcow2 L2 cache, detect-zeroes, and dedicated input/capture QMP sockets) so apps
    // launch with low latency the instant setup finishes without requiring an extra restart.
    {
        std::string d = vm_dir_;
        for (auto& c : d) if (c == '\\') c = '/';
        reims("set " + vm_ + " --extra-args \"-vnc 127.0.0.1:15,display=gfx -set drive.disk.detect-zeroes=on -set drive.disk.l2-cache-size=32M"
              " -qmp " + qemu_extra_arg("unix:" + qemu_option_path(d) + "/lsm-in.sock,server=on,wait=off") +
              " -qmp " + qemu_extra_arg("unix:" + qemu_option_path(d) + "/lsm-cap.sock,server=on,wait=off") + "\"");
    }
    // Holds the password in clear text: secure-erase the payload and
    // wipe the in-memory copy now that the guest account is created
    // (or the attempt is over; a retry re-enters the settings).
    erase_fresh_install_payload(root_);
    fresh_settings_.wipe_password();
    if (!ok) { fail(err); return false; }

    set(ProvState::FirstBoot, 96, "Starting macOS", "First sign-in");
    // The SSH forward is present only when networking is enabled at the next boot.
    if (reims("set " + vm_ + " --network true") != 0) {
        fail("LSM couldn't enable the macOS runtime's network for first sign-in.");
        return false;
    }
    if (reims("set " + vm_ + " --audio true") != 0) {
        fail("LSM couldn't enable audio for the macOS runtime.");
        return false;
    }
    if (!restart_vm()) { fail("macOS didn't start after setup."); return false; }
    return wait_for_first_sign_in();
}

bool Provisioner::wait_for_first_sign_in() {
    set(ProvState::FirstBoot, 96, "Starting macOS", "Finishing first sign-in");
    // Signed in when LSM's key works (and sudo needs no password). Apple's first-run screen may
    // still want one "Get Started" click; press it when it shows.
    const auto start = std::chrono::steady_clock::now();
    int last_click = 0;
    int last_diag_frame = -30;
    int last_diag_log = -60;
    int last_ssh_probe = -15;
    int last_wake = -60;
    int welcome_since = -1;
    int ssh_stalled_since = -1;
    int last_clicked_step = 0;
    int same_step_clicks = 0;
    int stopped_restarts = 0;
    const bool new_install = !lsm::core::runtime_ready_for_vm(root_, vm_);
    const auto restart_marker = vm_dir_ + "\\lsm-welcome-restart";
    bool restart_attempted = fs::exists(restart_marker);
    int uau_since = -1;
    bool uau_unstuck = false;
    int buddy_since = -1;           // Setup Assistant owns the screen while SSH already works
    int buddy_skips = 0;
    int last_buddy_skip = -600;
    int blocked_since = -1;         // no SSH and the same setup screen for this long
    SetupAssistantStep blocked_step = SetupAssistantStep::Unknown;
    auto unstick_account_updater = [&]() {
        const std::string key = ssh_private_key_path(root_);
        if (key.empty()) return false;
        const std::string cmd = ssh_tool_command("ssh") + " -i \"" + key + "\"" +
            " -o IdentitiesOnly=yes -o BatchMode=yes -o StrictHostKeyChecking=no -o UserKnownHostsFile=NUL -o LogLevel=ERROR"
            " -o ConnectTimeout=8 -p " + std::to_string(runtime_ssh_port(root_, vm_)) +
            " " + guest_user() + "@127.0.0.1 \"V=$(defaults read /System/Library/CoreServices/SystemVersion ProductVersion 2>/dev/null); "
            "B=$(defaults read /System/Library/CoreServices/SystemVersion ProductBuildVersion 2>/dev/null); "
            "if [ -n \\\"$V\\\" ] && [ -n \\\"$B\\\" ]; then "
            "defaults write com.apple.loginwindow BuildVersionStampAsString -string \\\"$B\\\"; "
            "defaults write com.apple.loginwindow SystemVersionStampAsString -string \\\"$V\\\"; "
            "defaults write com.apple.loginwindow lastUpdatedBuildVersion -string \\\"$B\\\"; "
            "defaults write com.apple.loginwindow lastUpdatedSystemVersion -string \\\"$V\\\"; "
            "defaults write com.apple.UserAccountUpdater lastUpdatedBuildVersion -string \\\"$B\\\"; "
            "defaults write com.apple.UserAccountUpdater lastUpdatedSystemVersion -string \\\"$V\\\"; fi; "
            "sudo -n pkill -TERM -x IndexSettings 2>/dev/null; "
            "sudo -n pkill -TERM -x languageassetd 2>/dev/null; sleep 2; "
            "sudo -n pkill -9 -x UserAccountUpdater 2>/dev/null; true\"";
        return run_quiet(cmd, 15000) == 0;
    };
    auto save_signin_screen = [&]() {
        std::vector<uint8_t> snap; int sw = 0, sh = 0;
        if (!screen_dump(snap, sw, sh)) return;
        std::error_code ec;
        fs::create_directories(root_ + "\\logs", ec);
        fs::copy_file(root_ + "\\cache\\tmp\\prov_screen.ppm", root_ + "\\logs\\last-signin-screen.ppm",
                      fs::copy_options::overwrite_existing, ec);
    };
    // Audit A4: 30 minutes base (was 20, which a slow first boot
    // outlasted), extended by 10 minutes per restart this loop
    // performs, capped at +30 -- a restart is progress, not a
    // reason to fail sooner.
    int deadline_s = 30 * 60;
    auto extend_deadline = [&](const char* why) {
        if (deadline_s < 60 * 60) {
            deadline_s += 10 * 60;
            log(std::string("first sign-in deadline extended to ") +
                std::to_string(deadline_s / 60) + " min (" + why + ")");
        }
    };
    for (;;) {
        const auto elapsed = std::chrono::duration_cast<std::chrono::seconds>(std::chrono::steady_clock::now() - start).count();
        if (elapsed >= deadline_s) break;
        if (!vm_running()) {
            Sleep(3000);
            if (!vm_running()) {
                if (++stopped_restarts > 6) {
                    fail("The macOS runtime repeatedly stopped during first sign-in. Save a diagnostic report.");
                    return false;
                }
                log("runtime stopped during first sign-in; starting it again (attempt " + std::to_string(stopped_restarts) + ")");
                extend_deadline("runtime restart");
                reims("start " + vm_);
                welcome_since = -1;
                ssh_stalled_since = -1;
                Sleep(5000);
                continue;
            }
        }
        if (recover_paused_setup_vm()) {
            if (snapshot().state == ProvState::Failed) return false;
            welcome_since = -1;
            ssh_stalled_since = -1;
            Sleep(5000); continue;
        }
        if (ssh_ok(8000)) { log("first-boot setup: runtime reachable after " + std::to_string(elapsed) + " s"); return true; }
        {
            std::lock_guard<std::mutex> l(mu_);
            snap_.detail = "Waiting for the macOS desktop; " + std::to_string(elapsed / 60) + " min elapsed.";
        }
        const int now_s = static_cast<int>(elapsed);
        if (now_s - last_diag_frame >= 30) {
            save_signin_screen();
            last_diag_frame = now_s;
        }
        SetupAssistantStep current_step = SetupAssistantStep::Unknown;
        {
            std::vector<uint8_t> pixels; int w = 0, h = 0;
            if (screen_dump(pixels, w, h)) {
                current_step = recognize_setup_assistant(pixels.data(), w, h).step;
                if (now_s - last_wake >= 60 && screen_fraction_nonblack() <= 0.05) {
                    last_wake = now_s;
                    wake_recovery_screen(vm_dir_);
                }
            }
        }
        if (current_step == SetupAssistantStep::WelcomePending) {
            if (welcome_since < 0) welcome_since = now_s;
        } else {
            welcome_since = -1;
        }
        if (now_s >= 30 && now_s - last_click >= 10) {
            int clicked_step = 0;
            const bool clicked = click_blue_button(&clicked_step);
            last_click = now_s;
            if (clicked) {
                if (clicked_step != last_clicked_step) {
                    last_clicked_step = clicked_step;
                    same_step_clicks = 1;
                    ssh_stalled_since = -1;
                } else {
                    ++same_step_clicks;
                    if (same_step_clicks < 6) ssh_stalled_since = -1;
                }
                welcome_since = -1;
            }
        }
        if (now_s >= 30 && now_s - last_ssh_probe >= 15) {
            last_ssh_probe = now_s;
            std::string status;
            if (ssh_signin_status(8000, status)) {
                // Never treat active first-login account initialization (UserAccountUpdater) as
                // a stall; rebooting mid-initialization forces macOS to redo it from scratch.
                const bool initializing_account = status.find("uau=0") == std::string::npos;
                if (initializing_account) {
                    ssh_stalled_since = -1;
                    if (uau_since < 0) uau_since = now_s;
                    if (!uau_unstuck && now_s - uau_since >= 90) {
                        uau_unstuck = true;
                        log("UserAccountUpdater hung for 90 s during first sign-in; clearing hung updater so Finder can start");
                        unstick_account_updater();
                        uau_since = -1;
                    }
                } else {
                    uau_since = -1;
                    if (ssh_stalled_since < 0) ssh_stalled_since = now_s;
                }
                const bool buddy_running = status.find("console=" + guest_user()) == std::string::npos &&
                    (status.find("sa=0") == std::string::npos || status.find("sb=0") == std::string::npos ||
                     status.find("console=_mbsetupuser") != std::string::npos ||
                     current_step != SetupAssistantStep::Unknown);
                if (!buddy_running) buddy_since = -1;
                else if (buddy_since < 0) buddy_since = now_s;
                if (buddy_running && now_s - buddy_since >= 45 && buddy_skips < 3 && now_s - last_buddy_skip >= 120) {
                    ++buddy_skips;
                    last_buddy_skip = now_s;
                    log("Setup Assistant is running although setup marked it done (" + status +
                        "); finishing it over SSH, attempt " + std::to_string(buddy_skips));
                    skip_setup_assistant_via_ssh();
                    buddy_since = -1;
                    ssh_stalled_since = -1;
                }
                if (now_s - last_diag_log >= 60) {
                    log("first-sign-in waiting (" + std::to_string(now_s) + " s): " + status +
                        " step=" + std::to_string(static_cast<int>(current_step)));
                    last_diag_log = now_s;
                }
            } else {
                ssh_stalled_since = -1;
            }
        }
        if (current_step != SetupAssistantStep::Unknown && current_step == blocked_step) {
            if (blocked_since < 0) blocked_since = now_s;
        } else {
            blocked_step = current_step;
            blocked_since = current_step != SetupAssistantStep::Unknown ? now_s : -1;
        }
        if (new_install && !restart_attempted && blocked_since >= 0 && now_s - blocked_since >= 360 &&
            !ssh_ok(8000, false)) {
            std::ofstream marker(restart_marker, std::ios::binary);
            marker << "one forced restart: setup screen without SSH\n";
            marker.close();
            restart_attempted = true;
            log("setup screen " + std::to_string(static_cast<int>(blocked_step)) +
                " unchanged for 6 minutes without SSH; restarting macOS once");
            extend_deadline("setup-screen restart");
            restart_vm();
            blocked_since = -1;
            welcome_since = -1;
            ssh_stalled_since = -1;
            continue;
        }
        if (new_install && !restart_attempted) {
            const int welcome_elapsed = welcome_since >= 0 ? now_s - welcome_since : 0;
            const int ssh_stalled = ssh_stalled_since >= 0 ? now_s - ssh_stalled_since : 0;
            const bool welcome_due = welcome_restart_due(new_install, restart_attempted, welcome_elapsed);
            if (first_sign_in_restart_due(new_install, restart_attempted, welcome_elapsed, ssh_stalled) &&
                (ssh_stalled >= 180 || ssh_ok(10000, false))) {
                // Offline setup already succeeded (SSH + passwordless sudo work), but macOS is
                // stuck on the final Welcome animation or stalled before Finder/desktop appears.
                // One graceful guest restart resolves this on Tahoe. Persist the marker so this
                // recovery runs at most once per new installation and can never reboot-loop.
                std::ofstream marker(restart_marker, std::ios::binary);
                marker << (welcome_due ? "one graceful final-welcome restart\n" : "one graceful first-sign-in stall restart\n");
                marker.close();
                if (!marker) { fail("LSM couldn't save its setup recovery state. Save a diagnostic report."); return false; }
                restart_attempted = true;
                welcome_since = -1;
                ssh_stalled_since = -1;
                log(welcome_due
                    ? "final Welcome animation stalled for 120 s; requesting one graceful macOS restart"
                    : "SSH reachable for 180 s without desktop progress; requesting one graceful macOS restart");
                extend_deadline("graceful restart");
                const bool accepted = request_guest_restart();
                log(accepted ? "graceful first-sign-in restart accepted" : "first-sign-in restart request ended; waiting to verify the desktop");
                Sleep(10000);
                continue;
            }
        }
        Sleep(5000);
    }
    save_signin_screen();
    fail("macOS started, but LSM couldn't sign in to it.");
    return false;
}

bool Provisioner::repair_first_boot(const std::string& vm, int ssh_port, std::string& err) {
    // Linux contract (parity item 160): a setup already running is
    // refused first, in the Linux provisioner's wording; the
    // Windows SSH-tools prerequisite is kept, evaluated only once
    // this repair holds the running slot, and the slot is released
    // again when the tools are missing.
    if (running_.exchange(true)) { err = setup_repair_gate(true).error; return false; }
    if (!ssh_tools_available()) {
        running_ = false;
        err = ssh_tools_missing_message();
        return false;
    }
    // Repair carries no account settings: never reuse an earlier job's
    // (the recorded account for this VM is resolved from disk instead).
    fresh_settings_.wipe_password();
    has_fresh_settings_ = false;
    fresh_additional_ = false;
    csr_applied_ = false;
    vm_ = vm;
    ssh_port_ = ssh_port;
    vm_dir_ = root_ + "\\runtime\\reims-ctl\\vms\\" + vm;
    { std::lock_guard<std::mutex> l(mu_); snap_ = {}; }
    if (worker_.joinable()) worker_.join();
    setup_crash_restarts_ = 0;
    worker_ = std::thread([this] {
        SetupLock lock(root_, vm_);
        if (step_first_boot_setup()) {
            // The account that just answered is this VM's SSH route
            // from now on (custom account or the fixed one alike).
            const std::string user = guest_user();
            {
                const std::string ssh_log =
                    guest_ssh_config_persist_log(
                        vm_,
                        save_guest_ssh_config(
                            root_, vm_,
                            user + "@127.0.0.1",
                            fresh_install_ssh_key_path(
                                root_),
                            user));
                if (!ssh_log.empty()) log(ssh_log);
            }
            // The main runtime, not yet marked ready (a reset or a just-installed macOS): finish
            // exactly like setup does.
            if (!lsm::core::runtime_ready_for_vm(root_, vm_)) step_finish();
            else set(ProvState::Ready, 100, "macOS is set up for LSM");
        }
        restore_served_target();
        running_ = false;
    });
    return true;
}

// Golden Gate additional-VM finishing (parity item 35): the Windows
// counterpart of the Linux provisioner's finish_goldengate_first_
// boot. The assembly driver (goldengate-install.ps1) has already
// created the user-chosen account offline; this boots the new VM
// once, verifies auto-login to the Finder desktop over SSH (no
// Setup Assistant), finalizes the guest agent from the payload the
// offline setup staged in the guest, syncs apps, records ready
// state, and stops the VM cleanly. Differences from Linux, all
// explicit: no TCC auto-grant attempt (the Recovery grant path is
// not ported; Windows WindowMode uses QMP, so grant_status stays
// "unknown" and is reported as such, never faked), and no hostfwd
// re-adding (the Windows runtime forwards the SSH port itself).
// settings.password must already be wiped by the caller.
bool Provisioner::finish_goldengate_first_boot(
    const std::string& vm_name, const std::string& vm_dir, int ssh_port,
    FreshInstallSettings settings,
    const std::function<void(int, const std::string&, const std::string&)>& progress,
    std::string& error, std::string& grant_status) {
    settings.wipe_password();
    grant_status.clear();
    if (running_.exchange(true)) { error = "macOS setup is already running"; return false; }
    struct RunningGuard { std::atomic<bool>& f; ~RunningGuard() { f = false; } } guard{running_};
    const std::string prev_vm = vm_, prev_dir = vm_dir_;
    const int prev_port = ssh_port_;
    vm_ = vm_name; vm_dir_ = vm_dir;
    if (ssh_port > 0 && ssh_port < 65536) ssh_port_ = ssh_port;
    fresh_settings_ = settings; has_fresh_settings_ = true;
    fresh_additional_ = true; csr_applied_ = false;
    {
        std::lock_guard<std::mutex> lk(mu_);
        snap_.os_kind = "goldengate";
        if (!snap_.started_epoch)
            snap_.started_epoch = snap_.stage_started_epoch =
                static_cast<int64_t>(std::time(nullptr));
    }
    auto report = [&](int pct, const std::string& stage, const std::string& detail) {
        set(pct >= 98 ? ProvState::Finishing : ProvState::FirstBoot, pct, detail);
        if (progress) progress(pct, stage, detail);
    };
    auto restore_context = [&] {
        // The daemon keeps serving the previously selected VM; a
        // finished/failed Golden Gate job must not re-point it.
        vm_ = prev_vm; vm_dir_ = prev_dir; ssh_port_ = prev_port;
        has_fresh_settings_ = false; fresh_additional_ = false;
        fresh_settings_.wipe_password();
    };
    auto fail_with = [&](const std::string& why) {
        error = why;
        FreshInstallState st; st.origin = "fresh"; st.phase = "failed";
        st.settings = fresh_settings_; st.settings.password.clear();
        st.last_error = why; st.os_kind = "goldengate";
        st.screen_recording = grant_status;
        std::string e; save_fresh_install_state(root_, vm_, st, e);
        // Not fail(): that records a Tahoe setup result and erases
        // the payload (already erased by the daemon after assembly).
        {
            std::lock_guard<std::mutex> l(mu_);
            // Linux contract (parity item
            // 191): the Golden Gate failure
            // snapshot is fail()'s -- title,
            // detail, resume_hint, -1/-1.
            const auto f = setup_progress_failure(
                why, snap_.os_kind, snap_.stage,
                snap_.resume_hint);
            snap_.state = ProvState::Failed; snap_.error = f.error;
            snap_.title = f.title; snap_.detail = f.detail;
            snap_.resume_hint = f.resume_hint;
            snap_.percent = -1; snap_.stage_percent = -1;
            snap_.input_locked = false; snap_.qemu_visible = false;
            snap_.resumable = true;
        }
        log("[failed] " + why);
        restore_context();
        return false;
    };
    auto ssh_run = [&](const std::string& remote, std::string& out,
                       DWORD timeout_ms) {
        const std::string key = ssh_private_key_path(root_);
        if (key.empty()) return -1;
        const std::string cmd =
            ssh_tool_command("ssh") + " -i \"" + key + "\"" +
            " -o IdentitiesOnly=yes -o BatchMode=yes -o StrictHostKeyChecking=no -o UserKnownHostsFile=NUL -o LogLevel=ERROR"
            " -o ConnectTimeout=8 -p " +
            std::to_string(runtime_ssh_port(root_, vm_)) +
            " " + guest_user() + "@127.0.0.1 \"" + remote + "\"";
        return run_quiet_capture(cmd, timeout_ms, out);
    };
    report(96, "first-boot", "Starting Golden Gate for first-boot verification");
    // Preflight: the assembly must have left a bootable VM folder.
    // Failing here is fast and explicit instead of a 30-minute wait
    // for a desktop that can never appear.
    if (!fs::exists(vm_dir_ + "\\disk.qcow2") ||
        !fs::exists(vm_dir_ + "\\vm.toml") ||
        !fs::exists(vm_dir_ + "\\opencore.qcow2"))
        return fail_with("Golden Gate assembly did not leave a bootable VM "
                         "folder (disk.qcow2, vm.toml and opencore.qcow2 are "
                         "required); the VM folder was kept.");
    if (!ssh_tools_available())
        return fail_with(ssh_tools_missing_message());
    std::string out;
    reims("set " + vm_ + " --network true --audio true --ssh-port " +
          std::to_string(ssh_port_), &out);
    {
        FreshInstallState st; st.origin = "fresh"; st.phase = "first-boot";
        st.settings = fresh_settings_; st.settings.password.clear();
        st.os_kind = "goldengate";
        std::string e; save_fresh_install_state(root_, vm_, st, e);
    }
    if (!vm_running() && reims("start " + vm_) != 0 && !vm_running())
        return fail_with("Golden Gate didn't start after assembly.");
    report(97, "desktop-check", "Waiting for auto-login to the Finder desktop");
    bool desktop = false;
    for (int t = 0; t < 1800; t += 10) {
        if (ssh_ok(15000, true)) { desktop = true; break; }
        if (!vm_running()) reims("start " + vm_);
        Sleep(10000);
    }
    if (!desktop)
        return fail_with("Golden Gate did not reach the auto-logged-in desktop "
                         "within 30 minutes; the VM folder was kept.");
    report(98, "guest-sync", "Finalizing the guest agent");
    {
        std::string agent_out;
        const int rc = ssh_run(
            "sh ~/.local/share/lsm/guest-agent/install-in-guest-linux.sh",
            agent_out, 300000);
        log("goldengate guest-agent install rc=" + std::to_string(rc) +
            "\n" + agent_out);
        if (agent_out.find("screen_recording_grant=granted") != std::string::npos)
            grant_status = "granted";
        // Agent linkage must be real, not just installed files:
        // identity marker from the installer plus a running agent.
        bool agent = false;
        for (int t = 0; t < 300; t += 10) {
            std::string check;
            const int crc = ssh_run(
                "test -f ~/.local/share/lsm/guest-agent/identity.txt && "
                "pgrep -f lsm-guest-agent >/dev/null && echo agent-ok",
                check, 30000);
            if (crc == 0 && check.find("agent-ok") != std::string::npos) {
                agent = true; break;
            }
            Sleep(10000);
        }
        if (!agent)
            return fail_with("Golden Gate reached the desktop, but the guest "
                             "agent did not start; the VM folder was kept.");
    }
    report(99, "guest-sync", "Syncing macOS apps");
    {
        // Persist GoldenGate's own guest SSH settings so later app
        // sync never falls back to another VM's recorded account.
        {
            const std::string ssh_log =
                guest_ssh_config_persist_log(
                    vm_,
                    save_guest_ssh_config(
                        root_, vm_,
                        fresh_settings_.username +
                            "@127.0.0.1",
                        fresh_install_ssh_key_path(root_),
                        fresh_settings_.username));
            if (!ssh_log.empty()) log(ssh_log);
        }
        AppRegistry registry(app_registry_path(root_, vm_));
        int synced = 0; std::string sync_err;
        if (sync_guest_apps(registry, ssh_port_,
                            fresh_settings_.username + "@127.0.0.1",
                            fresh_install_ssh_key_path(root_), synced, sync_err))
            log("goldengate apps-sync: " + std::to_string(synced) + " apps");
        else
            log("goldengate apps-sync deferred: " + sync_err);
    }
    {
        FreshInstallState st; st.origin = "fresh"; st.phase = "ready";
        st.settings = fresh_settings_; st.settings.password.clear();
        st.os_kind = "goldengate"; st.screen_recording = grant_status;
        std::string e; save_fresh_install_state(root_, vm_, st, e);
    }
    report(100, "done", "Golden Gate desktop, auto-login and guest agent verified");
    // Stop the added VM so it is left stopped like a finished
    // install, ACPI first (guest shutdown hangs on Golden Gate,
    // measured on Linux 2026-12-15). The install is already
    // verified ready, so a stop failure only warns.
    {
        std::string sync_out;
        ssh_run("sync", sync_out, 30000);
        std::string stop_out;
        reims("stop " + vm_, &stop_out);
        for (int t = 0; t < 120 && vm_running(); ++t) Sleep(1000);
        if (vm_running()) {
            log("goldengate ACPI stop timed out; forcing stop");
            reims("stop " + vm_ + " --force", &stop_out);
            for (int t = 0; t < 30 && vm_running(); ++t) Sleep(1000);
        }
        if (vm_running()) {
            log("goldengate VM still running after forced stop; "
                "install remains ready");
            report(100, "done", "Golden Gate is ready; the VM could not be "
                                "stopped and was left running");
        }
    }
    set(ProvState::Ready, 100, "macOS Golden Gate is ready");
    restore_context();
    return true;
}

bool Provisioner::step_finish() {
    set(ProvState::Finishing, 94, "Finishing up");
    reims("eject " + vm_);
    reims("set " + vm_ + " --network true");
    // The install ran with macOS's screen in a window
    // (REIMS_VGPU_WINDOW=1). Keep the window: Desktop mode unparks
    // it, WindowMode parks it off-screen. Turning it off left
    // Desktop mode with no desktop (measured 2026-12-26).
    reims("set " + vm_ + " --env REIMS_VGPU_WINDOW=1");
    // No install-time memory boost to undo: the VM was created at
    // the Linux-recommended size (audit A3) and keeps it.
    if (csr_applied_) {
        TemporaryCsrState cst;
        if (load_temporary_csr_state(root_, vm_, cst) && cst.temporary &&
            (cst.applied_csr != cst.original_csr ||
             cst.applied_boot_args != cst.original_boot_args)) {
            // Temporary csr/boot-args return to their original values
            // before the VM is reported ready, as on Linux: shut macOS
            // down, restore, restart and verify the desktop returns.
            set(ProvState::Finishing, 99, "Restoring OpenCore security settings",
                "Returning csr-active-config and boot-args to their original values");
            const std::string key = ssh_private_key_path(root_);
            if (!key.empty()) {
                const std::string cmd =
                    ssh_tool_command("ssh") + " -i \"" + key + "\"" +
                    " -o IdentitiesOnly=yes -o BatchMode=yes -o StrictHostKeyChecking=no -o UserKnownHostsFile=NUL -o LogLevel=ERROR"
                    " -o ConnectTimeout=8 -p " +
                    std::to_string(runtime_ssh_port(root_, vm_)) +
                    " " + guest_user() + "@127.0.0.1 \"sudo -n shutdown -h now\"";
                run_quiet(cmd, 15000);
            }
            for (int t = 0; t < 120 && vm_running(); ++t) Sleep(1000);
            if (vm_running()) {
                reims("stop " + vm_ + " --force");
                for (int t = 0; t < 30 && vm_running(); ++t) Sleep(1000);
            }
            if (!restore_applied_csr("setup complete", false)) {
                csr_applied_ = false;
                fail("Setup completed but restoring the original csr-active-config failed. The relaxed value is still applied; restore it from VM Settings before trusting this VM.");
                return false;
            }
            csr_applied_ = false;
            if (reims("start " + vm_) != 0) {
                fail("macOS did not restart after restoring the original csr-active-config.");
                return false;
            }
            bool desktop = false;
            for (int t = 0; t < 900; t += 10) {
                if (ssh_ok(8000)) { desktop = true; break; }
                if (!vm_running()) reims("start " + vm_);
                Sleep(10000);
            }
            if (!desktop) {
                fail("macOS did not return to the desktop after restoring the original csr-active-config.");
                return false;
            }
        } else if (load_temporary_csr_state(root_, vm_, cst) &&
                   !cst.temporary) {
            std::string e;
            bool restored = false;
            restore_temporary_csr(root_, vm_, e, restored);
            log("csr options kept by explicit choice");
            csr_applied_ = false;
        } else {
            csr_applied_ = false;
        }
    }
    // Guest agent survival before Ready (parity item 235, audit
    // A5): Ready used to be recorded with no agent check at all,
    // so an install whose agent never started still reported
    // success and WindowMode/app sync failed afterwards with no
    // setup error. Verify identity + a running agent over SSH,
    // finalizing it from the staged payload once if needed; a
    // still-dead agent fails setup (resumable), never Ready.
    set(ProvState::Finishing, 98, "Checking the guest agent");
    {
        auto ssh_run = [&](const std::string& remote, std::string& out,
                           DWORD timeout_ms) {
            const std::string key = ssh_private_key_path(root_);
            if (key.empty()) return -1;
            const std::string cmd =
                ssh_tool_command("ssh") + " -i \"" + key + "\"" +
                " -o IdentitiesOnly=yes -o BatchMode=yes -o StrictHostKeyChecking=no -o UserKnownHostsFile=NUL -o LogLevel=ERROR"
                " -o ConnectTimeout=8 -p " +
                std::to_string(runtime_ssh_port(root_, vm_)) +
                " " + guest_user() + "@127.0.0.1 \"" + remote + "\"";
            return run_quiet_capture(cmd, timeout_ms, out);
        };
        auto agent_alive = [&]() {
            std::string check;
            const int rc = ssh_run(
                "test -f ~/.local/share/lsm/guest-agent/identity.txt && "
                "pgrep -f lsm-guest-agent >/dev/null && echo agent-ok",
                check, 30000);
            return rc == 0 &&
                   check.find("agent-ok") != std::string::npos;
        };
        bool agent = false;
        for (int t = 0; t < 120 && !agent; t += 10) {
            agent = agent_alive();
            if (!agent) Sleep(10000);
        }
        if (!agent) {
            std::string install_out;
            const int rc = ssh_run(
                "sh ~/.local/share/lsm/guest-agent/install-in-guest-linux.sh",
                install_out, 300000);
            log("guest-agent finalize rc=" + std::to_string(rc) +
                "\n" + install_out);
            for (int t = 0; t < 120 && !agent; t += 10) {
                agent = agent_alive();
                if (!agent) Sleep(10000);
            }
        }
        if (!agent) {
            fail("macOS is installed, but the LSM guest agent did not start. Save a diagnostic report, then retry setup to resume.");
            return false;
        }
        log("guest agent verified running");
    }
    // Sync the guest app library before recording Ready (audit
    // A5): mark_runtime_ready/record used to run first, so the
    // Manager could show a ready VM whose Mac apps list was still
    // the six seeded apps. Deferred on failure, never fatal.
    set(ProvState::Finishing, 99, "Syncing macOS apps");
    {
        AppRegistry registry(app_registry_path(root_, vm_));
        int synced = 0; std::string sync_err;
        const std::string user = guest_user();
        if (sync_guest_apps(registry, runtime_ssh_port(root_, vm_),
                            user + "@127.0.0.1",
                            fresh_install_ssh_key_path(root_), synced, sync_err))
            log("apps-sync: " + std::to_string(synced) + " apps");
        else
            log("apps-sync deferred: " + sync_err);
    }
    // Any VM name counts: recording readiness only for lsm-default
    // left roots whose VM is named e.g. "Tahoe" stuck in the setup
    // wizard. mark_runtime_ready also selects this VM when it is the
    // only usable one and no valid selection exists.
    // Parity item 256: a ready record that did not persist
    // logs naming the VM instead of being discarded.
    { const std::string ready_log =
          lsm::runtime::runtime_ready_persist_log(
              vm_, lsm::core::mark_runtime_ready(root_, vm_));
      if (!ready_log.empty()) log(ready_log); }
    clear_installing_marker();
    // Record the chosen account (guest-ssh-<vm>.conf + ready state)
    // before reporting ready, so the first streamer connection
    // already resolves the right user.
    record_setup_result(true);
    set(ProvState::Ready, 100, "macOS is ready");
    return true;
}

// ---------------------------------------------------------------- driver

bool Provisioner::start_setup(bool license_accepted, bool has_settings,
                              FreshInstallSettings settings, CsrOptions csr,
                              bool additional, std::string& err) {
    if (!license_accepted) {
        settings.wipe_password();
        err = "Apple's license must be accepted before macOS can be installed.";
        return false;
    }
    if (has_settings && !validate_fresh_install_settings(settings, err)) {
        settings.wipe_password();
        return false;
    }
    if (has_settings) {
        // Linux contract (parity item 186): an existing disk
        // that is not a fresh install (an imported disk) is
        // refused unmodified, and a fresh install already
        // ready answers ready, both before the busy refusal
        // and before the state is rewritten to "fresh"
        // below. An additional-VM install reaches here only
        // with no disk.qcow2 (its existing-VM gate), so the
        // gate proceeds there; the legacy fixed-account
        // begin carries no settings and keeps its own path.
        FreshInstallState state;
        const bool have =
            load_fresh_install_state(root_, vm_, state);
        const auto disk_gate = setup_begin_disk_gate(
            fs::exists(vm_dir_ + "\\disk.qcow2"),
            fs::exists(vm_dir_ + "\\opencore.qcow2"),
            have, state.origin, state.phase);
        if (disk_gate.already_ready) {
            settings.wipe_password();
            set(ProvState::Ready, 100, "macOS is ready");
            return true;
        }
        if (!disk_gate.proceed) {
            settings.wipe_password();
            err = disk_gate.error;
            return false;
        }
    }
    if (running_.exchange(true)) {
        settings.wipe_password();
        // Linux contract (parity item 159): the setup-busy
        // wording is the Linux provisioner's, through the
        // shared gate.
        err = setup_begin_gate(true, false).error;
        return false;
    }
    // Only now take ownership: a refused start must not clobber the
    // running job's settings or retain this password.
    fresh_settings_ = std::move(settings);
    csr_options_ = csr;
    csr_applied_ = false;
    has_fresh_settings_ = has_settings;
    fresh_additional_ = additional;
    if (has_settings) {
        // Non-secret fields only; the password stays in memory until
        // the offline payload is written, then it is wiped.
        FreshInstallState state;
        state.origin = "fresh";
        state.phase = "prepared";
        state.settings = fresh_settings_;
        state.settings.password.clear();
        state.os_kind = "tahoe";
        std::string state_err;
        save_fresh_install_state(root_, vm_, state, state_err);
    }
    fs::create_directories(root_ + "\\runtime\\config");
    SYSTEMTIME st; GetLocalTime(&st);
    char ts[40]; snprintf(ts, sizeof(ts), "%04d-%02d-%02dT%02d:%02d:%02d", st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond);
    std::ofstream(root_ + "\\runtime\\config\\license-acceptance.json")
        << "{\"license\":\"Apple macOS Software License Agreement\",\"accepted\":true,\"accepted_at\":\"" << ts
        << "\",\"accepted_via\":\"Install in LSM setup, with the license notice and link shown above it\"}\n";
    {
        std::lock_guard<std::mutex> l(mu_);
        snap_ = {};
        snap_.os_kind = "tahoe";
        snap_.started_epoch = static_cast<int64_t>(std::time(nullptr));
        snap_.stage_started_epoch = snap_.started_epoch;
    }
    if (worker_.joinable()) worker_.join();
    worker_ = std::thread([this, additional] {
        SetupLock lock(root_, vm_);
        run();
        if (additional) restore_served_target();
        running_ = false;
    });
    return true;
}

bool Provisioner::begin(bool license_accepted, std::string& err) {
    return begin(license_accepted, CsrOptions{}, err);
}

bool Provisioner::begin(bool license_accepted, CsrOptions csr,
                        std::string& err) {
    // No account fields: the historical fixed-account setup. A VM
    // whose fresh install chose an account must re-enter it (the
    // password is not stored), exactly as on Linux; never silently
    // fall back to the fixed account for such a VM.
    FreshInstallState state;
    std::error_code ec;
    if (fs::exists(fresh_install_state_path(root_, vm_), ec) &&
        load_fresh_install_state(root_, vm_, state) &&
        state.origin == "fresh" && state.phase != "ready" &&
        !state.settings.username.empty()) {
        err = "Re-enter your macOS account and locale settings to resume "
              "setup; the password is not stored.";
        return false;
    }
    return start_setup(license_accepted, false, FreshInstallSettings{},
                       csr, false, err);
}

bool Provisioner::begin(bool license_accepted, FreshInstallSettings settings,
                        std::string& err) {
    return begin(license_accepted, std::move(settings), CsrOptions{}, err);
}
bool Provisioner::begin(bool license_accepted, FreshInstallSettings settings,
                        CsrOptions csr, std::string& err) {
    return start_setup(license_accepted, true, std::move(settings), csr,
                       false, err);
}
bool Provisioner::begin_additional(const std::string& vm_name, bool license_accepted,
                                   FreshInstallSettings settings, CsrOptions csr,
                                   int ssh_port, std::string& err) {
    // Account fields are optional only for the legacy fixed-account
    // install; when present they are validated and applied like Linux.
    const bool has_settings = !settings.username.empty() || !settings.password.empty();
    auto refuse = [&settings](const std::string& why, std::string& out) {
        settings.wipe_password();
        out = why;
        return false;
    };
    // Linux contract (parity item 160): a setup already running is
    // refused before the license, the account validation, the VM
    // name and the existing-VM check, in the Linux provisioner's
    // wording through the shared gate.
    if (busy()) return refuse(setup_begin_gate(true, false).error, err);
    bool safe = !vm_name.empty() && vm_name.size() <= 63 &&
                vm_name != "." && vm_name != "..";
    for (char c : vm_name)
        if (!(std::isalnum(static_cast<unsigned char>(c)) || c == '-' || c == '_' || c == '.'))
            safe = false;
    // Linux contract (parity items 161/162): the VM name and the
    // existing-VM check (vm.toml or disk.qcow2) refuse before the
    // unaccepted license and the account validation, in that
    // order, through the shared gate. The stricter Windows
    // charset/length name rule above is kept, not loosened.
    const std::string vm_dir = root_ + "\\runtime\\reims-ctl\\vms\\" + vm_name;
    std::string settings_error;
    if (has_settings)
        validate_fresh_install_settings(settings, settings_error);
    const auto begin_gate = additional_vm_begin_gate(
        vm_name, safe, fs::exists(vm_dir + "\\vm.toml"),
        fs::exists(vm_dir + "\\disk.qcow2"), license_accepted,
        settings_error);
    if (!begin_gate.proceed) return refuse(begin_gate.error, err);
    const std::string prev_vm = vm_, prev_dir = vm_dir_;
    const int prev_port = ssh_port_;
    vm_ = vm_name;
    ssh_port_ = ssh_port > 0 ? ssh_port : 2222;
    vm_dir_ = vm_dir;
    if (!start_setup(license_accepted, has_settings, std::move(settings), csr,
                     true, err)) {
        vm_ = prev_vm;
        ssh_port_ = prev_port;
        vm_dir_ = prev_dir;
        return false;
    }
    return true;
}

void Provisioner::run() {
    setup_crash_restarts_ = 0;
    set(ProvState::Preparing, 1, "Checking this PC");
    if (!ssh_tools_available()) { fail(ssh_tools_missing_message()); return; }
    {
        // Required-asset preflight (audit A2/A5): fail by name
        // before the macOS download, not at Stage 4/10.
        const auto preflight = plan();
        if (!preflight.assets_error.empty()) {
            fail(preflight.assets_error);
            return;
        }
    }
    {
        // Parity with Linux: a root whose runtime assets stayed behind
        // (e.g. an isolated root copied without cache/cargo/bin) is
        // repaired from another complete WSM root on this PC before
        // setup gives up. The error names what is missing and where.
        RuntimeAssetsStatus assets;
        std::string asset_err;
        if (!ensure_reims_runtime_assets(
                root_, "",
                [this](const std::string& line) { log(line); },
                assets, asset_err)) {
            fail(asset_err);
            return;
        }
        if (!assets.source_root.empty()) log(assets.detail);
    }
    const auto whpx = lsm::core::probe_whpx(true);
    if (!whpx.hypervisor_present || !whpx.partition_create_verified) {
        log("WHPX preflight failed: " + whpx.error_detail);
        fail("Windows Hypervisor Platform is not available. Turn it on in Windows Features and restart Windows. If the problem remains, check that hardware virtualization is enabled in BIOS/UEFI and the Windows hypervisor can start.");
        return;
    }
    // Parity item 230: stop at preflight, before the macOS
    // download, when no GPU meets the Vulkan 1.3 floor. The old
    // preflight never looked, so a Vulkan 1.1 driver downloaded
    // ~18 GB and only failed when the installer QEMU refused the
    // device. A VM already running is already displaying on
    // this GPU, so a resume of it is not gated (as with the
    // memory check below).
    if (!vm_running()) {
        const auto gpu = lsm::core::probe_primary_gpu();
        if (!lsm::core::gpu_vulkan_ready(gpu)) {
            log("Vulkan preflight failed: " +
                lsm::core::vulkan_requirement_message(gpu));
            fail(lsm::core::vulkan_requirement_message(gpu) +
                 " Setup stopped before downloading or starting macOS; "
                 "any downloaded installer files are kept.");
            return;
        }
    }
    MEMORYSTATUSEX memory{}; memory.dwLength = sizeof(memory);
    if (!vm_running() && GlobalMemoryStatusEx(&memory)) {
        const auto required = setup_memory_mib(memory.ullTotalPhys / (1024 * 1024), read_all(vm_dir_ + "\\vm.toml"));
        if (!setup_commit_available(memory.ullAvailPageFile, required)) {
            fail("Windows does not have enough available committed memory to start macOS (" +
                 std::to_string(required) + " MiB needed, plus overhead). Close other apps or enable a system-managed Windows paging file, then try again. Downloaded installer files are kept.");
            return;
        }
    }
    if (!lsm::core::runtime_ready_for_vm(root_, vm_)) {
        // What is still to be written: the rest of the download, and the disk's growth to its
        // install-time peak. A resumed setup needs only what is left.
        const auto storage = plan();
        // Resumable-based (audit A10): plan() already subtracts
        // the partial download and the allocated disk.
        const uint64_t still = storage.disk_needed_bytes;
        if (storage.free_bytes != 0 && storage.free_bytes < still) {
            char need[32], got[32];
            snprintf(need, sizeof(need), "%.1f", static_cast<double>(still) / 1e9);
            snprintf(got, sizeof(got), "%.1f", static_cast<double>(storage.free_bytes) / 1e9);
            fail("Not enough free space on " + storage.drive + ": setup needs about " + need + " GB more, and " + got +
                 " GB is free. Free some space or choose another drive. Afterwards the runtime uses about 20 GB.");
            return;
        }
    }
    if (!step_create_runtime()) return;
    // OpenCore csr/boot-args options chosen in the Manager, applied
    // to this VM's OpenCore before the installer boots, as on Linux.
    // A default temporary "sip" choice (or no csr fields) does not
    // touch the ESP, preserving the historical Windows behaviour; a
    // permanent "sip" choice does apply (parity item 192); temporary
    // choices are restored after setup (or on failure), keeping a
    // relaxed value requires the explicit csr_temporary=false.
    if (csr_options_non_default(csr_options_)) {
        const std::string oc = vm_dir_ + "\\opencore.qcow2";
        if (fs::exists(oc)) {
            if (vm_running()) {
                reims("stop " + vm_ + " --force");
                for (int i = 0; i < 30 && vm_running(); ++i) Sleep(1000);
            }
            TemporaryCsrState cst;
            std::string cerr;
            // Mark before applying: a half-applied change still has
            // persisted state, and fail() must restore it (Linux
            // finish_fail does the same).
            csr_applied_ = true;
            if (!apply_temporary_csr(root_, vm_, oc, csr_options_, cst,
                                     cerr)) {
                fail(csr_apply_error(cerr));
                return;
            }
            log("csr options applied: profile=" + csr_options_.profile +
                (csr_options_.temporary
                     ? " (temporary; restored after setup)"
                     : " (kept by explicit choice)"));
        }
    }
    if (!fs::exists(vm_dir_ + "\\lsm-installing") &&
        !lsm::core::runtime_ready_for_vm(root_, vm_) &&
        legacy_install_needs_resume(read_all(root_ + "\\logs\\provision.log"))) {
        std::ofstream marker(vm_dir_ + "\\lsm-installing", std::ios::binary);
        marker << "resuming installer launched by an older LSM build\n"; marker.close();
        if (!marker) { fail("LSM couldn't save the existing installation's recovery state."); return; }
        log("retry: recovered an older installation checkpoint; preserving the existing disk instead of opening Recovery again");
    }
    if (fs::exists(vm_dir_ + "\\lsm-installing") && !vm_running()) {
        log("retry: continuing the installation already launched on the existing disk");
        apply_install_io_profile();
        if (reims("start " + vm_) != 0) { fail("The existing macOS installation couldn't be resumed. Save a diagnostic report."); return; }
    }
    if (vm_running() && ssh_ok(10000, false)) {
        log("retry: existing macOS account is reachable; continuing first sign-in without reinstalling");
        if (wait_for_first_sign_in()) step_finish();
        return;
    }
    // A retry may find an already installed OS waiting at its initial setup screen. Never
    // run disk preparation again in that case; proceed using the existing installed disk.
    std::vector<uint8_t> initial; int iw = 0, ih = 0;
    if (vm_running() && screen_dump(initial, iw, ih)) {
        const auto screen = recognize_setup_assistant(initial.data(), iw, ih).step;
        if (screen != SetupAssistantStep::Unknown) {
            log("retry: installed macOS setup detected; preserving disk and continuing first sign-in");
            if (step_first_boot_setup()) step_finish();
            return;
        }
    }
    if (fs::exists(vm_dir_ + "\\lsm-installing")) {
        set(ProvState::Installing, 58, "Continuing macOS installation", "Using the installation already on this disk");
    } else {
        bool already_at_setup = false;
        if (!step_boot_recovery(&already_at_setup)) return;
        if (already_at_setup) {
            if (step_first_boot_setup()) step_finish();
            return;
        }
        if (!step_install()) return;
    }
    if (!step_wait_first_boot()) return;
    if (!step_first_boot_setup()) return;
    step_finish();
}

} // namespace lsm::runtime
