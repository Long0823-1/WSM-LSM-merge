#pragma once
// Parity item 260: tighten a secret
// file or folder to this account
// and verify it landed. Windows
// sets a protected DACL with a
// single current-account ACE and
// reads it back
// (restrict_to_current_account);
// Linux chmods to the expected
// owner-only mode and stats it
// back, so a filesystem that cannot
// enforce the mode reports failure
// instead of silent exposure.
#include "lsm/secret_file_answers.hpp"

#include <filesystem>
#ifdef _WIN32
#include "lsm/ssh_private_key.hpp"
#else
#include <sys/stat.h>
#endif

namespace lsm::runtime {

inline bool tighten_secret_path(
    const std::filesystem::path& path,
    int posix_mode, bool directory = false) {
#ifdef _WIN32
    (void)posix_mode;
    return restrict_to_current_account(path,
                                       directory);
#else
    (void)directory;
    if (::chmod(path.c_str(),
                static_cast<mode_t>(posix_mode)) != 0)
        return false;
    struct stat st {};
    if (::stat(path.c_str(), &st) != 0)
        return false;
    return secret_mode_tightened(
        static_cast<unsigned>(st.st_mode),
        static_cast<unsigned>(posix_mode));
#endif
}

}  // namespace lsm::runtime
