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

    std::cout << "smbios apply answers ok\n";
    return 0;
}
