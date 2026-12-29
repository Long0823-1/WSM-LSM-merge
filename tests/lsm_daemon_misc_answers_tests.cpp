// Parity item 128: the last
// daemon answers still built
// with the Windows escaping --
// the virtual-HDD settings
// note, the system storage
// answer, and the Windows-only
// import-progress, VM-status,
// setup-frame and input-test
// extras. The shared shapes
// (Linux bytes, including its
// escaping: quote, backslash,
// newline and carriage return
// escaped, a tab or another
// control character raw) are
// pinned here.
#include "lsm/daemon_misc_answers.hpp"

#include <cassert>
#include <iostream>
#include <string>

int main() {
    using namespace lsm::runtime;

    // CR/tab/control in a string
    // read back as printed: CR
    // escaped, tab and control
    // raw, quote/backslash
    // escaped.
    const std::string tricky =
        "a\rb\tc\x01\"d\\e\nf";
    const std::string escaped =
        "a\\rb\tc\x01\\\"d\\\\e\\nf";
    assert(daemon_misc_json_escape(
               tricky) == escaped);

    // The Linux hdd_gib answer,
    // byte-identical.
    assert(vm_settings_hdd_note_json(
               tricky) ==
           "{\"ok\":true,\"note\":\"" +
               escaped +
               "\",\"applies\":"
               "\"stopped-only\"}");

    // The Linux storage answer
    // (root as drive, bus
    // unknown, not spinning)
    // and the Windows values.
    assert(system_storage_json(
               "/home/u/lsm", "unknown",
               false, false) ==
           "{\"drive\":\"/home/u/lsm\","
           "\"bus\":\"unknown\","
           "\"spinning\":false,"
           "\"slow\":false}");
    assert(system_storage_json(
               "D:", tricky, true,
               true) ==
           "{\"drive\":\"D:\",\"bus\":\"" +
               escaped +
               "\",\"spinning\":true,"
               "\"slow\":true}");

    // Windows-only extras keep
    // their fields and order.
    assert(setup_progress_import_extra_json(
               true, false, tricky) ==
           ",\"ready\":true,"
           "\"failed\":false,"
           "\"source_kind\":\"" +
               escaped + "\"");
    assert(vm_status_windows_extra_json(
               "running", true, false,
               tricky, "Speakers") ==
           ",\"legacy_state\":\"running\","
           "\"headless\":true,"
           "\"reims_vgpu\":false,"
           "\"compositor_gpu\":\"" +
               escaped +
               "\",\"audio_device\":"
               // No closing brace: the caller
               // inserts the extras before its
               // own "}" (item 268: this pinned
               // a trailing "}" while assert()
               // was compiled out in Release CI).
               "\"Speakers\"");
    assert(setup_frame_error_json(
               tricky) ==
           "{\"error\":\"" + escaped +
               "\"}");
    // Parity item 136: the
    // input-test action is read
    // literally, the Linux way.
    assert(stream_input_test_action(
               "{\"action\":\"text\","
               "\"text\":\"hi\"}") ==
           "text");
    // Spacing around the colon
    // reads as no action.
    assert(stream_input_test_action(
               "{\"action\": \"text\"}")
               .empty());
    assert(stream_input_test_action(
               "{\"action\" :\"text\"}")
               .empty());
    // A non-string value and an
    // unterminated string read
    // as empty; a missing field
    // too.
    assert(stream_input_test_action(
               "{\"action\":1}").empty());
    assert(stream_input_test_action(
               "{\"action\":\"text}")
               .empty());
    assert(stream_input_test_action(
               "{}").empty());
    // Escapes are not decoded:
    // an escaped quote ends the
    // action, and the first
    // occurrence wins.
    assert(stream_input_test_action(
               "{\"action\":\"te\\\"xt\"}") ==
           "te\\");
    assert(stream_input_test_action(
               "{\"action\":\"key\","
               "\"action\":\"text\"}") ==
           "key");
    assert(stream_input_test_json(
               tricky) ==
           "{\"ok\":true,\"action\":\"" +
               escaped + "\"}");

    std::cout
        << "daemon misc answers ok\n";
    return 0;
}
