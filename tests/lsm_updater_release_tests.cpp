// Windows updater release target (parity item 24): the updater reads
// Long0823-1/WSM-LSM-merge releases and installs exactly the
// WSM-Setup-<version>-x64.exe asset the Inno Setup build produces.
// Both OSes pin the repo path, asset name and JSON parsing so the
// Windows updater can never drift back to the Linux repo / LSM-Setup
// asset (which made every update check find nothing installable).
#include "lsm/updater_release.hpp"

#include <iostream>
#include <string>

static int failures = 0;
#define CHECK(x) do { if (!(x)) { std::cerr << "FAIL " << __LINE__ << ": " #x "\n"; ++failures; } } while (0)

namespace {
using namespace lsm::runtime::updater_release;

// Shape of a GitHub latest-release body: decoy assets first (the old
// LSM-Setup name, a checksum file, a same-named asset on a foreign
// host), then the real WSM installer asset.
std::string release_json() {
    return R"JSON({
  "url": "https://api.github.com/repos/Long0823-1/WSM-LSM-merge/releases/1",
  "tag_name": "v0.4.0",
  "name": "WSM 0.4.0",
  "assets": [
    {
      "url": "https://api.github.com/repos/Long0823-1/WSM-LSM-merge/releases/assets/10",
      "name": "LSM-Setup-0.4.0.exe",
      "size": 111,
      "digest": "sha256:aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa",
      "browser_download_url": "https://github.com/Long0823-1/WSM-LSM-merge/releases/download/v0.4.0/LSM-Setup-0.4.0.exe"
    },
    {
      "url": "https://api.github.com/repos/Long0823-1/WSM-LSM-merge/releases/assets/11",
      "name": "WSM-Setup-0.4.0-x64.exe.sha256",
      "size": 65,
      "browser_download_url": "https://github.com/Long0823-1/WSM-LSM-merge/releases/download/v0.4.0/WSM-Setup-0.4.0-x64.exe.sha256"
    },
    {
      "url": "https://api.github.com/repos/Long0823-1/WSM-LSM-merge/releases/assets/12",
      "name": "WSM-Setup-0.4.0-x64.exe",
      "size": 222,
      "browser_download_url": "https://example.com/WSM-Setup-0.4.0-x64.exe"
    },
    {
      "url": "https://api.github.com/repos/Long0823-1/WSM-LSM-merge/releases/assets/13",
      "name": "WSM-Setup-0.4.0-x64.exe",
      "size": 12345678,
      "digest": "sha256:0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef",
      "browser_download_url": "https://github.com/Long0823-1/WSM-LSM-merge/releases/download/v0.4.0/WSM-Setup-0.4.0-x64.exe"
    }
  ]
})JSON";
}
}  // namespace

int main() {
    CHECK(std::string(kLatestReleasePath) ==
          "/repos/Long0823-1/WSM-LSM-merge/releases/latest");
    CHECK(installer_asset_name("0.4.0") == "WSM-Setup-0.4.0-x64.exe");

    const Release r = parse_latest_release(release_json());
    CHECK(r.version == "0.4.0");
    CHECK(r.installer_url ==
          "https://github.com/Long0823-1/WSM-LSM-merge/releases/download/"
          "v0.4.0/WSM-Setup-0.4.0-x64.exe");
    CHECK(r.installer_size == 12345678);
    CHECK(r.installer_sha256 ==
          "0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef");

    // A release whose only installer asset uses the old LSM-Setup name
    // (or a different version) yields no installer: never installable.
    const Release old = parse_latest_release(
        R"({"tag_name":"0.4.1","assets":[{"url":"https://api.github.com/x",)"
        R"("size":5,"browser_download_url":)"
        R"("https://github.com/Long0823-1/WSM-LSM-merge/releases/download/)"
        R"(0.4.1/LSM-Setup-0.4.1.exe"}]})");
    CHECK(old.version == "0.4.1");
    CHECK(old.installer_url.empty());
    CHECK(old.installer_size == 0);
    CHECK(old.installer_sha256.empty());

    // No digest published: size still read, sha256 stays empty.
    const Release nod = parse_latest_release(
        R"({"tag_name":"v1.0.0","assets":[{"url":"https://api.github.com/x",)"
        R"("size":42,"browser_download_url":)"
        R"("https://github.com/Long0823-1/WSM-LSM-merge/releases/download/)"
        R"(v1.0.0/WSM-Setup-1.0.0-x64.exe"}]})");
    CHECK(nod.version == "1.0.0");
    CHECK(nod.installer_size == 42);
    CHECK(nod.installer_sha256.empty());

    // Empty / tagless bodies parse to nothing.
    CHECK(parse_latest_release("").version.empty());
    CHECK(parse_latest_release("{}").installer_url.empty());

    if (failures) {
        std::cerr << failures << " failure(s)\n";
        return 1;
    }
    std::cout << "lsm_updater_release_tests ok\n";
    return 0;
}
