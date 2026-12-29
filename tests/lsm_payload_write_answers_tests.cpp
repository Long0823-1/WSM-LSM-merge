// Parity item 264: the legacy payload
// write verdict (stream good after
// close AND read-back identical) and
// the file-naming error text. The
// Windows Provisioner::make_payload
// chain itself is Windows-only; the
// verdict and error are shared so both
// OSes pin them.
#include "lsm/payload_write_answers.hpp"

#include <cassert>
#include <iostream>
#include <string>

using namespace lsm::runtime;

int main() {
    assert(payload_write_landed(true, true));
    // A failed flush/close never counts,
    // even if a stale file happens to
    // read back the same bytes.
    assert(!payload_write_landed(false, true));
    // A good stream over a truncated or
    // empty file (the old silent success
    // item 260's tightening could not
    // see) never counts.
    assert(!payload_write_landed(true, false));
    assert(!payload_write_landed(false, false));

    // The error names the payload file
    // only: no contents, no host path.
    const std::string err =
        payload_write_error("kcpassword");
    assert(err.find("kcpassword") !=
           std::string::npos);
    assert(err.find('\\') ==
           std::string::npos);
    assert(err.find('/') ==
           std::string::npos);
    assert(payload_write_error(
               "authorized_keys")
               .find("authorized_keys") !=
           std::string::npos);
    assert(payload_write_error("password") !=
           payload_write_error("kcpassword"));

    std::cout
        << "lsm_payload_write_answers_tests ok\n";
    return 0;
}
