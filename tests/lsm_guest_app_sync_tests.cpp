// Portable guest app sync (lsm/guest_app_sync.hpp): the same guest
// app-list parsing, icon-archive handling and not-connected errors
// must come out of the Linux and Windows builds. No guest is
// contacted: sync is only exercised on its error paths.
#include "lsm/guest_app_sync.hpp"
#include "lsm/guest_ssh_save_answers.hpp"
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

static int failures = 0;
#define CHECK(cond)                                                     \
    do {                                                                \
        if (!(cond)) {                                                  \
            std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
            ++failures;                                                 \
        }                                                               \
    } while (0)

namespace fs = std::filesystem;

static void set_env(const char* name, const char* value) {
#ifdef _WIN32
    _putenv_s(name, value);
#else
    if (*value) setenv(name, value, 1);
    else unsetenv(name);
#endif
}

int main() {
    using namespace lsm::runtime;

    // Guest list parsing: tab-separated id/name/version/path/icon
    // fields from the PlistBuddy enumeration in the guest.
    auto apps = parse_guest_app_list(
        "com.example.Alpha\tAlpha\t1.2\t/Applications/Alpha.app\tAppIcon\t\t0\n"
        "com.example.Beta\t\t2.0\t/Applications/Beta.app\t\tBetaIcon\t1\n"
        "com.example.Alpha\tDupe\t9\t/Applications/Dupe.app\t\t\t0\r\n"
        "bad id!\tBad\t1\t/Applications/Bad.app\t\t\t0\n"
        "com.example.Relative\tRel\t1\tApplications/Rel.app\t\t\t0\n"
        "com.example.Escape\tEsc\t1\t/Applications/../Esc.app\t\t\t0\n"
        "too\tfew\tfields\n");
    CHECK(apps.size() == 2);
    if (apps.size() == 2) {
        CHECK(apps[0].id == "com.example.Alpha");
        CHECK(apps[0].name == "Alpha");
        CHECK(apps[0].version == "1.2");
        CHECK(apps[0].source == "guest");
        CHECK(apps[0].icon_source == "CFBundleIconFile");
        CHECK(apps[0].icon_path ==
              "/Applications/Alpha.app/Contents/Resources/AppIcon.icns");
        // Empty display name falls back to the bundle id; an
        // Assets.car icon name is recorded as such.
        CHECK(apps[1].name == "com.example.Beta");
        CHECK(apps[1].icon_source == "CFBundleIconName");
        CHECK(apps[1].icon_path ==
              "/Applications/Beta.app/Contents/Resources/Assets.car");
    }
    CHECK(parse_guest_app_list("").empty());

    // Remote commands enumerate the standard locations (Finder
    // included) and build one icon archive per sync.
    CHECK(guest_app_list_remote_command().find(
              "/System/Library/CoreServices/Finder.app") !=
          std::string::npos);
    std::string icon_cmd = guest_app_icon_archive_remote_command(apps);
    CHECK(icon_cmd.find("com.example.Alpha.png") != std::string::npos);
    CHECK(icon_cmd.find("tar -czf") != std::string::npos);
    // An app with an invalid bundle id never reaches the guest shell.
    AppBundleInfo evil;
    evil.id = "x;rm -rf /";
    evil.bundle_path = "/Applications/Evil.app";
    CHECK(guest_app_icon_archive_remote_command({evil})
              .find("x;rm") == std::string::npos);

    // Icon archive install: only flat <bundle-id>.png entries that
    // were asked for, with real PNG magic, land in the cache.
    fs::path root = fs::temp_directory_path() / "lsm-guest-app-sync-tests";
    std::error_code ec;
    fs::remove_all(root, ec);
    fs::path staging = root / "staging";
    fs::path cache = root / "cache";
    fs::create_directories(staging, ec);
    const unsigned char png[8] = {0x89, 'P', 'N', 'G', 0x0D, 0x0A, 0x1A, 0x0A};
    {
        std::ofstream f(staging / "com.example.Alpha.png", std::ios::binary);
        f.write(reinterpret_cast<const char*>(png), sizeof(png));
        std::ofstream g(staging / "com.example.Beta.png", std::ios::binary);
        g << "not a png";
    }
    auto make_archive = [&](const fs::path& archive) {
        std::string cmd = "tar -czf \"" + archive.string() + "\" -C \"" +
                          staging.string() + "\" .";
        return std::system(cmd.c_str()) == 0;
    };
    fs::path archive = root / "icons.tgz";
    CHECK(make_archive(archive));
    auto icon_apps = apps;
    CHECK(install_guest_app_icons(archive.string(), cache.string(),
                                  icon_apps) == 1);
    CHECK(icon_apps[0].icon_source == "guest");
    CHECK(fs::is_regular_file(cache / "com.example.Alpha.png", ec));
    CHECK(!fs::exists(cache / "com.example.Beta.png", ec));

    // An archive carrying an unrequested entry is rejected whole.
    {
        std::ofstream f(staging / "unexpected.txt");
        f << "x";
    }
    CHECK(make_archive(archive));
    auto rejected = apps;
    CHECK(install_guest_app_icons(archive.string(), cache.string(),
                                  rejected) == 0);

    // Error paths never pretend to have synced.
    AppRegistry reg((root / "apps.json").string());
    int synced = -1;
    std::string err;
    CHECK(!sync_guest_apps(reg, 2222, "", "", synced, err));
    CHECK(synced == 0);
    CHECK(err == "guest SSH target is empty");

    set_env("LSM_GUEST_SSH_TARGET", "");
    set_env("WSM_GUEST_SSH_TARGET", "");
    synced = -1;
    err.clear();
    CHECK(!sync_guest_apps(reg, 2222, synced, err));
    CHECK(synced == 0);
    CHECK(err.find("not connected") != std::string::npos);
#ifdef _WIN32
    CHECK(err.find("WSM_GUEST_SSH_TARGET") != std::string::npos);
#else
    CHECK(err.find("LSM_GUEST_SSH_TARGET") != std::string::npos);
#endif


    // Daemon endpoints (POST /api/apps/sync-guest, GET
    // /api/apps/status): shared JSON/routing for both daemons. The
    // Linux strings below are byte-identical to what lsmd_linux
    // returned before the helpers were shared; only the not-connected
    // guidance and environment naming differ per platform.
    CHECK(apps_sync_valid_vm_name("lsm-default"));
    CHECK(apps_sync_valid_vm_name("Tahoe.1_x"));
    CHECK(!apps_sync_valid_vm_name(""));
    CHECK(!apps_sync_valid_vm_name("-x"));
    CHECK(!apps_sync_valid_vm_name(".x"));
    CHECK(!apps_sync_valid_vm_name("a..b"));
    CHECK(!apps_sync_valid_vm_name("a/b"));
    CHECK(!apps_sync_valid_vm_name("a b"));
    CHECK(!apps_sync_valid_vm_name(std::string(64, 'a')));
    CHECK(apps_sync_vm_from_query("vm=Tahoe&name=Other", "lsm-default") ==
          "Tahoe");
    CHECK(apps_sync_vm_from_query("name=Tahoe", "lsm-default") == "Tahoe");
    CHECK(apps_sync_vm_from_query("vm=&name=Tahoe", "lsm-default") ==
          "Tahoe");
    CHECK(apps_sync_vm_from_query("", "lsm-default") == "lsm-default");
    CHECK(apps_sync_vm_from_query("vm=My%2DVM", "lsm-default") == "My-VM");
    CHECK(!apps_sync_valid_vm_name(
        apps_sync_vm_from_query("vm=a+b", "lsm-default")));

    {
        AppRegistry lib((root / "lib" / "apps.json").string());
        AppBundleInfo a;
        a.id = "com.example.Alpha";
        a.name = "Alpha";
        a.icon_path = (staging / "com.example.Alpha.png").string();
        a.last_synced_at = "2026-01-01T00:00:00Z";
        AppBundleInfo b;
        b.id = "com.example.Beta";
        b.name = "Beta";
        b.icon_path = (root / "missing.png").string();
        b.last_synced_at = "2026-02-02T00:00:00Z";
        lib.upsert(a);
        lib.upsert(b);
        CHECK(apps_library_status_json(lib, "lsm-default", true, false) ==
              "{\"ok\":true,\"vm_name\":\"lsm-default\",\"current\":true,"
              "\"count\":2,\"icon_count\":1,"
              "\"last_synced_at\":\"2026-02-02T00:00:00Z\","
              "\"guest_connected\":false,\"cache_available\":true}");
        AppRegistry empty_lib((root / "empty" / "apps.json").string());
        CHECK(apps_library_status_json(empty_lib, "Tahoe", false, true) ==
              "{\"ok\":true,\"vm_name\":\"Tahoe\",\"current\":false,"
              "\"count\":0,\"icon_count\":0,\"last_synced_at\":\"\","
              "\"guest_connected\":true,\"cache_available\":false}");
    }
    {
        // Regression (2026-12-27): the provisioner's fresh-install
        // apps-sync writes the library through its own registry
        // while the daemon/installer holds a stale in-memory copy
        // (the six seeded apps). Reloading before upsert+save --
        // what AppInstaller and the daemon scan now do -- must
        // keep the synced apps instead of clobbering 67 -> 6.
        const std::string db = (root / "stale" / "apps.json").string();
        AppRegistry stale(db);
        AppBundleInfo seed;
        seed.id = "com.apple.Safari";
        seed.name = "Safari";
        stale.upsert(seed);
        CHECK(stale.save());
        AppRegistry sync_writer(db);
        CHECK(sync_writer.load());
        for (int i = 0; i < 67; ++i) {
            AppBundleInfo a;
            a.id = "com.example.App" + std::to_string(i);
            a.name = "App" + std::to_string(i);
            sync_writer.upsert(a);
        }
        CHECK(sync_writer.save());
        // Stale copy reloads, then upserts one seed and saves.
        CHECK(stale.load());
        stale.upsert(seed);
        CHECK(stale.save());
        AppRegistry reopened(db);
        CHECK(reopened.load());
        CHECK(reopened.list().size() == 68);
    }
    CHECK(apps_sync_error_json("invalid VM name") ==
          "{\"ok\":false,\"error\":\"invalid VM name\"}");
    CHECK(apps_sync_error_json("a\"b\\c\nd") ==
          "{\"ok\":false,\"error\":\"a\\\"b\\\\c\\nd\"}");
    CHECK(apps_sync_success_json("lsm-default", 3, "{\"ok\":true}") ==
          "{\"ok\":true,\"vm_name\":\"lsm-default\",\"synced\":3,"
          "\"status\":{\"ok\":true}}");
#ifdef _WIN32
    CHECK(apps_sync_not_connected_error("lsm-default") ==
          "App sync is not connected for lsm-default yet. Start that "
          "VM and run 'lsm guest-agent offline-repair', or enable "
          "Remote Login in macOS and set "
          "WSM_GUEST_SSH_TARGET=user@127.0.0.1 (and WSM_GUEST_SSH_KEY "
          "if needed; the LSM_* names are also accepted), then retry. "
          "Cached apps for lsm-default remain available.");
#else
    CHECK(apps_sync_not_connected_error("lsm-default") ==
          "App sync is not connected for lsm-default yet. Start that "
          "VM and use Repair guest integration, or enable Remote Login "
          "in it. Cached apps for lsm-default remain available.");
#endif

    // Route resolution + per-VM endpoint responses, with an
    // injected sync so no guest is contacted.
    {
        fs::path droot = root / "daemon-root";
        fs::path vm_dir =
            droot / "runtime" / "reims-ctl" / "vms" / "lsm-default";
        fs::create_directories(vm_dir, ec);
        auto write_toml = [&](const std::string& text) {
            std::ofstream f(vm_dir / "vm.toml", std::ios::trunc);
            f << text;
        };
        auto clear_route_env = [&] {
            set_env("WSM_GUEST_SSH_TARGET", "");
            set_env("LSM_GUEST_SSH_TARGET", "");
            set_env("WSM_GUEST_SSH_KEY", "");
            set_env("LSM_GUEST_SSH_KEY", "");
            set_env("WSM_SSH_PORT", "");
            set_env("LSM_SSH_PORT", "");
        };
        clear_route_env();
        write_toml("ssh_port = 22022\n");
        auto route = resolve_guest_apps_sync_route(droot.string(),
                                                   "lsm-default");
        CHECK(route.ssh_port == 22022);
        CHECK(route.target.empty());
        CHECK(route.key.empty());

        // Environment route: platform naming order wins, and a valid
        // vm.toml ssh_port still overrides the environment port.
        set_env("WSM_GUEST_SSH_TARGET", "wsm@127.0.0.1");
        set_env("LSM_GUEST_SSH_TARGET", "lsm@127.0.0.1");
        set_env("WSM_GUEST_SSH_KEY", "wsm-key");
        set_env("LSM_GUEST_SSH_KEY", "lsm-key");
        set_env("WSM_SSH_PORT", "23001");
        set_env("LSM_SSH_PORT", "23002");
        route = resolve_guest_apps_sync_route(droot.string(), "lsm-default");
#ifdef _WIN32
        CHECK(route.target == "wsm@127.0.0.1");
        CHECK(route.key == "wsm-key");
#else
        CHECK(route.target == "lsm@127.0.0.1");
        CHECK(route.key == "lsm-key");
#endif
        CHECK(route.ssh_port == 22022);
        // An out-of-range vm.toml port is ignored, as on Linux.
        write_toml("ssh_port = 99999\n");
        route = resolve_guest_apps_sync_route(droot.string(), "lsm-default");
#ifdef _WIN32
        CHECK(route.ssh_port == 23001);
#else
        CHECK(route.ssh_port == 23002);
#endif
        write_toml("ssh_port = 0\n");
        route = resolve_guest_apps_sync_route(droot.string(), "lsm-default");
#ifdef _WIN32
        CHECK(route.ssh_port == 23001);
#else
        CHECK(route.ssh_port == 23002);
#endif

        // A copied per-VM config file is honoured before the
        // environment, exactly like the Windows CLI.
        CHECK(save_guest_ssh_config(droot.string(), "lsm-default",
                                    "cfg@127.0.0.1", "cfg-key", "alice"));
        route = resolve_guest_apps_sync_route(droot.string(), "lsm-default");
        CHECK(route.target == "cfg@127.0.0.1");
        CHECK(route.key == "cfg-key");
        CHECK(remove_guest_ssh_config(droot.string(), "lsm-default"));

        // Parity item 266: the guest SSH config save counts only
        // when the stream is good after close and the file parses
        // back to what was written; a save that did not land
        // returns false and leaves the legacy file alone instead
        // of retiring it over a record that never landed.
        CHECK(guest_ssh_config_save_landed(true, true));
        CHECK(!guest_ssh_config_save_landed(false, true));
        CHECK(!guest_ssh_config_save_landed(true, false));
        CHECK(!guest_ssh_config_save_landed(false, false));
        CHECK(guest_ssh_config_persist_log("lsm-default", true)
                  .empty());
        CHECK(guest_ssh_config_persist_log("lsm-default", false) ==
              "could not persist the guest SSH config for VM "
              "lsm-default; later apps sync may fall back to "
              "another SSH route");
        {
            fs::path cfg_dir = droot / "runtime" / "config";
            fs::create_directories(cfg_dir, ec);
            { std::ofstream(cfg_dir / "guest-ssh.conf")
                  << "vm=lsm-default\ntarget=old@127.0.0.1\n"; }
            // A directory where the per-VM file belongs makes
            // the write fail on both OSes.
            fs::create_directories(
                cfg_dir / "guest-ssh-lsm-default.conf", ec);
            CHECK(!save_guest_ssh_config(
                droot.string(), "lsm-default", "cfg@127.0.0.1",
                "cfg-key", "alice"));
            CHECK(fs::is_regular_file(cfg_dir / "guest-ssh.conf"));
            fs::remove_all(cfg_dir / "guest-ssh-lsm-default.conf",
                           ec);
            fs::remove(cfg_dir / "guest-ssh.conf", ec);
        }

        // Parity item 68: fresh-install SSH backfill, as on Linux.
        // A finish that never wrote guest-ssh-<vm>.conf still left
        // the chosen account in fresh-install-<vm>.state; the
        // route resolves to it (ahead of the environment route
        // still set above) and the scoped conf is recreated.
        fs::path dcfg = droot / "runtime" / "config";
        fs::create_directories(dcfg / "guest", ec);
        { std::ofstream(dcfg / "guest" / "id_ed25519") << "key"; }
        { std::ofstream(dcfg / "fresh-install-lsm-default.state")
              << "origin=fresh\nphase=ready\nusername=backfilluser\n"; }
        route = resolve_guest_apps_sync_route(droot.string(),
                                              "lsm-default");
        CHECK(route.target == "backfilluser@127.0.0.1");
        CHECK(route.key ==
              (dcfg / "guest" / "id_ed25519").string());
        CHECK(fs::is_regular_file(
            dcfg / "guest-ssh-lsm-default.conf"));
        CHECK(remove_guest_ssh_config(droot.string(), "lsm-default"));
        fs::remove(dcfg / "fresh-install-lsm-default.state", ec);
        // The legacy unscoped state is never attributed to a VM,
        // and a not-ready phase does not backfill either: both
        // fall through to the environment route.
        { std::ofstream(dcfg / "fresh-install.state")
              << "origin=fresh\nphase=ready\nusername=legacyuser\n"; }
        { std::ofstream(dcfg / "fresh-install-lsm-default.state")
              << "origin=fresh\nphase=prepared\nusername=earlyuser\n"; }
        route = resolve_guest_apps_sync_route(droot.string(),
                                              "lsm-default");
#ifdef _WIN32
        CHECK(route.target == "wsm@127.0.0.1");
#else
        CHECK(route.target == "lsm@127.0.0.1");
#endif
        CHECK(!fs::exists(dcfg / "guest-ssh-lsm-default.conf"));
        fs::remove(dcfg / "fresh-install.state", ec);
        fs::remove(dcfg / "fresh-install-lsm-default.state", ec);
        clear_route_env();

        // Legacy single library: migrated to the current VM once.
        AppRegistry daemon_reg(
            (droot / "runtime" / "config" / "apps.json").string());
        AppBundleInfo cached;
        cached.id = "com.example.Cached";
        cached.name = "Cached";
        cached.last_synced_at = "2026-03-03T00:00:00Z";
        daemon_reg.upsert(cached);
        CHECK(daemon_reg.save());

        int code = 0;
        CHECK(apps_library_status_response(droot.string(), "", "lsm-default",
                                           false, code) ==
              "{\"ok\":true,\"vm_name\":\"lsm-default\",\"current\":true,"
              "\"count\":1,\"icon_count\":0,"
              "\"last_synced_at\":\"2026-03-03T00:00:00Z\","
              "\"guest_connected\":false,\"cache_available\":true}");
        CHECK(code == 200);
        // The legacy library now lives in the current VM's per-VM
        // file, owned by it.
        CHECK(fs::is_regular_file(
            app_registry_path(droot.string(), "lsm-default")));
        CHECK(legacy_app_registry_owner(droot.string()) == "lsm-default");
        // Another VM gets its own (empty) library, never the current
        // VM's apps, and guest_connected stays a current-VM fact.
        CHECK(apps_library_status_response(droot.string(), "vm=Other",
                                           "lsm-default", true, code) ==
              "{\"ok\":true,\"vm_name\":\"Other\",\"current\":false,"
              "\"count\":0,\"icon_count\":0,\"last_synced_at\":\"\","
              "\"guest_connected\":false,\"cache_available\":false}");
        CHECK(code == 200);
        CHECK(apps_library_status_response(droot.string(), "vm=bad%2Fname",
                                           "lsm-default", false, code) ==
              "{\"ok\":false,\"error\":\"invalid VM name\"}");
        CHECK(code == 400);

        int sync_calls = 0;
        int seen_port = 0;
        std::string seen_target, seen_key;
        auto fake_ok = [&](AppRegistry& reg, int port,
                           const std::string& target,
                           const std::string& key, int& synced,
                           std::string&) {
            ++sync_calls;
            seen_port = port;
            seen_target = target;
            seen_key = key;
            AppBundleInfo fresh;
            fresh.id = "com.example.Fresh";
            fresh.name = "Fresh";
            fresh.last_synced_at = "2026-04-04T00:00:00Z";
            reg.load();
            reg.upsert(fresh);
            synced = 2;
            return reg.save();
        };

        // Not connected: 409 with the platform guidance, sync not run.
        clear_route_env();
        fs::remove(vm_dir / "vm.toml", ec);
        std::string body = apps_sync_guest_response(
            droot.string(), "", "lsm-default", false, fake_ok,
            code);
        CHECK(code == 409);
        CHECK(sync_calls == 0);
        CHECK(body == apps_sync_error_json(
                          apps_sync_not_connected_error("lsm-default")));
        // Invalid VM names are refused before any sync; another VM
        // with no SSH route is the not-connected 409 for that VM.
        body = apps_sync_guest_response(droot.string(),
                                        "vm=bad%2Fname", "lsm-default",
                                        false, fake_ok, code);
        CHECK(code == 400);
        CHECK(body == "{\"ok\":false,\"error\":\"invalid VM name\"}");
        body = apps_sync_guest_response(droot.string(),
                                        "vm=Other", "lsm-default", false,
                                        fake_ok, code);
        CHECK(code == 409);
        CHECK(body == apps_sync_error_json(
                          apps_sync_not_connected_error("Other")));
        CHECK(sync_calls == 0);

        // Connected via the environment: the resolved route reaches
        // the sync core and the success body carries the status.
        set_env("WSM_GUEST_SSH_TARGET", "alice@127.0.0.1");
        set_env("LSM_GUEST_SSH_TARGET", "alice@127.0.0.1");
        set_env("WSM_GUEST_SSH_KEY", "/tmp/id_test");
        set_env("LSM_GUEST_SSH_KEY", "/tmp/id_test");
        set_env("WSM_SSH_PORT", "22444");
        set_env("LSM_SSH_PORT", "22444");
        body = apps_sync_guest_response(droot.string(),
                                        "vm=lsm-default", "lsm-default",
                                        true, fake_ok, code);
        CHECK(code == 200);
        CHECK(sync_calls == 1);
        CHECK(seen_port == 22444);
        CHECK(seen_target == "alice@127.0.0.1");
        CHECK(seen_key == "/tmp/id_test");
        CHECK(body ==
              "{\"ok\":true,\"vm_name\":\"lsm-default\",\"synced\":2,"
              "\"status\":{\"ok\":true,\"vm_name\":\"lsm-default\","
              "\"current\":true,\"count\":2,\"icon_count\":0,"
              "\"last_synced_at\":\"2026-04-04T00:00:00Z\","
              "\"guest_connected\":true,\"cache_available\":true}}");
        // The sync wrote the current VM's per-VM library (cached +
        // fresh); the legacy file is untouched.
        {
            AppRegistry per_vm(
                app_registry_path(droot.string(), "lsm-default"));
            CHECK(per_vm.load());
            CHECK(per_vm.list().size() == 2);
        }
        // Syncing another VM writes only that VM's library.
        body = apps_sync_guest_response(droot.string(), "vm=Other",
                                        "lsm-default", true, fake_ok,
                                        code);
        CHECK(code == 200);
        CHECK(body ==
              "{\"ok\":true,\"vm_name\":\"Other\",\"synced\":2,"
              "\"status\":{\"ok\":true,\"vm_name\":\"Other\","
              "\"current\":false,\"count\":1,\"icon_count\":0,"
              "\"last_synced_at\":\"2026-04-04T00:00:00Z\","
              "\"guest_connected\":false,\"cache_available\":true}}");
        {
            AppRegistry other(
                app_registry_path(droot.string(), "Other"));
            CHECK(other.load());
            CHECK(other.list().size() == 1);
            AppRegistry per_vm(
                app_registry_path(droot.string(), "lsm-default"));
            CHECK(per_vm.load());
            CHECK(per_vm.list().size() == 2);
        }

        // Sync failure: 409 with the sync error verbatim (escaped).
        auto fake_fail = [&](AppRegistry&, int, const std::string&,
                             const std::string&, int& synced,
                             std::string& err) {
            ++sync_calls;
            synced = 0;
            err = "guest app discovery over SSH failed: boom\n Cached "
                  "apps and icons remain available.";
            return false;
        };
        body = apps_sync_guest_response(droot.string(), "",
                                        "lsm-default", true, fake_fail,
                                        code);
        CHECK(code == 409);
        CHECK(body ==
              "{\"ok\":false,\"error\":\"guest app discovery over SSH "
              "failed: boom\\n Cached apps and icons remain "
              "available.\"}");
        clear_route_env();
    }

    fs::remove_all(root, ec);
    if (failures) {
        std::printf("%d check(s) failed\n", failures);
        return 1;
    }
    std::printf("all guest app sync checks passed\n");
    return 0;
}
