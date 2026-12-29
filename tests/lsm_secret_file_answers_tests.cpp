// Parity item 260: secret-file
// tightening verdicts pinned here;
// both OSes decide through them,
// and tighten_secret_path itself
// is exercised on a real file.
#include "lsm/secret_file.hpp"

#include <cassert>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <random>
#include <string>
#ifndef _WIN32
#include <sys/stat.h>
#endif

int main() {
    using namespace lsm::runtime;
    namespace fs = std::filesystem;

    assert(secret_mode_tightened(0600, 0600));
    assert(secret_mode_tightened(0100600, 0600));
    assert(secret_mode_tightened(0700, 0700));
    assert(!secret_mode_tightened(0644, 0600));
    assert(!secret_mode_tightened(0777, 0600));
    assert(!secret_mode_tightened(0755, 0700));
    assert(!secret_mode_tightened(0600, 0700));
    assert(!secret_mode_tightened(0, 0600));

    assert(secret_permissions_log("WebDAV share token", true).empty());
    const std::string log =
        secret_permissions_log("WebDAV share token", false);
    assert(log.find("WebDAV share token") != std::string::npos);
    assert(log.find("other local accounts") != std::string::npos);

    const std::string error =
        secret_permissions_error("offline payload folder");
    assert(error.find("offline payload folder") !=
           std::string::npos);
    assert(error.find("setup stopped") != std::string::npos);

    std::random_device rd;
    const fs::path dir = fs::temp_directory_path() /
        ("lsm-secret-file-test-" + std::to_string(rd()));
    fs::create_directories(dir);
    const fs::path file = dir / "secret.txt";
    { std::ofstream f(file); f << "x\n"; }
#ifndef _WIN32
    ::chmod(file.c_str(), 0644);
#endif
    assert(tighten_secret_path(file, 0600));
#ifndef _WIN32
    struct stat st {};
    assert(::stat(file.c_str(), &st) == 0);
    assert(secret_mode_tightened(
        static_cast<unsigned>(st.st_mode), 0600));
    // Re-tightening an already tight
    // file (existing token/password)
    // also succeeds.
    assert(tighten_secret_path(file, 0600));
#endif
    assert(tighten_secret_path(dir, 0700, true));
    assert(!tighten_secret_path(dir / "missing.txt", 0600));
    std::error_code ec;
    fs::remove_all(dir, ec);

    std::cout << "secret file answers ok\n";
    return 0;
}
