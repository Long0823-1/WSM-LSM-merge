#pragma once
// LSM's own version, the single source of truth: `lsm --version`, the
// guest agent, the CMake project version, and the Windows installer
// (scripts/build-wsm-installer.ps1 reads this file and refuses to
// build when CMakeLists.txt disagrees) all carry this number. The
// updater compares it with the newest GitHub release. Bump it here
// and in CMakeLists.txt (and the guest-agent copies) together.
namespace lsm {
inline constexpr const char* kLsmVersion = "0.3.35";
}
