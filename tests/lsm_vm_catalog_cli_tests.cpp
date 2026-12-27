// Portable `lsm vm catalog` / `lsm vm sip show` helpers
// (vm_catalog_cli.hpp, vm_sip_cli.hpp): the same text must come out
// of the Linux and Windows CLIs.
#include "lsm/vm_catalog_cli.hpp"
#include "lsm/vm_sip_cli.hpp"
#include "lsm/setup_options.hpp"
#include <cstdio>
#include <filesystem>
#include <string>

static int failures = 0;
#define CHECK(cond)                                                     \
    do {                                                                \
        if (!(cond)) {                                                  \
            std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
            ++failures;                                                 \
        }                                                               \
    } while (0)

static bool contains(const std::string& hay, const std::string& needle) {
    return hay.find(needle) != std::string::npos;
}

int main() {
    using namespace lsm::runtime;

    std::string catalog = vm_catalog_cli_text();
    CHECK(!catalog.empty());
    CHECK(catalog.back() == '\n');
    // Every catalog entry appears exactly once as a line start.
    for (auto& os : vm_os_catalog()) {
        std::string line_start = std::string(os.id) + "\t" + os.label + " " +
                                 os.version + "\t" +
                                 vm_os_support_id(os.support) + "\tSMBIOS " +
                                 os.smbios + "\t";
        CHECK(contains(catalog, line_start));
        if (vm_legacy_profile(os.kind)) {
            CHECK(contains(catalog, "promotion blockers: "));
            CHECK(contains(catalog, "unmet (docs/LEGACY_MACOS.md)\n"));
        }
    }
    // Known anchors: Tahoe is the supported install, Golden Gate is
    // experimental, legacy kinds stay planned.
    CHECK(contains(catalog, "tahoe\tmacOS Tahoe 26\tsupported\t"));
    CHECK(contains(catalog, "goldengate\t"));
    CHECK(contains(catalog, "\texperimental\t"));
    CHECK(contains(catalog, "mojave\tmacOS Mojave 10.14\tplanned\t"));
    CHECK(contains(catalog, "  legacy profile: cpu "));
    CHECK(contains(catalog, "    macrecovery: "));
    // Parity item 189: the complete CLI output is the catalog
    // text alone (Linux prints no trailing note line).
    CHECK(vm_catalog_cli_output() == catalog);
    CHECK(!contains(vm_catalog_cli_output(), "Note: on Windows"));

    // sip show text is byte-identical to the historical Linux output.
    CHECK(vm_sip_show_text("Tahoe", 0, "") ==
          "VM: Tahoe\ncsr-active-config: 0x0\nboot-args: (empty)\n");
    CHECK(vm_sip_show_text("lsm-default", 0x867, "-v keepsyms=1") ==
          "VM: lsm-default\ncsr-active-config: 0x867\n"
          "boot-args: -v keepsyms=1\n");
    CHECK(vm_sip_show_text("x", 0xFFFFFFFFu, "a") ==
          "VM: x\ncsr-active-config: 0xFFFFFFFF\nboot-args: a\n");

    // VM names are single folder names; traversal is refused.
    CHECK(vm_sip_cli_valid_name("Tahoe"));
    CHECK(vm_sip_cli_valid_name("lsm-default"));
    CHECK(vm_sip_cli_valid_name("my.vm_2"));
    CHECK(!vm_sip_cli_valid_name(""));
    CHECK(!vm_sip_cli_valid_name("."));
    CHECK(!vm_sip_cli_valid_name(".."));
    CHECK(!vm_sip_cli_valid_name("../Tahoe"));
    CHECK(!vm_sip_cli_valid_name("a/b"));
    CHECK(!vm_sip_cli_valid_name("a\\b"));
    CHECK(!vm_sip_cli_valid_name("a..b"));

    // Parity item 168: with the daemon up, vm sip delegates to
    // it (show JSON; apply/restore queue for the next start
    // even without --queue); offline only with no daemon.
    CHECK(vm_sip_cli_daemon_up("{\"ok\":true}"));
    CHECK(!vm_sip_cli_daemon_up(""));
    CHECK(!vm_sip_cli_daemon_up("not json"));
    CHECK(vm_sip_cli_daemon_path("show", "Tahoe") ==
          "/api/vm/sip?name=Tahoe");
    CHECK(vm_sip_cli_daemon_path("apply", "Tahoe") ==
          "/api/vm/sip?name=Tahoe");
    CHECK(vm_sip_cli_daemon_path("restore", "Tahoe") ==
          "/api/vm/sip/restore?name=Tahoe");
    CHECK(vm_sip_cli_daemon_body("restore", "", "", false, "", false,
                                 false) ==
          "{\"apply_when\":\"next_start\"}");
    CHECK(vm_sip_cli_daemon_body("apply", "custom", "0x867", true,
                                 "-v \"x\"", true, true) ==
          "{\"csr_profile\":\"custom\",\"csr_custom\":\"0x867\","
          "\"csr_temporary\":true,\"boot_args\":\"-v \\\"x\\\"\","
          "\"boot_args_set\":true,\"boot_args_confirmed\":true,"
          "\"apply_when\":\"next_start\"}");
    CHECK(vm_sip_cli_daemon_body("apply", "sip", "", false, "", false,
                                 false) ==
          "{\"csr_profile\":\"sip\",\"csr_custom\":\"\","
          "\"csr_temporary\":false,\"boot_args\":\"\","
          "\"boot_args_set\":false,\"boot_args_confirmed\":false,"
          "\"apply_when\":\"next_start\"}");
    CHECK(vm_sip_cli_daemon_exit_code("{\"ok\":true}") == 0);
    CHECK(vm_sip_cli_daemon_exit_code("{\"ok\":false}") == 1);
    CHECK(vm_sip_cli_daemon_exit_code("") == 1);

    // SIP apply/restore state layer (setup_options_sip.cpp, shared by
    // both platforms): profile parsing matches the Linux CLI exactly.
    {
        CsrOptions o;
        std::string e;
        CHECK(parse_csr_options_json(
            "{\"csr_profile\":\"minimal\",\"csr_custom\":\"\","
            "\"csr_temporary\":true,\"boot_args\":\"\","
            "\"boot_args_set\":false,\"boot_args_confirmed\":false}", o, e));
        CHECK(o.profile == "minimal" && o.value == 0x2 && o.temporary);
        CHECK(parse_csr_options_json(
            "{\"csr_profile\":\"custom\",\"csr_custom\":\"0x867\"}", o, e));
        CHECK(o.value == 0x867);
        CHECK(parse_csr_options_json(
            "{\"csr_profile\":\"oclp\",\"csr_temporary\":false}", o, e));
        CHECK(o.value == 0xFFF && !o.temporary);
        CHECK(!parse_csr_options_json("{\"csr_profile\":\"bogus\"}", o, e));
        CHECK(e == "csr_profile must be one of: sip, minimal, oclp, custom");
        CHECK(!parse_csr_options_json(
            "{\"csr_profile\":\"custom\",\"csr_custom\":\"867\"}", o, e));
    }
    // State file round-trip, including saving over an existing file
    // (std::filesystem::rename does not replace on Windows).
    {
        namespace fs = std::filesystem;
        fs::path root = fs::temp_directory_path() / "lsm-sip-cli-tests";
        std::error_code ec;
        fs::remove_all(root, ec);
        fs::create_directories(root, ec);
        TemporaryCsrState st;
        st.vm_name = "Tahoe";
        st.opencore_qcow2 =
            (root / "runtime/reims-ctl/vms/Tahoe/opencore.qcow2").string();
        st.original_csr = 0;
        st.original_present = true;
        st.applied_csr = 0x2;
        st.temporary = true;
        st.pending_apply = true;
        st.pending_profile = "minimal";
        st.pending_csr = 0x2;
        std::string e;
        CHECK(save_temporary_csr_state(root.string(), st, e));
        st.pending_csr = 0xFFF;
        st.pending_profile = "oclp";
        CHECK(save_temporary_csr_state(root.string(), st, e));
        TemporaryCsrState back;
        CHECK(load_temporary_csr_state(root.string(), "Tahoe", back));
        CHECK(back.pending_apply && back.pending_csr == 0xFFF &&
              back.pending_profile == "oclp" && back.original_present);
        CHECK(!load_temporary_csr_state(root.string(), "Other", back));
        // Invalid names never reach the filesystem.
        st.vm_name = "../evil";
        CHECK(!save_temporary_csr_state(root.string(), st, e));
        clear_temporary_csr_state(root.string(), "Tahoe");
        CHECK(!load_temporary_csr_state(root.string(), "Tahoe", back));
        // No recorded state: restore/pending are no-op successes, the
        // CLI prints "No recorded SIP setting to restore ...".
        bool restored = true, applied = true;
        CHECK(restore_recorded_csr(root.string(), "Tahoe", e, restored));
        CHECK(!restored);
        CHECK(apply_pending_csr(root.string(), "Tahoe", e, applied));
        CHECK(!applied);
        fs::remove_all(root, ec);
    }

    if (failures) {
        std::printf("%d failure(s)\n", failures);
        return 1;
    }
    std::printf("all vm catalog/sip cli tests passed\n");
    return 0;
}
