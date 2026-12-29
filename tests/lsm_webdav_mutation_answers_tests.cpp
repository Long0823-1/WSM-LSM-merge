// Parity item 259: WebDAV mutation
// verdicts pinned here; both
// servers decide through them.
#include "lsm/webdav_mutation_answers.hpp"

#include <cassert>
#include <iostream>

int main() {
    using namespace lsm::runtime;

    assert(webdav_put_persisted(true, true));
    assert(!webdav_put_persisted(false, true));
    assert(!webdav_put_persisted(true, false));
    assert(!webdav_put_persisted(false, false));

    assert(webdav_delete_status(false, false, false) == 404);
    assert(webdav_delete_status(false, true, true) == 404);
    assert(webdav_delete_status(true, false, false) == 204);
    assert(webdav_delete_status(true, true, false) == 403);
    assert(webdav_delete_status(true, false, true) == 403);
    assert(webdav_delete_status(true, true, true) == 403);

    assert(webdav_overwrite_ready(false, false));
    assert(webdav_overwrite_ready(false, true));
    assert(webdav_overwrite_ready(true, false));
    assert(!webdav_overwrite_ready(true, true));

    assert(webdav_mkcol_status(true, true, false) == 405);
    assert(webdav_mkcol_status(true, false, false) == 405);
    assert(webdav_mkcol_status(false, false, false) == 409);
    assert(webdav_mkcol_status(false, true, true) == 201);
    assert(webdav_mkcol_status(false, true, false) == 403);

    std::cout << "webdav mutation answers ok\n";
    return 0;
}
