#pragma once
// Parity item 205: whether a setup/install
// request body carries account/locale fields.
// On Linux POST /api/setup/begin and the Tahoe
// POST /api/vm/install always run
// parse_fresh_install_settings_json, so a body
// whose account fields are present but empty
// ({"username":"","password":""}, or an empty
// locale field alone) fails validation with a
// 400: the defaults leave the account name
// empty. Item 13 kept a Windows-only
// fixed-account install for a body with no
// account fields at all, but the Windows
// daemon decided "has account fields" by
// non-empty values, so present-but-empty (or
// non-string) fields read as absent and the
// same body started the fixed `lsm` account
// install instead of being refused. Presence
// is the contract: any of the seven fields
// present in the body, whatever its value,
// means the user chose an account and the
// body parses (and refuses) exactly as Linux;
// only a body with none of them keeps the
// fixed-account install. The Golden Gate
// install already parses unconditionally on
// both OSes, and the CLI counts an account
// option by its presence, empty value
// included, so this is the daemon catching up
// with both.
#include <string>

namespace lsm::runtime {

// One field present in the body: the first
// `"key"` with a colon after it, the same
// search the Linux JSON string reader
// (daemon_json_string.hpp) and the settings
// parser make, so a key the parser would
// read counts here too. The value is not
// inspected: an empty string, a number or
// null is present, and the parser then
// decides, exactly as on Linux. A key with
// no colon after it is not a field.
inline bool daemon_json_field_present(
    const std::string& body,
    const std::string& key) {
    const std::string pat = "\"" + key + "\"";
    const size_t p = body.find(pat);
    if (p == std::string::npos) return false;
    return body.find(':', p + pat.size()) !=
           std::string::npos;
}

// Any account/locale field present: the
// seven fields parse_fresh_install_settings_
// json reads. Present-but-empty counts;
// absent keeps the fixed-account install
// (parity item 13).
inline bool fresh_install_account_fields_present(
    const std::string& body) {
    for (const char* key :
         {"username", "password", "display_name",
          "language", "region", "keyboard",
          "timezone"})
        if (daemon_json_field_present(body, key))
            return true;
    return false;
}

}  // namespace lsm::runtime
