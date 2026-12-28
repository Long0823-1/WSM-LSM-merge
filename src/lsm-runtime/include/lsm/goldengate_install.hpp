#pragma once
// Golden Gate additional-VM install: the decision, wording and
// command-construction pieces both daemons share, header-only so the
// Linux and Windows paths judge and phrase a job identically (parity
// item 35). The assembly itself stays in the host installer script
// (packaging/linux/goldengate-install.sh on Linux,
// scripts/goldengate-install.ps1 on Windows, item 15); this header
// only decides how the daemon reaches it and how the job is reported.
// Nothing here creates an identity, touches signing/Gatekeeper, or
// talks to Apple Account: account creation is the offline payload's
// job, exactly as on Linux.
#include <cstdint>
#include <string>
#include <vector>

namespace lsm::runtime {

// POSIX shell single-quote (the Linux daemon's goldengate_install_
// command quoting, moved verbatim from vm_install.cpp).
inline std::string goldengate_shell_quote(const std::string& s) {
    std::string out = "'";
    for (char c : s) {
        if (c == '\'') out += "'\\''";
        else out += c;
    }
    return out + "'";
}

// PowerShell single-quote: the only escape inside a single-quoted
// PowerShell string is a doubled single quote.
inline std::string goldengate_powershell_quote(const std::string& s) {
    std::string out = "'";
    for (char c : s) {
        if (c == '\'') out += "''";
        else out += c;
    }
    return out + "'";
}

inline void goldengate_replace_all(std::string& text, const std::string& from,
                                   const std::string& to) {
    size_t pos = 0;
    while ((pos = text.find(from, pos)) != std::string::npos) {
        text.replace(pos, from.size(), to);
        pos += to.size();
    }
}

// Substitute the installer-command template placeholders {vm} {root}
// {disk} {account_payload}. Values are quoted for the host shell
// (POSIX sh on Linux, PowerShell on Windows); only the payload path
// travels on the command line, never the password.
inline std::string goldengate_substitute_template(
    std::string cmd, const std::string& vm_name, const std::string& root,
    const std::string& disk_path, const std::string& account_payload,
    bool powershell) {
    auto quote = [powershell](const std::string& s) {
        return powershell ? goldengate_powershell_quote(s)
                          : goldengate_shell_quote(s);
    };
    goldengate_replace_all(cmd, "{vm}", quote(vm_name));
    goldengate_replace_all(cmd, "{root}", quote(root));
    goldengate_replace_all(cmd, "{disk}", quote(disk_path));
    goldengate_replace_all(cmd, "{account_payload}", quote(account_payload));
    return cmd;
}

// Golden Gate resume eligibility, identical on both daemons: assembly
// finished (disk + work disk + vm.toml present) but account creation
// or a later step failed before opencore.qcow2 was extracted.
// Re-entering the account settings then resumes at account creation
// instead of refusing the existing VM or redoing the assembly.
inline bool goldengate_resume_eligible(bool valid_name, bool has_disk,
                                       bool has_work, bool has_vm_toml,
                                       bool has_opencore) {
    return valid_name && has_disk && has_work && has_vm_toml && !has_opencore;
}

// The not-configured preflight refusal. `env_names`/`script_path` are
// the platform spellings; with the Linux arguments this reproduces
// the Linux daemon's string byte for byte.
inline std::string goldengate_not_configured_error(
    const std::string& env_names, const std::string& script_path) {
    return "Golden Gate installer is not configured. Set " + env_names +
           " (template with {vm} {root} {disk} {account_payload}) or "
           "install " +
           script_path +
           ". No VM was created and existing VMs were not modified.";
}

// Where the Windows daemon looks for the bundled PowerShell host
// entry, in order: an operator copy under the root's share tree
// (wins, like the Linux <root>/share/lsm/goldengate-install.sh), the
// installed payload beside the exe, the installer's scripts folder,
// then beside the exe itself (source-tree/dev runs).
inline std::vector<std::string> goldengate_windows_script_candidates(
    const std::string& root, const std::string& exe_dir) {
    std::vector<std::string> cand = {
        root + "\\share\\lsm\\goldengate-install.ps1",
        exe_dir + "\\share\\lsm\\goldengate-install.ps1",
        exe_dir + "\\..\\share\\lsm\\goldengate-install.ps1",
        exe_dir + "\\..\\scripts\\goldengate-install.ps1",
        exe_dir + "\\goldengate-install.ps1",
    };
    // Parity item 235 (audit B-D4): a dev build deep inside a
    // checkout (build\\windows\\bin\\Release) reached none of the
    // fixed candidates, although scripts\\goldengate-install.ps1
    // sits at the checkout root. Walk the exe ancestors (bounded)
    // for the installed share tree, the checkout scripts folder and
    // packaging\\linux, after every explicit candidate above.
    std::string anc = exe_dir;
    for (int depth = 0; depth < 6; ++depth) {
        const size_t slash = anc.find_last_of("\\/");
        if (slash == std::string::npos || slash == 0) break;
        anc = anc.substr(0, slash);
        cand.push_back(anc + "\\share\\lsm\\goldengate-install.ps1");
        cand.push_back(anc + "\\scripts\\goldengate-install.ps1");
        cand.push_back(anc +
                       "\\packaging\\linux\\goldengate-install.ps1");
    }
    return cand;
}

// The Windows installer command line. An operator template
// (WSM_GOLDENGATE_INSTALL_CMD, LSM_GOLDENGATE_INSTALL_CMD alias)
// wins over the bundled script, mirroring the Linux resolution
// order; the caller runs the result through
// `powershell.exe -NoProfile -ExecutionPolicy Bypass -Command`.
// Empty when neither is configured (a preflight refusal, never a
// silent success).
inline std::string goldengate_windows_command(
    const std::string& env_template, const std::string& script_path,
    const std::string& vm_name, const std::string& root,
    const std::string& disk_path, const std::string& account_payload,
    bool resume_account) {
    if (!env_template.empty())
        return goldengate_substitute_template(env_template, vm_name, root,
                                              disk_path, account_payload,
                                              true);
    if (script_path.empty()) return {};
    std::string cmd = "& " + goldengate_powershell_quote(script_path) +
                      " -Vm " + goldengate_powershell_quote(vm_name) +
                      " -Root " + goldengate_powershell_quote(root) +
                      " -Disk " + goldengate_powershell_quote(disk_path);
    if (!account_payload.empty())
        cmd += " -AccountPayload " +
               goldengate_powershell_quote(account_payload);
    if (resume_account) cmd += " -ResumeAccount";
    return cmd;
}

// Windows environment naming (parity item 49): WSM_* is the primary
// spelling and LSM_* the compatibility alias, like every other
// Windows setting (WSM_ROOT, WSM_GOLDENGATE_INSTALL_CMD, ...). The
// Golden Gate inputs used to be read under LSM_GG_* only, so a
// WSM_GG_INSTALLER_IMG / WSM_GG_WORK_DIR set in the Windows spelling
// was silently ignored by both the daemon's capacity check and
// goldengate-install.ps1. Empty counts as unset. Linux keeps reading
// LSM_GG_* only, unchanged.
inline std::string goldengate_windows_env_value(const char* wsm_value,
                                                const char* lsm_value) {
    if (wsm_value && *wsm_value) return wsm_value;
    if (lsm_value && *lsm_value) return lsm_value;
    return {};
}

// Effective Golden Gate capacity requirement on the Windows root,
// mirroring goldengate_required_bytes(): the generic 160 GiB covers
// preparing kit+installer image and keeping the work disk on the
// root; with the installer image already prepared and the work disk
// offloaded (WSM_GG_WORK_DIR / LSM_GG_WORK_DIR, the placement
// goldengate-install.ps1
// honours) only the assembled target (~45 GiB) lands on the root,
// so 60 GiB suffices. There is no /mnt/ntfs-sda1 secondary on
// Windows, so that Linux branch does not exist here. An explicit
// operator override (WSM_GOLDENGATE_REQUIRED_BYTES, LSM_ alias)
// wins; it exists for operators whose custom installer command has
// a known smaller footprint, and CI uses it with a stub installer.
inline uint64_t goldengate_windows_required_bytes(bool installer_present,
                                                  bool work_offloaded,
                                                  uint64_t override_bytes) {
    if (override_bytes) return override_bytes;
    const uint64_t gib = 1024ull * 1024 * 1024;
    if (installer_present && work_offloaded) return 60 * gib;
    return 160 * gib;
}

// Job-completion wording, shared so both daemons report the same
// ready/failed detail (the Linux strings, verbatim).
inline std::string goldengate_ready_detail(const std::string& vm_name,
                                           const std::string& username,
                                           const std::string& grant_status) {
    return "VM '" + vm_name + "' installed with account '" + username +
           "'; auto-login desktop and guest agent verified (Screen "
           "Recording: " +
           (grant_status.empty() ? "unknown" : grant_status) +
           "). Select it in VM Settings to use it.";
}

inline std::string goldengate_first_boot_failed_detail(
    const std::string& error) {
    return error +
           " Existing VMs were not modified; the new VM folder was kept.";
}

inline std::string goldengate_installer_failed_detail(int rc,
                                                      const std::string& tail) {
    return "Installer exited with code " + std::to_string(rc) +
           (tail.empty() ? "" : ": " + tail) +
           " Existing VMs were not modified; the partial VM folder was "
           "kept for diagnosis.";
}

}  // namespace lsm::runtime
