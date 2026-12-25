#pragma once
// Which GitHub release the Windows updater installs (parity item 24).
//
// The Windows build is WSM from Long0823-1/WSM-LSM-merge, and its
// installer asset is WSM-Setup-<version>-x64.exe (packaging/windows/
// wsm.iss OutputBaseFilename, scripts/build-wsm-installer.ps1). The
// updater used to read the Linux repo's releases and look for an
// LSM-Setup-*.exe asset, so it could never find a WSM update. The
// release-JSON parsing lives here, OS-free, so both-OS tests pin the
// repo path, the asset name and the size/digest extraction; the Linux
// updater keeps reading its own repo and does not use this header.
#include <cstdint>
#include <cstdlib>
#include <string>

namespace lsm::runtime::updater_release {

// GitHub API path of the newest WSM (Windows) release.
inline constexpr const char* kLatestReleasePath =
    "/repos/Long0823-1/WSM-LSM-merge/releases/latest";

// Installer asset file name for a release version (no leading "v").
inline std::string installer_asset_name(const std::string& version) {
    return "WSM-Setup-" + version + "-x64.exe";
}

struct Release {
    std::string version;           // tag without a leading "v"
    std::string installer_url;     // browser_download_url of the asset
    uint64_t installer_size = 0;
    std::string installer_sha256;  // lowercase hex, empty when absent
};

namespace detail {
inline std::string json_string_after(const std::string& json,
                                     const std::string& key, size_t from = 0,
                                     size_t* at = nullptr) {
    const std::string k = "\"" + key + "\"";
    size_t p = json.find(k, from);
    if (p == std::string::npos) return {};
    p = json.find(':', p + k.size());
    if (p == std::string::npos) return {};
    p = json.find('"', p);
    if (p == std::string::npos) return {};
    const size_t e = json.find('"', p + 1);
    if (e == std::string::npos) return {};
    if (at) *at = p;
    return json.substr(p + 1, e - p - 1);
}
}  // namespace detail

// Parse a GitHub "latest release" JSON body. The installer asset must
// be exactly installer_asset_name(version) served from github.com;
// any other asset (including the old LSM-Setup-*.exe name) is ignored,
// so a release without the WSM installer reports no installer.
inline Release parse_latest_release(const std::string& body) {
    Release r;
    std::string tag = detail::json_string_after(body, "tag_name");
    while (!tag.empty() && (tag[0] == 'v' || tag[0] == 'V')) tag.erase(0, 1);
    r.version = tag;
    if (tag.empty()) return r;
    const std::string wanted = installer_asset_name(tag);
    for (size_t from = 0;;) {
        size_t at = 0;
        const std::string url =
            detail::json_string_after(body, "browser_download_url", from, &at);
        if (url.empty()) break;
        from = at + 1;
        const std::string name = url.substr(url.find_last_of('/') + 1);
        if (name != wanted) continue;
        if (url.rfind("https://github.com/", 0) != 0) continue;
        r.installer_url = url;
        // Fields of the same asset come before browser_download_url.
        const size_t asset_start = body.rfind("\"url\"", at);
        const size_t size_at = body.rfind("\"size\":", at);
        if (size_at != std::string::npos &&
            (asset_start == std::string::npos || size_at > asset_start))
            r.installer_size =
                std::strtoull(body.c_str() + size_at + 7, nullptr, 10);
        size_t digest_at = 0;
        const std::string digest = detail::json_string_after(
            body, "digest", asset_start == std::string::npos ? 0 : asset_start,
            &digest_at);
        if (digest_at < at && digest.rfind("sha256:", 0) == 0)
            r.installer_sha256 = digest.substr(7);
        break;
    }
    return r;
}

}  // namespace lsm::runtime::updater_release
