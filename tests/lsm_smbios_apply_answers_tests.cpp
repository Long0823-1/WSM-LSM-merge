// Parity item 105: the SMBIOS apply
// request and answer. Linux reads
// the key=value body by presence
// (empty model is a generate
// failure, empty overrides clear);
// the Windows daemon read it by
// non-empty value and answered an
// unknown model 409 instead of 400.
// The shared build is pinned here.
#include "lsm/smbios_apply_answers.hpp"

#include <cassert>
#include <iostream>
#include <map>
#include <string>

int main() {
    using namespace lsm::runtime;
    using Kv = std::map<std::string, std::string>;

    // A present model generates, and
    // present overrides win, empty
    // included (the field is cleared,
    // as on Linux).
    {
        SmbiosIdentity id;
        std::string err;
        assert(smbios_apply_identity(
            Kv{{"model", "iMac20,1"},
               {"seed", "42"},
               {"serial", ""},
               {"rom", "aabbccddeeff"}},
            id, err));
        assert(id.system_product_name == "iMac20,1");
        assert(id.system_serial_number.empty());
        assert(id.rom == "aabbccddeeff");
        assert(!id.mlb.empty());
    }

    // An empty or unknown model is a
    // generate failure (the caller
    // answers 400, as on Linux), not
    // silently skipped.
    {
        SmbiosIdentity id;
        std::string err;
        assert(!smbios_apply_identity(
            Kv{{"model", ""}}, id, err));
        assert(err ==
               "unknown model '' "
               "(see: lsm smbios models)");
        assert(!smbios_apply_identity(
            Kv{{"model", "NoSuchMac99,9"}},
            id, err));
        assert(err ==
               "unknown model 'NoSuchMac99,9' "
               "(see: lsm smbios models)");
    }

    // No model: overrides alone build
    // the identity, and an unparsable
    // seed is ignored without a model.
    {
        SmbiosIdentity id;
        std::string err;
        assert(smbios_apply_identity(
            Kv{{"seed", "junk"},
               {"product", "MacPro7,1"},
               {"uuid", ""}},
            id, err));
        assert(id.system_product_name ==
               "MacPro7,1");
        assert(id.system_uuid.empty());
    }

    // The success answer, byte for
    // byte, with the Linux escaping.
    assert(smbios_apply_success_json(
               "C:\\vm\\opencore.qcow2.bak",
               "{\"product\":\"iMac20,1\"}") ==
           "{\"ok\":true,\"backup\":"
           "\"C:\\\\vm\\\\opencore.qcow2.bak\","
           "\"smbios\":"
           "{\"product\":\"iMac20,1\"}}");
    assert(smbios_apply_escape("a\"b\nc\rd") ==
           "a\\\"b\\nc\\rd");

    // Parity item 137: the esp-apply
    // target is selected by presence.
    // No path=/vm= is the default
    // image; a present path= wins
    // over the default, empty
    // included; a present vm= wins
    // over path=; an empty or invalid
    // vm= is the invalid flag.
    {
        const std::string def =
            "/vms/current/opencore.qcow2";
        auto t = smbios_esp_apply_target(Kv{}, def);
        assert(!t.invalid_vm && t.vm.empty());
        assert(t.img == def);
        t = smbios_esp_apply_target(
            Kv{{"path", "/tmp/oc.qcow2"}}, def);
        assert(!t.invalid_vm && t.vm.empty());
        assert(t.img == "/tmp/oc.qcow2");
        t = smbios_esp_apply_target(
            Kv{{"path", ""}}, def);
        assert(!t.invalid_vm && t.vm.empty());
        assert(t.img.empty());
        t = smbios_esp_apply_target(
            Kv{{"path", "/tmp/oc.qcow2"},
               {"vm", "Other"}},
            def);
        assert(!t.invalid_vm);
        assert(t.vm == "Other");
        t = smbios_esp_apply_target(
            Kv{{"vm", ""}}, def);
        assert(t.invalid_vm);
        t = smbios_esp_apply_target(
            Kv{{"vm", "../Other"}}, def);
        assert(t.invalid_vm);
        t = smbios_esp_apply_target(
            Kv{{"vm", "-Other"}}, def);
        assert(t.invalid_vm);
        assert(smbios_vm_name_valid("Tahoe-1.2_x"));
        assert(!smbios_vm_name_valid(".hidden"));
        assert(!smbios_vm_name_valid(
            std::string(64, 'a')));
    }

    // Parity item 164: only the
    // ESP route answers a failed
    // read-back 500; the non-ESP
    // apply answers its 200
    // success JSON either way,
    // as on Linux.
    assert(smbios_apply_read_back_answers_500(
        true, false));
    assert(!smbios_apply_read_back_answers_500(
        false, false));
    assert(!smbios_apply_read_back_answers_500(
        true, true));
    assert(!smbios_apply_read_back_answers_500(
        false, true));

    // Parity item 169: only
    // set/apply/esp-apply read the
    // CLI override flags; generate
    // ignores them, as on Linux.
    assert(smbios_cli_accepts_overrides("set"));
    assert(smbios_cli_accepts_overrides("apply"));
    assert(smbios_cli_accepts_overrides(
        "esp-apply"));
    assert(!smbios_cli_accepts_overrides(
        "generate"));
    assert(!smbios_cli_accepts_overrides(
        "models"));
    assert(!smbios_cli_accepts_overrides("show"));
    assert(!smbios_cli_accepts_overrides(
        "esp-show"));
    assert(!smbios_cli_accepts_overrides(
        "esp-restore"));
    assert(!smbios_cli_accepts_overrides(""));

    // Parity item 173: the non-ESP
    // apply target is selected by
    // presence. An absent path= is
    // the caller's default; a present
    // path= wins, empty included (the
    // caller then fails the apply
    // 409, as on Linux), and a vm=
    // beside it does not retarget.
    {
        const std::string def =
            "/vms/current/EFI/OC/config.plist";
        auto t = smbios_apply_target(Kv{}, def);
        assert(!t.path_present);
        assert(t.path == def);
        t = smbios_apply_target(
            Kv{{"vm", "Other"}}, def);
        assert(!t.path_present);
        assert(t.path == def);
        t = smbios_apply_target(
            Kv{{"path", "/tmp/config.plist"}}, def);
        assert(t.path_present);
        assert(t.path == "/tmp/config.plist");
        t = smbios_apply_target(
            Kv{{"path", ""}}, def);
        assert(t.path_present);
        assert(t.path.empty());
        t = smbios_apply_target(
            Kv{{"path", ""}, {"vm", "Other"}}, def);
        assert(t.path_present);
        assert(t.path.empty());
        t = smbios_apply_target(
            Kv{{"path", "/tmp/config.plist"},
               {"vm", "../Other"}},
            def);
        assert(t.path_present);
        assert(t.path == "/tmp/config.plist");
    }

    std::cout << "smbios apply answers ok\n";
    return 0;
}
