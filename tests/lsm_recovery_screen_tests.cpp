// Parity item 235 (fresh-install audit A1/A5/A6/A7/A13, B-D1..D5):
// the shared Recovery screen judgement (settled UI, language
// picker, Terminal evidence incl. a stale verdict covering it),
// the required fresh-install asset table, and the ancestor-walk
// asset/agent-iso/payload-dir lookups.
#include "lsm/fresh_install_assets.hpp"
#include "lsm/guest_agent_install.hpp"
#include "lsm/guest_script_lookup.hpp"
#include "lsm/recovery_screen.hpp"

#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>
#include <vector>

static int failures = 0;
#define CHECK(x) do { if (!(x)) { std::cerr << "FAIL " << __LINE__ << ": " #x "\n"; ++failures; } } while (0)

namespace fs = std::filesystem;
using namespace lsm::runtime;

static std::vector<uint8_t> frame(int w, int h, uint8_t r, uint8_t g,
                                  uint8_t b) {
    std::vector<uint8_t> px(static_cast<size_t>(w) * h * 3);
    for (size_t i = 0; i + 2 < px.size(); i += 3) {
        px[i] = r; px[i + 1] = g; px[i + 2] = b;
    }
    return px;
}
static void paint(std::vector<uint8_t>& px, int w, int x0, int y0,
                  int x1, int y1, uint8_t r, uint8_t g, uint8_t b) {
    for (int y = y0; y < y1; ++y)
        for (int x = x0; x < x1; ++x) {
            uint8_t* p = &px[(static_cast<size_t>(y) * w + x) * 3];
            p[0] = r; p[1] = g; p[2] = b;
        }
}

int main() {
    const int W = 800, H = 500;
    // Verdicts: muted Tahoe green, red, neutral grey.
    CHECK(recovery_verdict_from_pixels(frame(W, H, 108, 170, 113), W, H) ==
          RecoveryVerdict::Green);
    CHECK(recovery_verdict_from_pixels(frame(W, H, 200, 40, 40), W, H) ==
          RecoveryVerdict::Red);
    CHECK(recovery_verdict_from_pixels(frame(W, H, 90, 90, 90), W, H) ==
          RecoveryVerdict::None);

    // Terminal evidence: slate window in the centre counts; slate
    // only at the edges does not; a stale green verdict covering
    // the whole Terminal counts (the resume case).
    {
        auto px = frame(W, H, 90, 90, 90);
        paint(px, W, 100, 60, 700, 440, 38, 44, 56);
        CHECK(recovery_terminal_visible(px, W, H));
    }
    {
        auto px = frame(W, H, 90, 90, 90);
        paint(px, W, 0, 0, W, 40, 38, 44, 56);
        CHECK(!recovery_terminal_visible(px, W, H));
    }
    CHECK(recovery_terminal_visible(frame(W, H, 108, 170, 113), W, H));
    CHECK(!recovery_terminal_visible(frame(W, H, 90, 90, 90), W, H));

    // Settled: black logo is not a UI; a many-colour lit screen
    // is, and three identical polls settle.
    CHECK(recovery_ui_signature(frame(W, H, 0, 0, 0), W, H) == 0);
    std::vector<uint8_t> ui = frame(W, H, 60, 60, 70);
    for (int i = 0; i < 40; ++i)
        paint(ui, W, i * 20, 0, i * 20 + 10, H,
              static_cast<uint8_t>(40 + i * 5),
              static_cast<uint8_t>(200 - i * 4),
              static_cast<uint8_t>(30 + i * 3));
    const uint64_t sig = recovery_ui_signature(ui, W, H);
    CHECK(sig != 0);
    RecoverySettled settled;
    CHECK(!settled.feed(0));
    CHECK(!settled.feed(sig));
    CHECK(!settled.feed(sig));
    CHECK(!settled.feed(sig));
    CHECK(settled.feed(sig));
    settled.reset();
    CHECK(!settled.feed(sig));

    // Language picker: dark corners + blue centre row.
    {
        auto px = frame(W, H, 10, 10, 10);
        paint(px, W, W * 2 / 5, H * 2 / 5, W * 3 / 5, H * 3 / 5,
              20, 80, 220);
        CHECK(recovery_language_picker_visible(px, W, H));
        auto grey = frame(W, H, 90, 90, 90);
        paint(grey, W, W * 2 / 5, H * 2 / 5, W * 3 / 5, H * 3 / 5,
              20, 80, 220);
        CHECK(!recovery_language_picker_visible(grey, W, H));
    }

    // Menu points cycle and stay in range.
    for (int attempt = 0; attempt < 9; ++attempt) {
        const auto* pts = recovery_menu_points(attempt);
        CHECK(pts->menu_x > 0 && pts->menu_x < 0.5);
        CHECK(pts->item_y > pts->menu_y && pts->item_y < 0.5);
    }

    // Required assets: the agent/session/arm64 set is required,
    // legacy + hao are not; missing names come back in table order.
    {
        auto missing = missing_required_fresh_assets(
            [](const char*) { return false; });
        CHECK(missing.size() >= 10);
        CHECK(missing.front() == "lsm-offline-setup.sh");
        bool has_agent = false, has_legacy = false, has_hao = false;
        for (const auto& m : missing) {
            has_agent |= m == "lsm-guest-agent";
            has_legacy |= m == "lsm-guest-agent-legacy";
            has_hao |= m == "hao-embed-toolchain.tar.gz";
        }
        CHECK(has_agent && !has_legacy && !has_hao);
        CHECK(missing_required_fresh_assets(
                  [](const char*) { return true; })
                  .empty());
        // Every required asset has a prebuilt or share candidate.
        for (const auto& a : fresh_install_assets())
            CHECK(!a.rels.empty());
    }

    // Ancestor-walk lookups from a dev-build exe dir.
    {
        const fs::path base =
            fs::temp_directory_path() / "wsm-audit235-lookup";
        std::error_code ec;
        fs::remove_all(base, ec);
        auto touch = [](const fs::path& p) {
            std::error_code e;
            fs::create_directories(p.parent_path(), e);
            std::ofstream(p) << "x";
        };
        touch(base / "src/lsm-guest-agent/prebuilt/lsm-guest-agent");
        touch(base / "src/lsm-guest-agent/install-in-guest-linux.sh");
        touch(base / "scripts/agent-iso.ps1");
        touch(base / "share/lsm/guest-agent/lsm-guest-agent");
        GuestScriptSearch s;
        s.exe_dir = base / "build/windows/bin/Release";
        s.root = base / "data-root";
        s.current_path = base / "elsewhere";
        // Installed share tree at an ancestor wins for the asset;
        // the checkout prebuilt is found when share is absent.
        CHECK(find_guest_asset(s, "guest-agent/lsm-guest-agent") ==
              fs::weakly_canonical(
                  base / "share/lsm/guest-agent/lsm-guest-agent"));
        CHECK(find_guest_asset(
                  s, "lsm-guest-agent/prebuilt/lsm-guest-agent") ==
              fs::weakly_canonical(
                  base / "src/lsm-guest-agent/prebuilt/lsm-guest-agent"));
        CHECK(find_agent_iso_ps1(s) ==
              fs::weakly_canonical(base / "scripts/agent-iso.ps1"));
        CHECK(find_guest_agent_payload_dir(s) ==
              fs::weakly_canonical(base / "src/lsm-guest-agent"));
        fs::remove_all(base, ec);
    }

    // Guest-agent alternate locations include prebuilt/ for the
    // compiled agent (audit B-D3).
    {
        const auto alts = guest_agent_install_alt_candidates(
            fs::path("/payload/guest-agent"), "lsm-guest-agent");
        bool has_prebuilt = false;
        for (const auto& a : alts)
            has_prebuilt |=
                a.generic_string().find("prebuilt/lsm-guest-agent") !=
                std::string::npos;
        CHECK(has_prebuilt);
        CHECK(guest_agent_install_has_alt_locations("lsm-guest-agent"));
    }

    if (failures) {
        std::cerr << failures << " failures\n";
        return 1;
    }
    std::cout << "recovery screen ok\n";
    return 0;
}
