// Parity item 259: WebDAV mutation
// verdicts pinned here; both
// servers decide through them.
// Item 314: the Windows GET/HEAD
// Range decision pinned here too.
#include "lsm/webdav_mutation_answers.hpp"
#include "lsm/webdav_range_answers.hpp"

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

    // Item 314: Range decisions.
    // No/invalid header is ignored
    // (200 whole file, like Linux);
    // a valid range is partial and
    // clamped; a valid range with
    // no overlap is unsatisfiable
    // (416) instead of a wrapped
    // Content-Length.
    using Kind = WebDavRange::Kind;
    auto full = [](const char* h, uint64_t size) {
        const auto r = parse_webdav_range(h, size);
        return r.kind == Kind::Full && r.length == size;
    };
    auto part = [](const char* h, uint64_t size, uint64_t from,
                   uint64_t to) {
        const auto r = parse_webdav_range(h, size);
        return r.kind == Kind::Partial && r.from == from &&
               r.to == to && r.length == to - from + 1;
    };
    auto unsat = [](const char* h, uint64_t size) {
        const auto r = parse_webdav_range(h, size);
        return r.kind == Kind::Unsatisfiable && r.length == 0;
    };
    assert(full("", 10));
    assert(full("items=0-1", 10));
    assert(full("bytes=", 10));
    assert(full("bytes=-", 10));
    assert(full("bytes=abc-def", 10));
    assert(full("bytes=1-2-3", 10));
    assert(full("bytes=5-3", 10));
    assert(full("bytes=0-1,3-4", 10));
    assert(full("bytes=+1-2", 10));
    assert(part("bytes=0-0", 10, 0, 0));
    assert(part("bytes=2-5", 10, 2, 5));
    assert(part("bytes=2-", 10, 2, 9));
    assert(part("bytes=2-999", 10, 2, 9));
    assert(part("bytes=9-9", 10, 9, 9));
    assert(part("bytes=-3", 10, 7, 9));
    assert(part("bytes=-10", 10, 0, 9));
    assert(part("bytes=-999", 10, 0, 9));
    assert(part("bytes= 2 - 5 ", 10, 2, 5));
    assert(part("bytes=0-18446744073709551616", 10, 0, 9));
    assert(unsat("bytes=10-", 10));
    assert(unsat("bytes=10-20", 10));
    assert(unsat("bytes=99999999999999999999999-", 10));
    assert(unsat("bytes=-0", 10));
    assert(unsat("bytes=0-", 0));
    assert(unsat("bytes=-1", 0));
    assert(full("", 0));

    std::cout << "webdav mutation answers ok\n";
    return 0;
}
