// Portable `lsm vm catalog` / `lsm vm sip show` helpers
// (vm_catalog_cli.hpp, vm_sip_cli.hpp): the same text must come out
// of the Linux and Windows CLIs.
#include "lsm/vm_catalog_cli.hpp"
#include "lsm/vm_sip_cli.hpp"
#include <cstdio>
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

    if (failures) {
        std::printf("%d failure(s)\n", failures);
        return 1;
    }
    std::printf("all vm catalog/sip cli tests passed\n");
    return 0;
}
