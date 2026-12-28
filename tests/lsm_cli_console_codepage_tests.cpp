// Parity item 217: the Windows CLI
// switches its console code pages
// to UTF-8 (its argv and output are
// UTF-8 under the activeCodePage
// manifest) and restores them on
// exit; the decision is shared and
// pinned on both OSes.
#include "lsm/cli_console_codepage.hpp"

#include <cassert>
#include <iostream>

int main() {
    using namespace lsm::runtime;

    assert(kUtf8CodePage == 65001);

    // No console attached (0): switch
    // nothing, restore nothing.
    auto none = console_codepage_switch(0, 0);
    assert(!none.switch_input);
    assert(!none.switch_output);
    assert(!console_codepage_restore_needed(0));

    // A legacy console (CP932 input
    // and output, CP1252 output):
    // switch both, restore both.
    auto legacy = console_codepage_switch(932, 932);
    assert(legacy.switch_input);
    assert(legacy.switch_output);
    assert(console_codepage_switch(1252, 1252).switch_input);
    assert(console_codepage_switch(1252, 1252).switch_output);
    assert(console_codepage_restore_needed(932));
    assert(console_codepage_restore_needed(1252));

    // Already UTF-8: leave the
    // console exactly as found.
    auto utf8 = console_codepage_switch(
        kUtf8CodePage, kUtf8CodePage);
    assert(!utf8.switch_input);
    assert(!utf8.switch_output);
    assert(!console_codepage_restore_needed(kUtf8CodePage));

    // Mixed pages switch only the
    // side that needs it.
    auto mixed_in = console_codepage_switch(kUtf8CodePage, 932);
    assert(!mixed_in.switch_input);
    assert(mixed_in.switch_output);
    auto mixed_out = console_codepage_switch(932, kUtf8CodePage);
    assert(mixed_out.switch_input);
    assert(!mixed_out.switch_output);
    auto detached_in = console_codepage_switch(0, 932);
    assert(!detached_in.switch_input);
    assert(detached_in.switch_output);

    std::cout << "lsm_cli_console_codepage_tests OK\n";
    return 0;
}
