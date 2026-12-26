#pragma once
// Parity item 70: the Linux Manager honours
// LSM_MANAGER_WIDTH / LSM_MANAGER_HEIGHT for its initial window
// size (src/lsm-manager-app/main.cpp: a value below 420 / 480, or
// no value at all, keeps the default), but the Windows WebView2
// Manager ignored both and always opened at a fixed 1280x820, so
// the same environment that sizes the Manager on Linux did
// nothing on Windows. This header is the shared decision: the
// caller passes the primary (WSM_* on Windows) and alias (LSM_*)
// spellings of each dimension plus its own defaults, and gets
// the size to open with. Linux behaviour/strings are unchanged;
// the Linux Manager keeps its own Qt parsing and defaults.
#include <cstdlib>
#include <string>

namespace lsm::runtime {

struct ManagerWindowSize {
    int width;
    int height;
};

// The Linux Manager's minimums: a smaller requested dimension is
// ignored and the default for that dimension is used instead.
inline constexpr int kManagerWindowMinWidth = 420;
inline constexpr int kManagerWindowMinHeight = 480;

// One dimension. `primary` wins when set (non-empty), exactly
// like the WSM_*/LSM_* port resolution in lsm/paths.hpp: an
// invalid primary does not fall through to the alias. A value
// that is not a whole number, or is below the minimum, keeps
// the default. Empty/nullptr means unset.
inline int manager_window_dimension(const char* primary,
                                    const char* alias, int minimum,
                                    int fallback) {
    const char* value =
        (primary && *primary) ? primary : alias;
    if (!value || !*value) return fallback;
    char* end = nullptr;
    const long parsed = std::strtol(value, &end, 10);
    if (!end || end == value || *end) return fallback;
    if (parsed < minimum) return fallback;
    return static_cast<int>(parsed);
}

inline ManagerWindowSize manager_window_size(
    const char* width_primary, const char* width_alias,
    const char* height_primary, const char* height_alias,
    int default_width, int default_height) {
    return {
        manager_window_dimension(width_primary, width_alias,
                                 kManagerWindowMinWidth,
                                 default_width),
        manager_window_dimension(height_primary, height_alias,
                                 kManagerWindowMinHeight,
                                 default_height),
    };
}

}  // namespace lsm::runtime
