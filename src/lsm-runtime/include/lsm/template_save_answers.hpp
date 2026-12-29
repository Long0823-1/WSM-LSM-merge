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
//
// Parity item 263: the copy itself
// still claimed success it did not
// earn. Copy-Item reports a locked
// destination, a full disk or a
// vanished source as a non-terminating
// error, so the command ran on to
// Write-Host '... template saved ...'
// and powershell.exe exited 0; the
// legacy job then answered
// "Completed successfully" at 100%
// over the previous (or half-copied:
// new disk, old NVRAM) template, and
// telemetry has_template kept reading
// the stale disk as current. The
// command now stops on the first
// error, copies both files to .tmp
// siblings, verifies each landed at
// the source size, and only then
// moves the pair over the template
// and prints the saved line; any
// failure removes the .tmp files,
// names the failure and exits 1, so
// the job reports the exit code
// instead of a saved template. The
// saved line and the success answer
// are unchanged.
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
// Parity item 263: -LiteralPath (a
// bracket in the root is not a
// wildcard), $ErrorActionPreference
// 'Stop' so a Copy-Item failure is
// terminating, .tmp siblings verified
// at the source size before the pair
// is moved over the template, and a
// failure that names itself and exits
// 1 instead of the saved line at
// exit 0. The saved line is quoted
// like the paths, so a root
// containing ' no longer breaks it
// either.
inline std::string template_save_command(
    const std::string& disk,
    const std::string& nvram,
    const std::string& template_dir) {
    const std::string disk_dest =
        template_dir + "\\macos-base.qcow2";
    const std::string nvram_dest =
        template_dir + "\\OVMF_VARS.fd";
    const std::string disk_tmp =
        disk_dest + ".tmp";
    const std::string nvram_tmp =
        nvram_dest + ".tmp";
    return "powershell.exe -NoProfile "
           "-Command \""
           "$ErrorActionPreference='Stop'; "
           "try { Copy-Item -LiteralPath " +
           powershell_single_quoted(disk) +
           " -Destination " +
           powershell_single_quoted(disk_tmp) +
           " -Force; Copy-Item -LiteralPath " +
           powershell_single_quoted(nvram) +
           " -Destination " +
           powershell_single_quoted(nvram_tmp) +
           " -Force; if ((Get-Item "
           "-LiteralPath " +
           powershell_single_quoted(disk_tmp) +
           ").Length -ne (Get-Item "
           "-LiteralPath " +
           powershell_single_quoted(disk) +
           ").Length) { throw 'template "
           "disk copy did not land' }; "
           "if ((Get-Item -LiteralPath " +
           powershell_single_quoted(nvram_tmp) +
           ").Length -ne (Get-Item "
           "-LiteralPath " +
           powershell_single_quoted(nvram) +
           ").Length) { throw 'template "
           "NVRAM copy did not land' }; "
           "Move-Item -LiteralPath " +
           powershell_single_quoted(disk_tmp) +
           " -Destination " +
           powershell_single_quoted(disk_dest) +
           " -Force; Move-Item -LiteralPath " +
           powershell_single_quoted(nvram_tmp) +
           " -Destination " +
           powershell_single_quoted(nvram_dest) +
           " -Force; Write-Host " +
           powershell_single_quoted(
               "Reusable runtime template "
               "saved to " +
               template_dir) +
           " } catch { Remove-Item "
           "-LiteralPath " +
           powershell_single_quoted(disk_tmp) +
           ", " +
           powershell_single_quoted(nvram_tmp) +
           " -Force -ErrorAction "
           "SilentlyContinue; Write-Host "
           "('Reusable runtime template "
           "save failed: ' + "
           "$_.Exception.Message); exit 1 }\"";
}

}  // namespace lsm::runtime
