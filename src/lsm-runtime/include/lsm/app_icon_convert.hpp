#pragma once
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <string>
#include <system_error>
#include <vector>

namespace lsm::runtime {

// Parity item 201: the app icon conversion both OSes share.
// A registered app's icon_path is usually a host-cached PNG
// (guest apps-sync installs <id>.png and records it; the app
// installer does the same), sometimes a local .icns from an
// imported bundle. The Linux convert_icns_to_ico accepts
// both: a PNG input is copied as-is for a .png output and
// wrapped PNG-in-ICO for a .ico output, and an .icns input
// contributes its best PNG chunk (ic08 over ic09 over ic07
// over ic10, any other PNG chunk last). The Windows
// convert_icns_to_ico demanded the "icns" magic, so every
// PNG icon_path failed conversion and `lsm app-shortcut`,
// `lsm relink-shortcuts`, the daemon shortcut route and the
// daemon icon route produced shortcuts with no icon (or no
// icon at all) for exactly the apps apps-sync registered.
// The byte conversion below is the Linux logic verbatim and
// both OSes' convert_icns_to_ico run it; Linux behaviour
// and output bytes are unchanged.
inline bool app_icon_convert_bytes(const std::vector<uint8_t>& data,
                                   bool out_is_ico,
                                   std::vector<uint8_t>& out) {
    const uint8_t png_magic[8] = {0x89, 'P', 'N', 'G',
                                  0x0D, 0x0A, 0x1A, 0x0A};
    std::vector<uint8_t> png;
    if (data.size() > 8 &&
        std::memcmp(data.data(), png_magic, 8) == 0) {
        png = data;
    } else {
        if (data.size() < 8 ||
            std::memcmp(data.data(), "icns", 4) != 0)
            return false;
        auto be32 = [](const uint8_t* p) {
            return (static_cast<uint32_t>(p[0]) << 24) |
                   (static_cast<uint32_t>(p[1]) << 16) |
                   (static_cast<uint32_t>(p[2]) << 8) |
                   static_cast<uint32_t>(p[3]);
        };
        std::vector<uint8_t> best;
        int best_rank = -1;
        size_t pos = 8;
        while (pos + 8 <= data.size()) {
            const char* tag =
                reinterpret_cast<const char*>(data.data() + pos);
            const uint32_t len = be32(data.data() + pos + 4);
            if (len < 8 || pos + len > data.size()) break;
            const size_t payload_len = len - 8;
            const uint8_t* payload = data.data() + pos + 8;
            if (payload_len > 8 &&
                std::memcmp(payload, png_magic, 8) == 0) {
                int rank = 0;
                if (!std::memcmp(tag, "ic08", 4)) rank = 4;
                else if (!std::memcmp(tag, "ic09", 4)) rank = 3;
                else if (!std::memcmp(tag, "ic07", 4)) rank = 2;
                else if (!std::memcmp(tag, "ic10", 4)) rank = 1;
                if (rank > best_rank) {
                    best_rank = rank;
                    best.assign(payload, payload + payload_len);
                }
            }
            pos += len;
        }
        if (best.empty()) return false;
        png = std::move(best);
    }
    if (!out_is_ico) {
        out = std::move(png);
        return true;
    }
    // ICONDIR (6 bytes) + ICONDIRENTRY (16 bytes) + PNG
    // payload; width/height 0 encode 256 in ICO.
    uint8_t hdr[22] = {};
    hdr[2] = 1;  // type = 1 (ICO)
    hdr[4] = 1;  // count = 1 image
    hdr[10] = 1; // planes
    hdr[12] = 32; // bpp
    const uint32_t png_sz = static_cast<uint32_t>(png.size());
    const uint32_t offset = 22;
    std::memcpy(hdr + 14, &png_sz, 4);
    std::memcpy(hdr + 18, &offset, 4);
    out.assign(hdr, hdr + sizeof(hdr));
    out.insert(out.end(), png.begin(), png.end());
    return true;
}

// File form of the conversion above, shared by both OSes'
// convert_icns_to_ico: the output extension decides the
// wrap (".ico" wraps, anything else is the raw PNG), as on
// Linux.
inline bool app_icon_convert_file(const std::string& icon_path,
                                  const std::string& out_path) {
    std::ifstream f(icon_path, std::ios::binary);
    if (!f) return false;
    const std::vector<uint8_t> data(
        (std::istreambuf_iterator<char>(f)),
        std::istreambuf_iterator<char>());
    std::vector<uint8_t> out_bytes;
    if (!app_icon_convert_bytes(
            data,
            std::filesystem::path(out_path).extension() == ".ico",
            out_bytes))
        return false;
    std::error_code ec;
    std::filesystem::create_directories(
        std::filesystem::path(out_path).parent_path(), ec);
    std::ofstream out(out_path, std::ios::binary | std::ios::trunc);
    if (!out) return false;
    out.write(reinterpret_cast<const char*>(out_bytes.data()),
              static_cast<std::streamsize>(out_bytes.size()));
    return out.good();
}

// Parity item 201, stale half: the Windows shortcut/icon
// routes converted only when no cached .ico existed, so an
// icon refreshed by a later apps-sync (the cached PNG is
// rewritten in place) never reached the shortcut -- the
// .ico from the first conversion stayed forever. Linux
// shortcuts name icon_path itself, so they always show the
// current icon. The cached icon is (re)built when the
// source exists and the cache is missing, empty, or older
// than the source; with no usable source an existing cache
// is kept as the fallback it already was. Parity item 270
// generalises the decision from the Windows .ico cache to
// every cached icon (the names were app_icon_ico_*): the
// Linux daemon icon route converted an .icns source only
// when no cached PNG existed, so a refreshed .icns never
// reached the Manager -- the first conversion's PNG was
// served forever, and an empty cache file was served as
// the icon. Both OSes now ask this one decision.
inline bool app_icon_cache_needs_refresh(bool cache_exists,
                                       uint64_t cache_size,
                                       bool source_exists,
                                       bool source_newer_than_cache) {
    return source_exists &&
           (!cache_exists || cache_size == 0 ||
            source_newer_than_cache);
}

inline bool app_icon_cache_refresh_needed(
    const std::string& cache_path,
    const std::string& source_path) {
    namespace fs = std::filesystem;
    std::error_code ec;
    const bool source_exists = !source_path.empty() &&
        fs::is_regular_file(source_path, ec);
    const bool cache_exists = !cache_path.empty() &&
        fs::is_regular_file(cache_path, ec);
    const uint64_t cache_size = cache_exists
        ? static_cast<uint64_t>(fs::file_size(cache_path, ec))
        : 0;
    bool source_newer = false;
    if (cache_exists && source_exists) {
        std::error_code src_ec, cache_ec;
        const auto src_time = fs::last_write_time(source_path, src_ec);
        const auto cache_time =
            fs::last_write_time(cache_path, cache_ec);
        source_newer = !src_ec && !cache_ec && src_time > cache_time;
    }
    return app_icon_cache_needs_refresh(cache_exists, cache_size,
                                      source_exists, source_newer);
}

// Parity item 233: a failed icon conversion is reported,
// not swallowed. Linux shortcuts name icon_path itself, so
// there is no conversion step to fail: an existing icon
// shows, and no icon at all still creates an iconless
// shortcut. Windows must convert icon_path to a cached
// .ico first, and `lsm relink-shortcuts`,
// `lsm app-shortcut` and the daemon shortcut route all
// discarded the conversion result, so an app whose source
// icon exists but does not convert (a corrupt cached PNG
// or .icns, an unwritable icon cache) got an iconless
// shortcut reported as "linked" / exit 0 / 200 created.
// The conversion only counts as failed when a refresh was
// needed, it did not succeed, and no usable .ico remains:
// a stale .ico kept as the item 201 fallback still gives
// the shortcut its (old) icon, and no source icon keeps
// the Linux iconless-shortcut behaviour.
enum class AppIconShortcutIcon { Ready, ConversionFailed };

inline AppIconShortcutIcon app_icon_shortcut_icon(
    bool refresh_needed, bool convert_ok, bool ico_usable) {
    return refresh_needed && !convert_ok && !ico_usable
               ? AppIconShortcutIcon::ConversionFailed
               : AppIconShortcutIcon::Ready;
}

inline bool app_icon_cache_usable(const std::string& cache_path) {
    namespace fs = std::filesystem;
    std::error_code ec;
    return !cache_path.empty() &&
           fs::is_regular_file(cache_path, ec) &&
           fs::file_size(cache_path, ec) > 0 && !ec;
}

// Parity item 275: the Linux shortcut routes picked the
// shortcut icon by exists() alone. A registered icon_path
// that exists but is empty (a truncated earlier copy) was
// chosen over a usable cached PNG, and an empty cached PNG
// was chosen when icon_path was gone, so the .desktop
// entry named an empty file as its Icon= and showed no
// icon -- the same empty cache item 272 stopped counting
// as an icon. Both routes now ask this one selection: the
// registered icon when usable, else the cached PNG when
// usable, else no icon (the iconless shortcut both OSes
// already create). A usable icon is picked exactly as
// before, so success bytes are unchanged.
inline std::string app_shortcut_icon_path(
    const std::string& icon_path,
    const std::string& cached_path) {
    if (app_icon_cache_usable(icon_path)) return icon_path;
    if (app_icon_cache_usable(cached_path)) return cached_path;
    return {};
}

// The named refusal for the CLI (after "Error: ", with a
// full stop) and the daemon shortcut route's error field;
// no Linux wording exists to copy, as Linux has no
// conversion step (see above).
inline const char* app_icon_conversion_failure_message() {
    return "could not convert app icon";
}

// Parity item 269: the remaining convert_icns_to_ico
// callers name a failed conversion instead of discarding
// it. Item 233 covered the shortcut routes; the CLI
// import/open cache warm-up (both OSes), the Linux
// daemon install job and both daemons' icon route still
// threw the result away, so an app whose source icon
// exists but does not convert imported / installed /
// answered its icon route over a missing cached icon --
// or, worse, a stale one from an earlier conversion --
// with nothing naming the failure anywhere. The import
// and install themselves still succeed (registration is
// their product, and the shortcut/icon routes retry the
// conversion), so the failure is a named warning/log
// line, not a failed import: no cached icon left, or
// the previous cached icon kept. Success bytes, stage
// and exit codes are unchanged; the line names the app,
// never a full path. Parity item 270: the Windows app
// installer's png_to_ico was the last discarded result --
// the icon PNG copied from the guest converted to the
// cached .ico with its failure thrown away, so an install
// finished over a missing or stale .ico unnamed. It names
// the failure through this same decision (daemon log line,
// install still succeeds); the Linux install job's
// conversion already did (item 269).
enum class AppIconCacheWarm {
    Ready,
    FailedNoCache,
    FailedStaleCache
};

inline AppIconCacheWarm app_icon_cache_warm(
    bool attempted, bool convert_ok, bool cache_usable) {
    if (!attempted || convert_ok)
        return AppIconCacheWarm::Ready;
    return cache_usable
               ? AppIconCacheWarm::FailedStaleCache
               : AppIconCacheWarm::FailedNoCache;
}

inline std::string app_icon_cache_warning(
    const std::string& app_name, AppIconCacheWarm warm) {
    if (warm == AppIconCacheWarm::Ready) return {};
    const std::string name =
        app_name.empty() ? "app" : app_name;
    return std::string(app_icon_conversion_failure_message()) +
           " for " + name +
           (warm == AppIconCacheWarm::FailedStaleCache
                ? "; the previous cached icon is kept"
                : "; no cached icon is available");
}

// Parity item 271: the Windows app installer's icon
// fetch itself was silent. Item 270 named a failed
// png_to_ico after copy_from_guest succeeded, but a
// failed copy (the guest produced no icon PNG, SSH
// dropped, the cache folder unwritable) fell through
// with nothing naming it, and the registry recorded
// whatever PNG already sat in the cache -- a stale
// icon from an earlier install, kept unnamed. The
// fetch now lands on a .tmp sibling and only renames
// over the cached PNG once it arrived whole, so a
// failed or partial copy cannot truncate the previous
// icon either; the failure is named through the same
// item 269 warm decision (previous cache kept vs none
// available) while the install still succeeds, as
// registration is its product and apps-sync / the icon
// routes retry. Linux has no equivalent fetch: its
// install job registers a local bundle and converts
// the local icon (item 269), so there is no Linux
// site to align. Success bytes and stage are
// unchanged; the line names the app, never a path.
inline std::string app_icon_fetch_warning(
    const std::string& app_name, AppIconCacheWarm warm) {
    if (warm == AppIconCacheWarm::Ready) return {};
    const std::string name =
        app_name.empty() ? "app" : app_name;
    return "could not fetch app icon for " + name +
           (warm == AppIconCacheWarm::FailedStaleCache
                ? "; the previous cached icon is kept"
                : "; no cached icon is available");
}

} // namespace lsm::runtime
