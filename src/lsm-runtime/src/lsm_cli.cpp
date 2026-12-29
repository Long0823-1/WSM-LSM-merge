#include <winsock2.h>
#include <ws2tcpip.h>
#include "lsm/host_probe.hpp"
#include "lsm/internal_save_answers.hpp"
#include "lsm/vm_manager.hpp"
#include "lsm/qmp_unix.hpp"
#include "lsm/compositor.hpp"
#include "lsm/services.hpp"
#include "lsm/app_registry.hpp"
#include "lsm/app_icon_cache.hpp"
#include "lsm/app_icon_convert.hpp"
#include "lsm/shell_integration.hpp"
#include "lsm/paths.hpp"
#include "lsm/smbios.hpp"
#include "lsm/smbios_apply_answers.hpp"
#include "lsm/disk_import.hpp"
#include "lsm/disk_resize_cli.hpp"
#include "lsm/vm_catalog_cli.hpp"
#include "lsm/vm_import.hpp"
#include "lsm/vm_sip_cli.hpp"
#include "lsm/setup_options.hpp"
#include "lsm/fresh_install.hpp"
#include "lsm/shared_folder_cleanup.hpp"
#include "lsm/vm_delete_cleanup.hpp"
#include "lsm/vm_delete_state_cleanup.hpp"
#include "lsm/runtime_ready.hpp"
#include "lsm/share_cli.hpp"
#include "lsm/shared_folders_linux.hpp"
#include "lsm/usb_cli.hpp"
#include "lsm/btm_profile.hpp"
#include "lsm/guest_agent_install.hpp"
#include "lsm/guest_script_windows.hpp"
#include "lsm/guest_session_policy.hpp"
#include "lsm/setup_progress_cli.hpp"
#include "lsm/cli_result_lines.hpp"
#include "lsm/setup_repair_contract.hpp"
#include "lsm/reims_registry.hpp"
#include "lsm/guest_app_sync.hpp"
#include "lsm/import_agent_iso_cli.hpp"
#include "lsm/manager_cli_answers.hpp"
#include "lsm/shell_association_target.hpp"
#include "lsm/picker_autoboot.hpp"
#include "lsm/qmp_type_cli.hpp"
#include "lsm/qmp_reset_hold_cli.hpp"
#include "lsm/reims_ctl_lookup.hpp"
#include "lsm/windows_cli_exit.hpp"
#include "lsm/compositor_verify_answers.hpp"
#include "lsm/windows_cli_args.hpp"
#include "lsm/cli_usage_answers.hpp"
#include "lsm/cli_daemon_autostart.hpp"
#include "lsm/cli_console_codepage.hpp"
#include "lsm/cli_opt_scan.hpp"
#include "lsm/served_vm.hpp"
#include "lsm/version.hpp"
#include <cstdint>
#include <cstdio>
#include <cstdlib>

#include <windows.h>
#include <io.h>
#include <algorithm>
#include <tlhelp32.h>
#include <shlobj.h>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>
#include <vector>

static void print_usage() {
    std::cout << "WSM \u2014 Windows Subsystem for macOS (CLI " << lsm::kLsmVersion << ")\n"
              << "Usage:\n"
              << "  lsm doctor              Probe WHPX, Vulkan/GPU, storage, and host readiness\n"
              << "  lsm vm-cmd              Print the configured QEMU WHPX + WSM graphics command\n"
              << "  lsm inspect <path>      Inspect a macOS .app bundle or Mach-O binary\n"
              << "  lsm apps                List registered macOS applications\n"
              << "  lsm apps-sync           Discover guest macOS apps over SSH (no shortcuts are created)\n"
              << "  lsm app-shortcut <bundle-id>  Create that one app's shortcut on the Windows desktop\n"
              << "  lsm import <path>       Import a macOS .app/.dmg/.pkg (no shortcut created)\n"
              << "  lsm open <path>         Handle double-clicked .dmg/.pkg/.app from Windows Explorer\n"
              << "  lsm launch <bundle_id>  Auto-start WSM runtime and launch a registered macOS app\n"
              << "  lsm register-shell      Register .dmg, .pkg, .app double-click handlers in Windows\n"
              << "  lsm desktop-shortcut    Create/update the WSM Manager shortcut on the Windows desktop\n"
              << "  lsm bench               Measure real DirectComposition full-frame & dirty-rect latency\n"
              << "  lsm compositor-verify   Verify hardware DirectComposition rootless surface\n"
              << "  lsm audio-verify        Verify WASAPI low-latency audio endpoint\n"
              << "  lsm smbios models|generate|show|set|apply|esp-show|esp-apply|esp-restore ...\n"
              << "                          SMBIOS identity editing (same options as Linux)\n"
              << "  lsm disk inspect|import|resize <image> ...\n"
              << "                          Disk-image inspect/import/resize (bundled runtime qemu-img, PATH fallback)\n"
              << "  lsm vm inspect <vm-folder-or-wsm-root>  List WSM VMs that can be imported\n"
              << "  lsm vm import <vm-folder-or-wsm-root> [--source-vm NAME] [--name NAME]\n"
              << "                          [--cpus N] [--memory-mib N] [--display-mode window|desktop] [--no-agent-iso]\n"
              << "                          Copy a complete WSM VM (disk/OpenCore/firmware/settings); source is never modified\n"
              << "  lsm vm export <name> <dest-folder> [--no-runtime]  Export a stopped VM (disk copied as-is)\n"
              << "  lsm vm delete <name> --confirm <name> [--stop]  Permanently delete a VM folder (cannot be undone)\n"
              << "  lsm vm catalog          List installable macOS versions with support levels\n"
              << "  lsm vm install --os tahoe|goldengate [--name NAME] [--accept-license]\n"
              << "                          [--username USER] [--display-name NAME] [--language ja-JP]\n"
              << "                          [--region JP] [--keyboard ID] [--timezone Asia/Tokyo]\n"
              << "                          Install an additional Tahoe/Golden Gate VM via the daemon;\n"
              << "                          account password is prompted on the terminal\n"
              << "  lsm vm sip show <name>  Show SIP csr-active-config/boot-args and pending state\n"
              << "  lsm vm sip apply <name> --profile sip|minimal|oclp|custom [--custom 0xFFF]\n"
              << "                          [--temporary|--permanent] [--boot-args TEXT --confirm-boot-args] [--queue]\n"
              << "                          Adjust SIP after install; backup kept, applies at next start\n"
              << "  lsm vm sip restore <name> [--queue]  Restore the original SIP setting (backup kept)\n"
              << "  lsm agent-iso build|mount|unmount|status\n"
              << "                          Guest-agent ISO, Windows native (docs/WINDOWS.md)\n"
              << "  lsm display-mode [window|desktop]  WindowMode rootless app windows or full macOS desktop\n"
              << "  lsm display-scale [auto|0.5-3]  Rootless display scale (auto = Windows display scaling)\n"
              << "  lsm display-backend [auto|x11|wayland]  Rootless window backend (auto = DirectComposition; x11/wayland are Linux-only)\n"
              << "  lsm setup [--accept-license] [--username USER] [--display-name NAME]\n"
              << "            [--language ja-JP] [--region JP] [--keyboard ID] [--timezone Asia/Tokyo]\n"
              << "                          Start fresh macOS setup via the daemon;\n"
              << "                          account password is prompted on the terminal\n"
              << "  lsm setup-progress [--watch]  Show setup/import progress\n"
              << "  lsm manager [--setup]  Open the WSM Manager\n"
              << "  lsm daemon [args...]  Run lsmd in the foreground\n"
              << "  lsm runtime [args...]  Pass through to reims-ctl (default: doctor)\n"
              << "  lsm share list|add <folder> [--read-only]|remove <id> [--vm NAME]\n"
              << "                          Shared folders (served by the daemon at ~/Linux in macOS)\n"
              << "  lsm usb list            List host USB devices the daemon can pass through\n"
              << "  lsm usb attach <key|vvvv:pppp|bus:address>  Give that USB device to macOS (remembered; reconnects on VM start/replug)\n"
              << "  lsm usb detach <key|vvvv:pppp|bus:address>  Return that USB device to Windows and forget the selection\n"
              << "  lsm guest-agent install  Copy + register the macOS guest agent over SSH (WSM_GUEST_SSH_TARGET; interactive sudo in guest); without an SSH target, stage the agent ISO\n"
              << "  lsm guest-agent offline-repair [--user USER]  Recovery repair via the daemon (no macOS password)\n"
              << "  lsm guest-agent btm-profile [path]  Write a notifications-only profile that suppresses BTM advisories (manual install in macOS, admin password; never staged automatically)\n"
              << "  lsm guest-session status|script  Show auto-login/keep-awake script and SSH route (host only)\n"
              << "  lsm guest-session install-script  Copy the session-policy script into macOS over SSH\n"
              << "  lsm guest-session enable [--user USER] [--replace-existing]  Interactive in macOS; password never leaves the guest prompt\n"
              << "  lsm guest-session disable [--user USER]  Restore settings captured before enable\n"
              << "  lsm guest-session verify [--user USER]  Check a logged-in Finder session over SSH\n"
              << "  lsm qmp-status          Query QMP status\n"
              << "  lsm qmp <json>...       Send raw QMP commands\n"
              << "  lsm qmp-type <text>     Type ASCII text through QMP\n"
              << "  lsm help | --version\n";
}

// --- Linux-era parity commands (mirror lsm_cli_linux.cpp) -------------------
// smbios/disk/vm run natively: smbios.cpp, disk_import.cpp and
// vm_import.cpp are compiled
// into the Windows lsm-appman library. agent-iso runs Windows-native:
// scripts/agent-iso.ps1 (PowerShell + IMAPI2FS, no WSL2) is the primary
// path. The Linux POSIX script under WSL2 remains only as a fallback for
// installs that predate the .ps1; new installs never need WSL2 for this.
// Guest-side scripts inside the ISO stay sh: they run inside macOS.
// Parity item 145: scan for options/flags only after the
// command's positional arguments, at the same start index
// Linux uses (shared lsm/cli_opt_scan.hpp), so a positional
// spelled like a flag (an image named `--dest`, a resize
// image named `--allow-shrink`) is never read as that
// option or flag.
static std::string cli_opt(int argc, char** argv, int first,
                           const char* name) {
    return lsm::runtime::cli_opt_from(argc, argv, first, name);
}
static bool cli_flag(int argc, char** argv, int first,
                     const char* name) {
    return lsm::runtime::cli_flag_from(argc, argv, first, name);
}
// Fresh-install account options, same names/strings as the Linux CLI:
// the password is prompted on the terminal (echo off), never accepted
// as an argument, and wiped from this process once the daemon body is
// built (the daemon wipes its copy after the offline payload is used).
static std::string cli_json_esc(const std::string& s) {
    std::string o;
    for (unsigned char c : s) {
        if (c == '"' || c == '\\') { o += '\\'; o += static_cast<char>(c); }
        else if (c == '\n') o += "\\n";
        else if (c == '\r') o += "\\r";
        else if (c == '\t') o += "\\t";
        else if (c < 0x20) { char b[8]; snprintf(b, sizeof(b), "\\u%04x", c); o += b; }
        else o += static_cast<char>(c);
    }
    return o;
}
static bool cli_prompt_password(const char* label, std::string& out) {
    HANDLE in = GetStdHandle(STD_INPUT_HANDLE);
    DWORD mode = 0;
    if (in == INVALID_HANDLE_VALUE || !GetConsoleMode(in, &mode)) {
        std::cerr << "Error: password must be entered on a terminal; it is never accepted as an argument.\n";
        return false;
    }
    std::cerr << label;
    SetConsoleMode(in, mode & ~ENABLE_ECHO_INPUT);
    const bool ok = static_cast<bool>(std::getline(std::cin, out));
    SetConsoleMode(in, mode);
    std::cerr << "\n";
    while (!out.empty() && (out.back() == '\r' || out.back() == '\n')) out.pop_back();
    return ok;
}
// Prompt + confirm + validate; 0 on success, else the exit code.
static int cli_finish_account_settings(lsm::runtime::FreshInstallSettings& settings) {
    if (settings.display_name.empty()) settings.display_name = settings.username;
    std::string pw, pw2;
    auto wipe = [](std::string& s) {
        std::fill(s.begin(), s.end(), '\0');
        s.clear(); s.shrink_to_fit();
    };
    if (!cli_prompt_password("macOS account password: ", pw)) return 1;
    if (!cli_prompt_password("Confirm password: ", pw2)) { wipe(pw); return 1; }
    if (pw != pw2) {
        std::cerr << "Error: passwords do not match.\n";
        wipe(pw); wipe(pw2);
        return 2;
    }
    settings.password = pw;
    wipe(pw); wipe(pw2);
    std::string err;
    if (!lsm::runtime::validate_fresh_install_settings(settings, err)) {
        settings.wipe_password();
        std::cerr << "Error: " << err << "\n";
        return 2;
    }
    return 0;
}
static std::string cli_account_json_fields(
    const lsm::runtime::FreshInstallSettings& settings) {
    return ",\"username\":\"" + cli_json_esc(settings.username) +
           "\",\"display_name\":\"" + cli_json_esc(settings.display_name) +
           "\",\"password\":\"" + cli_json_esc(settings.password) +
           "\",\"language\":\"" + cli_json_esc(settings.language) +
           "\",\"region\":\"" + cli_json_esc(settings.region) +
           "\",\"keyboard\":\"" + cli_json_esc(settings.keyboard) +
           "\",\"timezone\":\"" + cli_json_esc(settings.timezone) + "\"";
}
static int run_smbios_cli(int argc, char** argv) {
    using namespace lsm::runtime;
    std::string sub = argc >= 3 ? argv[2] : "";
    if (sub == "models") {
        for (auto& m : smbios_models()) std::cout << m.product << "\t" << m.description << "\n";
        return 0;
    }
    auto generate = [&](SmbiosIdentity& id, std::string& err) {
        std::string model = cli_opt(argc, argv, 3, "--model");
        if (model.empty()) model = "iMac20,1";
        std::string seed_s = cli_opt(argc, argv, 3, "--seed");
        uint64_t seed = 0;
        if (!seed_s.empty()) {
            char* end = nullptr;
            seed = std::strtoull(seed_s.c_str(), &end, 10);
            if (!end || *end) { err = "--seed must be a number"; return false; }
        }
        return smbios_generate(model, seed, id, err);
    };
    auto overrides = [&](SmbiosIdentity& id) {
        // Parity item 169: generate
        // ignores override flags, as
        // on Linux.
        if (!smbios_cli_accepts_overrides(sub)) return;
        auto over = [&](const char* name, std::string& dst) {
            std::string v = cli_opt(argc, argv, 3, name);
            if (!v.empty()) dst = v;
        };
        over("--product", id.system_product_name);
        over("--serial", id.system_serial_number);
        over("--mlb", id.mlb);
        over("--uuid", id.system_uuid);
        over("--rom", id.rom);
        over("--board-product", id.board_product);
    };
    std::string err;
    if (sub == "generate") {
        SmbiosIdentity id;
        if (!generate(id, err)) { std::cerr << "Error: " << err << "\n"; return 1; }
        overrides(id);
        std::cout << smbios_to_json(id) << "\n";
        return 0;
    }
    if (sub == "show" && argc >= 4) {
        SmbiosIdentity id;
        if (!smbios_read_config(argv[3], id, err)) { std::cerr << "Error: " << err << "\n"; return 1; }
        std::cout << smbios_to_json(id) << "\n";
        return 0;
    }
    if ((sub == "set" || sub == "apply") && argc >= 4) {
        SmbiosIdentity id;
        if (sub == "apply" && !generate(id, err)) { std::cerr << "Error: " << err << "\n"; return 1; }
        overrides(id);
        std::string backup;
        if (!smbios_apply_config(argv[3], id, backup, err)) { std::cerr << "Error: " << err << "\n"; return 1; }
        SmbiosIdentity back;
        smbios_read_config(argv[3], back, err);
        std::cout << smbios_to_json(back) << "\nBackup: " << backup << "\n";
        return 0;
    }
    if (sub == "esp-show" && argc >= 4) {
        SmbiosIdentity id;
        if (!smbios_read_opencore_qcow2(argv[3], id, err)) { std::cerr << "Error: " << err << "\n"; return 1; }
        std::cout << smbios_to_json(id) << "\n";
        return 0;
    }
    if (sub == "esp-apply" && argc >= 4) {
        SmbiosIdentity id;
        if (!cli_opt(argc, argv, 3, "--model").empty() && !generate(id, err)) {
            std::cerr << "Error: " << err << "\n"; return 1;
        }
        overrides(id);
        std::string backup;
        if (!smbios_apply_opencore_qcow2(argv[3], id, backup, err,
                                         cli_flag(argc, argv, 4, "--allow-running-replace"))) {
            std::cerr << "Error: " << err << "\n"; return 1;
        }
        SmbiosIdentity back;
        if (!smbios_read_opencore_qcow2(argv[3], back, err)) { std::cerr << "Error: " << err << "\n"; return 1; }
        std::cout << smbios_to_json(back) << "\nBackup: " << backup
                  << "\nRestore: lsm smbios esp-restore " << argv[3] << " " << backup << "\n";
        return 0;
    }
    if (sub == "esp-restore" && argc >= 5) {
        std::string pre;
        if (!smbios_restore_opencore_qcow2(argv[3], argv[4], pre, err,
                                           cli_flag(argc, argv, 5, "--allow-running-replace"))) {
            std::cerr << "Error: " << err << "\n"; return 1;
        }
        std::cout << "Restored. Pre-restore backup: " << pre << "\n";
        return 0;
    }
    std::cerr << "usage: lsm smbios models|generate|show|set|apply|esp-show|esp-apply|esp-restore ...\n";
    return 2;
}
// Guest-agent ISO mount for one named VM (parity item 81);
// defined with run_agent_iso_cli below, whose served-VM target
// resolution the import CLIs must not use (they mount for the
// resolved / destination VM, like Linux).
static int run_agent_iso_for_vm(const std::string& sub,
                                const std::string& target_vm);
static int run_disk_cli(int argc, char** argv) {
    using namespace lsm::runtime;
    std::string sub = argc >= 3 ? argv[2] : "";
    std::string err;
    if (sub == "inspect" && argc >= 4) {
        DiskImageInfo info;
        if (!disk_inspect(argv[3], info, err)) { std::cerr << "Error: " << err << "\n"; return 1; }
        std::cout << disk_info_json(info) << "\n";
        return 0;
    }
    if (sub == "import" && argc >= 4) {
        std::string root = lsm::core::resolve_lsm_root();
        std::string dest = cli_opt(argc, argv, 4, "--dest");
        if (dest.empty())
            dest = (std::filesystem::path(lsm::core::resolve_vm_dir(root)) / "imported").string();
        std::string name = cli_opt(argc, argv, 4, "--name");
        if (name.empty()) name = "imported";
        std::string mode_s = cli_opt(argc, argv, 4, "--mode");
        DiskImportMode mode = DiskImportMode::Auto;
        if (mode_s == "system") mode = DiskImportMode::System;
        else if (mode_s == "data") mode = DiskImportMode::Data;
        else if (mode_s == "wrap-gpt") mode = DiskImportMode::WrapGpt;
        else if (!mode_s.empty() && mode_s != "auto") {
            std::cerr << "Error: --mode must be auto|system|data|wrap-gpt\n"; return 2;
        }
        DiskImportResult res;
        if (!disk_import(argv[3], dest, name, mode, res, err)) {
            std::cerr << "Error: " << err << "\n"; return 1;
        }
        // Parity item 79: record the imported origin for the VM
        // the disk was imported into (the resolved VM, whose
        // folder holds the default dest), as on Linux.
        { std::string mark_err;
          if (!mark_imported_install(root, lsm::core::resolve_vm_name(),
                                     mark_err))
              std::cout << "Note: imported-disk state not recorded: "
                        << mark_err << "\n"; }
        std::cout << disk_info_json(res.info) << "\n"
                  << "Imported (" << res.mode_used << "): " << res.output_path << "\n"
                  << res.note << "\nSource image unchanged.\n";
        // Parity item 81: build (if stale) + mount the
        // guest-agent ISO automatically, like Linux, for the
        // resolved VM the disk was imported into. A mount
        // failure warns with the retry command; the import
        // already succeeded, so the exit code stays 0.
        const bool no_agent_iso =
            cli_flag(argc, argv, 4, "--no-agent-iso");
        if (!disk_import_agent_iso_should_mount(res.mode_used,
                                                no_agent_iso)) {
            std::cout << disk_import_agent_iso_skipped_message(
                res.mode_used, no_agent_iso);
            return 0;
        }
        std::cout << disk_import_agent_iso_before_message()
                  << std::flush;
        const int iso_rc = run_agent_iso_for_vm(
            "mount", lsm::core::resolve_vm_name());
        if (iso_rc != 0)
            std::cout << disk_import_agent_iso_warning(iso_rc);
        std::cout << disk_import_agent_iso_next_message(
            "WSM_GUEST_SSH_TARGET");
        return 0;
    }
    if (sub == "resize" && argc >= 5) {
        // Linux contract (parity item 193): the size is
        // the leading decimal number of the argument
        // (shared lsm/disk_resize_cli.hpp), read with no
        // pre-validation; a size with no leading number
        // reads 0 and the shared disk_resize refuses it
        // after the image inspect ("Error: new size must
        // be > 0", exit 1), exactly as on Linux. The
        // shrink guard is disk_resize's own, unchanged.
        const uint64_t gib = disk_resize_cli_gib(argv[4]);
        std::string note;
        if (!disk_resize(argv[3], disk_resize_cli_bytes(gib),
                         cli_flag(argc, argv, 5, "--allow-shrink"), note, err)) {
            std::cerr << "Error: " << err << "\n"; return 1;
        }
        std::cout << disk_resize_cli_success_message(gib, note);
        return 0;
    }
    std::cerr << "usage: lsm disk inspect|import|resize <image> ...\n";
    return 2;
}

// VM folder import/export/delete, mirroring lsm_cli_linux.cpp,
// including the automatic guest-agent ISO mount after import
// (parity item 81; agent-iso.ps1 is native since item 1).
static bool daemon_http(const std::string& method, const std::string& path,
                        const std::string& body, std::string& resp_body,
                        bool quiet = false, DWORD timeout_ms = 5000);
// Parity item 216: auto-start lsmd.exe for the eight
// commands Linux ensure_daemon() covers; defined with
// daemon_http below.
static bool cli_ensure_daemon();
static std::string quote_arg(const std::string& a);
static int run_process_wait(const std::string& cmdline, std::string* capture);
// reims-ctl passthrough with the daemon's registry isolation
// (parity item 47); defined with run_runtime_cli below.
static int run_reims_ctl_cli(const std::string& root,
                             const std::vector<std::string>& args);
static int run_vm_cli(int argc, char** argv) {
    using namespace lsm::runtime;
    std::string sub = argc >= 3 ? argv[2] : "";
    std::string err;
    if ((sub == "inspect" || sub == "import") && argc >= 4) {
        std::vector<VmImportCandidate> candidates;
        if (!vm_import_inspect(argv[3], candidates, err)) {
            std::cerr << "Error: " << err << "\n"; return 1;
        }
        if (sub == "inspect") {
            std::cout << vm_import_candidates_json(candidates) << "\n";
            return 0;
        }
        std::string source_name = cli_opt(argc, argv, 4, "--source-vm");
        const VmImportCandidate* chosen = nullptr;
        for (auto& c : candidates)
            if (source_name.empty() || c.name == source_name) {
                chosen = &c; break;
            }
        if (!chosen) {
            std::cerr << "Error: no VM named " << source_name << " there\n";
            return 1;
        }
        if (candidates.size() > 1 && source_name.empty()) {
            std::cerr << "Error: that WSM root contains " << candidates.size()
                      << " VMs; choose one with --source-vm NAME:\n";
            for (auto& c : candidates) std::cerr << "  " << c.name << "\n";
            return 2;
        }
        VmImportOptions o;
        o.dest_name = cli_opt(argc, argv, 4, "--name");
        if (o.dest_name.empty()) o.dest_name = chosen->name;
        o.display_mode = cli_opt(argc, argv, 4, "--display-mode");
        // Same validated resolver as Linux (parity item 45): an
        // invalid WSM_SSH_PORT/LSM_SSH_PORT falls back to 2222
        // instead of writing the raw atoi result (0, 22, 99999...)
        // into the imported VM's vm.toml.
        o.ssh_port = lsm::core::resolve_ssh_port();
        o.progress = [](const std::string& line) {
            std::cout << line << "\n";
        };
        try {
            if (!cli_opt(argc, argv, 4, "--cpus").empty())
                o.cpus = std::stoi(cli_opt(argc, argv, 4, "--cpus"));
            if (!cli_opt(argc, argv, 4, "--memory-mib").empty())
                o.memory_mib = std::stoi(cli_opt(argc, argv, 4, "--memory-mib"));
        } catch (...) {
            std::cerr << "Error: --cpus/--memory-mib must be numbers\n";
            return 2;
        }
        std::string root = lsm::core::resolve_lsm_root();
        VmImportResult res;
        if (!vm_import_copy(*chosen, root, o, res, err)) {
            std::cerr << "Error: " << err << "\n"; return 1;
        }
        // Parity item 79: record the imported origin for the
        // destination VM, as on Linux.
        { std::string mark_err;
          mark_imported_install(root, o.dest_name, mark_err); }
        std::cout << "Imported WSM VM '" << o.dest_name << "' to "
                  << res.dest_dir << "\n" << res.note << "\n";
        // Parity item 81: mount the guest-agent ISO for the
        // destination VM automatically, like Linux (not the
        // daemon's served VM: the imported VM is not served
        // yet). A mount failure warns; exit code stays 0.
        const bool no_agent_iso =
            cli_flag(argc, argv, 4, "--no-agent-iso");
        if (!vm_import_agent_iso_should_mount(no_agent_iso)) {
            std::cout << vm_import_agent_iso_skipped_message(
                no_agent_iso);
            return 0;
        }
        const int iso_rc =
            run_agent_iso_for_vm("mount", o.dest_name);
        if (iso_rc != 0)
            std::cout << vm_import_agent_iso_warning(iso_rc);
        return 0;
    }
    if (sub == "export" && argc >= 5) {
        std::string name = argv[3], dest = argv[4];
        VmExportOptions opt;
        for (int i = 5; i < argc; ++i) {
            std::string a = argv[i];
            if (a == "--no-runtime") opt.include_runtime = false;
            else {
                std::cerr << "Error: unknown vm export argument: " << a << "\n";
                return 2;
            }
        }
        std::string root = lsm::core::resolve_lsm_root();
        VmExportInfo info;
        if (!vm_export_inspect(root, name, dest, opt.include_runtime, info,
                               err)) {
            std::cerr << "Error: " << err << "\n"; return 1;
        }
        std::cout << "Export: " << name << " -> " << info.dest_dir
                  << "\nRequired: " << info.required_bytes
                  << " bytes, free: " << info.free_bytes << " bytes\n";
        VmExportResult res;
        if (!vm_export_copy(root, name, dest, opt,
                [](const std::string& line) { std::cout << line << "\n"; },
                res, err)) {
            std::cerr << "Error: " << err << "\n"; return 1;
        }
        std::cout << "Exported: " << res.dest_dir << "\n";
        return 0;
    }
    if (sub == "delete" && argc >= 4) {
        // Parity item 78: the Linux CLI contract. Arguments are
        // parsed strictly (--confirm NAME, --stop; anything else
        // refused instead of silently ignored), a missing
        // --confirm prompts on a terminal, a running daemon
        // owns the delete (stop mechanics, full per-VM cleanup,
        // selected-vm fixup), and offline --stop stops the VM
        // through reims-ctl before the same shared cleanup.
        std::string name = argv[3];
        const auto parsed = vm_delete_cli_parse_args(
            std::vector<std::string>(argv + 4, argv + argc));
        if (!parsed.ok) {
            std::cerr << parsed.error;
            return 2;
        }
        std::string confirm = parsed.confirm;
        const bool stop = parsed.stop;
        std::string root = lsm::core::resolve_lsm_root();
        VmDeleteInfo info;
        if (!vm_delete_inspect(root, name, info, err)) {
            std::cerr << "Error: " << err << "\n"; return 1;
        }
        std::cout << "VM: " << name << "\nFolder: " << info.path
                  << "\nSize on host: "
                  << (info.total_bytes / 1073741824.0)
                  << " GiB\n";
        for (auto& w : info.warnings) std::cout << "Preserved: " << w << "\n";
        auto decision = vm_delete_cli_confirm_decision(
            name, confirm, _isatty(_fileno(stdin)) != 0);
        if (decision.prompt) {
            std::cerr << "Type the VM name exactly to permanently "
                         "delete it: ";
            std::getline(std::cin, confirm);
            decision = vm_delete_cli_confirm_decision(name, confirm,
                                                      false, true);
        }
        if (!decision.proceed) {
            std::cerr << decision.error;
            return decision.exit_code;
        }
        // A running daemon owns the served/selected VM state, so
        // delegate like Linux instead of deleting the folder
        // under it. The stop + delete can take far longer than
        // the default daemon timeout.
        std::string health;
        if (daemon_http("GET", "/api/health", "", health, true) &&
            health.find("\"ok\"") != std::string::npos) {
            std::string resp;
            if (!daemon_http("POST", "/api/vm/delete?name=" + name,
                             vm_delete_cli_daemon_body(name, stop), resp,
                             false, 180000))
                return 1;
            std::cout << resp << "\n";
            return resp.find("\"ok\":true") != std::string::npos ? 0 : 1;
        }
        const auto offline =
            vm_delete_cli_offline_decision(name, info.running, stop);
        if (!offline.proceed) {
            std::cerr << offline.error;
            return offline.exit_code;
        }
        if (info.running) {
            // Linux offline stop: graceful stop, then --force,
            // polling the inspect running flag; the VM is not
            // deleted unless it actually stopped.
            auto stopped = [&]() {
                VmDeleteInfo now;
                std::string e;
                return vm_delete_inspect(root, name, now, e) &&
                       !now.running;
            };
            run_reims_ctl_cli(root, {"stop", name});
            bool done = false;
            for (int i = 0; i < 100 && !done; ++i) {
                done = stopped();
                if (!done) Sleep(1000);
            }
            if (!done) {
                run_reims_ctl_cli(root, {"stop", name, "--force"});
                for (int i = 0; i < 30 && !done; ++i) {
                    done = stopped();
                    if (!done) Sleep(1000);
                }
            }
            if (!done) {
                std::cerr << "Error: VM '" << name
                          << "' did not stop in time; it was not "
                             "deleted.\n";
                return 1;
            }
        }
        // Resolved before the folder goes: afterwards a
        // persisted selection naming the deleted VM no
        // longer resolves to it (parity item 152).
        const std::string resolved_current =
            lsm::core::resolve_vm_name();
        if (!vm_delete(root, name, confirm, info, err)) {
            std::cerr << "Error: " << err << "\n"; return 1;
        }
        std::vector<std::string> remaining;
        {
            std::error_code rec;
            for (const auto& e : std::filesystem::directory_iterator(
                     std::filesystem::path(root) / "runtime" /
                         "reims-ctl" / "vms",
                     rec)) {
                if (!e.is_directory(rec)) continue;
                const std::string n = e.path().filename().string();
                if (served_vm_name_valid(n)) remaining.push_back(n);
            }
            std::sort(remaining.begin(), remaining.end());
        }
        // The same full per-VM state cleanup the daemon runs
        // (items 58-69), shared since parity item 78.
        {
            // Parity item 257: as the daemon; the
            // success line and exit code are
            // unchanged, a leftover warns.
            const std::string log =
                lsm::runtime::
                    vm_delete_cleanup_leftover_log(
                        name,
                        vm_delete_state_cleanup(
                            root, name, remaining));
            if (!log.empty())
                std::cerr << "Warning: " << log
                          << "\n";
        }
        // A persisted selection naming the deleted VM moves to
        // the first remaining VM or is removed. Deleting the
        // current VM also answers `Current VM: <next>` (or
        // `(none)`) before the deleted line, like Linux
        // (parity item 152): current is the persisted
        // selection, or -- with none persisted -- the
        // resolved VM (environment or the compatibility
        // default), whose place the first remaining VM then
        // takes in the persisted selection too.
        {
            std::string selected;
            {
                std::ifstream f(std::filesystem::path(root) / "runtime" /
                                "config" / "selected-vm");
                std::getline(f, selected);
                while (!selected.empty() &&
                       (selected.back() == '\r' ||
                        selected.back() == '\n' ||
                        selected.back() == ' ' ||
                        selected.back() == '\t'))
                    selected.pop_back();
            }
            const auto fixup =
                vm_delete_selected_fixup(selected, name, remaining);
            const bool was_current =
                lsm::runtime::vm_delete_was_current(
                    selected, name, resolved_current);
            if (was_current || fixup) {
                const std::string next =
                    fixup ? *fixup
                          : (remaining.empty() ? std::string()
                                               : remaining.front());
                const auto selected_file =
                    std::filesystem::path(root) / "runtime" / "config" /
                    "selected-vm";
                // Parity item 255: the offline fixup discarded
                // its result behind the deleted success line,
                // so the saved selection could keep naming
                // the deleted VM. The VM is already deleted
                // and the success line is unchanged; a save
                // that did not persist warns on stderr naming
                // the deleted VM, like the Linux CLI.
                bool persisted = false;
                if (next.empty()) {
                    std::error_code sec;
                    std::filesystem::remove(selected_file, sec);
                    std::error_code xec;
                    persisted = !std::filesystem::exists(
                        selected_file, xec);
                } else {
                    {
                        std::ofstream out(selected_file,
                                          std::ios::trunc);
                        out << next << "\n";
                        out.close();
                    }
                    std::string saved;
                    {
                        std::ifstream in(selected_file);
                        std::getline(in, saved);
                        while (!saved.empty() &&
                               (saved.back() == '\r' ||
                                saved.back() == '\n' ||
                                saved.back() == ' '))
                            saved.pop_back();
                    }
                    persisted =
                        lsm::runtime::internal_save_readback_matches(
                            next, saved);
                }
                {
                    const std::string log =
                        lsm::runtime::vm_delete_current_fixup_log(
                            name, persisted);
                    if (!log.empty())
                        std::cerr << "Warning: " << log << "\n";
                }
                if (was_current)
                    std::cout << lsm::runtime::vm_delete_current_message(
                        next);
            }
        }
        std::cout << lsm::runtime::vm_delete_success_message(
            name, info.total_bytes);
        return 0;
    }
    if (sub == "install") {
        std::string os_text, name;
        FreshInstallSettings settings;
        bool accepted = false, has_account = false;
        for (int i = 3; i < argc; ++i) {
            std::string a = argv[i];
            auto need = [&](std::string& dst) {
                if (i + 1 >= argc) {
                    std::cerr << "Error: " << a << " requires a value\n";
                    return false;
                }
                dst = argv[++i];
                return true;
            };
            if (a == "--os") { if (!need(os_text)) return 2; }
            else if (a == "--name") { if (!need(name)) return 2; }
            else if (a == "--username") { has_account = true; if (!need(settings.username)) return 2; }
            else if (a == "--display-name") { has_account = true; if (!need(settings.display_name)) return 2; }
            else if (a == "--language") { has_account = true; if (!need(settings.language)) return 2; }
            else if (a == "--region") { has_account = true; if (!need(settings.region)) return 2; }
            else if (a == "--keyboard") { has_account = true; if (!need(settings.keyboard)) return 2; }
            else if (a == "--timezone") { has_account = true; if (!need(settings.timezone)) return 2; }
            else if (a == "--accept-license") accepted = true;
            else if (a == "--password") {
                std::cerr << "Error: --password is not accepted; the password is prompted on the terminal.\n";
                return 2;
            } else {
                std::cerr << "Error: unknown vm install argument: " << a << "\n";
                return 2;
            }
        }
        VmOsKind kind;
        if (os_text.empty() || !parse_vm_os_kind(os_text, kind)) {
            std::cerr << "Error: --os must be a catalog id (see: lsm vm catalog)\n";
            return 2;
        }
        if (vm_os_info(kind).support == VmOsSupport::Planned) {
            std::cerr << "Error: " << vm_os_info(kind).label
                      << " cannot be installed by WSM yet. "
                      << vm_os_info(kind).note << " Official route: "
                      << vm_os_info(kind).route << "\n";
            return 1;
        }
        if (!accepted) {
            std::cout << "By continuing you agree to Apple's macOS Software License "
                         "Agreement (https://www.apple.com/legal/sla/).\n"
                         "Type yes to accept: ";
            std::string answer;
            std::getline(std::cin, answer);
            accepted = (answer == "yes");
        }
        if (!accepted) {
            std::cerr << "Error: Apple's license must be accepted before macOS can be installed.\n";
            return 1;
        }
        if (has_account || kind == VmOsKind::GoldenGate) {
            if (int rc = cli_finish_account_settings(settings)) return rc;
            has_account = true;
        }
        // Parity item 216: like Linux, auto-start the
        // daemon after the password prompt, before the
        // request body is built; a failed start wipes
        // the held password and answers in Linux's
        // words.
        if (!cli_ensure_daemon()) {
            settings.wipe_password();
            std::cerr << lsm::runtime::
                             kCliDaemonAutostartFailureMessage;
            return lsm::runtime::
                kCliDaemonAutostartFailureExitCode;
        }
        std::string body = "{\"os\":\"" + std::string(vm_os_kind_id(kind)) +
                           "\",\"vm_name\":\"" + cli_json_esc(name) +
                           "\",\"license_accepted\":true" +
                           (has_account ? cli_account_json_fields(settings) : "") + "}";
        settings.wipe_password();
        std::string resp;
        const bool sent = daemon_http("POST", "/api/vm/install", body, resp);
        std::fill(body.begin(), body.end(), '\0');
        body.clear(); body.shrink_to_fit();
        if (!sent) return 1;
        std::cout << resp << "\n";
        if (resp.find("\"ok\":true") == std::string::npos) return 1;
        std::cout << lsm::runtime::install_started_message();
        return 0;
    }
    if (sub == "catalog") {
        // vm_install.cpp is plain C++ and compiled on Windows too, so
        // the catalog output is identical to Linux
        // (parity item 189: no trailing note line).
        std::cout << vm_catalog_cli_output();
        return 0;
    }
    if (sub == "sip" && argc >= 5) {
        // Same semantics and output as the Linux CLI
        // (lsm_cli_linux.cpp): the temporary-CSR state layer
        // (setup_options_sip.cpp) and the opencore.qcow2 edit
        // (smbios.cpp, bundled runtime qemu-img, native ESP FAT access)
        // are shared code. Parity item 168: with the daemon up
        // the CLI delegates to its /api/vm/sip endpoint (parity
        // queue item 9) exactly as Linux does, so `show` prints
        // the daemon JSON and a running VM queues apply/restore
        // for the next start even without --queue; only with no
        // daemon does it run the offline path. A queued change
        // is applied by RuntimeHost before the next start,
        // exactly as the Linux daemon applies it.
        std::string action = argv[3], name = argv[4];
        if (!vm_sip_cli_valid_name(name)) {
            std::cerr << "Error: invalid VM name: " << name << "\n";
            return 2;
        }
        std::string root = lsm::core::resolve_lsm_root();
        std::filesystem::path oc = std::filesystem::path(root) / "runtime" /
                                   "reims-ctl" / "vms" / name /
                                   "opencore.qcow2";
        auto daemon_up = []() {
            std::string health;
            return daemon_http("GET", "/api/health", "", health, true) &&
                   vm_sip_cli_daemon_up(health);
        };
        if (action == "show") {
            if (daemon_up()) {
                std::string resp;
                daemon_http("GET", vm_sip_cli_daemon_path(action, name),
                            "", resp, true);
                std::cout << resp << "\n";
                return vm_sip_cli_daemon_exit_code(resp);
            }
            if (!std::filesystem::exists(oc)) {
                std::cerr << "Error: no opencore.qcow2 for VM '" << name
                          << "' at " << oc.string() << "\n";
                return 1;
            }
            uint32_t csr = 0;
            bool present = false;
            std::string boot;
            if (!opencore_read_csr_qcow2(oc.string(), csr, present, err) ||
                !opencore_read_boot_args_qcow2(oc.string(), boot, present,
                                               err)) {
                std::cerr << "Error: " << err << "\n";
                return 1;
            }
            std::cout << vm_sip_show_text(name, csr, boot);
            TemporaryCsrState st;
            if (load_temporary_csr_state(root, name, st)) {
                char ohex[16];
                std::snprintf(ohex, sizeof ohex, "0x%X", st.original_csr);
                std::cout << "temporary: " << (st.temporary ? "yes" : "no")
                          << "\noriginal csr-active-config: " << ohex
                          << "\noriginal boot-args: "
                          << (st.original_boot_args.empty()
                                  ? "(empty)"
                                  : st.original_boot_args)
                          << "\npending apply: "
                          << (st.pending_apply ? "yes" : "no")
                          << "\npending restore: "
                          << (st.pending_restore ? "yes" : "no")
                          << "\nbackup: " << st.backup_path << "\n";
            }
            return 0;
        }
        if (action != "apply" && action != "restore") {
            std::cerr << "usage: lsm vm sip show|apply|restore <name> ...\n";
            return 2;
        }
        auto json_esc = [](const std::string& v) {
            std::string o;
            for (unsigned char c : v) {
                if (c == '"' || c == '\\') { o += '\\'; o += c; }
                else if (c == '\n') o += "\\n";
                else if (c == '\r') o += "\\r";
                else if (c == '\t') o += "\\t";
                else if (c < 0x20) {
                    char b[8];
                    std::snprintf(b, sizeof(b), "\\u%04x", c);
                    o += b;
                } else o += c;
            }
            return o;
        };
        CsrOptions opt;
        bool queue = false, boot_set = false;
        std::string profile, custom, boot_args;
        for (int i = 5; i < argc; ++i) {
            std::string a = argv[i];
            if (a == "--profile" && i + 1 < argc) profile = argv[++i];
            else if (a == "--custom" && i + 1 < argc) custom = argv[++i];
            else if (a == "--temporary") opt.temporary = true;
            else if (a == "--permanent") opt.temporary = false;
            else if (a == "--boot-args" && i + 1 < argc) {
                boot_args = argv[++i];
                boot_set = true;
            }
            else if (a == "--confirm-boot-args")
                opt.boot_args_confirmed = true;
            else if (a == "--queue") queue = true;
            else {
                std::cerr << "Error: unknown vm sip argument: " << a << "\n";
                return 2;
            }
        }
        if (action == "apply") {
            if (profile.empty()) {
                std::cerr << "Error: --profile sip|minimal|oclp|custom is "
                             "required.\n";
                return 2;
            }
            std::string body = "{\"csr_profile\":\"" + json_esc(profile) +
                "\",\"csr_custom\":\"" + json_esc(custom) +
                "\",\"csr_temporary\":" + (opt.temporary ? "true" : "false") +
                ",\"boot_args\":\"" + json_esc(boot_args) +
                "\",\"boot_args_set\":" + (boot_set ? "true" : "false") +
                ",\"boot_args_confirmed\":" +
                (opt.boot_args_confirmed ? "true" : "false") + "}";
            if (!parse_csr_options_json(body, opt, err)) {
                std::cerr << "Error: " << err << "\n";
                return 2;
            }
            opt.boot_args_set = boot_set;
        }
        if (daemon_up()) {
            std::string resp;
            daemon_http("POST", vm_sip_cli_daemon_path(action, name),
                        vm_sip_cli_daemon_body(action, opt.profile, custom,
                                               opt.temporary, opt.boot_args,
                                               opt.boot_args_set,
                                               opt.boot_args_confirmed),
                        resp, true);
            std::cout << resp << "\n";
            return vm_sip_cli_daemon_exit_code(resp);
        }
        VmDeleteInfo info;
        bool running = vm_delete_inspect(root, name, info, err) && info.running;
        TemporaryCsrState st;
        if (running && !queue) {
            std::cerr << "Error: VM '" << name
                      << "' is running; stop it first or pass --queue "
                         "to apply at the next start.\n";
            return 1;
        }
        bool ok = false;
        if (action == "apply") {
            ok = running
                     ? queue_temporary_csr(root, name, oc.string(), opt, st,
                                           err)
                     : apply_temporary_csr(root, name, oc.string(), opt, st,
                                           err);
            if (ok) {
                char hex[16];
                std::snprintf(hex, sizeof hex, "0x%X", opt.value);
                std::cout << (running ? "Queued" : "Applied")
                          << " SIP csr-active-config " << hex << " ("
                          << opt.profile << ", "
                          << (opt.temporary ? "temporary" : "permanent")
                          << ") for VM '" << name
                          << "'; applies at next start.\n";
                if (!st.backup_path.empty())
                    std::cout << "Backup: " << st.backup_path << "\n";
            }
        } else if (running) {
            ok = queue_csr_restore(root, name, oc.string(), st, err);
            if (ok)
                std::cout << "Queued SIP restore for VM '" << name
                          << "'; applies at next start.\n";
        } else {
            bool restored = false;
            ok = restore_recorded_csr(root, name, err, restored);
            if (ok)
                std::cout << (restored
                                  ? "Restored original SIP setting for VM '"
                                  : "No recorded SIP setting to restore for "
                                    "VM '")
                          << name << "'.\n";
        }
        if (!ok) {
            std::cerr << "Error: " << err << "\n";
            return 1;
        }
        return 0;
    }
    std::cerr << lsm::runtime::vm_usage_line();
    return 2;
}

// Quote one argument for a Windows command line (CreateProcess rules).
static std::string quote_arg(const std::string& a) {
    if (!a.empty() && a.find_first_of(" \t\"") == std::string::npos) return a;
    std::string out = "\"";
    size_t backslashes = 0;
    for (char c : a) {
        if (c == '\\') { ++backslashes; continue; }
        if (c == '"') out.append(backslashes * 2 + 1, '\\');
        else out.append(backslashes, '\\');
        backslashes = 0;
        out += c;
    }
    out.append(backslashes * 2, '\\');
    return out + "\"";
}
static int run_process_wait(const std::string& cmdline, std::string* capture) {
    HANDLE read_pipe = nullptr, write_pipe = nullptr;
    SECURITY_ATTRIBUTES sa{sizeof(sa), nullptr, TRUE};
    if (capture && !CreatePipe(&read_pipe, &write_pipe, &sa, 0)) return -1;
    if (capture) SetHandleInformation(read_pipe, HANDLE_FLAG_INHERIT, 0);
    STARTUPINFOA si{};
    si.cb = sizeof(si);
    if (capture) {
        si.dwFlags = STARTF_USESTDHANDLES;
        si.hStdOutput = write_pipe;
        si.hStdError = write_pipe;
        si.hStdInput = GetStdHandle(STD_INPUT_HANDLE);
    }
    PROCESS_INFORMATION pi{};
    std::vector<char> buf(cmdline.begin(), cmdline.end());
    buf.push_back('\0');
    BOOL ok = CreateProcessA(nullptr, buf.data(), nullptr, nullptr, TRUE, 0,
                             nullptr, nullptr, &si, &pi);
    if (write_pipe) CloseHandle(write_pipe);
    if (!ok) { if (read_pipe) CloseHandle(read_pipe); return -1; }
    if (capture) {
        char chunk[4096];
        DWORD n = 0;
        while (ReadFile(read_pipe, chunk, sizeof(chunk), &n, nullptr) && n > 0)
            capture->append(chunk, n);
        CloseHandle(read_pipe);
    }
    WaitForSingleObject(pi.hProcess, INFINITE);
    DWORD code = 1;
    GetExitCodeProcess(pi.hProcess, &code);
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    return static_cast<int>(code);
}
static bool wsl_path(const std::string& win_path, std::string& out) {
    std::string captured;
    int rc = run_process_wait("wsl.exe --exec wslpath -a " + quote_arg(win_path), &captured);
    if (rc != 0) return false;
    while (!captured.empty() && (captured.back() == '\n' || captured.back() == '\r'))
        captured.pop_back();
    out = captured;
    return !out.empty();
}
static int run_agent_iso_cli(int argc, char** argv) {
    std::string sub = argc >= 3 ? argv[2] : "status";
    if (!lsm::runtime::agent_iso_cli_valid_subcommand(sub)) {
        std::cerr << "usage: lsm agent-iso build|mount|unmount|status\n";
        return 2;
    }
    // The ISO belongs to the daemon's pinned served VM, like
    // /api/vm/agent-iso's default, not a fresh selected-vm
    // resolution (parity item 76, like items 72-75): after
    // selecting another VM the booted guest is still the
    // served one, and guest-agent install's ISO staging must
    // agree with its SSH route (item 73). An explicit
    // WSM_VM_NAME / LSM_VM_NAME still wins; no daemon answer
    // falls back to the resolution the next start serves.
    std::string vms_body;
    daemon_http("GET", "/api/vms", "", vms_body, true);
    const char* explicit_vm = std::getenv("WSM_VM_NAME");
    if (!explicit_vm || !*explicit_vm)
        explicit_vm = std::getenv("LSM_VM_NAME");
    const std::string target_vm = lsm::runtime::agent_iso_target_vm(
        lsm::runtime::served_vm_from_vms_json(vms_body),
        lsm::core::resolve_vm_name(),
        explicit_vm ? explicit_vm : "");
    return run_agent_iso_for_vm(sub, target_vm);
}
static int run_agent_iso_for_vm(const std::string& sub,
                                const std::string& target_vm) {
    namespace fs = std::filesystem;
    std::string root = lsm::core::resolve_lsm_root();
    // Parity item 179: like Linux, repair the reims runtime
    // assets before running the agent-iso script (every valid
    // subcommand, status included); a repair failure is the
    // Linux "Error: <error>" exit 1 before script lookup, so
    // a root missing components self-repairs from a complete
    // sibling root instead of failing inside agent-iso.ps1.
    if (lsm::runtime::agent_iso_cli_repairs_runtime_assets(sub)) {
        lsm::runtime::RuntimeAssetsStatus status;
        std::string repair_error;
        if (!lsm::runtime::ensure_reims_runtime_assets(
                root, "",
                [](const std::string& line) {
                    std::cout << line << "\n";
                },
                status, repair_error)) {
            std::cerr << lsm::runtime::
                             agent_iso_cli_repair_error_line(
                                 repair_error);
            return 1;
        }
    }
    char exe_buf[MAX_PATH] = {};
    GetModuleFileNameA(nullptr, exe_buf, MAX_PATH);
    fs::path exe_dir = fs::path(exe_buf).parent_path();
    auto find_script = [&](const std::vector<fs::path>& cand) {
        for (auto& c : cand) {
            std::error_code ec;
            auto n = fs::weakly_canonical(c, ec);
            if (fs::is_regular_file(n, ec)) return n;
        }
        return fs::path{};
    };
    // Windows-native first: agent-iso.ps1 (PowerShell + IMAPI2FS),
    // through the shared candidate walk (parity item 235, audit
    // B-D2: ancestor walk + checkout scripts/ mapping, same list
    // the daemon uses).
    fs::path ps1 = lsm::runtime::find_agent_iso_ps1(
        lsm::runtime::guest_script_search_windows(root));
    if (!ps1.empty()) {
        SetEnvironmentVariableA("WSM_ROOT", root.c_str());
        SetEnvironmentVariableA("WSM_VM_NAME", target_vm.c_str());
        int rc = run_process_wait(
            "powershell.exe -ExecutionPolicy Bypass -File " +
                quote_arg(ps1.string()) + " " + sub + " -Root " + quote_arg(root),
            nullptr);
        if (rc < 0) {
            std::cerr << "Error: could not start powershell.exe for agent-iso.ps1.\n";
            return 1;
        }
        return rc;
    }
    // Fallback for installs predating the native script: the Linux
    // POSIX script inside WSL2. New installs ship agent-iso.ps1 and
    // never take this path.
    fs::path script = find_script({
        exe_dir / "agent-iso.sh",
        exe_dir / ".." / "share" / "lsm" / "agent-iso.sh",
        fs::path(root) / "share" / "lsm" / "agent-iso.sh",
        fs::path(root) / "packaging" / "linux" / "agent-iso.sh",
        fs::current_path() / "packaging" / "linux" / "agent-iso.sh",
    });
    if (script.empty()) {
        std::cerr << "Error: agent-iso.ps1 is not installed next to lsm.exe or under "
                  << root << "\\share\\lsm; reinstall WSM.\n";
        return 1;
    }
    std::string wsl_script, wsl_root;
    if (!wsl_path(script.string(), wsl_script) || !wsl_path(root, wsl_root)) {
        std::cerr << "Error: agent-iso.ps1 is missing and the WSL2 fallback is "
                     "unavailable (wsl.exe/wslpath not available). Reinstall "
                     "WSM to get the Windows-native script. See docs/WINDOWS.md.\n";
        return 1;
    }
    // WSLENV forwards the two variables into the distribution.
    SetEnvironmentVariableA("LSM_ROOT", wsl_root.c_str());
    SetEnvironmentVariableA("LSM_VM_NAME", target_vm.c_str());
    SetEnvironmentVariableA("WSLENV", "LSM_ROOT:LSM_VM_NAME");
    int rc = run_process_wait("wsl.exe --exec /bin/sh " + quote_arg(wsl_script) + " " + sub,
                              nullptr);
    if (rc < 0) {
        std::cerr << "Error: could not start wsl.exe.\n";
        return 1;
    }
    return rc;
}
// Shared-folder configuration (same per-VM config file and format as
// Linux). The Windows daemon serves these folders over WebDAV at
// ~/Linux in the guest (mount name retained for compatibility) and
// its tick picks up config changes within a few seconds; it serves
// one VM, so a change for another VM says so instead of implying
// the guest can already see the folder.
static int run_share_cli(int argc, char** argv) {
    using namespace lsm::runtime;
    std::string sub = argc >= 3 ? argv[2] : "list";
    std::string root = lsm::core::resolve_lsm_root();
    // Parity item 208: the arguments after the positional
    // are parsed strictly (shared lsm/share_cli.hpp), like
    // every other CLI subcommand on both OSes, before any
    // config is read or written or the daemon is asked: a
    // mistyped --read-onlyy no longer shares read-write, a
    // value-less --vm or --vm=NAME no longer falls back to
    // the resolved VM past the item 199 gate below, and an
    // unknown argument is the usual exit 2. The scan still
    // starts after the subcommand / folder positional
    // (parity item 145).
    const int first_arg =
        (sub == "add" || sub == "remove") ? 4 : 3;
    std::vector<std::string> rest;
    for (int i = first_arg; i < argc; ++i) rest.emplace_back(argv[i]);
    const ShareCliArgs parsed = parse_share_cli_args(sub, rest);
    if (!parsed.ok) {
        std::cerr << parsed.error;
        return 2;
    }
    const bool explicit_vm = parsed.vm_explicit;
    std::string vm = explicit_vm
                         ? parsed.vm
                         : lsm::core::resolve_vm_name();
    // Parity item 199: an explicit --vm passes the Linux
    // daemon's name/existence gate (shared
    // lsm/share_cli.hpp) before any config is read or
    // written, so a traversal name cannot write outside
    // runtime\config and a nonexistent VM cannot collect
    // an orphan config. The resolved default is already
    // validated and keeps its pre-install empty answer.
    if (explicit_vm &&
        (sub == "list" || sub == "add" || sub == "remove")) {
        std::error_code ec;
        const SharedFolderVmGate gate = shared_folder_vm_gate(
            vm, std::filesystem::is_directory(
                    std::filesystem::path(root) / "runtime" /
                        "reims-ctl" / "vms" / vm,
                    ec));
        if (gate != SharedFolderVmGate::Ok) {
            std::cerr << share_cli_vm_error(gate, vm);
            return share_cli_vm_exit_code(gate);
        }
    }
    auto folders = load_shared_folders(root, vm);
    auto print_all = [&] {
        if (folders.empty()) std::cout << "(no shared folders for " << vm << ")\n";
        for (auto& f : folders)
            std::cout << f.id << "\t" << f.host_path
                      << (f.read_only ? "\tread-only" : "\tread-write")
                      << (f.exists ? "" : "\t(missing)") << "\n";
    };
    std::string err;
    if (sub == "list") { print_all(); return 0; }
    // The daemon serves/mounts its pinned VM (parity item 52),
    // not a fresh selected-vm resolution: after selecting another
    // VM the note must still name the served VM (parity item
    // 72). No daemon answer falls back to the resolution, which
    // the next start serves.
    std::string vms_body;
    daemon_http("GET", "/api/vms", "", vms_body, true);
    const std::string daemon_vm = lsm::runtime::shared_folder_daemon_vm(
        lsm::runtime::served_vm_from_vms_json(vms_body),
        lsm::core::resolve_vm_name());
    const std::string pending =
        lsm::runtime::shared_folder_cli_note(vm, daemon_vm);
    if (sub == "add" && argc >= 4) {
        SharedFolder added;
        if (!add_shared_folder(folders, root, argv[3],
                               parsed.read_only, added, err) ||
            !save_shared_folders(root, vm, folders, err)) {
            std::cerr << "Error: " << err << "\n"; return 1;
        }
        std::cout << "Shared folder " << added.id << ": " << added.host_path << "\n" << pending;
        return 0;
    }
    if (sub == "remove" && argc >= 4) {
        if (!remove_shared_folder(folders, argv[3])) {
            std::cerr << "Error: no shared folder with id " << argv[3] << " for " << vm << "\n";
            return 1;
        }
        if (!save_shared_folders(root, vm, folders, err)) {
            std::cerr << "Error: " << err << "\n"; return 1;
        }
        std::cout << "Removed shared folder " << argv[3] << " for " << vm << "\n" << pending;
        return 0;
    }
    std::cerr << "usage: lsm share list|add <folder> [--read-only]|remove <id> [--vm NAME]\n";
    return 2;
}
// HTTP to the running lsmd (same endpoints the Linux CLI uses).
// This helper never spawns the daemon: parity item 216
// auto-starts lsmd.exe only at the eight explicit command
// sites Linux ensure_daemon() covers (shared
// lsm/cli_daemon_autostart.hpp), so the quiet probes below
// (served-VM reads, vm sip, vm delete) and setup-progress
// keep the Linux no-spawn behaviour and a refused
// connection stays a clear error for them.
static bool daemon_http(const std::string& method, const std::string& path,
                        const std::string& body, std::string& resp_body,
                        bool quiet, DWORD timeout_ms) {
    WSADATA wsa{};
    if (WSAStartup(MAKEWORD(2, 2), &wsa) != 0) return false;
    SOCKET s = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (s == INVALID_SOCKET) { WSACleanup(); return false; }
    setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, reinterpret_cast<const char*>(&timeout_ms), sizeof(timeout_ms));
    setsockopt(s, SOL_SOCKET, SO_SNDTIMEO, reinterpret_cast<const char*>(&timeout_ms), sizeof(timeout_ms));
    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_port = htons(lsm::core::resolve_manager_port());
    addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    if (connect(s, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) != 0) {
        if (!quiet)
        std::cerr << "Error: lsmd is not running on 127.0.0.1:"
                  << lsm::core::resolve_manager_port()
                  << "; start WSM Manager first.\n";
        closesocket(s);
        WSACleanup();
        return false;
    }
    std::string req = method + " " + path + " HTTP/1.1\r\nHost: 127.0.0.1\r\n"
                      "Content-Length: " + std::to_string(body.size()) +
                      "\r\nConnection: close\r\n\r\n" + body;
    send(s, req.data(), static_cast<int>(req.size()), 0);
    std::string resp;
    char buf[4096];
    int n;
    while ((n = recv(s, buf, sizeof(buf), 0)) > 0) resp.append(buf, static_cast<size_t>(n));
    closesocket(s);
    WSACleanup();
    auto pos = resp.find("\r\n\r\n");
    resp_body = pos == std::string::npos ? resp : resp.substr(pos + 4);
    return true;
}
// Parity item 216: the Linux ensure_daemon() contract
// for the eight commands that call it (setup, vm
// install, launch, guest-agent offline-repair, usb
// list|attach|detach, display-mode, display-backend,
// display-scale). lsmd.exe beside this CLI is spawned
// detached with no window and no arguments, the exe
// folder as working directory -- the lsmlaunch.exe
// ensure_service() route, which is how the daemon is
// already started without the Manager; lsmd resolves
// its own root. The wait polls /api/health with the
// Linux predicate, so something else listening on the
// port is not mistaken for lsmd.
static bool cli_daemon_up() {
    std::string health;
    return daemon_http("GET", "/api/health", "", health,
                       true, 1000) &&
           lsm::runtime::cli_daemon_health_answers(health);
}
static bool cli_ensure_daemon() {
    if (cli_daemon_up()) return true;
    wchar_t buf[MAX_PATH] = {};
    if (GetModuleFileNameW(nullptr, buf, MAX_PATH) == 0)
        return false;
    const std::filesystem::path dir =
        std::filesystem::path(buf).parent_path();
    const std::filesystem::path lsmd = dir / L"lsmd.exe";
    std::error_code ec;
    if (!std::filesystem::exists(lsmd, ec)) return false;
    STARTUPINFOW si{};
    si.cb = sizeof(si);
    PROCESS_INFORMATION pi{};
    if (!CreateProcessW(lsmd.c_str(), nullptr, nullptr,
                        nullptr, FALSE,
                        CREATE_NO_WINDOW |
                            DETACHED_PROCESS,
                        nullptr, dir.c_str(), &si, &pi))
        return false;
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    for (int i = 0;
         i < lsm::runtime::
                 kCliDaemonAutostartWaitAttempts;
         ++i) {
        Sleep(lsm::runtime::
                  kCliDaemonAutostartWaitIntervalMs);
        if (cli_daemon_up()) return true;
    }
    return false;
}
// The persisted current VM (selected-vm), read the way
// resolve_vm_name reads it -- trimmed, a valid name, and a
// VM folder that still exists -- but without its explicit
// WSM_VM_NAME / LSM_VM_NAME step: naming a target VM for
// one command does not make it the current VM.
static std::string cli_persisted_current_vm(
    const std::string& root) {
    std::ifstream f(std::filesystem::path(root) / "runtime" /
                    "config" / "selected-vm");
    std::string s;
    if (!std::getline(f, s)) return "";
    while (!s.empty() &&
           (s.back() == '\r' || s.back() == '\n' ||
            s.back() == ' ' || s.back() == '\t'))
        s.pop_back();
    const size_t first = s.find_first_not_of(" \t");
    if (first == std::string::npos) return "";
    s = s.substr(first);
    std::error_code ec;
    if (!lsm::runtime::served_vm_name_valid(s) ||
        !std::filesystem::is_directory(
            std::filesystem::path(root) / "runtime" /
                "reims-ctl" / "vms" / s,
            ec))
        return "";
    return s;
}
// Per-VM app library for the targeted VM (Linux layout).
// The legacy single apps.json migrates once to the
// persisted current VM, like Linux (parity item 176),
// never to a VM one command merely targets -- an explicit
// WSM_VM_NAME / LSM_VM_NAME listing another VM must not
// claim the current VM's legacy library for it.
static lsm::runtime::AppRegistry cli_apps_registry_for(
    const std::string& vm) {
    const std::string root = lsm::core::resolve_lsm_root();
    lsm::runtime::migrate_legacy_app_registry(
        root, lsm::runtime::legacy_app_registry_owner_vm(
                  cli_persisted_current_vm(root),
                  lsm::core::resolve_vm_name()));
    return lsm::runtime::AppRegistry(
        lsm::runtime::app_registry_path(root, vm));
}
// Which VM the CLI app-library commands target (parity item
// 75): the same library `apps-sync` writes (item 74) and the
// daemon serves -- the pinned served VM from GET /api/vms,
// not a fresh selected-vm resolution. An explicit
// WSM_VM_NAME / LSM_VM_NAME wins; no daemon answer falls back
// to the resolution the next start serves.
static std::string cli_daemon_current_vm() {
    std::string vms_body;
    daemon_http("GET", "/api/vms", "", vms_body, true);
    return lsm::runtime::served_vm_from_vms_json(vms_body);
}
static std::string cli_explicit_vm() {
    const char* explicit_vm = std::getenv("WSM_VM_NAME");
    if (!explicit_vm || !*explicit_vm)
        explicit_vm = std::getenv("LSM_VM_NAME");
    return explicit_vm ? explicit_vm : "";
}
static std::string cli_app_library_vm() {
    return lsm::runtime::app_library_target_vm(
        cli_daemon_current_vm(), lsm::core::resolve_vm_name(),
        cli_explicit_vm());
}
// Which VM `lsm launch` targets (parity item 83): the same
// rule as the app-library commands above, so the app just
// listed by `lsm apps` is the one launched. The target
// rides in the path like Linux (?vm=); a non-served target
// gets the daemon's 409 restart_required, as that VM's
// shortcut does, instead of silently launching the served
// VM's copy of the app.
static std::string cli_launch_vm() {
    return lsm::runtime::launch_target_vm(
        cli_daemon_current_vm(), lsm::core::resolve_vm_name(),
        cli_explicit_vm());
}
static int run_launch_cli(const std::string& bundle_id) {
    // Parity item 216: auto-start the daemon first, as
    // Linux does, so the served-VM probe below reads a
    // live daemon instead of falling back.
    if (!cli_ensure_daemon()) {
        std::cerr << lsm::runtime::
                         kCliDaemonAutostartFailureMessage;
        return lsm::runtime::
            kCliDaemonAutostartFailureExitCode;
    }
    std::string body;
    if (!daemon_http("POST",
                     lsm::runtime::launch_cli_path(cli_launch_vm()),
                     bundle_id, body))
        return 1;
    std::cout << body << "\n";
    return body.find("\"ok\":true") != std::string::npos ? 0 : 1;
}
// WindowMode (rootless app windows, the LSM implementation standard)
// vs the full macOS desktop. Same daemon endpoint and responses as
// Linux; parity item 216 auto-starts the daemon once the
// argument is well-formed, as Linux ensure_daemon() does.
static int run_display_mode_cli(int argc, char** argv) {
    std::string body;
    std::string mode;
    if (argc >= 3) {
        mode = argv[2];
        if (mode != "window" && mode != "desktop") {
            std::cerr << "Error: display mode must be window or desktop\n";
            return 2;
        }
    }
    if (!cli_ensure_daemon()) {
        std::cerr << lsm::runtime::
                         kCliDaemonAutostartFailureMessage;
        return lsm::runtime::
            kCliDaemonAutostartFailureExitCode;
    }
    if (argc >= 3) {
        if (!daemon_http("POST", "/api/settings/display-mode", mode, body)) return 1;
        std::cout << body << "\n";
        return body.find("\"ok\":true") != std::string::npos ? 0 : 1;
    }
    if (!daemon_http("GET", "/api/settings/display-mode", "", body)) return 1;
    std::cout << body << "\n";
    return 0;
}
// USB passthrough via the daemon's /api/usb/* endpoints. The
// selection is remembered (runtime\config\usb-passthrough.txt, same
// format as Linux) and reconnects on VM start/replug. Honest limits
// vs Linux (docs/WINDOWS.md): identity is vendor:product only (no
// serial/port), so a duplicate vendor:product is never
// auto-attached.
static int run_display_scale_cli(int argc, char** argv) {
    // Parity item 216: auto-start the daemon, as Linux
    // ensure_daemon() does (the value itself is the
    // daemon's to validate, as on Linux).
    if (!cli_ensure_daemon()) {
        std::cerr << lsm::runtime::
                         kCliDaemonAutostartFailureMessage;
        return lsm::runtime::
            kCliDaemonAutostartFailureExitCode;
    }
    std::string body;
    if (argc >= 3) {
        if (!daemon_http("POST", "/api/settings/display-scale", argv[2], body)) return 1;
        std::cout << body << "\n";
        return body.find("\"ok\":true") != std::string::npos ? 0 : 1;
    }
    if (!daemon_http("GET", "/api/settings/display-scale", "", body)) return 1;
    std::cout << body << "\n";
    return 0;
}
// Rootless display backend, mirroring the Linux CLI (parity item
// 77): same validation message/exit code and daemon endpoint.
// "auto" is DirectComposition on Windows; x11/wayland are refused
// by the daemon with 409. Parity item 216 auto-starts the
// daemon once the argument is well-formed, like
// display-mode/display-scale.
static int run_display_backend_cli(int argc, char** argv) {
    std::string body;
    std::string backend;
    if (argc >= 3) {
        backend = argv[2];
        if (backend != "auto" && backend != "x11" &&
            backend != "wayland") {
            std::cerr << "Error: display backend must be auto, x11 "
                         "or wayland\n";
            return 2;
        }
    }
    if (!cli_ensure_daemon()) {
        std::cerr << lsm::runtime::
                         kCliDaemonAutostartFailureMessage;
        return lsm::runtime::
            kCliDaemonAutostartFailureExitCode;
    }
    if (argc >= 3) {
        if (!daemon_http("POST", "/api/settings/display-backend",
                         backend, body))
            return 1;
        std::cout << body << "\n";
        return body.find("\"ok\":true") != std::string::npos ? 0 : 1;
    }
    if (!daemon_http("GET", "/api/settings/display-backend", "",
                     body))
        return 1;
    std::cout << body << "\n";
    return 0;
}
static int run_setup_cli(int argc, char** argv) {
    using namespace lsm::runtime;
    FreshInstallSettings settings;
    bool accepted = false, has_account = false;
    for (int i = 2; i < argc; ++i) {
        std::string a = argv[i];
        auto need = [&](std::string& dst) {
            if (i + 1 >= argc) {
                std::cerr << "Error: " << a << " requires a value\n";
                return false;
            }
            dst = argv[++i];
            return true;
        };
        if (a == "--username") { has_account = true; if (!need(settings.username)) return 2; }
        else if (a == "--display-name") { has_account = true; if (!need(settings.display_name)) return 2; }
        else if (a == "--language") { has_account = true; if (!need(settings.language)) return 2; }
        else if (a == "--region") { has_account = true; if (!need(settings.region)) return 2; }
        else if (a == "--keyboard") { has_account = true; if (!need(settings.keyboard)) return 2; }
        else if (a == "--timezone") { has_account = true; if (!need(settings.timezone)) return 2; }
        else if (a == "--accept-license") accepted = true;
        else if (a == "--password") {
            std::cerr << "Error: --password is not accepted; the password is prompted on the terminal.\n";
            return 2;
        } else {
            std::cerr << "Error: unknown setup argument: " << a << "\n";
            return 2;
        }
    }
    if (!accepted) {
        std::cout << "By continuing you agree to Apple's macOS Software License "
                     "Agreement (https://www.apple.com/legal/sla/).\nType yes to accept: ";
        std::string answer;
        std::getline(std::cin, answer);
        accepted = answer == "yes";
    }
    if (!accepted) {
        std::cerr << "Error: Apple's license must be accepted before macOS can be installed.\n";
        return 1;
    }
    // With account options, prompt for the password and send the
    // chosen account/locale (Linux parity). Without them, the
    // historical fixed-account setup body is sent unchanged.
    if (has_account) {
        if (int rc = cli_finish_account_settings(settings)) return rc;
    }
    // Parity item 216: like Linux, auto-start the
    // daemon after the password prompt, before the
    // request body is built; a failed start wipes the
    // held password and answers in Linux's words.
    if (!cli_ensure_daemon()) {
        settings.wipe_password();
        std::cerr << lsm::runtime::
                         kCliDaemonAutostartFailureMessage;
        return lsm::runtime::
            kCliDaemonAutostartFailureExitCode;
    }
    std::string request = "{\"license_accepted\":true" +
                          (has_account ? cli_account_json_fields(settings) : "") + "}";
    settings.wipe_password();
    std::string body;
    const bool sent = daemon_http("POST", "/api/setup/begin", request, body);
    std::fill(request.begin(), request.end(), '\0');
    request.clear(); request.shrink_to_fit();
    if (!sent) return 1;
    std::cout << body << "\n";
    if (body.find("\"ok\":true") == std::string::npos) return 1;
    std::cout << lsm::runtime::setup_started_message();
    return 0;
}
static int run_setup_progress_cli(int argc, char** argv) {
    // Linux report format and exit decision (parity item 80):
    // the human stage report, exit 1 on a failed job watched or
    // not, --watch polls every 5 s until ready/idle/failed.
    // This used to dump the raw JSON and look for a
    // "failed":true the provisioner progress JSON never emits,
    // so a failed fresh install exited 0.
    const bool watch = argc >= 3 && std::string(argv[2]) == "--watch";
    for (;;) {
        std::string body;
        if (!daemon_http("GET", "/api/setup/progress", "", body, true) ||
            body.empty()) {
            std::cerr << "lsmd is not running; start it with: "
                         "lsm manager\n";
            return 1;
        }
        std::cout << lsm::runtime::setup_progress_cli_format(body)
                  << std::flush;
        const int rc =
            lsm::runtime::setup_progress_cli_exit_code(body, watch);
        if (rc >= 0) return rc;
        Sleep(5000);
    }
}
static std::filesystem::path cli_exe_dir() {
    char buf[MAX_PATH] = {};
    GetModuleFileNameA(nullptr, buf, MAX_PATH);
    return std::filesystem::path(buf).parent_path();
}
static int run_manager_cli(int argc, char** argv) {
    // Parity item 175: like Linux, start the Manager detached
    // and answer at once (0 on launch, 1 when it cannot start)
    // instead of waiting for the window to close and returning
    // the Manager's own exit code. Argument forwarding (e.g.
    // --setup-account) is a Windows addition and stays.
    const auto exe = cli_exe_dir() / "LsmManager.exe";
    std::string cmd = quote_arg(exe.string());
    for (int i = 2; i < argc; ++i) cmd += " " + quote_arg(argv[i]);
    STARTUPINFOA si{};
    si.cb = sizeof(si);
    PROCESS_INFORMATION pi{};
    std::vector<char> buf(cmd.begin(), cmd.end());
    buf.push_back('\0');
    const BOOL ok = CreateProcessA(
        nullptr, buf.data(), nullptr, nullptr, FALSE,
        DETACHED_PROCESS | CREATE_NEW_PROCESS_GROUP, nullptr,
        nullptr, &si, &pi);
    if (ok) {
        CloseHandle(pi.hThread);
        CloseHandle(pi.hProcess);
    } else {
        std::cerr << "Error: could not start " << exe.string() << "\n";
    }
    return lsm::runtime::manager_cli_exit_code(ok != FALSE);
}
static int run_daemon_cli(int argc, char** argv) {
    const auto exe = cli_exe_dir() / "lsmd.exe";
    std::string cmd = quote_arg(exe.string());
    for (int i = 2; i < argc; ++i) cmd += " " + quote_arg(argv[i]);
    const int rc = run_process_wait(cmd, nullptr);
    if (rc < 0) {
        std::cerr << "Error: could not start " << exe.string() << "\n";
        return 1;
    }
    return rc;
}
static int run_reims_ctl_cli(const std::string& root,
                             const std::vector<std::string>& args) {
    namespace fs = std::filesystem;
    // Parity item 202: search where the Linux CLI
    // searches -- the root locations in Linux order,
    // then the home folder's .cargo/bin and .local/bin,
    // then PATH -- instead of the root alone, so a
    // cargo-installed reims-ctl.exe is found.
    const char* home_env = std::getenv("USERPROFILE");
    if (!home_env || !*home_env) home_env = std::getenv("HOME");
    const auto is_file = [](const fs::path& c) {
        std::error_code ec;
        return fs::is_regular_file(c, ec);
    };
    std::string ctl = lsm::runtime::find_reims_ctl_in(
        lsm::runtime::reims_ctl_candidates(
            root, home_env ? home_env : "", "reims-ctl.exe"),
        is_file);
    if (ctl.empty()) {
        if (const char* path_env = std::getenv("PATH");
            path_env && *path_env)
            ctl = lsm::runtime::find_reims_ctl_in(
                lsm::runtime::reims_ctl_path_candidates(
                    path_env, "reims-ctl.exe", ';'),
                is_file);
    }
    if (ctl.empty()) {
        std::cerr << lsm::runtime::reims_ctl_not_found_error(root);
        return 1;
    }
    _putenv_s("XDG_DATA_HOME", (root + "\\runtime").c_str());
    _putenv_s("XDG_CACHE_HOME", (root + "\\cache").c_str());
    // Parity item 47: the daemon isolates a new installation's
    // reims-ctl registry under the root (REIMS_CTL_CONFIG_DIR), but
    // this passthrough never set it, so `lsm runtime ...` talked to
    // the shared registry the daemon's VM is not registered in.
    // Apply the daemon's exact decision (an explicit
    // REIMS_CTL_CONFIG_DIR still wins).
    {
        const char* registry_env = std::getenv("REIMS_CTL_CONFIG_DIR");
        if ((!registry_env || !*registry_env) &&
            lsm::runtime::should_isolate_reims_registry(root)) {
            const auto registry_dir =
                lsm::runtime::isolated_reims_registry_dir(root);
            std::error_code ec;
            fs::create_directories(registry_dir, ec);
            if (!ec)
                _putenv_s("REIMS_CTL_CONFIG_DIR",
                          registry_dir.string().c_str());
        }
    }
    std::string cmd = quote_arg(ctl);
    for (const auto& a : args) cmd += " " + quote_arg(a);
    const int rc = run_process_wait(cmd, nullptr);
    return rc < 0 ? 1 : rc;
}
static int run_runtime_cli(int argc, char** argv) {
    std::vector<std::string> args;
    if (argc < 3) args.push_back("doctor");
    for (int i = 2; i < argc; ++i) args.push_back(argv[i]);
    const std::string root = lsm::core::resolve_lsm_root();
    // Parity item 84: a plain `lsm runtime start <vm>` is a
    // normal start too, so run the OpenCore picker auto-boot
    // guard before the passthrough, as the Linux CLI does
    // (item 67 guarded only the daemon start paths). A VM
    // left at the offline-repair temporary picker value
    // would otherwise sit at the picker forever. Failure
    // never blocks the start; it is reported in the Linux
    // CLI's words.
    const std::string vm =
        lsm::runtime::picker_autoboot_cli_start_target(args);
    if (!vm.empty()) {
        std::string detail, perr;
        if (lsm::runtime::opencore_ensure_autoboot(root, vm, detail,
                                                   perr)) {
            if (!detail.empty()) std::cerr << detail << "\n";
        } else {
            std::cerr << lsm::runtime::
                             picker_autoboot_cli_failure_message(vm,
                                                                 perr)
                      << "\n";
        }
    }
    return run_reims_ctl_cli(root, args);
}
static int run_usb_cli(int argc, char** argv) {
    using namespace lsm::runtime;
    std::string sub = argc >= 3 ? argv[2] : "list";
    if (sub == "grant-permission") {
        std::cerr << "Error: 'lsm usb grant-permission' is a Linux udev step and "
                     "does not exist on Windows. Attach needs a compatible "
                     "WinUSB/UsbDk driver for the device instead; if attach "
                     "fails, install that driver, then retry 'lsm usb attach'.\n";
        return 1;
    }
    if (sub != "list" && sub != "attach" && sub != "detach") {
        std::cerr << "usage: lsm usb list|attach <key|vvvv:pppp|bus:address>|"
                     "detach <key|vvvv:pppp|bus:address>|grant-permission\n";
        return 2;
    }
    // Parity item 167: a missing selector is the usage error
    // before any device-list fetch (the Linux order), not the
    // fetch's daemon/USB-unavailable error.
    if (usb_cli_missing_selector(sub, argc >= 4)) {
        std::cerr << usb_cli_selector_usage(sub);
        return 2;
    }
    // Parity item 216: auto-start the daemon for the
    // three daemon subcommands, as Linux
    // ensure_daemon() does; grant-permission and usage
    // errors above start nothing.
    if (lsm::runtime::cli_daemon_autostart_usb_subcommand(
            sub) &&
        !cli_ensure_daemon()) {
        std::cerr << lsm::runtime::
                         kCliDaemonAutostartFailureMessage;
        return lsm::runtime::
            kCliDaemonAutostartFailureExitCode;
    }
    // Parity item 187: only `list` fetches the device list.
    // Attach/detach post the selector raw, as on Linux; the
    // daemon resolves it (key, vendor:product, bus:address,
    // legacy numeric, remembered variants) and its JSON is
    // the whole answer.
    if (!usb_cli_fetches_device_list(sub)) {
        std::string resp;
        if (!daemon_http("POST", "/api/usb/" + sub, argv[3], resp))
            return 1;
        std::cout << resp << "\n";
        return usb_cli_response_exit_code(resp);
    }
    std::string json;
    if (!daemon_http("GET", "/api/usb/devices", "", json)) return 1;
    std::vector<UsbCliDevice> devices;
    if (!usb_cli_parse_devices(json, devices)) {
        std::cout << json << "\n";
        return 1;
    }
    if (devices.empty())
        std::cout << "No USB devices found (hubs are not listed).\n";
    for (auto& d : devices) std::cout << usb_cli_format(d);
    std::cout << usb_cli_list_footer(json);
    return 0;
}
// Defined with the guest-session CLI below; shared ssh/scp spawning
// (Windows OpenSSH client, clear error when the feature is missing).
static int run_argv_wait(const std::vector<std::string>& argv);
static int guest_session_env_port(const char* wsm_name,
                                  const char* lsm_name, int fallback);
static std::string guest_ssh_target_vm();
static int guest_ssh_port_for_served_vm(const std::string& root,
                                        const std::string& vm);
static lsm::core::QmpUnixClient guest_qmp_client(const std::string& root,
                                                 const std::string& vm);

// `guest-agent install` mirrors Linux (parity item 30): with an SSH
// target configured it copies the payload into the booted guest and
// runs the in-guest installer over ssh.exe/scp.exe; without one it
// stages the agent ISO natively and the in-guest double-click stays
// explicit. btm-profile is a pure file write (shared with Linux via
// lsm/btm_profile.hpp); offline-repair posts to the daemon.
static int run_guest_agent_install_ssh(const std::string& target) {
    namespace fs = std::filesystem;
    using namespace lsm::runtime;
    std::string root = lsm::core::resolve_lsm_root();
    char exe_buf[MAX_PATH] = {};
    GetModuleFileNameA(nullptr, exe_buf, MAX_PATH);
    fs::path exe_dir = fs::path(exe_buf).parent_path();
    // Shared payload-dir walk (parity item 235, audit B-D3):
    // ancestor walk included, so a dev build inside a checkout
    // finds src/lsm-guest-agent.
    fs::path dir = lsm::runtime::find_guest_agent_payload_dir(
        lsm::runtime::guest_script_search_windows(root));
    if (dir.empty()) {
        std::cerr << "Error: guest-agent files not found; reinstall WSM.\n";
        return 1;
    }
    const std::string ssh_vm = guest_ssh_target_vm();
    int ssh_port = guest_ssh_port_for_served_vm(root, ssh_vm);
    {
        // Best effort, as on Linux and in guest-session: add loopback
        // SSH/agent forwards to an already-running VM. The Windows
        // QEMU command already forwards both, so failure here
        // (already forwarded, VM not running) is not an error.
        lsm::core::QmpUnixClient qmp = guest_qmp_client(root, ssh_vm);
        std::string resp;
        auto hostfwd = [&](int host_port, int guest_port) {
            qmp.execute("{\"execute\":\"human-monitor-command\","
                        "\"arguments\":{\"command-line\":\"hostfwd_add net0 "
                        "tcp:127.0.0.1:" +
                            std::to_string(host_port) + "-:" +
                            std::to_string(guest_port) + "\"}}",
                        resp, 1500);
        };
        hostfwd(ssh_port, 22);
        hostfwd(guest_session_env_port("WSM_AGENT_PORT", "LSM_AGENT_PORT",
                                       4445),
                4445);
    }
    std::string key = guest_agent_env_first(
        std::getenv("WSM_GUEST_SSH_KEY"), std::getenv("LSM_GUEST_SSH_KEY"));
    int rc = run_argv_wait(
        guest_agent_mkdir_argv("ssh.exe", ssh_port, key, target));
    if (rc != 0) return rc;
    // Copy individual files so the session-policy script rides along.
    for (std::string_view f : guest_agent_install_files()) {
        fs::path src = dir / std::string(f);
        std::error_code ec;
        if (!fs::exists(src, ec)) {
            // Alternate homes incl. prebuilt/ (audit B-D3), shared
            // with the Linux CLI.
            for (const auto& alt :
                 guest_agent_install_alt_candidates(dir, f)) {
                if (fs::exists(alt, ec)) { src = alt; break; }
            }
        }
        if (!fs::exists(src, ec)) continue;
        rc = run_argv_wait(guest_agent_scp_argv("scp.exe", ssh_port, key,
                                                target, src.string()));
        if (rc != 0) return rc;
    }
    rc = run_argv_wait(
        guest_agent_run_argv("ssh.exe", ssh_port, key, target));
    if (rc != 0) return rc;
    std::cout << "Guest agent installed over SSH.\n";
    // No Screen Recording grant cycle here: Windows WindowMode uses
    // QMP, not guest TCC (parity item 7), so unlike Linux there is
    // no temporary csr boot to run.
    std::cout << "For auto-login / sleep suppression on this imported "
                 "disk, run: lsm guest-session enable\n";
    return 0;
}
static int run_guest_agent_cli(int argc, char** argv) {
    std::string sub = argc >= 3 ? argv[2] : "";
    if (sub == "btm-profile") {
        std::filesystem::path out = argc >= 4
            ? std::filesystem::path(argv[3])
            : std::filesystem::path("com.lsm.btm-notifications.mobileconfig");
        if (argc > 4) {
            std::cerr << "usage: lsm guest-agent btm-profile [path]\n";
            return 2;
        }
        std::error_code ec;
        if (std::filesystem::exists(out, ec)) {
            std::cerr << lsm::runtime::btm_profile_exists_error(out.string());
            return 1;
        }
        std::ofstream f(out, std::ios::trunc);
        if (!f) { std::cerr << lsm::runtime::btm_profile_cannot_write_error(out.string()); return 1; }
        f << lsm::runtime::btm_notifications_profile();
        f.close();
        if (!f) { std::cerr << lsm::runtime::btm_profile_cannot_write_error(out.string()); return 1; }
        std::cout << lsm::runtime::btm_profile_wrote_message(out.string(), "WSM");
        return 0;
    }
    if (sub == "install") {
        // SSH route first, like Linux: WSM_GUEST_SSH_TARGET (LSM_*
        // alias accepted) names the booted guest's Remote Login.
        std::string target = lsm::runtime::guest_agent_env_first(
            std::getenv("WSM_GUEST_SSH_TARGET"),
            std::getenv("LSM_GUEST_SSH_TARGET"));
        if (!target.empty()) return run_guest_agent_install_ssh(target);
        // No SSH target: stage the agent ISO natively; macOS does not
        // auto-run it, so the in-guest step stays explicit (same note
        // as Linux).
        char arg0[] = "lsm";
        char arg1[] = "agent-iso";
        char arg2[] = "mount";
        char* fake_argv[] = {arg0, arg1, arg2, nullptr};
        const int rc = run_agent_iso_cli(3, fake_argv);
        if (rc != 0) return rc;
        std::cout << "Guest-agent ISO mounted for the next VM start. Boot macOS "
                     "and double-click install.command on the LSM_AGENT volume; "
                     "macOS does not auto-run it. With Remote Login enabled "
                     "in macOS, set WSM_GUEST_SSH_TARGET=user@127.0.0.1 and "
                     "re-run to install over SSH instead.\n";
        return 0;
    }
    if (sub == "offline-repair") {
        std::string user;
        for (int i = 3; i < argc; ++i) {
            std::string a = argv[i];
            if (a == "--user" && i + 1 < argc) user = argv[++i];
            else {
                std::cerr << "usage: lsm guest-agent offline-repair [--user USER]\n";
                return 2;
            }
        }
        // Parity item 216: auto-start the daemon, as
        // Linux ensure_daemon() does.
        if (!cli_ensure_daemon()) {
            std::cerr << lsm::runtime::
                             kCliDaemonAutostartFailureMessage;
            return lsm::runtime::
                kCliDaemonAutostartFailureExitCode;
        }
        const std::string body = user.empty()
            ? "{}" : "{\"user\":\"" + user + "\"}";
        std::string resp;
        if (!daemon_http("POST", "/api/guest/offline-repair", body, resp))
            return 1;
        std::cout << resp << "\n";
        if (resp.find("\"ok\":true") == std::string::npos) return 1;
        std::cout << lsm::runtime::repair_running_message();
        return 0;
    }
    std::cerr << lsm::runtime::guest_agent_usage_line();
    return 2;
}

// Guest session policy (auto-login / keep-awake), mirroring the Linux
// CLI. guest_session_policy_linux.cpp is plain C++ apart from exe_dir
// and is compiled on Windows too; ssh/scp are the Windows OpenSSH
// client (ssh.exe/scp.exe). The account password is prompted for only
// inside macOS over the interactive SSH terminal -- never accepted
// here. This is the imported-disk path: WSM_GUEST_SSH_TARGET (LSM_*
// alias accepted) names the guest SSH route. A fresh install sets
// auto-login up itself with the chosen account.
static int guest_session_env_port(const char* wsm_name, const char* lsm_name,
                                  int fallback) {
    for (const char* name : {wsm_name, lsm_name}) {
        const char* v = std::getenv(name);
        if (!v || !*v) continue;
        char* end = nullptr;
        long port = std::strtol(v, &end, 10);
        if (end && !*end && port >= 1024 && port <= 65535)
            return static_cast<int>(port);
        return fallback;
    }
    return fallback;
}

// Which VM the guest-session / guest-agent SSH route targets
// (parity item 73): the daemon's pinned served VM, read from
// GET /api/vms like the share note (item 72), not a fresh
// selected-vm resolution -- after selecting another VM
// (restart_required) the booted guest is still the served one.
// An explicit WSM_VM_NAME / LSM_VM_NAME names the target
// directly and wins; no daemon answer falls back to the
// resolution the next start serves.
static std::string guest_ssh_target_vm() {
    std::string vms_body;
    daemon_http("GET", "/api/vms", "", vms_body, true);
    const char* explicit_vm = std::getenv("WSM_VM_NAME");
    if (!explicit_vm || !*explicit_vm)
        explicit_vm = std::getenv("LSM_VM_NAME");
    return lsm::runtime::guest_ssh_target_vm(
        lsm::runtime::served_vm_from_vms_json(vms_body),
        lsm::core::resolve_vm_name(),
        explicit_vm ? explicit_vm : "");
}

// Guest SSH port for the target VM (parity items 46/73):
// explicit WSM_SSH_PORT/LSM_SSH_PORT wins, otherwise that VM's
// vm.toml ssh_port (the forward moves when 2222 is taken), not
// a hardcoded 2222.
static int guest_ssh_port_for_served_vm(const std::string& root,
                                        const std::string& vm) {
    namespace fs = std::filesystem;
    const fs::path toml = fs::path(root) / "runtime" / "reims-ctl" /
                          "vms" / vm / "vm.toml";
    std::ifstream in(toml, std::ios::binary);
    const std::string text((std::istreambuf_iterator<char>(in)),
                           std::istreambuf_iterator<char>());
    return lsm::runtime::resolve_guest_ssh_port(
        std::getenv("WSM_SSH_PORT"), std::getenv("LSM_SSH_PORT"), text);
}

// QMP client for the same target VM's best-effort hostfwd
// (parity item 73): the WSM_QMP_SOCKET / LSM_QMP_SOCKET dev
// override still wins, otherwise the target VM's socket --
// never a fresh selected-vm resolution.
static lsm::core::QmpUnixClient guest_qmp_client(const std::string& root,
                                                 const std::string& vm) {
    const std::string override_path = lsm::core::qmp_socket_env_override(
        std::getenv("WSM_QMP_SOCKET"), std::getenv("LSM_QMP_SOCKET"));
    if (!override_path.empty())
        return lsm::core::QmpUnixClient(override_path);
    namespace fs = std::filesystem;
    const fs::path vm_dir = fs::path(root) / "runtime" / "reims-ctl" /
                            "vms" / vm;
    return lsm::core::QmpUnixClient(
        lsm::core::qmp_socket_in_vm_dir(vm_dir.string(), '\\'));
}
static int run_argv_wait(const std::vector<std::string>& argv) {
    std::string cmdline;
    for (auto& a : argv) {
        if (!cmdline.empty()) cmdline += ' ';
        cmdline += quote_arg(a);
    }
    int rc = run_process_wait(cmdline, nullptr);
    if (rc < 0) {
        std::cerr << "Error: could not start '" << argv.front()
                  << "'; install the Windows OpenSSH Client optional "
                     "feature (Settings > System > Optional features), "
                     "then retry.\n";
        return 1;
    }
    return rc;
}
static int run_guest_session_cli(int argc, char** argv) {
    using namespace lsm::runtime;
    std::string sub = argc >= 3 ? argv[2] : "status";
    std::string user;
    bool replace = false;
    for (int i = 3; i < argc; ++i) {
        std::string a = argv[i];
        if (a == "--user" && i + 1 < argc) user = argv[++i];
        else if (a == "--replace-existing") replace = true;
        else {
            std::cerr << "Error: unknown guest-session argument: " << a << "\n";
            return 2;
        }
    }
    if (!user.empty() && !valid_guest_session_user(user)) {
        std::cerr << "Error: invalid macOS user name: " << user << "\n";
        return 2;
    }
    std::string root = lsm::core::resolve_lsm_root();
    const std::string ssh_vm = guest_ssh_target_vm();
    int ssh_port = guest_ssh_port_for_served_vm(root, ssh_vm);
    auto st = guest_session_host_status(root, ssh_port);
    if (sub == "script") {
        if (!st.script_present) {
            std::cerr << "Error: lsm-session-policy.sh was not found; reinstall WSM.\n";
            return 1;
        }
        std::cout << st.script_path << "\n";
        return 0;
    }
    if (sub == "status") {
        std::cout << guest_session_status_json(st, false, 0, "host-only") << "\n";
        std::cout << "Fresh installs configure auto-login automatically. "
                     "For an imported disk, run: lsm guest-session enable"
                  << (user.empty() ? "" : " --user " + user) << "\n";
        return st.script_present ? 0 : 1;
    }
    if (sub != "install-script" && sub != "enable" && sub != "disable" &&
        sub != "verify" && sub != "remote-status") {
        std::cerr << "usage: lsm guest-session status|script|install-script|"
                     "enable|disable|verify|remote-status [--user USER] "
                     "[--replace-existing]\n";
        return 2;
    }
    if (!st.script_present) {
        std::cerr << "Error: lsm-session-policy.sh was not found; reinstall WSM.\n";
        return 1;
    }
    if (!st.ssh_target_configured) {
        std::cerr << "Error: WSM_GUEST_SSH_TARGET is not set. Fresh "
                     "installs set this up automatically; for an "
                     "imported disk, enable SSH/Remote Login in the "
                     "guest, set "
                     "WSM_GUEST_SSH_TARGET=user@127.0.0.1 (and "
                     "WSM_GUEST_SSH_KEY if needed; the LSM_* names are "
                     "also accepted), then retry. Alternatively copy "
                  << st.script_path << " into macOS and run it there: "
                     "sh lsm-session-policy.sh enable. The password is "
                     "prompted for inside macOS only.\n";
        return 1;
    }
    {
        // Best effort, as on Linux: add loopback SSH/agent forwards to
        // an already-running VM. The Windows QEMU command already
        // forwards both, so failure here (already forwarded, VM not
        // running) is not an error.
        lsm::core::QmpUnixClient qmp = guest_qmp_client(root, ssh_vm);
        std::string resp;
        auto hostfwd = [&](int host_port, int guest_port) {
            qmp.execute("{\"execute\":\"human-monitor-command\","
                        "\"arguments\":{\"command-line\":\"hostfwd_add net0 "
                        "tcp:127.0.0.1:" +
                            std::to_string(host_port) + "-:" +
                            std::to_string(guest_port) + "\"}}",
                        resp, 1500);
        };
        hostfwd(ssh_port, 22);
        hostfwd(guest_session_env_port("WSM_AGENT_PORT", "LSM_AGENT_PORT", 4445),
                4445);
    }
    auto install_script = [&] {
        int rc = run_argv_wait(guest_session_mkdir_argv(st));
        if (rc != 0) return rc;
        return run_argv_wait(guest_session_scp_argv(st));
    };
    if (sub == "install-script") {
        int rc = install_script();
        if (rc == 0)
            std::cout << "Installed " << st.remote_script_path << " in macOS.\n";
        return rc;
    }
    // Always refresh the guest copy first so enable/disable/verify use this build.
    int rc = install_script();
    if (rc != 0) {
        std::cerr << "Error: could not copy the session-policy script into "
                     "macOS over SSH.\n";
        return rc;
    }
    std::string remote_cmd = sub == "verify" ? "verify-session"
                             : sub == "remote-status" ? "status" : sub;
    bool interactive = (sub == "enable" || sub == "disable");
    return run_argv_wait(
        guest_session_ssh_argv(st, remote_cmd, user, replace, interactive));
}
// Parity item 210: the fixed-arity Windows-only commands
// (snap-manager, qmp-reset-hold, relink-shortcuts,
// hide-runtime-windows, qmp-dump) refuse an argument past
// their documented form with the strict-parse line every
// other subcommand uses (shared lsm/windows_cli_args.hpp),
// exit 2, before any side effect -- a `--dry-run` no
// longer deletes shortcuts or resets the runtime.
// Returns 0 to proceed, 2 when the command was refused.
static int windows_cli_reject_extra_args(const std::string& cmd,
                                         std::size_t expected,
                                         int argc, char** argv) {
    std::vector<std::string> args;
    for (int i = 2; i < argc; ++i) args.emplace_back(argv[i]);
    const std::string err =
        lsm::runtime::windows_cli_unknown_argument(cmd, expected,
                                                   args);
    if (err.empty()) return 0;
    std::cerr << err;
    return 2;
}

// Parity item 217: argv and every
// narrow string in this process are
// UTF-8 (activeCodePage manifest),
// but the console still decodes
// input and encodes output in its
// own code page, so switch both to
// UTF-8 for this process and
// restore the saved pages on exit
// (shared decision in
// lsm/cli_console_codepage.hpp);
// the parent shell's console is
// left as it was found. With no
// console attached nothing changes.
static UINT g_saved_console_cp = 0;
static UINT g_saved_console_output_cp = 0;
static void restore_console_codepages() {
    if (lsm::runtime::console_codepage_restore_needed(
            g_saved_console_cp))
        SetConsoleCP(g_saved_console_cp);
    if (lsm::runtime::console_codepage_restore_needed(
            g_saved_console_output_cp))
        SetConsoleOutputCP(g_saved_console_output_cp);
}
static void install_utf8_console_codepages() {
    const UINT input_cp = GetConsoleCP();
    const UINT output_cp = GetConsoleOutputCP();
    const auto sw = lsm::runtime::console_codepage_switch(
        input_cp, output_cp);
    bool switched = false;
    if (sw.switch_input && SetConsoleCP(CP_UTF8)) {
        g_saved_console_cp = input_cp;
        switched = true;
    }
    if (sw.switch_output && SetConsoleOutputCP(CP_UTF8)) {
        g_saved_console_output_cp = output_cp;
        switched = true;
    }
    if (switched) std::atexit(restore_console_codepages);
}

int main(int argc, char** argv) {
    install_utf8_console_codepages();
    if (argc < 2) {
        print_usage();
        return 0;
    }

    std::string cmd = argv[1];

    if (cmd == "snap-manager" && argc >= 3) {
        // Parity item 210: an argument past <file> is
        // refused before the window is touched.
        if (int rc = windows_cli_reject_extra_args(cmd, 1, argc, argv))
            return rc;
        // Dev aid: captures the WSM Manager window (including WebView2 content) to a BMP.
        HWND h = FindWindowW(L"LsmNativeManagerWindow", nullptr);
        if (!h) { std::cerr << "WSM window not found\n"; return 1; }
        ShowWindow(h, SW_RESTORE); SetForegroundWindow(h); Sleep(500);
        RECT r{}; GetWindowRect(h, &r);
        int w = r.right - r.left, hh = r.bottom - r.top;
        // Parity item 203: a degenerate rect, a failed GDI
        // capture or an unwritable output file is exit 1 --
        // never a "WxH" success line over a BMP that was not
        // captured or not written.
        if (!lsm::runtime::snap_manager_geometry_ok(w, hh)) {
            std::cerr << "WSM window capture failed: degenerate window geometry "
                      << w << "x" << hh << "\n";
            return 1;
        }
        HDC screen = GetDC(nullptr), mem = CreateCompatibleDC(screen);
        HBITMAP bmp = screen && mem ? CreateCompatibleBitmap(screen, w, hh) : nullptr;
        bool blt = false;
        if (bmp) {
            SelectObject(mem, bmp);
            blt = BitBlt(mem, 0, 0, w, hh, screen, r.left, r.top, SRCCOPY) != FALSE;
        }
        BITMAPINFOHEADER bi{sizeof(bi), w, -hh, 1, 24, BI_RGB};
        int stride = ((w * 3 + 3) & ~3);
        std::vector<char> px(static_cast<size_t>(stride) * hh);
        int lines = bmp ? GetDIBits(mem, bmp, 0, hh, px.data(), reinterpret_cast<BITMAPINFO*>(&bi), DIB_RGB_COLORS) : 0;
        BITMAPFILEHEADER fh{0x4D42, static_cast<DWORD>(sizeof(fh) + sizeof(bi) + px.size()), 0, 0, sizeof(fh) + sizeof(bi)};
        bool captured = lsm::runtime::snap_manager_capture_ok(hh, blt, lines);
        bool written = captured && lsm::runtime::cli_write_binary_file(
            argv[2], {{&fh, sizeof(fh)}, {&bi, sizeof(bi)}, {px.data(), px.size()}});
        if (bmp) DeleteObject(bmp);
        if (mem) DeleteDC(mem);
        if (screen) ReleaseDC(nullptr, screen);
        if (!captured) {
            std::cerr << "WSM window capture failed\n";
            return 1;
        }
        if (!written) {
            std::cerr << lsm::runtime::cli_output_write_failure_message(
                "WSM window capture failed", argv[2]);
            return 1;
        }
        std::cout << w << "x" << hh << "\n";
        return 0;
    }

    if (cmd == "qmp" && argc >= 3) {
        // Dev aid: sends each argument as one raw QMP command on the runtime's socket.
        lsm::core::QmpUnixClient qmp;
        int rc = 0;
        for (int i = 2; i < argc; ++i) {
            std::string resp;
            bool ok = qmp.execute(argv[i], resp, 5000);
            std::cout << resp << "\n";
            if (!ok) rc = 1;
            Sleep(60);
        }
        return rc;
    }

    if (cmd == "qmp-reset-hold" && argc >= 4) {
        // Resets the runtime and keeps a key combination pressed through firmware start, e.g.
        // "meta_l+r" for OpenCore's Recovery hotkey. Usage: lsm qmp-reset-hold <combo> <seconds>
        // Parity item 200: the combo and hold time are
        // validated before QMP is touched (an invalid
        // argument is a usage error, exit 2, and resets
        // nothing), a failed reset exits 1 with no key
        // press after it, and the success line/exit 0
        // require every press to have been accepted --
        // never a held hotkey that was not held.
        // Parity item 210: an argument past <seconds> is
        // refused first, before the combo is even read --
        // `qmp-reset-hold meta_l+r 5 --dry-run` resets
        // nothing.
        if (int rc = windows_cli_reject_extra_args(cmd, 2, argc, argv))
            return rc;
        std::string combo = argv[2];
        std::vector<std::string> keys;
        uint64_t hold_ms = 0;
        if (!lsm::runtime::qmp_reset_hold_parse_combo(combo, keys) ||
            !lsm::runtime::qmp_reset_hold_parse_seconds(argv[3], hold_ms)) {
            std::cerr << lsm::runtime::qmp_reset_hold_usage();
            return 2;
        }
        lsm::core::QmpUnixClient qmp;
        std::string resp;
        if (!qmp.execute("{\"execute\":\"system_reset\"}", resp)) {
            std::cerr << lsm::runtime::qmp_reset_hold_reset_failure_message(resp);
            return lsm::runtime::qmp_reset_hold_exit_code(false, 0, 0);
        }
        std::string send_key =
            lsm::runtime::qmp_reset_hold_send_key_command(keys);
        ULONGLONG until = GetTickCount64() + hold_ms;
        int sent = 0;
        int failed = 0;
        while (GetTickCount64() < until) {
            if (qmp.execute(send_key, resp, 1500)) ++sent;
            else ++failed;
        }
        int rc = lsm::runtime::qmp_reset_hold_exit_code(true, sent, failed);
        if (rc != 0) {
            std::cerr << "QMP send-key failed (" << failed
                      << " of " << (sent + failed)
                      << " presses refused): " << resp << "\n";
            return rc;
        }
        std::cout << "reset, held " << combo << " (" << sent << " presses)\n";
        return 0;
    }

    if (cmd == "relink-shortcuts") {
        // Parity item 210: any argument is refused before
        // a shortcut is deleted -- `--dry-run` included.
        if (int rc = windows_cli_reject_extra_args(cmd, 0, argc, argv))
            return rc;
        // Re-creates every installed app's Start menu and Desktop shortcuts (used after upgrades).
        const std::string vm = cli_app_library_vm();
        lsm::runtime::AppRegistry reg = cli_apps_registry_for(vm);
        reg.load();
        int failed = 0;
        for (const auto& a : reg.list()) {
            // Scoped file plus the pre-per-VM legacy file, then
            // recreate only the VM-scoped shortcut.
            lsm::runtime::remove_app_shortcuts(a.name, a.id, vm);
            std::string ico = lsm::runtime::app_icon_cache_path(lsm::core::resolve_lsm_root(), a.id, ".ico");
            // Parity item 201: rebuild a missing/empty/stale
            // .ico from the current icon_path (usually the
            // apps-sync cached PNG), not only a missing one.
            // Parity item 233: a conversion that fails with
            // no usable .ico left makes the app FAILED (the
            // shortcut is still recreated, iconless, so an
            // upgrade does not drop the launcher) instead of
            // "linked" over an iconless shortcut.
            const bool refresh =
                lsm::runtime::app_icon_cache_refresh_needed(ico, a.icon_path);
            const bool converted = !refresh ||
                lsm::runtime::convert_icns_to_ico(a.icon_path, ico);
            const bool icon_failed =
                lsm::runtime::app_icon_shortcut_icon(
                    refresh, converted,
                    lsm::runtime::app_icon_cache_usable(ico)) ==
                lsm::runtime::AppIconShortcutIcon::ConversionFailed;
            std::string lnk;
            bool ok = lsm::runtime::create_app_start_menu_shortcut(a.name, a.id, ico, lnk, vm) &&
                      !icon_failed;
            if (!ok) ++failed;
            std::cout << (ok ? "linked  " : "FAILED  ") << a.name << "  " << lnk << "\n";
        }
        std::error_code ec;
        PWSTR p = nullptr;
        if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_Programs, 0, nullptr, &p))) {
            std::filesystem::path old = std::filesystem::path(p) / L"LSM Apps";
            if (std::filesystem::is_empty(old, ec)) std::filesystem::remove(old, ec);
        }
        CoTaskMemFree(p);
        // Parity item 203: any FAILED line makes the run
        // exit 1, so an upgrade script can tell a relink
        // that linked nothing from one that linked all.
        return lsm::runtime::relink_shortcuts_exit_code(failed);
    }

    if (cmd == "hide-runtime-windows") {
        // Parity item 210: any argument is refused before
        // a window is moved.
        if (int rc = windows_cli_reject_extra_args(cmd, 0, argc, argv))
            return rc;
        // The macOS runtime must never be visible to the user: hide any window owned by QEMU.
        // Parity item 229: every Win32 result is checked (shared
        // lsm/windows_cli_exit.hpp). A failed enumeration or a
        // window that could not be parked is exit 1, not a
        // "Hidden N" success line over a still-visible window;
        // no runtime process is the honest Hidden 0 success.
        lsm::runtime::HideRuntimeWindowsResult result;
        std::vector<DWORD> pids;
        HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
        PROCESSENTRY32W pe{}; pe.dwSize = sizeof(pe);
        if (snap != INVALID_HANDLE_VALUE && Process32FirstW(snap, &pe)) {
            do { if (_wcsicmp(pe.szExeFile, L"qemu-system-x86_64.exe") == 0) pids.push_back(pe.th32ProcessID); }
            while (Process32NextW(snap, &pe));
            // The loop ends on ERROR_NO_MORE_FILES; anything else
            // is a partial process list that could miss a QEMU.
            result.processes_enumerated =
                GetLastError() == ERROR_NO_MORE_FILES;
        }
        if (snap != INVALID_HANDLE_VALUE) CloseHandle(snap);
        if (!result.processes_enumerated) {
            std::cerr << lsm::runtime::hide_runtime_windows_failure_message(result);
            return lsm::runtime::hide_runtime_windows_exit_code(result);
        }
        struct Ctx { std::vector<DWORD>* pids; lsm::runtime::HideRuntimeWindowsResult* result; } ctx{&pids, &result};
        // No runtime process: nothing to park, and no window
        // enumeration to fail (the daemon loop returns here too).
        result.windows_enumerated = pids.empty() || EnumWindows([](HWND h, LPARAM l) -> BOOL {
            auto* c = reinterpret_cast<Ctx*>(l);
            DWORD pid = 0; GetWindowThreadProcessId(h, &pid);
            // Hiding the window stalls reims-vgpu's presenter (no swapchain -> the guest display stops).
            // Instead keep it shown but off-screen, out of the taskbar and Alt+Tab, and click-through.
            for (DWORD p : *c->pids) if (p == pid) {
                bool class_read = false, style_read = false,
                     style_written = false, rect_read = false,
                     moved = false, gone = false;
                wchar_t cls[64]{};
                class_read = GetClassNameW(h, cls, 64) > 0;
                if (!class_read)
                    gone = GetLastError() == ERROR_INVALID_WINDOW_HANDLE;
                else if (wcscmp(cls, L"IME") == 0 || wcscmp(cls, L"MSCTFIME UI") == 0)
                    continue;
                LONG_PTR ex = 0;
                if (class_read) {
                    // Zero is a valid style and a valid previous
                    // style; only GetLastError tells failure apart.
                    SetLastError(0);
                    ex = GetWindowLongPtrW(h, GWL_EXSTYLE);
                    style_read = ex != 0 || GetLastError() == 0;
                    if (!style_read)
                        gone = GetLastError() == ERROR_INVALID_WINDOW_HANDLE;
                }
                if (style_read) {
                    ex = (ex | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE | WS_EX_TRANSPARENT) & ~WS_EX_APPWINDOW;
                    SetLastError(0);
                    style_written = SetWindowLongPtrW(h, GWL_EXSTYLE, ex) != 0 ||
                                    GetLastError() == 0;
                    if (!style_written)
                        gone = GetLastError() == ERROR_INVALID_WINDOW_HANDLE;
                }
                RECT r{};
                if (style_written) {
                    rect_read = GetWindowRect(h, &r) != FALSE;
                    if (!rect_read)
                        gone = GetLastError() == ERROR_INVALID_WINDOW_HANDLE;
                }
                if (rect_read) {
                    moved = SetWindowPos(h, HWND_BOTTOM, -32000, -32000, r.right - r.left, r.bottom - r.top,
                                         SWP_NOACTIVATE | SWP_SHOWWINDOW | SWP_FRAMECHANGED) != FALSE;
                    if (!moved)
                        gone = GetLastError() == ERROR_INVALID_WINDOW_HANDLE;
                }
                lsm::runtime::hide_runtime_windows_record(
                    *c->result,
                    lsm::runtime::hide_runtime_window_outcome(
                        class_read, style_read, style_written,
                        rect_read, moved, gone));
            }
            return TRUE;
        }, reinterpret_cast<LPARAM>(&ctx)) != FALSE;
        std::cout << "Hidden " << result.hidden << " runtime window(s) across " << pids.size() << " runtime process(es).\n";
        std::cerr << lsm::runtime::hide_runtime_windows_failure_message(result);
        return lsm::runtime::hide_runtime_windows_exit_code(result);
    }

    if (cmd == "doctor") {
        auto report = lsm::core::probe_host_system(lsm::core::resolve_lsm_root() + "");
        std::cout << lsm::core::host_report_to_json(report) << "\n";
        // Parity item 230: a Vulkan device below 1.3 is not
        // ready, however well it enumerates; name it on stderr
        // (stdout stays the JSON report) and exit 1.
        if (!lsm::core::gpu_vulkan_ready(report.primary_gpu)) {
            std::cerr << lsm::core::vulkan_requirement_message(report.primary_gpu) << "\n";
        }
        return (report.whpx.partition_create_verified &&
                lsm::core::gpu_vulkan_ready(report.primary_gpu)) ? 0 : 1;
    }

    if (cmd == "vm-cmd") {
        lsm::core::VmManager vm;
        lsm::core::VmConfig cfg;
        std::cout << vm.build_qemu_command(cfg) << "\n";
        return 0;
    }

    if (cmd == "inspect" && argc >= 3) {
        lsm::runtime::AppBundleInfo info;
        std::string err;
        if (!lsm::runtime::inspect_macos_app(argv[2], info, err)) {
            std::cerr << "Error: " << err << "\n";
            return 1;
        }
        std::cout << "Name:       " << info.name << "\n"
                  << "Bundle ID:  " << info.id << "\n"
                  << "Version:    " << info.version << "\n"
                  << "Min macOS:  " << info.min_macos << "\n"
                  << "Arch:       " << lsm::runtime::arch_to_string(info.arch) << "\n"
                  << "ARM64 JIT:  " << (info.requires_arm64_translation ? "required" : "native x86_64") << "\n"
                  << "Executable: " << info.executable_path << "\n";
        return 0;
    }

    if (cmd == "apps") {
        lsm::runtime::AppRegistry reg =
            cli_apps_registry_for(cli_app_library_vm());
        reg.load();
        std::cout << reg.to_json();
        return 0;
    }

    if (cmd == "apps-sync") {
        // Mirror of the Linux CLI: discover guest apps over SSH into
        // the registry `lsm apps`/the daemon read, creating no
        // shortcuts, into the target VM's per-VM library. The SSH
        // route may come from WSM_GUEST_SSH_TARGET/WSM_GUEST_SSH_KEY (LSM_*
        // aliases accepted) for imported disks; a fresh install
        // records guest-ssh-<vm>.conf with the chosen account, and
        // that per-VM config file is honoured first, as on Linux.
        std::string root = lsm::core::resolve_lsm_root();
        // The booted guest is the daemon's pinned served VM, not
        // a fresh selected-vm resolution (parity item 74, like
        // items 72/73): route and library both target it, an
        // explicit WSM_VM_NAME / LSM_VM_NAME still wins, and no
        // daemon answer falls back to the resolution.
        std::string vms_body;
        daemon_http("GET", "/api/vms", "", vms_body, true);
        const char* explicit_vm = std::getenv("WSM_VM_NAME");
        if (!explicit_vm || !*explicit_vm)
            explicit_vm = std::getenv("LSM_VM_NAME");
        std::string vm = lsm::runtime::apps_sync_target_vm(
            lsm::runtime::served_vm_from_vms_json(vms_body),
            lsm::core::resolve_vm_name(),
            explicit_vm ? explicit_vm : "");
        lsm::runtime::AppRegistry reg = cli_apps_registry_for(vm);
        int synced = 0;
        std::string err;
        // Same route resolution the daemon's /api/apps/sync-guest
        // endpoint uses (per-VM config first, then the environment;
        // vm.toml ssh_port overrides the environment port).
        auto route = lsm::runtime::resolve_guest_apps_sync_route(root, vm);
        int port = route.ssh_port;
        std::string target = route.target, key = route.key;
        bool ok = !target.empty()
            ? lsm::runtime::sync_guest_apps(reg, port, target, key, synced, err)
            : (err = "App sync is not connected for " + vm +
                     " yet. Enable Remote Login in macOS and set "
                     "WSM_GUEST_SSH_TARGET=user@127.0.0.1 (and "
                     "WSM_GUEST_SSH_KEY if needed; the LSM_* names are "
                     "also accepted), then retry.",
               false);
        if (!ok) {
            std::cerr << "Error: " << err << "\n";
            return 1;
        }
        std::cout << lsm::runtime::apps_sync_success_message(
            synced, vm);
        std::cout << reg.to_json();
        return 0;
    }

    if (cmd == "app-shortcut" && argc >= 3) {
        // Mirror of the Linux CLI: one registered app's shortcut, on
        // request only (apps-sync/launch never create shortcuts).
        // Windows form is the VM-scoped "App (VM).lnk" on the Start
        // menu + Desktop via lsmlaunch --vm (item 20), from the
        // target VM's per-VM library (items 19/75: the library
        // apps-sync writes, shortcut embeds that same VM).
        const std::string vm = cli_app_library_vm();
        lsm::runtime::AppRegistry reg = cli_apps_registry_for(vm);
        reg.load();
        lsm::runtime::AppBundleInfo info;
        if (!reg.find(argv[2], info)) {
            std::cerr << "Error: app is not registered yet; run "
                         "'lsm apps-sync' first.\n";
            return 1;
        }
        std::string ico = lsm::runtime::app_icon_cache_path(
            lsm::core::resolve_lsm_root(), info.id, ".ico");
        // Parity item 201: as relink-shortcuts -- a stale
        // .ico is rebuilt from the current icon_path.
        // Parity item 233: a conversion that fails with no
        // usable .ico left is refused by name, exit 1,
        // before any shortcut is created, instead of an
        // iconless shortcut reported as success; no source
        // icon keeps the Linux iconless shortcut.
        const bool refresh =
            lsm::runtime::app_icon_cache_refresh_needed(ico, info.icon_path);
        const bool converted = !refresh ||
            lsm::runtime::convert_icns_to_ico(info.icon_path, ico);
        if (lsm::runtime::app_icon_shortcut_icon(
                refresh, converted,
                lsm::runtime::app_icon_cache_usable(ico)) ==
            lsm::runtime::AppIconShortcutIcon::ConversionFailed) {
            std::cerr << "Error: "
                      << lsm::runtime::app_icon_conversion_failure_message()
                      << ".\n";
            return 1;
        }
        if (!std::filesystem::exists(ico)) ico.clear();
        std::string out;
        if (!lsm::runtime::create_app_desktop_shortcut(
                info.name, info.id, ico, out, vm)) {
            std::cerr << "Error: could not create desktop shortcut.\n";
            return 1;
        }
        std::cout << "Desktop shortcut: " << out << "\n";
        return 0;
    }

    if ((cmd == "import" || cmd == "open") && argc >= 3) {
        // Linux contract (parity item 155): import and open
        // (the Explorer double-click handler) are one path --
        // register the app, create no shortcut, and answer
        // the Linux lines. A shortcut stays the explicit
        // `lsm app-shortcut` operation.
        const std::string vm = cli_app_library_vm();
        lsm::runtime::AppRegistry reg = cli_apps_registry_for(vm);
        reg.load();
        lsm::runtime::AppBundleInfo info;
        std::string err;
        if (!reg.register_app(argv[2], info, err)) {
            std::cerr << "Import failed: " << err << "\n";
            return 1;
        }
        std::string ico_out = lsm::runtime::app_icon_cache_path(lsm::core::resolve_lsm_root(), info.id, ".ico");
        // Parity item 269: the import still succeeds, but
        // a failed icon conversion is named instead of
        // discarded over a missing/stale cached .ico.
        if (!info.icon_path.empty()) {
            const bool converted =
                lsm::runtime::convert_icns_to_ico(info.icon_path, ico_out);
            const std::string warning =
                lsm::runtime::app_icon_cache_warning(
                    info.name,
                    lsm::runtime::app_icon_cache_warm(
                        true, converted,
                        lsm::runtime::app_icon_cache_usable(ico_out)));
            if (!warning.empty())
                std::cerr << "Warning: " << warning << ".\n";
        }
        std::cout << lsm::runtime::app_import_success_message(
            info.name, info.id,
            lsm::runtime::arch_to_string(info.arch));
        return 0;
    }

    if (cmd == "register-shell") {
        // The handler is lsmlaunch.exe --install beside this
        // executable (parity item 57), the same target the daemon
        // registers -- never a build-tree lsm.exe under the data
        // root, which an installed PC does not have and which
        // does not handle --install. Refuse to overwrite working
        // associations when the launcher is missing.
        wchar_t me[32768]{};
        const DWORD n = GetModuleFileNameW(nullptr, me, 32768);
        // Same narrow conversion the daemon registers, so the
        // registry value is byte-identical either way.
        const std::string self =
            (n > 0 && n < 32768)
                ? std::filesystem::path(me).string()
                : std::string{};
        const std::string launcher =
            lsm::runtime::shell_association_launcher_path(self);
        std::error_code ec;
        if (launcher.empty() ||
            !std::filesystem::is_regular_file(launcher, ec)) {
            std::cerr << "Shell registration failed: lsmlaunch.exe "
                         "not found next to lsm.exe: "
                      << (launcher.empty() ? std::string("(unknown)")
                                           : launcher)
                      << "\n";
            return 1;
        }
        std::string err;
        if (!lsm::runtime::register_windows_shell_associations(launcher, err)) {
            std::cerr << "Shell registration failed: " << err << "\n";
            return 1;
        }
        std::cout << "Registered Windows Explorer double-click handlers for .dmg, .pkg, and .app (HKCU): "
                  << launcher << " --install\n";
        return 0;
    }

    if (cmd == "desktop-shortcut") {
        // Mirror of the Linux CLI: create/update the Manager
        // shortcut on the desktop ("WSM.lnk", the installer's
        // name; a foreign WSM.lnk is never overwritten).
        std::string path, err;
        if (!lsm::runtime::create_manager_desktop_shortcut(path, err)) {
            std::cerr << "Desktop shortcut failed: " << err << "\n";
            return 1;
        }
        std::cout << "Desktop shortcut: " << path << "\n";
        return 0;
    }

    if (cmd == "qmp-status") {
        lsm::core::QmpUnixClient qmp;
        std::string resp;
        if (!qmp.execute("{\"execute\":\"query-status\"}", resp)) {
            std::cerr << lsm::runtime::qmp_status_failure_message(
                resp);
            return 1;
        }
        std::cout << resp << "\n";
        return 0;
    }

    if (cmd == "qmp-type" &&
        lsm::runtime::qmp_type_cli_has_text(argc)) {
        // Linux contract (parity item 85): every argument is
        // joined with single spaces and typed exactly as given
        // -- no Ctrl+C prefix, no appended newline -- and the
        // exit code is the typing result, never a success claim
        // for text that was not typed. With no text the guard
        // falls through to the generic usage print and exit 2,
        // like Linux (parity item 190).
        std::vector<std::string> args;
        for (int i = 2; i < argc; ++i) args.emplace_back(argv[i]);
        lsm::core::QmpUnixClient qmp;
        if (!qmp.type_ascii_text(
                lsm::runtime::qmp_type_cli_text(args))) {
            std::cerr << lsm::runtime::qmp_type_cli_failure_message();
            return 1;
        }
        return 0;
    }

    if (cmd == "qmp-dump" && argc >= 3) {
        // Parity item 210: an argument past <file> is
        // refused before QMP is asked for a screendump.
        if (int rc = windows_cli_reject_extra_args(cmd, 1, argc, argv))
            return rc;
        lsm::core::QmpUnixClient qmp;
        std::string ppm = lsm::core::resolve_lsm_root() + "\\cache\\tmp\\cli_screendump.ppm";
        std::string err;
        if (!qmp.capture_screendump_ppm(ppm, err)) {
            std::cerr << "QMP screendump failed: " << err << "\n";
            return 1;
        }
        std::vector<uint8_t> bmp;
        if (!lsm::core::ppm_file_to_bmp_bytes(ppm, bmp)) {
            std::cerr << "PPM -> BMP conversion failed\n";
            return 1;
        }
        // Parity item 203: an unwritable output path is
        // exit 1, not a "Captured" line over no file.
        if (!lsm::runtime::cli_write_binary_file(
                argv[2], {{bmp.data(), bmp.size()}})) {
            std::cerr << lsm::runtime::cli_output_write_failure_message(
                "QMP screendump failed", argv[2]);
            return 1;
        }
        std::cout << "Captured headless setup frame to " << argv[2] << " (" << bmp.size() << " bytes)\n";
        return 0;
    }

    if (cmd == "bench") {
        lsm::compositor::RootlessCompositor comp;
        std::string err;
        if (!comp.start({}, err)) {
            std::cerr << "Compositor start failed: " << err << "\n";
            return 1;
        }
        std::cout << "Benchmarking DirectComposition on " << comp.gpu_adapter_name() << " (1920x1080, 120 frames)...\n";
        auto full = comp.benchmark_present(1920, 1080, 120, false);
        auto dirty = comp.benchmark_present(1920, 1080, 120, true);
        std::cout << "  Full-frame 1080p : avg=" << full.avg_us << " us, p50=" << full.p50_us
                  << " us, p99=" << full.p99_us << " us (" << full.fps << " FPS)\n"
                  << "  Dirty-rect 128x64: avg=" << dirty.avg_us << " us, p50=" << dirty.p50_us
                  << " us, p99=" << dirty.p99_us << " us (" << dirty.fps << " FPS)\n";
        comp.stop();
        return lsm::runtime::bench_exit_code(full.frames,
                                             dirty.frames);
    }

    if (cmd == "compositor-verify") {
        lsm::compositor::RootlessCompositor comp;
        std::string err;
        if (!comp.start({}, err)) {
            std::cerr << "Compositor start failed: " << err << "\n";
            return 1;
        }
        std::cout << "DirectComposition initialized on GPU: " << comp.gpu_adapter_name() << "\n";

        lsm::proto::WindowDescriptor desc{};
        desc.window_id = 1001;
        desc.pid = GetCurrentProcessId();
        desc.bounds = {120, 120, 640, 360};
        desc.visible = 1;
        // Parity item 231: the create only queues a
        // message to the compositor pump thread (Linux
        // creates synchronously and exits 1 on failure
        // before presenting). Check that it queued, then
        // poll the actual window list for the verify
        // window instead of guessing with a fixed
        // 150 ms sleep that a slow pump thread had
        // created it -- that failed healthy compositors
        // and misreported create/window failures as a
        // generic present failure.
        const bool create_queued = comp.create_or_update_window(
            desc, "WSM DirectComposition Hardware Surface Check");
        bool window_appeared = false;
        if (create_queued) {
            for (int attempt = 0;
                 attempt < lsm::runtime::
                               kCompositorVerifyWindowWaitAttempts;
                 ++attempt) {
                for (const auto& win : comp.list_windows())
                    if (win.window_id == desc.window_id)
                        window_appeared = true;
                if (window_appeared) break;
                Sleep(lsm::runtime::
                          kCompositorVerifyWindowWaitIntervalMs);
            }
        }
        if (!create_queued || !window_appeared) {
            const auto outcome =
                lsm::runtime::compositor_verify_outcome(
                    create_queued, window_appeared, false);
            std::cerr << lsm::runtime::
                             compositor_verify_failure_message(
                                 outcome);
            // A create that lands after the wait must
            // not outlive the verdict; the destroy
            // queues behind it on the pump thread.
            comp.destroy_window(1001);
            comp.stop();
            return lsm::runtime::compositor_verify_exit_code(
                outcome);
        }

        std::vector<uint8_t> pixels(640u * 360u * 4u, 0xFF);
        for (uint32_t y = 0; y < 360; ++y) {
            for (uint32_t x = 0; x < 640; ++x) {
                size_t idx = (y * 640u + x) * 4u;
                pixels[idx + 0] = static_cast<uint8_t>((x * 255) / 640); // B
                pixels[idx + 1] = static_cast<uint8_t>((y * 255) / 360); // G
                pixels[idx + 2] = 48;                                    // R
                pixels[idx + 3] = 255;                                   // A
            }
        }
        bool presented = comp.present_bgra_frame(1001, 640, 360, 640 * 4, pixels.data());
        auto wins = comp.list_windows();
        std::cout << "Presented hardware frame: " << (presented ? "OK" : "FAIL")
                  << " | Active windows: " << wins.size() << "\n";
        const auto outcome =
            lsm::runtime::compositor_verify_outcome(
                create_queued, window_appeared, presented);
        if (!presented)
            std::cerr << lsm::runtime::
                             compositor_verify_failure_message(
                                 outcome);
        Sleep(250);
        // Best-effort on purpose (parity item
        // 287): stop() follows immediately and
        // its pump cleanup destroys every
        // tracked window.
        comp.destroy_window(1001);
        Sleep(100);
        comp.stop();
        return lsm::runtime::compositor_verify_exit_code(
            outcome);
    }

    if (cmd == "audio-verify") {
        lsm::services::WasapiAudioBridge audio;
        if (!audio.initialize(48000, 2)) {
            std::cerr << "WASAPI initialization failed.\n";
            return 1;
        }
        std::cout << "WASAPI initialized on endpoint: " << audio.device_name() << "\n";
        std::vector<float> silence(480 * 2, 0.0f);
        bool ok = audio.write_float_pcm(silence.data(), 480);
        std::cout << "PCM buffer submission: " << (ok ? "OK" : "FAIL") << "\n";
        audio.shutdown();
        return ok ? 0 : 1;
    }

    if (cmd == "help" || cmd == "--help" || cmd == "-h") { print_usage(); return 0; }
    if (cmd == "--version" || cmd == "version") { std::cout << lsm::kLsmVersion << "\n"; return 0; }
    if (cmd == "smbios") return run_smbios_cli(argc, argv);
    if (cmd == "disk") return run_disk_cli(argc, argv);
    if (cmd == "vm") return run_vm_cli(argc, argv);
    if (cmd == "agent-iso") return run_agent_iso_cli(argc, argv);
    if (cmd == "display-mode") return run_display_mode_cli(argc, argv);
    if (cmd == "display-scale") return run_display_scale_cli(argc, argv);
    if (cmd == "display-backend") return run_display_backend_cli(argc, argv);
    if (cmd == "setup") return run_setup_cli(argc, argv);
    if (cmd == "setup-progress") return run_setup_progress_cli(argc, argv);
    if (cmd == "manager") return run_manager_cli(argc, argv);
    if (cmd == "daemon") return run_daemon_cli(argc, argv);
    if (cmd == "runtime" || cmd == "reims") return run_runtime_cli(argc, argv);
    if (cmd == "share") return run_share_cli(argc, argv);
    if (cmd == "launch" && argc >= 3) return run_launch_cli(argv[2]);
    if (cmd == "usb") return run_usb_cli(argc, argv);
    if (cmd == "guest-agent") return run_guest_agent_cli(argc, argv);
    if (cmd == "guest-session") return run_guest_session_cli(argc, argv);

    // Linux contract (parity item 103): an
    // unknown command, or a known command
    // missing its required argument, is a
    // usage error (exit 2, like every
    // subcommand handler), not a runtime
    // failure (exit 1).
    print_usage();
    return lsm::runtime::cli_usage_exit_code(cmd);
}
