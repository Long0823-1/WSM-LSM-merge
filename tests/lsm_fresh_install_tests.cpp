// Fresh-install account/locale contract, identical on Linux and
// Windows: user-chosen settings validate and reach the offline
// payload, the password is never persisted in state/settings JSON,
// and the recorded account resolves per-VM (guest-ssh config first,
// then fresh-install state, then the historical fixed "lsm").
#include "lsm/fresh_install.hpp"
#include "lsm/reims_create_args.hpp"
#include "lsm/guest_user.hpp"
#include "lsm/runtime_desktop.hpp"

#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>

namespace fs = std::filesystem;
using namespace lsm::runtime;

#define CHECK(cond) do { \
    if (!(cond)) { \
        std::cerr << "CHECK FAILED at line " << __LINE__ << ": " #cond "\n"; \
        return 1; \
    } \
} while (0)

static std::string read_all(const fs::path& p) {
    std::ifstream f(p, std::ios::binary);
    return std::string((std::istreambuf_iterator<char>(f)),
                       std::istreambuf_iterator<char>());
}
static void write_all(const fs::path& p, const std::string& data) {
    std::error_code ec;
    fs::create_directories(p.parent_path(), ec);
    std::ofstream(p, std::ios::binary | std::ios::trunc) << data;
}
static void set_asset_env(const std::string& value) {
#ifdef _WIN32
    _putenv_s("LSM_FRESH_INSTALL_ASSET_DIR", value.c_str());
#else
    setenv("LSM_FRESH_INSTALL_ASSET_DIR", value.c_str(), 1);
#endif
}

int main() {
    std::error_code ec;
    fs::path root = fs::temp_directory_path(ec) / "lsm-fresh-install-tests";
    fs::remove_all(root, ec);
    fs::create_directories(root, ec);
    const std::string r = root.string();

    // --- reims-ctl create --prev-lang compatibility ---
    // Older reims-ctl offered it; the pinned Windows runtime build
    // dropped it, and passing it blind failed Stage 2/10 before any
    // download on a clean PC (DESKTOP-AQUBLRL, 2026-12-28).
    CHECK(reims_create_supports_prev_lang(
        "Options:\n      --prev-lang <PREV_LANG>  Installer language\n"));
    CHECK(reims_create_prev_lang_arg(
              "      --prev-lang <PREV_LANG>\n", "ja-JP") ==
          " --prev-lang ja-JP:0");
    CHECK(!reims_create_supports_prev_lang(
        "Usage: reims-ctl.exe create [OPTIONS] [NAME]\n"
        "      --macos <VERSION>\n      --offline\n"));
    CHECK(reims_create_prev_lang_arg(
              "Usage: reims-ctl.exe create [OPTIONS] [NAME]\n", "ja-JP")
              .empty());
    CHECK(reims_create_prev_lang_arg("--prev-lang <PREV_LANG>", "").empty());
    CHECK(reims_create_prev_lang_arg("", "ja-JP").empty());

    // --- settings parsing / validation (same strings as Linux) ---
    FreshInstallSettings st;
    std::string e;
    CHECK(parse_fresh_install_settings_json(
        "{\"username\":\"taro\",\"display_name\":\"Taro Yamada\","
        "\"password\":\"fixture-pw-1\",\"language\":\"en-GB\",\"region\":\"GB\","
        "\"keyboard\":\"com.apple.keylayout.British\","
        "\"timezone\":\"Europe/London\"}", st, e));
    CHECK(st.username == "taro" && st.language == "en-GB" && st.region == "GB");
    CHECK(st.keyboard == "com.apple.keylayout.British");
    CHECK(st.timezone == "Europe/London");
    CHECK(fresh_install_settings_json(st).find("fixture-pw-1") == std::string::npos);
    // Defaults only fill absent fields.
    FreshInstallSettings d;
    CHECK(parse_fresh_install_settings_json(
        "{\"username\":\"alice\",\"password\":\"abcd\"}", d, e));
    CHECK(d.language == "ja-JP" && d.region == "JP" && d.timezone == "Asia/Tokyo");
    CHECK(d.display_name == "alice");
    // Invalid values are refused before any install starts, password wiped.
    for (const char* bad : {
             "{\"username\":\"Root\",\"password\":\"abcd\"}",
             "{\"username\":\"alice\",\"password\":\"abc\"}",
             "{\"username\":\"alice\",\"password\":\"abcd\",\"language\":\"not a tag\"}",
             "{\"username\":\"alice\",\"password\":\"abcd\",\"region\":\"JPN\"}",
             "{\"username\":\"alice\",\"password\":\"abcd\",\"keyboard\":\"bad;id\"}",
             "{\"username\":\"alice\",\"password\":\"abcd\",\"timezone\":\"../etc/passwd\"}",
             "{\"language\":\"en-US\",\"region\":\"US\"}"}) {
        FreshInstallSettings b;
        CHECK(!parse_fresh_install_settings_json(bad, b, e));
        CHECK(b.password.empty());
        CHECK(!e.empty());
    }

    // --- per-VM state: non-secret fields only ---
    FreshInstallState state;
    state.origin = "fresh";
    state.phase = "prepared";
    state.settings = st;
    CHECK(save_fresh_install_state(r, "Tahoe", state, e));
    const std::string state_text =
        read_all(root / "runtime/config/fresh-install-Tahoe.state");
    CHECK(state_text.find("fixture-pw-1") == std::string::npos);
    CHECK(state_text.find("username=taro") != std::string::npos);
    CHECK(state_text.find("language=en-GB") != std::string::npos);

    // --- guest user resolution ---
    // Nothing recorded: historical fixed account.
    CHECK(resolve_guest_user(r, "Other") == "lsm");
    CHECK(recorded_guest_user(r, "Other").empty());
    // Fresh-install state names the chosen account for its VM only.
    CHECK(resolve_guest_user(r, "Tahoe") == "taro");
    CHECK(resolve_guest_user(r, "Tahoe-2") == "lsm");
    // guest-ssh config wins over state.
    CHECK(save_guest_ssh_config(r, "Tahoe", "taro2@127.0.0.1",
                                "/keys/id_ed25519", "taro2"));
    CHECK(resolve_guest_user(r, "Tahoe") == "taro2");
    CHECK(resolve_guest_user(r, "Tahoe-2") == "lsm");
    // A guest-ssh file naming another VM is never attributed here.
    write_all(root / "runtime/config/guest-ssh-Tahoe-2.conf",
              "vm=SomeoneElse\ntarget=mallory@127.0.0.1\nuser=mallory\n");
    CHECK(resolve_guest_user(r, "Tahoe-2") == "lsm");
    // Legacy unscoped file: only an explicit vm= match counts.
    write_all(root / "runtime/config/guest-ssh.conf",
              "vm=Legacy\ntarget=legacy@127.0.0.1\nuser=legacy\n");
    CHECK(resolve_guest_user(r, "Legacy") == "legacy");
    CHECK(resolve_guest_user(r, "Tahoe-2") == "lsm");
    // Imported origin does not name an install account.
    FreshInstallState imported;
    imported.origin = "imported";
    imported.phase = "manual";
    imported.settings.username = "importeduser";
    CHECK(save_fresh_install_state(r, "Imported", imported, e));
    CHECK(resolve_guest_user(r, "Imported") == "lsm");
    // Invalid recorded users fall back instead of reaching a shell.
    write_all(root / "runtime/config/guest-ssh-Bad.conf",
              "vm=Bad\ntarget=bad;rm@127.0.0.1\nuser=bad;rm\n");
    CHECK(resolve_guest_user(r, "Bad") == "lsm");
    // An invalid user= with a valid target prefix uses the target.
    write_all(root / "runtime/config/guest-ssh-Bad2.conf",
              "vm=Bad2\ntarget=taro@127.0.0.1\nuser=bad;rm\n");
    CHECK(resolve_guest_user(r, "Bad2") == "taro");
    CHECK(!valid_guest_username("bad;rm"));
    CHECK(valid_guest_username("taro-2_x.y"));

    // --- parity item 79: imported origin recorded per-VM ---
    {
        fs::path oroot = root / "origin";
        fs::create_directories(oroot, ec);
        const std::string o = oroot.string();
        // Nothing recorded: unknown for current and other alike.
        CHECK(load_vm_origin(o, "Tahoe", true).origin == "unknown");
        CHECK(load_vm_origin(o, "Tahoe", false).origin == "unknown");
        CHECK(load_vm_origin(o, "Tahoe", true).phase.empty());
        // Import marks only the destination VM.
        CHECK(mark_imported_install(o, "Imported", e));
        CHECK(load_vm_origin(o, "Imported", false).origin == "imported");
        CHECK(load_vm_origin(o, "Imported", false).phase == "manual");
        CHECK(load_vm_origin(o, "Tahoe", true).origin == "unknown");
        // A fresh install in progress is never re-marked imported,
        // and its state survives the refused mark.
        FreshInstallState busy;
        busy.origin = "fresh";
        busy.phase = "installing";
        CHECK(save_fresh_install_state(o, "Busy", busy, e));
        CHECK(!mark_imported_install(o, "Busy", e));
        CHECK(load_vm_origin(o, "Busy", false).origin == "fresh");
        CHECK(load_vm_origin(o, "Busy", false).phase == "installing");
        // A finished fresh install reports fresh/ready.
        FreshInstallState done;
        done.origin = "fresh";
        done.phase = "ready";
        CHECK(save_fresh_install_state(o, "Done", done, e));
        CHECK(load_vm_origin(o, "Done", false).origin == "fresh");
        CHECK(load_vm_origin(o, "Done", false).phase == "ready");
        // Legacy unscoped state is attributed to the current VM
        // only (the Linux report rule), never to another VM.
        FreshInstallState legacy;
        legacy.origin = "imported";
        legacy.phase = "manual";
        CHECK(save_fresh_install_state(o, legacy, e));
        CHECK(load_vm_origin(o, "Tahoe", true).origin == "imported");
        CHECK(load_vm_origin(o, "Tahoe", false).origin == "unknown");
        // The per-VM record wins over the legacy file.
        CHECK(load_vm_origin(o, "Done", true).origin == "fresh");
        // Marking one VM does not rewrite the legacy file.
        CHECK(mark_imported_install(o, "Second", e));
        FreshInstallState back;
        CHECK(load_fresh_install_state(o, back));
        CHECK(back.origin == "imported" && back.phase == "manual");
        // Decision arithmetic.
        CHECK(mark_imported_allowed("", ""));
        CHECK(mark_imported_allowed("fresh", "ready"));
        CHECK(mark_imported_allowed("imported", "manual"));
        CHECK(!mark_imported_allowed("fresh", "prepared"));
        CHECK(vm_origin_report("", "", "fresh", "ready", true).origin ==
              "fresh");
        CHECK(vm_origin_report("", "", "fresh", "ready", false).origin ==
              "unknown");
    }

    // --- desktop probe names the console account ---
    CHECK(desktop_probe_command().find("= lsm ]") != std::string::npos);
    CHECK(desktop_probe_command("taro").find("= taro ]") != std::string::npos);
    CHECK(desktop_probe_command("taro").find("= lsm ]") == std::string::npos);

    // --- offline payload carries settings + password, then erases ---
    fs::path assets = root / "assets";
    write_all(assets / "guest/lsm-offline-setup.sh", "#!/bin/sh\n");
    write_all(assets / "guest/lsm-session-policy.sh", "#!/bin/sh\n");
    // Parity item 235: every required payload asset must be present;
    // the payload writer now fails naming any that are missing.
    for (const char* name : {"lsm-tcc-grant.sh", "lsm-arm64-fixer.sh",
                             "lsm-arm64-preparer.py",
                             "lsm-arm64-watcher.py",
                             "lsm_arm64_common.py",
                             "install-arm64-preparer.sh"})
        write_all(assets / "guest" / name, "fixture\n");
    for (const char* name : {"Info.plist", "lsm.png",
                             "lsm_guest_agent.m",
                             "com.lsm.guestagent.plist",
                             "install-in-guest-linux.sh",
                             "lsm-guest-agent", "lsm-arm64-launcher"})
        write_all(assets / "guest-agent" / name, "fixture\n");
    // Pre-seed a dummy host key so no ssh-keygen run is needed.
    write_all(root / "runtime/config/guest/id_ed25519", "dummy-private\n");
    write_all(root / "runtime/config/guest/id_ed25519.pub",
              "ssh-ed25519 AAAAFIXTURE lsm-runtime\n");
    set_asset_env(assets.string());
    std::string payload;
    CHECK(prepare_fresh_install_payload(r, st, payload, e));
    const std::string settings_text = read_all(fs::path(payload) / "settings");
    CHECK(settings_text.find("username=taro") != std::string::npos);
    CHECK(settings_text.find("display_name=Taro Yamada") != std::string::npos);
    CHECK(settings_text.find("language=en-GB") != std::string::npos);
    CHECK(settings_text.find("region=GB") != std::string::npos);
    CHECK(settings_text.find("keyboard=com.apple.keylayout.British") != std::string::npos);
    CHECK(settings_text.find("timezone=Europe/London") != std::string::npos);
    CHECK(settings_text.find("fixture-pw-1") == std::string::npos);
    CHECK(read_all(fs::path(payload) / "password") == "fixture-pw-1");
    CHECK(fs::exists(fs::path(payload) / "kcpassword"));
    CHECK(read_all(fs::path(payload) / "authorized_keys")
              .find("AAAAFIXTURE") != std::string::npos);
    CHECK(fs::exists(fs::path(payload) / "lsm-offline-setup.sh"));
    CHECK(!fs::exists(fs::path(payload) / "id_ed25519"));
    erase_fresh_install_payload(r);
    CHECK(!fs::exists(payload));
    set_asset_env("");

    st.wipe_password();
    CHECK(st.password.empty());
    fs::remove_all(root, ec);
    std::cout << "lsm_fresh_install_tests OK\n";
    return 0;
}
