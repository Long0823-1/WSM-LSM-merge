#pragma once
// Recovery screen classification shared by the Windows provisioner's
// installer-prep boot (step_boot_recovery) and its offline-setup
// Recovery boot (boot_into_recovery), parity item 235 (fresh-install
// audit A1/A6/A7/A13). Both waits used to classify the same screens
// differently: installer-prep left its wait as soon as >2% of the
// screen was lit (the Apple logo / progress bar), then burned its
// four fixed Terminal attempts against a Recovery that had not
// finished booting, while boot_into_recovery waited for a settled
// UI signature. The settled/language/terminal/verdict judgements
// live here so both paths -- and the tests -- share one definition.
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace lsm::runtime {

enum class RecoveryVerdict { None, Green, Red };

// Colour verdict painted by a Recovery Terminal command (green =
// success, red = failure). Relative thresholds, so any Terminal
// theme works (Tahoe's Recovery paints a muted 108,170,113).
inline RecoveryVerdict recovery_verdict_from_pixels(
        const std::vector<uint8_t>& px, int w, int h) {
    if (w <= 0 || h <= 0 ||
        px.size() < static_cast<size_t>(w) * h * 3)
        return RecoveryVerdict::None;
    size_t green = 0, red = 0;
    const size_t total = static_cast<size_t>(w) * h;
    for (size_t i = 0; i < total; i += 3) {
        const int r = px[i * 3], g = px[i * 3 + 1], b = px[i * 3 + 2];
        if (g > 120 && g > r + 40 && g > b + 40) ++green;
        else if (r > 140 && r > g + 50 && r > b + 50) ++red;
    }
    const double gf = green / (total / 3.0);
    const double rf = red / (total / 3.0);
    if (gf > 0.04 && gf > rf) return RecoveryVerdict::Green;
    if (rf > 0.04) return RecoveryVerdict::Red;
    return RecoveryVerdict::None;
}

// Fraction of sampled pixels matching Terminal's slate background
// (about 38,44,56). Recovery itself is neutral grey and Apple's
// setup screens do not use this colour.
inline double recovery_terminal_slate_fraction(
        const std::vector<uint8_t>& px, int w, int h,
        double* centre_fraction = nullptr) {
    if (centre_fraction) *centre_fraction = 0;
    if (w <= 0 || h <= 0 ||
        px.size() < static_cast<size_t>(w) * h * 3)
        return 0;
    size_t hit = 0, n = 0, centre_hit = 0, centre_n = 0;
    for (int y = 0; y < h; y += 6)
        for (int x = 0; x < w; x += 6, ++n) {
            const uint8_t* p = &px[(static_cast<size_t>(y) * w + x) * 3];
            const bool slate =
                std::abs(p[0] - 38) <= 9 && std::abs(p[1] - 44) <= 9 &&
                std::abs(p[2] - 56) <= 9 && p[2] >= p[0] + 10;
            if (slate) ++hit;
            if (x >= w / 4 && x < 3 * w / 4 && y >= h / 4 &&
                y < 3 * h / 4) {
                ++centre_n;
                if (slate) ++centre_hit;
            }
        }
    if (centre_fraction && centre_n)
        *centre_fraction =
            static_cast<double>(centre_hit) / centre_n;
    return n ? static_cast<double>(hit) / n : 0;
}

// Terminal is on screen when its slate window covers a real part of
// the screen (centre included, so a slate-coloured desktop picture
// edge cannot pass), OR when a previous command's colour verdict
// still paints the whole Terminal window: on a resumed install the
// green verdict of the last command covers the slate completely,
// so the slate test alone read false forever and every Terminal
// attempt timed out although Terminal was open (measured on a real
// resume, 2026-12-28). A verdict is only ever painted by the
// Terminal command channel, so it is Terminal evidence; the caller
// clears it (guest_shell's neutral reset) before typing a command.
inline bool recovery_terminal_visible(
        const std::vector<uint8_t>& px, int w, int h) {
    if (recovery_verdict_from_pixels(px, w, h) !=
        RecoveryVerdict::None)
        return true;
    double centre = 0;
    const double slate =
        recovery_terminal_slate_fraction(px, w, h, &centre);
    return slate > 0.05 && centre > 0.02;
}

// UI signature for the settled judgement: 0 = not a UI yet (mostly
// black Apple logo, or the firmware's plain grey screen); Recovery
// has a gradient, a window and icons, so it has many colours and a
// mostly lit screen. The boot progress bar changes the signature;
// Recovery's options window / language picker sit still.
inline uint64_t recovery_ui_signature(const std::vector<uint8_t>& px,
                                      int w, int h) {
    if (w <= 0 || h <= 0 ||
        px.size() < static_cast<size_t>(w) * h * 3)
        return 0;
    uint64_t s = 1469598103934665603ull;
    size_t lit = 0, n = 0;
    std::vector<bool> seen(4096, false);
    int colours = 0;
    for (int y = 0; y < h; y += 8)
        for (int x = 0; x < w; x += 8, ++n) {
            const uint8_t* p = &px[(static_cast<size_t>(y) * w + x) * 3];
            s = (s ^ (p[0] >> 3) ^ ((p[1] >> 3) << 5) ^
                 ((p[2] >> 3) << 10)) * 1099511628211ull;
            if (p[0] + p[1] + p[2] > 60) ++lit;
            const int q = (p[0] >> 4) << 8 | (p[1] >> 4) << 4 |
                          (p[2] >> 4);
            if (!seen[q]) { seen[q] = true; ++colours; }
        }
    return (n && lit * 20 > n && colours >= 24) ? s : 0;
}

// Settled = the same UI signature for `needed` consecutive polls
// (the callers poll every 5 s and need 3, i.e. unchanged for 15 s).
struct RecoverySettled {
    uint64_t prev = 0;
    int still = 0;
    // Feed one poll's signature (0 = no UI / no frame); returns
    // true once settled.
    bool feed(uint64_t sig, int needed = 3) {
        if (sig == 0) { prev = 0; still = 0; return false; }
        still = (sig == prev) ? still + 1 : 0;
        prev = sig;
        return still >= needed;
    }
    void reset() { prev = 0; still = 0; }
};

// Recovery's Language picker (no menu bar, so Utilities > Terminal
// is unreachable until the preselected language is confirmed with
// Return): dark corners and a blue selection row in the centre.
// Detecting it inside the settle loop -- instead of after the whole
// 300 s wait -- is audit A7: the picker is a settled UI, so the old
// code sat on it for five minutes before confirming.
inline bool recovery_language_picker_visible(
        const std::vector<uint8_t>& px, int w, int h) {
    if (w < 100 || h < 100 ||
        px.size() < static_cast<size_t>(w) * h * 3)
        return false;
    auto at = [&](int x, int y) {
        return &px[(static_cast<size_t>(y) * w + x) * 3];
    };
    const uint8_t* c1 = at(10, 10);
    const uint8_t* c2 = at(w - 10, h - 10);
    size_t blue = 0, n = 0;
    for (int y = h * 2 / 5; y < h * 3 / 5; y += 4)
        for (int x = w * 2 / 5; x < w * 3 / 5; x += 4, ++n) {
            const uint8_t* q = at(x, y);
            if (q[2] > 140 && q[0] < 90 && q[1] < 140) ++blue;
        }
    return c1[0] + c1[1] + c1[2] < 90 &&
           c2[0] + c2[1] + c2[2] < 90 && n && blue * 100 > n;
}

// Utilities > Terminal menu click points as fractions of the guest
// display, in the order open_recovery_terminal tries them. The
// first pair is the measured 872x492 layout; the others cover
// wider/narrower menu bars (a different Recovery resolution or
// language moves "Utilities"), and every attempt is verified with
// recovery_terminal_visible before anything is typed, so a wrong
// point costs one retry instead of the whole install (audit A13).
struct RecoveryMenuPoints {
    double menu_x, menu_y, item_x, item_y;
};
inline const RecoveryMenuPoints* recovery_menu_points(int attempt) {
    static const RecoveryMenuPoints points[] = {
        {122.0 / 872, 7.0 / 492, 125.0 / 872, 48.0 / 492},
        {0.115, 0.014, 0.120, 0.098},
        {0.165, 0.014, 0.170, 0.098},
        {0.090, 0.014, 0.095, 0.120},
    };
    const int count =
        static_cast<int>(sizeof(points) / sizeof(points[0]));
    return &points[attempt < 0 ? 0 : attempt % count];
}

} // namespace lsm::runtime
