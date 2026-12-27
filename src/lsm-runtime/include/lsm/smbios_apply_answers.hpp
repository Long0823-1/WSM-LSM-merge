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
//
// Parity item 137: the esp-apply
// target selection. On Linux
// `POST /api/smbios/esp-apply`
// reads its target by presence:
// a present `path=` is the image
// (present-but-empty included),
// and a present `vm=` then wins
// over it, naming that VM's
// opencore.qcow2 -- an empty or
// otherwise invalid `vm=` is a
// 400. The Windows daemon read
// both by non-empty value and let
// `path=` win over `vm=`, so the
// same body changed a different
// image on Windows (and an empty
// `vm=`/`path=` silently fell
// back to the served VM). Both
// daemons now select the target
// here (Linux bytes unchanged;
// the non-ESP apply route keeps
// the Windows vm= targeting from
// item 105).
//
// Parity item 164: the apply
// read-back. On Linux
// `POST /api/smbios/apply` ignores
// the result of reading the
// config back after a successful
// apply and answers the 200
// success JSON (backup plus
// whatever identity read back)
// either way, while
// `POST /api/smbios/esp-apply`
// answers a failed read-back 500.
// The Windows daemon answered a
// failed read-back 500 on both
// routes, so the same externally
// disturbed config was a success
// on Linux and a 500 on Windows
// (the apply itself already
// re-reads and verifies, so a
// second read-back can only fail
// from outside). Both daemons now
// decide through the shared rule
// here (Linux bytes unchanged;
// the Windows confirm, vm=
// targeting and busy handling are
// kept, not loosened).
//
// Parity item 169: the CLI
// override flags. On Linux only
// `lsm smbios set|apply|esp-apply`
// read --product/--serial/--mlb/
// --uuid/--rom/--board-product;
// `generate` ignores them (and
// does not validate), printing
// the generated identity as-is.
// The Windows CLI applied and
// validated them on `generate`
// too, so the same command
// printed an overridden identity
// -- or failed validation -- on
// Windows and the generated one
// on Linux. Both CLIs now decide
// through the shared rule here
// (Linux behaviour unchanged).
//
// Parity item 173: the non-ESP
// apply target. On Linux
// `POST /api/smbios/apply` reads
// its target by presence: a
// present `path=` is the config
// (present-but-empty included,
// so the apply fails 409), the
// caller's default config only
// answers an absent `path=`, and
// `vm=` is not read at all. The
// Windows daemon read `path=` by
// non-empty value, so an empty
// `path=` silently applied to the
// vm=/current VM's config (200)
// instead of failing, and an
// invalid `vm=` beside a present
// `path=` was a 400 Linux never
// gives. Both daemons now select
// the target here (Linux bytes
// unchanged; the Windows vm=
// targeting from item 105 answers
// only an absent `path=`).
#include <cctype>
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

// The Linux VM-name rule, verbatim:
// 1-63 chars of [A-Za-z0-9._-],
// not starting with '-' or '.',
// and no ".." anywhere.
inline bool smbios_vm_name_valid(
    const std::string& s) {
    if (s.empty() || s.size() > 63 ||
        s.front() == '-' || s.front() == '.' ||
        s.find("..") != std::string::npos)
        return false;
    for (unsigned char c : s)
        if (!(std::isalnum(c) || c == '-' ||
              c == '_' || c == '.'))
            return false;
    return true;
}

// The Linux esp-apply target,
// verbatim: the image is a present
// `path=` (empty included) else
// the caller's default, and a
// present `vm=` wins over both --
// the caller joins that VM's
// opencore.qcow2. A present but
// invalid `vm=` (empty included)
// is the caller's 400
// "invalid VM name", decided
// after the confirm=apply check,
// as on Linux.
struct SmbiosEspApplyTarget {
    bool invalid_vm = false;
    std::string img;
    std::string vm;  // non-empty: use this VM
};

inline SmbiosEspApplyTarget
smbios_esp_apply_target(
    const std::map<std::string, std::string>& kv,
    const std::string& default_img) {
    SmbiosEspApplyTarget t;
    const auto path = kv.find("path");
    t.img = path == kv.end() ? default_img
                             : path->second;
    const auto vm = kv.find("vm");
    if (vm != kv.end()) {
        if (!smbios_vm_name_valid(vm->second))
            t.invalid_vm = true;
        else
            t.vm = vm->second;
    }
    return t;
}

// The Linux non-ESP apply target,
// verbatim (parity item 173): a
// present `path=` is the config,
// empty included; only an absent
// `path=` takes the caller's
// default. `path_present` tells
// the Windows daemon its vm=
// targeting (and its invalid-vm
// 400) does not apply.
struct SmbiosApplyTarget {
    bool path_present = false;
    std::string path;
};

inline SmbiosApplyTarget
smbios_apply_target(
    const std::map<std::string, std::string>& kv,
    const std::string& default_path) {
    const auto path = kv.find("path");
    if (path == kv.end())
        return {false, default_path};
    return {true, path->second};
}

// The Linux read-back rule,
// verbatim (parity item 164):
// only the ESP route answers a
// failed read-back 500; the
// non-ESP apply answers its 200
// success JSON either way.
// The Linux CLI override rule,
// verbatim (parity item 169):
// only set/apply/esp-apply read
// the override flags; generate
// (and every other subcommand)
// ignores them.
inline bool smbios_cli_accepts_overrides(
    const std::string& sub) {
    return sub == "set" || sub == "apply" ||
           sub == "esp-apply";
}

inline bool
smbios_apply_read_back_answers_500(
    bool esp, bool read_back_ok) {
    return esp && !read_back_ok;
}

}  // namespace lsm::runtime
