// Parity item 268 canary: the unit tests assert() their checks,
// but CI builds Release, where NDEBUG turns assert() into a no-op
// -- including the side-effecting calls inside assert(...), which
// then never run at all. tests/CMakeLists.txt undefines NDEBUG for
// test targets only; this test fails loudly if that ever stops
// working (e.g. a compiler flag-order change), instead of the whole
// suite silently passing without checking anything.
#include <cassert>
#include <cstdio>

namespace {
int side_effect_calls = 0;
bool bump() {
    ++side_effect_calls;
    return true;
}
}  // namespace

int main() {
#ifdef NDEBUG
    std::fprintf(stderr,
                 "NDEBUG is defined for a test target; assert() "
                 "checks would be compiled out (item 268)\n");
    return 1;
#endif
    assert(bump());
    if (side_effect_calls != 1) {
        std::fprintf(stderr,
                     "assert() side effect did not run (item 268)\n");
        return 1;
    }
    std::printf("assert active ok (item 268)\n");
    return 0;
}
