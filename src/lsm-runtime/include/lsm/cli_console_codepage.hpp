#pragma once
// Parity item 217: UTF-8 argv and
// paths on Windows. Linux argv and
// path strings are UTF-8 bytes, and
// the Windows side already speaks
// UTF-8 everywhere except the ANSI
// code page: the Manager and CLI
// send UTF-8 JSON bodies to lsmd,
// root.txt is written as UTF-8, and
// the app installer had to widen
// UTF-8 paths by hand because the
// narrow std::filesystem /
// CreateProcessA APIs read them in
// the system ANSI code page. The
// four shipped executables (lsm,
// lsmd, LsmManager, lsmlaunch) now
// carry an activeCodePage=UTF-8
// manifest (lsm.manifest), so argv,
// the environment, narrow
// filesystem paths and
// CreateProcessA command lines are
// UTF-8 like Linux instead of
// turning characters outside the
// ANSI code page into '?' or
// mojibake. The CLI additionally
// switches its console input/output
// code pages to UTF-8 for its own
// lifetime (the manifest does not
// change the console, so UTF-8
// output would still print as
// mojibake on a CP932 console) and
// restores the saved pages on exit,
// so the parent shell's console is
// left as it was found. This header
// carries only that switch/restore
// decision; a code page of 0 means
// no console is attached.
namespace lsm::runtime {

inline constexpr unsigned kUtf8CodePage = 65001;

struct ConsoleCodepageSwitch {
    bool switch_input = false;
    bool switch_output = false;
};

// Switch each attached console page
// that is not already UTF-8.
inline ConsoleCodepageSwitch console_codepage_switch(
    unsigned input_codepage, unsigned output_codepage) {
    ConsoleCodepageSwitch s;
    s.switch_input = input_codepage != 0 &&
                     input_codepage != kUtf8CodePage;
    s.switch_output = output_codepage != 0 &&
                      output_codepage != kUtf8CodePage;
    return s;
}

// A saved page is restored only
// when a switch actually replaced
// it (attached and not UTF-8).
inline bool console_codepage_restore_needed(
    unsigned saved_codepage) {
    return saved_codepage != 0 &&
           saved_codepage != kUtf8CodePage;
}

} // namespace lsm::runtime
