// Parity item 202: the CLI reims-ctl search follows the
// Linux order -- root cache/cargo/bin,
// runtime/reims-ctl/bin, bin, then the home folder's
// .cargo/bin and .local/bin, then PATH (empty entry =
// current directory, quoted Windows entries tolerated)
// -- instead of the Windows root-only search that
// missed a cargo-installed reims-ctl.exe. Linux
// behaviour and strings unchanged.
#include "lsm/reims_ctl_lookup.hpp"

#include <cassert>
#include <filesystem>
#include <iostream>
#include <set>
#include <string>
#include <vector>

namespace fs = std::filesystem;
using namespace lsm::runtime;

namespace {

std::vector<std::string> strings(
    const std::vector<fs::path>& paths) {
    std::vector<std::string> out;
    for (const auto& p : paths) out.push_back(p.generic_string());
    return out;
}

}  // namespace

int main() {
    // Linux candidate order, home included.
    assert(strings(reims_ctl_candidates("/root", "/home/u",
                                        "reims-ctl")) ==
           std::vector<std::string>({
               "/root/cache/cargo/bin/reims-ctl",
               "/root/runtime/reims-ctl/bin/reims-ctl",
               "/root/bin/reims-ctl",
               "/home/u/.cargo/bin/reims-ctl",
               "/home/u/.local/bin/reims-ctl"}));
    // Windows exe name rides the same list.
    assert(strings(reims_ctl_candidates("C:/root", "C:/Users/u",
                                        "reims-ctl.exe"))
               .back() == "C:/Users/u/.local/bin/reims-ctl.exe");
    // No home: root locations only.
    assert(reims_ctl_candidates("/root", "", "reims-ctl").size() ==
           3);

    // PATH walk: order kept, empty entry is ".", quoted
    // entries unquoted, trailing separator yields ".".
    assert(strings(reims_ctl_path_candidates(
               "/a:/b", "reims-ctl", ':')) ==
           std::vector<std::string>(
               {"/a/reims-ctl", "/b/reims-ctl"}));
    // Item 268: generic_string() normalises the
    // separator to "/" on Windows, so the Windows
    // entries read back with "/" there; on Linux the
    // backslash is a filename character and stays.
    // This pinned the Linux spelling on both OSes
    // while assert() was compiled out in Release CI.
#ifdef _WIN32
    assert(strings(reims_ctl_path_candidates(
               "C:\\a;;\"C:\\b c\";", "reims-ctl.exe", ';')) ==
           std::vector<std::string>(
               {"C:/a/reims-ctl.exe", "./reims-ctl.exe",
                "C:/b c/reims-ctl.exe", "./reims-ctl.exe"}));
#else
    assert(strings(reims_ctl_path_candidates(
               "C:\\a;;\"C:\\b c\";", "reims-ctl.exe", ';')) ==
           std::vector<std::string>(
               {"C:\\a/reims-ctl.exe", "./reims-ctl.exe",
                "C:\\b c/reims-ctl.exe", "./reims-ctl.exe"}));
#endif

    // Selection: first existing candidate wins, so a
    // root copy beats the home copy and the home copy
    // beats PATH; none existing is "".
    const auto cand =
        reims_ctl_candidates("/root", "/home/u", "reims-ctl");
    const std::set<std::string> present = {
        "/root/bin/reims-ctl", "/home/u/.cargo/bin/reims-ctl"};
    // find_reims_ctl_in returns the native spelling
    // (path::string()): on Windows the separators
    // appended after the input read back as
    // backslashes, so compare the generic form
    // (item 268, as above).
    assert(fs::path(find_reims_ctl_in(
               cand,
               [&](const fs::path& c) {
                   return present.count(
                              c.generic_string()) != 0;
               }))
               .generic_string() ==
           "/root/bin/reims-ctl");
    assert(find_reims_ctl_in(cand, [](const fs::path&) {
               return false;
           })
               .empty());
    const auto path_cand =
        reims_ctl_path_candidates("/x:/y", "reims-ctl", ':');
    assert(fs::path(find_reims_ctl_in(
               path_cand,
               [](const fs::path& c) {
                   return c.generic_string() ==
                          "/y/reims-ctl";
               }))
               .generic_string() == "/y/reims-ctl");

    // The not-found refusal names every searched place
    // and keeps the WSM Setup remedy.
    assert(reims_ctl_not_found_error("C:\\root") ==
           "Error: reims-ctl.exe not found under C:\\root, in "
           "your home folder, or on PATH; run WSM Setup "
           "(environment setup) first.\n");

    std::cout << "lsm_reims_ctl_lookup_tests ok\n";
    return 0;
}
