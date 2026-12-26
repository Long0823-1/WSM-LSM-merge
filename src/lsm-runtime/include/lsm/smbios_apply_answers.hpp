#pragma once
// Parity item 105: the SMBIOS apply
// request and answer. On Linux
// `POST /api/smbios/apply` and
// `POST /api/smbios/esp-apply` read
// the key=value body by presence: a
// `model=` line generates the
// identity for that model (an empty
// or unknown model is a 400), and
// each `product=`/`serial=`/`mlb=`/
// `uuid=`/`rom=`/`board_product=`
// line overrides the generated
// value even when empty, so a field
// can be cleared. The Windows daemon
// read the same body by non-empty
// value instead: `model=` was
// skipped, an unknown model was a
// 409 (the apply-failure code)
// instead of Linux's 400, and an
// empty override kept the generated
// value instead of clearing it, so
// the same request produced a
// different identity on Windows.
// Both daemons now build the
// identity and the success answer
// here (Linux bytes unchanged;
// Windows keeps its vm= targeting
// and trimmed key=value parsing).
#include <cstdint>
#include <map>
#include <string>

#include "lsm/smbios.hpp"

namespace lsm::runtime {

// The Linux identity build, verbatim:
// generate from a present `model=`
// (seed from a present `seed=`,
// unparsable reads as 0), then apply
// each present override, empty
// included. False only when
// generation fails; the caller
// answers that 400, as on Linux,
// while a failed apply stays 409.
inline bool smbios_apply_identity(
    const std::map<std::string, std::string>& kv,
    SmbiosIdentity& id, std::string& err) {
    const auto model = kv.find("model");
    if (model != kv.end()) {
        uint64_t seed = 0;
        const auto seed_it = kv.find("seed");
        try {
            seed = seed_it == kv.end()
                       ? 0
                       : std::stoull(seed_it->second);
        } catch (...) {
        }
        if (!smbios_generate(model->second, seed, id, err))
            return false;
    }
    const auto override_field =
        [&kv](const char* key, std::string& field) {
            const auto it = kv.find(key);
            if (it != kv.end()) field = it->second;
        };
    override_field("product", id.system_product_name);
    override_field("serial", id.system_serial_number);
    override_field("mlb", id.mlb);
    override_field("uuid", id.system_uuid);
    override_field("rom", id.rom);
    override_field("board_product", id.board_product);
    return true;
}

// The Linux daemon's escaping,
// verbatim: quote and backslash are
// backslash-escaped, newline and
// carriage return become \n and \r,
// everything else is copied as-is.
inline std::string smbios_apply_escape(
    const std::string& s) {
    std::string o;
    for (char c : s) {
        if (c == '"' || c == '\\') o += '\\';
        if (c == '\n') o += "\\n";
        else if (c == '\r') o += "\\r";
        else o += c;
    }
    return o;
}

// The apply success answer, in the
// Linux shape: the backup path,
// then the read-back identity JSON
// (smbios_to_json) as-is.
inline std::string smbios_apply_success_json(
    const std::string& backup,
    const std::string& smbios_json) {
    return "{\"ok\":true,\"backup\":\"" +
           smbios_apply_escape(backup) +
           "\",\"smbios\":" + smbios_json + "}";
}

}  // namespace lsm::runtime
