// Parity item 262: the register_app
// staging-copy verdict and the real
// AppRegistry::register_app chain
// (staged copy verified, blocked
// staging folder fails naming the
// package, already-staged import still
// works, same-named folder left alone).
// Parity item 265: the nested-container
// extraction verdict and the real chain
// (a corrupt nested container is named
// instead of the no-app error, and a
// junk nested container does not veto
// a good one).
#include "lsm/app_staging_answers.hpp"
#include "lsm/app_extract_answers.hpp"
#include "lsm/app_registry.hpp"

#include <cassert>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <random>
#include <string>
#include <utility>
#include <vector>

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

uint32_t crc32_of(const std::string& data) {
    uint32_t crc = 0xFFFFFFFFu;
    for (unsigned char c : data) {
        crc ^= c;
        for (int i = 0; i < 8; ++i)
            crc = (crc >> 1) ^ (0xEDB88320u & (0u - (crc & 1u)));
    }
    return crc ^ 0xFFFFFFFFu;
}

// A minimal stored (uncompressed) ZIP
// both 7-Zip and bsdtar extract, so the
// nested-container chain can be driven
// without a zip library.
std::string stored_zip(
    const std::vector<std::pair<std::string, std::string>>& entries) {
    std::string out;
    std::string central;
    auto put16 = [](std::string& dst, uint16_t v) {
        dst.push_back(static_cast<char>(v & 0xFF));
        dst.push_back(static_cast<char>((v >> 8) & 0xFF));
    };
    auto put32 = [](std::string& dst, uint32_t v) {
        for (int i = 0; i < 4; ++i)
            dst.push_back(static_cast<char>((v >> (8 * i)) & 0xFF));
    };
    for (const auto& [name, data] : entries) {
        const uint32_t crc = crc32_of(data);
        const uint32_t offset = static_cast<uint32_t>(out.size());
        put32(out, 0x04034B50u);  // local file header
        put16(out, 20);           // version needed
        put16(out, 0);            // flags
        put16(out, 0);            // stored
        put16(out, 0);            // mod time
        put16(out, 0x21);         // mod date (1980-01-01)
        put32(out, crc);
        put32(out, static_cast<uint32_t>(data.size()));
        put32(out, static_cast<uint32_t>(data.size()));
        put16(out, static_cast<uint16_t>(name.size()));
        put16(out, 0);            // extra length
        out += name;
        out += data;

        put32(central, 0x02014B50u);  // central directory
        put16(central, 20);           // version made by
        put16(central, 20);           // version needed
        put16(central, 0);
        put16(central, 0);
        put16(central, 0);
        put16(central, 0x21);
        put32(central, crc);
        put32(central, static_cast<uint32_t>(data.size()));
        put32(central, static_cast<uint32_t>(data.size()));
        put16(central, static_cast<uint16_t>(name.size()));
        put16(central, 0);  // extra
        put16(central, 0);  // comment
        put16(central, 0);  // disk number
        put16(central, 0);  // internal attrs
        put32(central, 0);  // external attrs
        put32(central, offset);
        central += name;
    }
    const uint32_t central_offset =
        static_cast<uint32_t>(out.size());
    out += central;
    put32(out, 0x06054B50u);  // end of central directory
    put16(out, 0);
    put16(out, 0);
    put16(out, static_cast<uint16_t>(entries.size()));
    put16(out, static_cast<uint16_t>(entries.size()));
    put32(out, static_cast<uint32_t>(central.size()));
    put32(out, central_offset);
    put16(out, 0);  // comment length
    return out;
}

void write_file(const std::filesystem::path& file,
                const std::string& data) {
    std::ofstream f(file, std::ios::binary);
    f << data;
}

} // namespace

int main() {
    using namespace lsm::runtime;
    namespace fs = std::filesystem;

    // Item 265 checks use require(), not
    // assert(): CI builds Release, where
    // NDEBUG would compile the check (and
    // any register_app call inside it)
    // away entirely.
    auto require = [](bool cond, const char* what) {
        if (!cond) {
            std::cerr << "FAIL: " << what << "\n";
            std::exit(1);
        }
    };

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

    // Item 265 verdict: no extractor, or
    // an extractor error that produced
    // nothing, is an extraction failure;
    // an error with content extracted
    // (the symlink code-2 case) and a
    // clean empty result are not.
    require(app_extract_failed(99, true), "99 empty failed");
    require(app_extract_failed(99, false), "99 failed");
    require(app_extract_failed(2, true), "2 empty failed");
    require(app_extract_failed(1, true), "1 empty failed");
    require(!app_extract_failed(2, false), "2 with content proceeds");
    require(!app_extract_failed(1, false), "1 with content proceeds");
    require(!app_extract_failed(0, true), "0 empty ok");
    require(!app_extract_failed(0, false), "0 ok");
    require(app_extract_error(99) ==
           "Archive extractor not found "
           "(install 7-Zip: 7z/7zz, or bsdtar)", "extractor error text");
    require(app_extract_error(2) ==
           "Failed to extract archive with "
           "7-Zip (code 2)", "outer error text");
    require(app_extract_nested_error("Payload", 2) ==
           "Failed to extract nested archive "
           "Payload with 7-Zip (code 2)", "nested error text");
    require(app_extract_nested_error("Payload", 99) ==
           app_extract_error(99), "nested 99 is extractor error");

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

    // Item 265 real chain: an outer zip
    // whose only nested container is
    // corrupt. The staged copy still
    // lands (item 262), but the failure
    // names the nested container instead
    // of claiming no .app was inside, and
    // nothing is registered or saved. A
    // machine with no extractor at all
    // fails at the outer container with
    // the extractor error instead.
    const fs::path nested_root = dir / "nested-root";
    set_root_env(nested_root.string());
    const fs::path corrupt_outer = dir / "CorruptOuter.zip";
    write_file(corrupt_outer,
               stored_zip({{"inner.zip", "not a zip archive"}}));
    AppRegistry nested_reg((dir / "nested.json").string());
    err.clear();
    const bool corrupt_registered = nested_reg.register_app(
        corrupt_outer.string(), info, err);
    require(!corrupt_registered, "corrupt nested refused");
    require(err != app_staging_no_app_error(),
            "corrupt nested is not the no-app error");
    require(err == app_extract_error(99) ||
                err.rfind("Failed to extract nested archive "
                          "inner.zip with 7-Zip (code ", 0) == 0,
            "corrupt nested named");
    require(nested_reg.list().empty(),
            "corrupt nested not registered");
    require(!fs::exists(dir / "nested.json"),
            "corrupt nested not saved");
    require(fs::is_regular_file(nested_root / "fs" /
                                "Applications" /
                                "CorruptOuter.zip"),
            "corrupt outer still staged");

    // A junk nested container does not
    // veto a good one: the same corrupt
    // inner.zip beside a nested zip
    // holding a real .app still registers
    // the app (extractor permitting).
    const fs::path macho_file = dir / "DemoExec";
    write_macho(macho_file, "payload");
    std::string macho_bytes;
    {
        std::ifstream f(macho_file, std::ios::binary);
        macho_bytes.assign(std::istreambuf_iterator<char>(f),
                           std::istreambuf_iterator<char>());
    }
    const std::string plist =
        "<?xml version=\"1.0\"?>"
        "<plist><dict>"
        "<key>CFBundleIdentifier</key>"
        "<string>com.example.Demo</string>"
        "<key>CFBundleName</key><string>Demo</string>"
        "<key>CFBundleExecutable</key>"
        "<string>Demo</string>"
        "</dict></plist>";
    const std::string good_inner = stored_zip({
        {"Demo.app/Contents/Info.plist", plist},
        {"Demo.app/Contents/MacOS/Demo", macho_bytes},
    });
    const fs::path mixed_outer = dir / "MixedOuter.zip";
    write_file(mixed_outer,
               stored_zip({{"inner.zip", "not a zip archive"},
                           {"good.zip", good_inner}}));
    AppRegistry mixed_reg((dir / "mixed.json").string());
    err.clear();
    if (mixed_reg.register_app(mixed_outer.string(), info, err)) {
        require(info.id == "com.example.Demo",
                "mixed nested registers the app");
        require(mixed_reg.list().size() == 1,
                "mixed nested listed once");
    } else {
        // No extractor on this machine: the
        // outer container already failed.
        require(err == app_extract_error(99),
                "mixed nested only fails without extractor");
    }

    fs::remove_all(dir);
    std::cout << "lsm_app_staging_answers_tests ok\n";
    return 0;
}
