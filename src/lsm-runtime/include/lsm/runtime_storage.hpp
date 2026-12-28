#pragma once
#include <cstdint>
#include <filesystem>
#include <string>

namespace lsm::runtime {
// Parity item 239 (audit C): the
// free-space floor for a fresh
// install. An import instead
// needs only its own required
// bytes (+ slack), so the floor
// is a parameter, not a constant
// baked into every storage move.
inline constexpr uint64_t kFreshInstallStorageMinFreeBytes =
    59700000000ull;

// True when `destination` already
// is the selected runtime storage
// (case-insensitive, lexically
// normalised): re-applying it is
// a no-op success, not the
// "choose an empty folder"
// refusal the switch mechanics
// would otherwise answer.
bool runtime_storage_is_current(const std::filesystem::path& root,
                                const std::filesystem::path& destination);

// The conditions select_runtime_
// storage enforces, checked
// without creating anything, so
// storage/validate and storage
// apply agree: local folder (not
// a drive root or UNC share),
// outside the current runtime/tmp
// folders, those folders still
// empty, destination empty or
// absent, and at least
// min_free_bytes free on its
// drive. The current storage
// passes trivially (no-op).
bool check_runtime_storage(const std::filesystem::path& root,
                           const std::filesystem::path& destination,
                           uint64_t min_free_bytes, std::string& error);

// Select storage before any VM or download exists. Existing data is never moved or deleted.
bool select_runtime_storage(const std::filesystem::path& root,
                            const std::filesystem::path& destination, std::string& error,
                            uint64_t min_free_bytes = kFreshInstallStorageMinFreeBytes);
std::filesystem::path runtime_storage_path(const std::filesystem::path& root);
}
