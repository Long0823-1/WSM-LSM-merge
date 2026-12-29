// Parity item 262: the register_app
// staging-copy verdict and the real
// AppRegistry::register_app chain
// (staged copy verified, blocked
// staging folder fails naming the
// package, already-staged import still
// works, same-named folder left alone).
#include "lsm/app_staging_answers.hpp"
#include "lsm/app_registry.hpp"

#include <cassert>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <random>
#include <string>

namespace {

void set_root_env(const std::string& value) {
#ifdef _WIN32
    _putenv_s("LSM_ROOT", value.c_str());
    _putenv_s("WSM_ROOT", value.c_str());
#else
    setenv("LSM_ROOT", value.c_str(), 1);
    setenv("WSM_ROOT", value.c_str(), 1);
#endif
}

// A minimal x86_64 Mach-O header:
// inspect_macos_app accepts it as a
// plain executable, and its magic is
// not a nested container.
void write_macho(const std::filesystem::path& file,
                 const std::string& tail) {
    std::ofstream f(file, std::ios::binary);
    const uint32_t magic = 0xFEEDFACFu;
    const uint32_t cputype = 0x01000007u;
    f.write(reinterpret_cast<const char*>(&magic), sizeof(magic));
    f.write(reinterpret_cast<const char*>(&cputype), sizeof(cputype));
    f << tail;
}

} // namespace

int main() {
    using namespace lsm::runtime;
    namespace fs = std::filesystem;

    assert(app_staging_copy_landed(true, false, true, true));
    assert(app_staging_copy_landed(true, true, false, false));
    assert(!app_staging_copy_landed(false, true, true, true));
    assert(!app_staging_copy_landed(true, false, false, true));
    assert(!app_staging_copy_landed(true, false, true, false));
    assert(!app_staging_copy_landed(false, false, false, false));
    assert(app_staging_copy_error("Example.dmg") ==
           "Could not stage Example.dmg in "
           "fs/Applications for native macOS "
           "installation.");
    assert(app_staging_no_app_error() ==
           "No valid macOS .app bundle found "
           "inside extracted package (staged "
           "original in fs/Applications for "
           "native macOS installation).");

    std::random_device rd;
    const fs::path dir = fs::temp_directory_path() /
        ("lsm-app-staging-test-" + std::to_string(rd()));
    fs::create_directories(dir);
    const fs::path source = dir / "Example";
    write_macho(source, "payload");

    // Success: the staged copy lands in
    // fs/Applications with the source
    // size and the app registers.
    const fs::path root = dir / "root";
    set_root_env(root.string());
    AppRegistry reg((dir / "apps.json").string());
    AppBundleInfo info;
    std::string err;
    assert(reg.register_app(source.string(), info, err));
    const fs::path staged = root / "fs" / "Applications" / "Example";
    assert(fs::is_regular_file(staged));
    assert(fs::file_size(staged) == fs::file_size(source));
    assert(reg.list().size() == 1);

    // Re-importing the already-staged
    // package itself still works and
    // leaves the staged file intact.
    AppRegistry reg2((dir / "apps2.json").string());
    assert(reg2.register_app(staged.string(), info, err));
    assert(fs::file_size(staged) == fs::file_size(source));

    // A stale staged copy is overwritten
    // by the newer package.
    { std::ofstream f(staged, std::ios::binary); f << "old"; }
    AppRegistry reg3((dir / "apps3.json").string());
    assert(reg3.register_app(source.string(), info, err));
    assert(fs::file_size(staged) == fs::file_size(source));

    // Staging folder blocked by a plain
    // file: registration fails naming the
    // package instead of answering
    // success with nothing staged, and
    // nothing is registered or saved.
    const fs::path blocked_root = dir / "blocked-root";
    fs::create_directories(blocked_root / "fs");
    { std::ofstream f(blocked_root / "fs" / "Applications"); f << "x"; }
    set_root_env(blocked_root.string());
    AppRegistry blocked((dir / "blocked.json").string());
    err.clear();
    assert(!blocked.register_app(source.string(), info, err));
    assert(err == app_staging_copy_error("Example"));
    assert(blocked.list().empty());
    assert(!fs::exists(dir / "blocked.json"));

    // Destination blocked by a same-named
    // folder: same honest failure, and
    // the folder is not removed.
    const fs::path folder_root = dir / "folder-root";
    fs::create_directories(
        folder_root / "fs" / "Applications" / "Example");
    set_root_env(folder_root.string());
    AppRegistry folder_reg((dir / "folder.json").string());
    err.clear();
    assert(!folder_reg.register_app(source.string(), info, err));
    assert(err == app_staging_copy_error("Example"));
    assert(fs::is_directory(
        folder_root / "fs" / "Applications" / "Example"));
    assert(folder_reg.list().empty());

    fs::remove_all(dir);
    std::cout << "lsm_app_staging_answers_tests ok\n";
    return 0;
}
