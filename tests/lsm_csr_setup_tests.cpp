// csr/boot-args during setup, additional-VM install and import
// (parity item 25): the shared parsing/validation and the
// default-vs-non-default decision must be identical on Linux and
// Windows, and the apply-failure text must stay byte-identical to
// the Linux daemon/provisioner wording.
#include "lsm/setup_options.hpp"
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <string>

static int failures = 0;
#define CHECK(cond)                                                     \
    do {                                                                \
        if (!(cond)) {                                                  \
            std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
            ++failures;                                                 \
        }                                                               \
    } while (0)

int main() {
    using namespace lsm::runtime;

    // No csr fields / explicit default "sip": not non-default, so the
    // Windows paths keep not touching the ESP (historical behaviour,
    // same end state as Linux's temporary default + restore).
    {
        CsrOptions o;
        std::string e;
        CHECK(parse_csr_options_json("{}", o, e));
        CHECK(o.profile == "sip" && o.value == 0 && o.temporary);
        CHECK(!csr_options_non_default(o));
        // Parity item 239: naming a profile is an explicit
        // choice and applies always, temporary "sip" included
        // (an imported relaxed OpenCore must not keep its
        // value through an install asked to run with SIP on).
        CHECK(parse_csr_options_json(
            "{\"csr_profile\":\"sip\",\"csr_custom\":\"\","
            "\"csr_temporary\":true,\"boot_args\":\"\","
            "\"boot_args_set\":false,\"boot_args_confirmed\":false}",
            o, e));
        CHECK(o.explicit_choice && csr_options_non_default(o));
        // Account/locale fields beside the csr fields are ignored,
        // exactly as the Linux setup/install handlers rely on.
        CHECK(parse_csr_options_json(
            "{\"username\":\"alice\",\"csr_profile\":\"sip\"}", o, e));
        CHECK(o.explicit_choice && csr_options_non_default(o));
    }

    // Every relaxed profile / boot-args choice is non-default and is
    // applied during setup/install/import.
    {
        CsrOptions o;
        std::string e;
        CHECK(parse_csr_options_json("{\"csr_profile\":\"minimal\"}", o, e));
        CHECK(o.value == 0x2 && csr_options_non_default(o));
        CHECK(parse_csr_options_json(
            "{\"csr_profile\":\"oclp\",\"csr_temporary\":false}", o, e));
        CHECK(o.value == 0xFFF && !o.temporary &&
              csr_options_non_default(o));
        CHECK(parse_csr_options_json(
            "{\"csr_profile\":\"custom\",\"csr_custom\":\"0x867\"}", o, e));
        CHECK(o.value == 0x867 && csr_options_non_default(o));
        CHECK(parse_csr_options_json(
            "{\"csr_profile\":\"sip\",\"boot_args\":\"-v\","
            "\"boot_args_confirmed\":true}",
            o, e));
        CHECK(csr_options_non_default(o));
        // Clearing boot-args exactly is also a change to apply.
        CHECK(parse_csr_options_json(
            "{\"csr_profile\":\"sip\",\"boot_args\":\"\","
            "\"boot_args_set\":true,\"boot_args_confirmed\":true}",
            o, e));
        CHECK(csr_options_non_default(o));
        // Parity item 192: a permanent "sip" choice is not the
        // temporary default. Linux applies it unconditionally, so a
        // relaxed imported/fresh OpenCore ends up SIP-enabled for
        // good; the Windows gate must let it through too instead of
        // silently keeping the relaxed value.
        CHECK(parse_csr_options_json(
            "{\"csr_profile\":\"sip\",\"csr_temporary\":false}",
            o, e));
        CHECK(o.value == 0 && !o.temporary &&
              csr_options_non_default(o));
        // No profile field at all, only the permanent flag: same.
        CHECK(parse_csr_options_json(
            "{\"csr_temporary\":false}", o, e));
        CHECK(o.profile == "sip" && csr_options_non_default(o));
    }

    // Validation errors are the Linux strings, byte for byte; the
    // Windows handlers answer them with HTTP 400 like Linux.
    {
        CsrOptions o;
        std::string e;
        CHECK(!parse_csr_options_json("{\"csr_profile\":\"bogus\"}", o, e));
        CHECK(e == "csr_profile must be one of: sip, minimal, oclp, custom");
        CHECK(!parse_csr_options_json("{\"csr_profile\":\"custom\"}", o, e));
        CHECK(e == "csr_profile \"custom\" requires csr_custom");
        CHECK(!parse_csr_options_json("{\"csr_temporary\":\"yes\"}", o, e));
        CHECK(e == "csr_temporary must be a boolean");
        CHECK(!parse_csr_options_json("{\"boot_args\":123}", o, e));
        CHECK(e == "boot_args must be a string");
    }

    // Apply-failure text: byte-identical to the Linux import/install/
    // setup failure ("Could not apply the selected OpenCore csr
    // options: " + detail).
    CHECK(csr_apply_error("detail") ==
          "Could not apply the selected OpenCore csr options: detail");

    // Applying to a missing/fake OpenCore image fails (never silently
    // succeeds), so import/install/setup surface the failure instead
    // of reporting ready with the csr options unapplied.
    {
        namespace fs = std::filesystem;
        fs::path root = fs::temp_directory_path() / "lsm-csr-setup-tests";
        std::error_code ec;
        fs::remove_all(root, ec);
        fs::create_directories(root, ec);
        CsrOptions o;
        std::string e;
        CHECK(parse_csr_options_json("{\"csr_profile\":\"oclp\"}", o, e));
        TemporaryCsrState st;
        std::string err;
        CHECK(!apply_temporary_csr(root.string(), "Tahoe",
                                   (root / "opencore.qcow2").string(), o, st,
                                   err));
        CHECK(!err.empty());
        // A file that is not a real ESP qcow2 fails the same way.
        {
            std::ofstream f(root / "opencore.qcow2", std::ios::binary);
            f << "not a qcow2";
        }
        err.clear();
        CHECK(!apply_temporary_csr(root.string(), "Tahoe",
                                   (root / "opencore.qcow2").string(), o, st,
                                   err));
        CHECK(!err.empty());
        fs::remove_all(root, ec);
    }

    if (failures) {
        std::printf("%d failure(s)\n", failures);
        return 1;
    }
    std::printf("lsm_csr_setup_tests OK\n");
    return 0;
}
