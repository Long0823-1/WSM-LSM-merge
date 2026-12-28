#pragma once
// Parity item 209: the template-save
// gate. `POST /api/template/save` is
// Windows-only (Linux has no such
// route; the template is only read
// back as telemetry `has_template`,
// and no Manager/CLI caller uses it,
// but item 44 kept the route on
// purpose, so it is gated, not
// retired). The Windows daemon copied
// the served VM's disk/NVRAM over
// runtime\templates\macos-base.qcow2
// / OVMF_VARS.fd with Copy-Item
// -Force and no gate at all: a
// running macOS (the copy is then
// inconsistent -- the Linux export
// and compact gates refuse exactly
// that, items 118/206), a busy
// setup/import/app-install, a missing
// disk/NVRAM, or a legacy job already
// running all still started the
// overwrite, and a copy that could
// not even start answered 200
// {"ok":false} with no error text.
// Paths were embedded in PowerShell
// single quotes unescaped, so a root
// containing ' broke the command.
// The gate and the command now live
// here; the success answer 200
// {"ok":true} is unchanged.
#include <string>

#include "lsm/vm_compact_answers.hpp"

namespace lsm::runtime {

inline constexpr int
    kTemplateSaveRefusalHttpCode = 409;

// The busy refusal is the item 206
// wording verbatim; the missing and
// legacy refusals follow the same
// style, and the running refusal
// adapts the export wording ("VM
// '<name>' is running; stop it
// before exporting so the disk copy
// is consistent.").
inline constexpr const char*
    kTemplateSaveMissingError =
        "macOS disk or NVRAM is missing.";
inline constexpr const char*
    kTemplateSaveLegacyBusyError =
        "A provisioning job is already "
        "running.";
inline constexpr const char*
    kTemplateSaveStartError =
        "could not start saving the "
        "template";

struct TemplateSaveGate {
    bool proceed = false;
    int code = 0;
    std::string error;
};

// Gate order follows the precedents:
// running first (Linux compact and
// export refuse an inconsistent disk
// copy before anything else), then
// busy (the item 206 reservation
// gate), then missing disk/NVRAM
// (the item 206 missing refusal),
// and the legacy job last -- it is
// the refusal start_command itself
// would give, now named instead of a
// bare 200 {"ok":false}.
inline TemplateSaveGate template_save_gate(
    const std::string& vm_name, bool running,
    bool busy, bool disk_present,
    bool nvram_present, bool legacy_running) {
    if (running)
        return {false,
                kTemplateSaveRefusalHttpCode,
                "VM '" + vm_name +
                    "' is running; stop it "
                    "before saving a template "
                    "so the disk copy is "
                    "consistent."};
    if (busy)
        return {false,
                kTemplateSaveRefusalHttpCode,
                kVmCompactBusyError};
    if (!disk_present || !nvram_present)
        return {false,
                kTemplateSaveRefusalHttpCode,
                kTemplateSaveMissingError};
    if (legacy_running)
        return {false,
                kTemplateSaveRefusalHttpCode,
                kTemplateSaveLegacyBusyError};
    return {true, 0, {}};
}

// A PowerShell single-quoted literal:
// the only escape inside one is a
// doubled single quote.
inline std::string
powershell_single_quoted(
    const std::string& value) {
    std::string out = "'";
    for (char c : value) {
        if (c == '\'') out += "''";
        else out += c;
    }
    out += "'";
    return out;
}

// The copy command, with every path
// single-quoted (and escaped) as
// above. template_dir is the
// runtime\templates folder; the
// template file names are the ones
// telemetry's has_template reads.
inline std::string template_save_command(
    const std::string& disk,
    const std::string& nvram,
    const std::string& template_dir) {
    return "powershell.exe -NoProfile "
           "-Command \"Copy-Item " +
           powershell_single_quoted(disk) +
           " " +
           powershell_single_quoted(
               template_dir +
               "\\macos-base.qcow2") +
           " -Force; Copy-Item " +
           powershell_single_quoted(nvram) +
           " " +
           powershell_single_quoted(
               template_dir + "\\OVMF_VARS.fd") +
           " -Force; Write-Host 'Reusable "
           "runtime template saved to " +
           template_dir + "'\"";
}

}  // namespace lsm::runtime
