#pragma once
// Parity item 265: register_app
// unpacks nested containers (a .pkg
// inside a .dmg, a Payload inside a
// .pkg, ...) stage by stage, but the
// nested stages discarded the run_7z
// result entirely. A nested container
// that could not be extracted at all
// -- corrupt, truncated, an extractor
// that vanished mid-import -- left an
// empty stage folder, no .app was
// found, and the import answered the
// no-.app-inside error, sending the
// user to check the package contents
// when the real problem was the
// extraction. The outer container
// already named its extraction
// failure; the nested stages now use
// the same verdict: extraction failed
// when no extractor ran (code 99) or
// the extractor reported an error and
// produced nothing. A non-zero code
// with content extracted still
// proceeds (7-Zip returns 2 for macOS
// symlinks it cannot create even
// though the regular files landed),
// and a failed nested container does
// not veto the others -- the search
// continues, an .app found anywhere
// still registers exactly as before,
// and only a search that found no
// .app reports the first nested
// extraction failure, naming the
// nested container, instead of the
// no-app error. The outer error texts
// are unchanged; success answers,
// stage texts and exit codes are
// unchanged.
#include <string>

namespace lsm::runtime {

inline bool app_extract_failed(int rc, bool extracted_empty) {
    return rc == 99 || (rc != 0 && extracted_empty);
}

// The pre-existing outer-container
// error texts, verbatim.
inline std::string app_extract_error(int rc) {
    if (rc == 99)
        return "Archive extractor not found "
               "(install 7-Zip: 7z/7zz, or bsdtar)";
    return "Failed to extract archive with 7-Zip (code " +
           std::to_string(rc) + ")";
}

// Names the nested container only,
// never a full host path.
inline std::string app_extract_nested_error(
    const std::string& filename, int rc) {
    if (rc == 99) return app_extract_error(rc);
    return "Failed to extract nested archive " + filename +
           " with 7-Zip (code " + std::to_string(rc) + ")";
}

} // namespace lsm::runtime
