// Parity item 70: the Windows Manager honours
// WSM_MANAGER_WIDTH / WSM_MANAGER_HEIGHT (LSM_* aliases) for its
// initial window size, like the Linux Manager honours
// LSM_MANAGER_WIDTH / LSM_MANAGER_HEIGHT. Unset, invalid or
// below-minimum values keep the caller's default per dimension.
#include "lsm/manager_window_size.hpp"

#include <cassert>
#include <iostream>

int main() {
    using namespace lsm::runtime;

    // Nothing set: the Windows default is kept.
    auto size = manager_window_size(nullptr, nullptr, nullptr,
                                    nullptr, 1280, 820);
    assert(size.width == 1280 && size.height == 820);
    size = manager_window_size("", "", "", "", 1280, 820);
    assert(size.width == 1280 && size.height == 820);

    // Primary (WSM_*) values win over the alias.
    size = manager_window_size("1600", "900", "1000", "600",
                               1280, 820);
    assert(size.width == 1600 && size.height == 1000);

    // The LSM_* alias applies when the primary is unset, per
    // dimension independently.
    size = manager_window_size(nullptr, "900", "", "600",
                               1280, 820);
    assert(size.width == 900 && size.height == 600);
    size = manager_window_size("1600", nullptr, nullptr, "600",
                               1280, 820);
    assert(size.width == 1600 && size.height == 600);

    // An invalid primary does not fall through to the alias,
    // matching the WSM_*/LSM_* port resolution.
    size = manager_window_size("wide", "900", "10x", "600",
                               1280, 820);
    assert(size.width == 1280 && size.height == 820);

    // Below the Linux minimums (420 / 480) the default is kept;
    // exactly at the minimum is honoured.
    size = manager_window_size("419", nullptr, "479", nullptr,
                               1280, 820);
    assert(size.width == 1280 && size.height == 820);
    size = manager_window_size("420", nullptr, "480", nullptr,
                               1280, 820);
    assert(size.width == 420 && size.height == 480);

    // Negative and zero values are below the minimum.
    size = manager_window_size("-800", nullptr, "0", nullptr,
                               1280, 820);
    assert(size.width == 1280 && size.height == 820);

    std::cout << "lsm_manager_window_size_tests ok\n";
    return 0;
}
