// Parity item 201: the shared app icon conversion accepts
// the host-cached PNG an apps-synced app records as
// icon_path (the old Windows convert_icns_to_ico demanded
// the "icns" magic, so PNG icons never converted and the
// shortcut came out iconless), an .icns contributes its
// best PNG chunk as on Linux, and a missing/empty/stale
// cached .ico is rebuilt from the current icon instead of
// the first conversion staying forever. Linux behaviour
// and output bytes unchanged.
#include "lsm/app_icon_convert.hpp"

#include <cassert>
#include <chrono>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>
#include <utility>
#include <vector>

namespace {

std::vector<uint8_t> png_bytes(uint8_t fill, size_t extra = 16) {
    std::vector<uint8_t> png = {0x89, 'P', 'N', 'G',
                                0x0D, 0x0A, 0x1A, 0x0A};
    png.insert(png.end(), extra, fill);
    return png;
}

void append_be32(std::vector<uint8_t>& v, uint32_t n) {
    v.push_back(static_cast<uint8_t>(n >> 24));
    v.push_back(static_cast<uint8_t>(n >> 16));
    v.push_back(static_cast<uint8_t>(n >> 8));
    v.push_back(static_cast<uint8_t>(n));
}

std::vector<uint8_t> icns_with(
    const std::vector<std::pair<std::string, std::vector<uint8_t>>>&
        chunks) {
    std::vector<uint8_t> icns = {'i', 'c', 'n', 's'};
    append_be32(icns, 0); // total length, unused by the reader
    for (const auto& [tag, payload] : chunks) {
        icns.insert(icns.end(), tag.begin(), tag.end());
        append_be32(icns,
                    static_cast<uint32_t>(8 + payload.size()));
        icns.insert(icns.end(), payload.begin(), payload.end());
    }
    return icns;
}

bool ico_wraps(const std::vector<uint8_t>& ico,
               const std::vector<uint8_t>& png) {
    if (ico.size() != 22 + png.size()) return false;
    if (ico[0] != 0 || ico[1] != 0 || ico[2] != 1 || ico[3] != 0 ||
        ico[4] != 1 || ico[5] != 0)
        return false;
    // Width/height 0 encode 256; planes 1, bpp 32.
    if (ico[6] != 0 || ico[7] != 0 || ico[10] != 1 || ico[12] != 32)
        return false;
    const uint32_t size = ico[14] | (ico[15] << 8) |
                          (ico[16] << 16) |
                          (static_cast<uint32_t>(ico[17]) << 24);
    const uint32_t offset = ico[18] | (ico[19] << 8) |
                            (ico[20] << 16) |
                            (static_cast<uint32_t>(ico[21]) << 24);
    if (size != png.size() || offset != 22) return false;
    return std::vector<uint8_t>(ico.begin() + 22, ico.end()) == png;
}

} // namespace

int main() {
    using namespace lsm::runtime;
    namespace fs = std::filesystem;

    const std::vector<uint8_t> png = png_bytes(0xAB);
    std::vector<uint8_t> out;
    // The apps-sync case: a PNG icon_path wraps into the
    // .ico and copies raw into a .png, as on Linux.
    assert(app_icon_convert_bytes(png, true, out));
    assert(ico_wraps(out, png));
    assert(app_icon_convert_bytes(png, false, out));
    assert(out == png);
    // An .icns contributes its best PNG chunk: ic08 beats
    // ic09/ic07/ic10 and an unranked PNG chunk, in any
    // order.
    const auto ic08 = png_bytes(0x08);
    const auto icns = icns_with({{"ic10", png_bytes(0x10)},
                                 {"ic07", png_bytes(0x07)},
                                 {"ic08", ic08},
                                 {"ic09", png_bytes(0x09)},
                                 {"ic14", png_bytes(0x14)}});
    assert(app_icon_convert_bytes(icns, true, out));
    assert(ico_wraps(out, ic08));
    assert(app_icon_convert_bytes(icns, false, out));
    assert(out == ic08);
    // Without ic08 the next rank wins.
    const auto ic09 = png_bytes(0x09);
    assert(app_icon_convert_bytes(
        icns_with({{"ic07", png_bytes(0x07)}, {"ic09", ic09}}),
        false, out));
    assert(out == ic09);
    // Non-PNG chunks and truncated chunks contribute
    // nothing; garbage and empty input refuse.
    assert(!app_icon_convert_bytes(
        icns_with({{"ic08", std::vector<uint8_t>(16, 0x00)}}),
        true, out));
    assert(!app_icon_convert_bytes({}, true, out));
    assert(!app_icon_convert_bytes(
        std::vector<uint8_t>{'n', 'o', 'p', 'e', 1, 2, 3, 4, 5},
        true, out));
    // A bare 8-byte PNG signature is not an icon (the
    // Linux size rule), and neither is a truncated chunk
    // header claiming more than the file holds.
    assert(!app_icon_convert_bytes(png_bytes(0x00, 0), true, out));
    std::vector<uint8_t> truncated = {'i', 'c', 'n', 's'};
    append_be32(truncated, 0);
    truncated.insert(truncated.end(), {'i', 'c', '0', '8'});
    append_be32(truncated, 4096);
    const auto payload = png_bytes(0x08);
    truncated.insert(truncated.end(), payload.begin(), payload.end());
    assert(!app_icon_convert_bytes(truncated, true, out));

    // Refresh decision: rebuild only from a usable source,
    // when the .ico is missing, empty or stale; a current
    // .ico and a source-less fallback both stay.
    assert(app_icon_cache_needs_refresh(false, 0, true, false));
    assert(app_icon_cache_needs_refresh(true, 0, true, false));
    assert(app_icon_cache_needs_refresh(true, 100, true, true));
    assert(!app_icon_cache_needs_refresh(true, 100, true, false));
    assert(!app_icon_cache_needs_refresh(false, 0, false, false));
    assert(!app_icon_cache_needs_refresh(true, 100, false, true));

    // Parity item 233: a needed conversion that fails with
    // no usable .ico left is a named failure, not an
    // iconless shortcut reported as success. A stale .ico
    // fallback, a successful conversion, and no refresh
    // (current .ico or no source icon, the Linux iconless
    // case) all stay ready.
    using Icon = AppIconShortcutIcon;
    assert(app_icon_shortcut_icon(true, false, false) ==
           Icon::ConversionFailed);
    assert(app_icon_shortcut_icon(true, false, true) ==
           Icon::Ready);
    assert(app_icon_shortcut_icon(true, true, false) ==
           Icon::Ready);
    assert(app_icon_shortcut_icon(true, true, true) ==
           Icon::Ready);
    assert(app_icon_shortcut_icon(false, false, false) ==
           Icon::Ready);
    assert(app_icon_shortcut_icon(false, true, false) ==
           Icon::Ready);
    assert(std::string(app_icon_conversion_failure_message()) ==
           "could not convert app icon");
    assert(!app_icon_cache_usable(""));
    assert(!app_icon_cache_usable(
        (fs::temp_directory_path() /
         "lsm-app-icon-convert-tests-missing.ico").string()));

    // Parity item 269: the CLI import/open warm-up, the
    // Linux daemon install job and both icon routes name
    // a failed conversion instead of discarding it. Not
    // attempted (no source icon) and converted both stay
    // silent; a failure names the app and whether a
    // previous cached icon is kept or none is available.
    using Warm = AppIconCacheWarm;
    assert(app_icon_cache_warm(false, false, false) ==
           Warm::Ready);
    assert(app_icon_cache_warm(false, false, true) ==
           Warm::Ready);
    assert(app_icon_cache_warm(true, true, false) ==
           Warm::Ready);
    assert(app_icon_cache_warm(true, true, true) ==
           Warm::Ready);
    assert(app_icon_cache_warm(true, false, false) ==
           Warm::FailedNoCache);
    assert(app_icon_cache_warm(true, false, true) ==
           Warm::FailedStaleCache);
    assert(app_icon_cache_warning("Example", Warm::Ready)
               .empty());
    assert(app_icon_cache_warning(
               "Example", Warm::FailedNoCache) ==
           "could not convert app icon for Example; "
           "no cached icon is available");
    assert(app_icon_cache_warning(
               "Example", Warm::FailedStaleCache) ==
           "could not convert app icon for Example; "
           "the previous cached icon is kept");
    // No name still names the failure, never a path.
    assert(app_icon_cache_warning(
               "", Warm::FailedNoCache) ==
           "could not convert app icon for app; "
           "no cached icon is available");

    // Parity item 271: the Windows installer's icon
    // fetch from the guest names its failure through
    // the same warm decision. A fetched icon and a
    // fetch never attempted (no guest icon path) stay
    // silent; a failed fetch names the app and whether
    // the previous cached PNG is kept or none exists.
    assert(app_icon_fetch_warning("Example", Warm::Ready)
               .empty());
    assert(app_icon_fetch_warning(
               "Example",
               app_icon_cache_warm(true, true, false))
               .empty());
    assert(app_icon_fetch_warning(
               "Example",
               app_icon_cache_warm(false, false, true))
               .empty());
    assert(app_icon_fetch_warning(
               "Example", Warm::FailedNoCache) ==
           "could not fetch app icon for Example; "
           "no cached icon is available");
    assert(app_icon_fetch_warning(
               "Example", Warm::FailedStaleCache) ==
           "could not fetch app icon for Example; "
           "the previous cached icon is kept");
    assert(app_icon_fetch_warning(
               "", Warm::FailedStaleCache) ==
           "could not fetch app icon for app; "
           "the previous cached icon is kept");

    // File form + mtime staleness, in a scratch directory.
    const fs::path dir = fs::temp_directory_path() /
                         "lsm-app-icon-convert-tests";
    std::error_code ec;
    fs::remove_all(dir, ec);
    fs::create_directories(dir, ec);
    const fs::path src = dir / "com.example.App.png";
    const fs::path ico = dir / "icons" / "com.example.App.ico";
    {
        std::ofstream f(src, std::ios::binary);
        f.write(reinterpret_cast<const char*>(png.data()),
                static_cast<std::streamsize>(png.size()));
    }
    assert(app_icon_cache_refresh_needed(ico.string(), src.string()));
    assert(!app_icon_cache_usable(ico.string()));
    assert(app_icon_convert_file(src.string(), ico.string()));
    assert(app_icon_cache_usable(ico.string()));
    // An empty .ico is not a usable fallback (item 233).
    const fs::path empty_ico = dir / "empty.ico";
    { std::ofstream f(empty_ico, std::ios::binary); }
    assert(!app_icon_cache_usable(empty_ico.string()));
    {
        std::ifstream f(ico, std::ios::binary);
        const std::vector<uint8_t> bytes(
            (std::istreambuf_iterator<char>(f)),
            std::istreambuf_iterator<char>());
        assert(ico_wraps(bytes, png));
    }
    // Current .ico: no refresh. Source touched newer (a
    // later apps-sync rewrote the cached PNG): refresh.
    assert(!app_icon_cache_refresh_needed(ico.string(), src.string()));
    const auto ico_time = fs::last_write_time(ico, ec);
    assert(!ec);
    fs::last_write_time(src, ico_time + std::chrono::seconds(5), ec);
    assert(!ec);
    assert(app_icon_cache_refresh_needed(ico.string(), src.string()));
    // No source: the existing .ico stays the fallback, and
    // a missing source converts nothing.
    assert(!app_icon_cache_refresh_needed(ico.string(), ""));
    assert(!app_icon_cache_refresh_needed(
        ico.string(), (dir / "gone.png").string()));
    assert(!app_icon_convert_file((dir / "gone.png").string(),
                                  ico.string()));

    // Parity item 270: the same freshness decision drives
    // the Linux daemon icon route's cached PNG from an
    // .icns source (it used to convert only when no cache
    // existed, serving the first conversion forever). A
    // missing, empty or stale cache rebuilds; a current
    // cache stays; no source keeps the cache fallback.
    const fs::path icns_src = dir / "com.example.Other.icns";
    const fs::path png_cache = dir / "com.example.Other.png";
    {
        std::ofstream f(icns_src, std::ios::binary);
        f.write(reinterpret_cast<const char*>(icns.data()),
                static_cast<std::streamsize>(icns.size()));
    }
    assert(app_icon_cache_refresh_needed(png_cache.string(),
                                         icns_src.string()));
    assert(app_icon_convert_file(icns_src.string(),
                                 png_cache.string()));
    assert(app_icon_cache_usable(png_cache.string()));
    assert(!app_icon_cache_refresh_needed(png_cache.string(),
                                          icns_src.string()));
    // An empty cache file is rebuilt, not served.
    { std::ofstream f(png_cache, std::ios::binary | std::ios::trunc); }
    assert(app_icon_cache_refresh_needed(png_cache.string(),
                                         icns_src.string()));
    assert(app_icon_convert_file(icns_src.string(),
                                 png_cache.string()));
    // A refreshed .icns (newer than the cache) rebuilds.
    const auto cache_time = fs::last_write_time(png_cache, ec);
    assert(!ec);
    fs::last_write_time(icns_src,
                        cache_time + std::chrono::seconds(5), ec);
    assert(!ec);
    assert(app_icon_cache_refresh_needed(png_cache.string(),
                                         icns_src.string()));
    // No source: the existing cache stays the fallback.
    assert(!app_icon_cache_refresh_needed(png_cache.string(), ""));
    assert(!app_icon_cache_refresh_needed(
        png_cache.string(), (dir / "gone.icns").string()));
    // Parity item 272: an empty cached PNG is not a
    // usable icon, so it is neither registered as
    // icon_path nor counted (has_icon / icon_count
    // ask this same judgement); a non-empty regular
    // file is, and missing/empty-path/directory are
    // not.
    const fs::path empty_png = dir / "empty.png";
    { std::ofstream f(empty_png, std::ios::binary | std::ios::trunc); }
    assert(fs::exists(empty_png, ec));
    assert(!app_icon_cache_usable(empty_png.string()));
    assert(app_icon_cache_usable(png_cache.string()));
    assert(!app_icon_cache_usable(""));
    assert(!app_icon_cache_usable((dir / "gone.png").string()));
    assert(!app_icon_cache_usable(dir.string()));

    // Parity item 275: the Linux shortcut icon selection
    // falls through an empty/missing registered icon to a
    // usable cached PNG, and to no icon when neither is
    // usable; a usable registered icon still wins.
    assert(app_shortcut_icon_path(png_cache.string(),
                                  empty_png.string()) ==
           png_cache.string());
    assert(app_shortcut_icon_path(empty_png.string(),
                                  png_cache.string()) ==
           png_cache.string());
    assert(app_shortcut_icon_path(
               (dir / "gone.png").string(),
               png_cache.string()) == png_cache.string());
    assert(app_shortcut_icon_path(empty_png.string(),
                                  empty_png.string())
               .empty());
    assert(app_shortcut_icon_path("", "").empty());
    assert(app_shortcut_icon_path(dir.string(),
                                  png_cache.string()) ==
           png_cache.string());

    fs::remove_all(dir, ec);

    std::cout << "lsm_app_icon_convert_tests ok\n";
    return 0;
}
