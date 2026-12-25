// Portable guest app sync (lsm/guest_app_sync.hpp): the same guest
// app-list parsing, icon-archive handling and not-connected errors
// must come out of the Linux and Windows builds. No guest is
// contacted: sync is only exercised on its error paths.
#include "lsm/guest_app_sync.hpp"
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

    fs::remove_all(root, ec);
    if (failures) {
        std::printf("%d check(s) failed\n", failures);
        return 1;
    }
    std::printf("all guest app sync checks passed\n");
    return 0;
}
