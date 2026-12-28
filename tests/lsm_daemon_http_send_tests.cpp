// Parity item 222: a daemon HTTP
// response is sent in full on both
// OSes. A partial send is followed
// by sends of the remainder (the
// Linux send_all loop); the
// Windows daemon's single send()
// truncated large answers at
// whatever Winsock accepted while
// the head promised the full
// Content-Length.
#include "lsm/daemon_http_send.hpp"

#include <cassert>
#include <iostream>
#include <string>
#include <vector>

namespace {
using lsm::runtime::daemon_http_send_all;

void expect(bool got, bool want,
            const char* what) {
    if (got != want) {
        std::cerr << what << ": got " << got
                  << " want " << want << "\n";
        assert(false);
    }
}
}  // namespace

int main() {
    // One send accepting everything.
    {
        std::string got;
        expect(daemon_http_send_all(
                   "hello",
                   [&](const char* p,
                       std::size_t n) -> long long {
                       got.append(p, n);
                       return static_cast<long long>(n);
                   }),
               true, "single send");
        assert(got == "hello");
    }
    // Partial sends: the remainder
    // is offered again from where
    // the previous send stopped,
    // until the whole answer is out.
    {
        std::string got;
        std::vector<std::size_t> offered;
        expect(daemon_http_send_all(
                   "0123456789",
                   [&](const char* p,
                       std::size_t n) -> long long {
                       offered.push_back(n);
                       const std::size_t take =
                           n > 3 ? 3 : n;
                       got.append(p, take);
                       return static_cast<long long>(
                           take);
                   }),
               true, "partial sends");
        assert(got == "0123456789");
        assert((offered ==
                std::vector<std::size_t>{10, 7, 4, 1}));
    }
    // A failed send stops the loop
    // and reports failure; bytes
    // already accepted stay sent.
    {
        std::string got;
        int calls = 0;
        expect(daemon_http_send_all(
                   "abcdef",
                   [&](const char* p,
                       std::size_t) -> long long {
                       if (++calls == 2) return -1;
                       got.append(p, 2);
                       return 2;
                   }),
               false, "send failure");
        assert(got == "ab");
        assert(calls == 2);
    }
    // A zero-byte send is a failure,
    // not a spin.
    {
        int calls = 0;
        expect(daemon_http_send_all(
                   "x",
                   [&](const char*,
                       std::size_t) -> long long {
                       ++calls;
                       return 0;
                   }),
               false, "zero send");
        assert(calls == 1);
    }
    // An empty response sends
    // nothing and succeeds.
    {
        int calls = 0;
        expect(daemon_http_send_all(
                   "",
                   [&](const char*,
                       std::size_t) -> long long {
                       ++calls;
                       return 1;
                   }),
               true, "empty response");
        assert(calls == 0);
    }
    // A sender claiming more than
    // it was offered is a failure,
    // not a walk past the end.
    {
        expect(daemon_http_send_all(
                   "abc",
                   [](const char*,
                      std::size_t n) -> long long {
                       return static_cast<long long>(n) +
                              1;
                   }),
               false, "over-reported send");
    }
    std::cout << "daemon http send tests ok\n";
    return 0;
}
