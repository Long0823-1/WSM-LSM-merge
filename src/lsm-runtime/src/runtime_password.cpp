#include "lsm/child_processes.hpp"
#include "lsm/runtime_password.hpp"
#include "lsm/runtime_password_paths.hpp"
#include "lsm/internal_save_answers.hpp"
#include "lsm/guest_app_path.hpp"
#include "lsm/ssh_private_key.hpp"
#include "lsm/ssh_tools.hpp"
#include "lsm/ssh_port.hpp"
#include "lsm/guest_user.hpp"
#include <windows.h>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <vector>

namespace lsm::runtime {
namespace {
// Account whose password this is: the one chosen at fresh install for
// the served VM, else the historical fixed "lsm" account.
std::string runtime_guest_user(const std::string& root,
                               const std::string& vm) {
    return resolve_guest_user(root, vm);
}

// macOS auto-login expects this obfuscated, padded representation in /etc/kcpassword.
std::string kc_password(const std::string& password) {
    static const unsigned char key[] = {0x7D,0x89,0x52,0x23,0xD2,0xBC,0xDD,0xEA,0xA3,0xB9,0x1F};
    std::string bytes = password; bytes.push_back('\0');
    while (bytes.size() % 12) bytes.push_back('\0');
    for (size_t i = 0; i < bytes.size(); ++i) bytes[i] ^= key[i % sizeof(key)];
    return bytes;
}

// The script and secret are delivered on stdin, not in a command line or the local HTTP API.
int run_guest_script(const std::string& root, const std::string& vm,
                     const std::string& script) {
    SECURITY_ATTRIBUTES sa{sizeof(sa), nullptr, TRUE};
    HANDLE read_pipe = nullptr, write_pipe = nullptr;
    if (!CreatePipe(&read_pipe, &write_pipe, &sa, 0)) return -1;
    SetHandleInformation(write_pipe, HANDLE_FLAG_INHERIT, 0);
    HANDLE nul = CreateFileW(L"NUL", GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, &sa,
                             OPEN_EXISTING, 0, nullptr);
    if (nul == INVALID_HANDLE_VALUE) { CloseHandle(read_pipe); CloseHandle(write_pipe); return -1; }
    std::string key = ssh_private_key_path(root);
    if (key.empty()) { CloseHandle(read_pipe); CloseHandle(write_pipe); CloseHandle(nul); return -1; }
    std::string cmd = ssh_tool_command("ssh") + " -T -i \"" + key +
        "\" -p " + std::to_string(runtime_ssh_port(root, vm)) + " -o IdentitiesOnly=yes -o BatchMode=yes -o StrictHostKeyChecking=no -o UserKnownHostsFile=NUL"
        " -o LogLevel=ERROR -o ConnectTimeout=8 " + resolve_guest_user(root, vm) + "@127.0.0.1 /bin/sh -s";
    STARTUPINFOA si{}; si.cb = sizeof(si); si.dwFlags = STARTF_USESTDHANDLES | STARTF_USESHOWWINDOW;
    si.wShowWindow = SW_HIDE; si.hStdInput = read_pipe; si.hStdOutput = nul; si.hStdError = nul;
    PROCESS_INFORMATION pi{};
    std::vector<char> line(cmd.begin(), cmd.end()); line.push_back(0);
    BOOL started = lsm::runtime::create_owned_process_a(nullptr, line.data(), nullptr, nullptr, TRUE, CREATE_NO_WINDOW,
                                  nullptr, nullptr, &si, &pi);
    CloseHandle(read_pipe); CloseHandle(nul);
    if (!started) { CloseHandle(write_pipe); return -1; }
    DWORD written = 0;
    const bool sent = WriteFile(write_pipe, script.data(), static_cast<DWORD>(script.size()), &written, nullptr)
                      && written == script.size();
    CloseHandle(write_pipe);
    DWORD wait = WaitForSingleObject(pi.hProcess, 60000), code = 255;
    if (wait == WAIT_TIMEOUT) { TerminateProcess(pi.hProcess, 255); WaitForSingleObject(pi.hProcess, 2000); }
    else GetExitCodeProcess(pi.hProcess, &code);
    CloseHandle(pi.hThread); CloseHandle(pi.hProcess);
    return sent ? static_cast<int>(code) : -1;
}
} // namespace

bool read_runtime_password(const std::string& root,
                           const std::string& vm,
                           std::string& password, std::string& error) {
    // An unfinished change leaves password-<vm>.pending; the saved
    // password stays readable meanwhile (reconcile_runtime_password
    // decides which of the two macOS accepts). The legacy shared
    // file is claimed for this VM first (parity item 62).
    migrate_legacy_runtime_password(root, vm);
    // Parity item 260: re-tighten the
    // existing saved password too; a
    // failure logs (never the value)
    // but the owner still reads it.
    if (std::filesystem::is_regular_file(
            runtime_password_path(root, vm))) {
        const std::string perm_log = secret_permissions_log(
            "saved password of " + vm,
            tighten_secret_path(runtime_password_path(root, vm),
                                0600));
        if (!perm_log.empty())
            std::cerr << "[lsm] " << perm_log << "\n";
    }
    std::ifstream in(runtime_password_path(root, vm), std::ios::binary);
    if (!in) { error = "The runtime password is not available on this PC."; return false; }
    password.assign(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
    while (!password.empty() && (password.back() == '\r' || password.back() == '\n')) password.pop_back();
    if (password.empty() || password.size() > 128) { error = "The saved runtime password is invalid."; return false; }
    return true;
}

bool runtime_password_pending(const std::string& root,
                              const std::string& vm) {
    migrate_legacy_runtime_password(root, vm);
    std::error_code ec;
    return std::filesystem::exists(
        runtime_password_pending_path(root, vm), ec);
}

namespace {
bool read_file_trimmed(const std::string& path, std::string& value) {
    std::ifstream in(path, std::ios::binary);
    if (!in) return false;
    value.assign(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
    while (!value.empty() && (value.back() == '\r' || value.back() == '\n')) value.pop_back();
    return !value.empty() && value.size() <= 128;
}

// The macOS runtime may still be waking from an idle pause or finishing its boot: the first SSH
// connection can fail although the next one, seconds later, succeeds. Users got "not responding"
// with the runtime visibly running.
bool runtime_reachable(const std::string& root, const std::string& vm,
                       int (*runner)(const std::string&, const std::string&,
                                     const std::string&)) {
    for (int attempt = 0; attempt < 3; ++attempt) {
        if (runner(root, vm, "exit 0\n") == 0) return true;
        if (attempt < 2) Sleep(2000);
    }
    return false;
}
} // namespace

// Parity item 258: clearing the pending
// record was discarded, so a record that
// stayed blocked every later password
// change behind CREATE_NEW ("another
// change is in progress") and reconcile
// kept re-asking macOS. Verify it is gone.
static bool clear_pending_password_record(
    const std::string& pending) {
    std::error_code ec;
    std::filesystem::remove(pending, ec);
    std::error_code xec;
    return !std::filesystem::exists(pending, xec) &&
           !xec;
}

bool reconcile_runtime_password_with_runner(
    const std::string& root, const std::string& vm, std::string& error,
    int (*runner)(const std::string&, const std::string&,
                  const std::string&)) {
    const std::string pending =
        runtime_password_pending_path(root, vm);
    if (!runtime_password_pending(root, vm)) return true;
    std::string proposed;
    if (!read_file_trimmed(pending, proposed)) {
        // empty/corrupt: nothing to keep
        if (!clear_pending_password_record(pending)) {
            error = password_pending_clear_error(false);
            return false;
        }
        return true;
    }
    // Exit 0: macOS accepts the pending password (the change went through); 1: it doesn't.
    const std::string script =
        "# lsm-reconcile\nset -u\npw=$(printf %s '" + guest_command_base64(proposed) + "' | /usr/bin/base64 -D)\n"
        "/usr/bin/dscl . -authonly " + runtime_guest_user(root, vm) + " \"$pw\" >/dev/null 2>&1 && exit 0\nexit 1\n";
    const int rc = runner(root, vm, script);
    if (rc == 0) {
        if (!MoveFileExA(pending.c_str(),
                        runtime_password_path(root, vm).c_str(),
                        MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
            error = "LSM couldn't save the runtime password. Check that the LSM folder is writable."; return false;
        }
        if (!tighten_secret_path(runtime_password_path(root, vm),
                                 0600)) {
            error = secret_permissions_error(
                "saved password of " + vm);
            return false;
        }
        return true;
    }
    if (rc == 1) {
        if (!clear_pending_password_record(pending)) {
            error = password_pending_clear_error(false);
            return false;
        }
        return true;
    }
    error = "The macOS runtime is not responding. Start it, then try again.";
    return false;
}

bool change_runtime_password_with_runner(
    const std::string& root, const std::string& vm,
    const std::string& password, std::string& error,
    int (*runner)(const std::string&, const std::string&,
                  const std::string&)) {
    if (password.size() < 8 || password.size() > 128) { error = "Use 8 to 128 characters."; return false; }
    for (unsigned char c : password) if (c < 32 || c > 126) {
        error = "Use standard printable characters without line breaks."; return false;
    }
    // Do not create a pending transaction until an SSH session is actually reachable.
    if (!runtime_reachable(root, vm, runner)) { error = "The macOS runtime is not responding. Start it, then try again."; return false; }
    // Finish an earlier interrupted change first, instead of refusing every change forever.
    if (!reconcile_runtime_password_with_runner(root, vm, error, runner)) return false;
    // The saved password is only needed to keep the login keychain in step. The account itself
    // is reset with LSM's passwordless sudo, so a saved password that no longer matches macOS
    // (the "shown password doesn't work" reports) can always be replaced.
    std::string old, ignored;
    if (!read_runtime_password(root, vm, old, ignored)) old.clear();
    const std::string pending =
        runtime_password_pending_path(root, vm);
    // Exclusive creation prevents two manager windows from changing the account concurrently.
    HANDLE file = CreateFileA(pending.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) { error = "Another password change is in progress. Try again in a moment."; return false; }
    DWORD written = 0;
    const bool saved = WriteFile(file, password.data(), static_cast<DWORD>(password.size()), &written, nullptr) &&
                       written == password.size() && FlushFileBuffers(file);
    CloseHandle(file);
    if (!saved) { DeleteFileA(pending.c_str()); error = "Could not save the pending password."; return false; }
    // Parity item 260: the pending
    // record holds the new password in
    // plaintext; if it cannot be
    // restricted to this account,
    // delete it and stop before macOS
    // is touched.
    if (!tighten_secret_path(pending, 0600)) {
        DeleteFileA(pending.c_str());
        error = secret_permissions_error(
            "pending saved password of " + vm);
        return false;
    }
    const std::string user = runtime_guest_user(root, vm);
    const std::string script =
        "set -u\nold=$(printf %s '" + guest_command_base64(old) + "' | /usr/bin/base64 -D)\n"
        "new=$(printf %s '" + guest_command_base64(password) + "' | /usr/bin/base64 -D)\n"
        "sudo -n /usr/bin/true >/dev/null 2>&1 || exit 12\n"
        "old_ok=0; [ -n \"$old\" ] && /usr/bin/dscl . -authonly " + user + " \"$old\" >/dev/null 2>&1 && old_ok=1\n"
        "tmp=$(/usr/bin/mktemp /tmp/lsm-password.XXXXXX) || exit 13\n"
        "dest=/private/etc/.lsm-kcpassword-$$\n"
        "trap 'rm -f \"$tmp\"; sudo -n rm -f \"$dest\"' EXIT\n"
        "printf %s '" + guest_command_base64(kc_password(password)) + "' | /usr/bin/base64 -D > \"$tmp\" || exit 13\n"
        "sudo -n /bin/cp \"$tmp\" \"$dest\" && sudo -n /bin/chmod 600 \"$dest\" && "
        "sudo -n /usr/sbin/chown root:wheel \"$dest\" || exit 13\n"
        "sudo -n /usr/bin/dscl . -passwd /Users/" + user + " \"$new\" || exit 15\n"
        "if ! sudo -n /bin/mv -f \"$dest\" /private/etc/kcpassword; then\n"
        "  [ \"$old_ok\" = 1 ] && sudo -n /usr/bin/dscl . -passwd /Users/" + user + " \"$old\" && exit 14\n"
        "  exit 15\nfi\n"
        // Keep the login keychain unlockable with the new password (no prompt for the old one).
        "if [ \"$old_ok\" = 1 ]; then /usr/bin/security set-keychain-password -o \"$old\" -p \"$new\" "
        "\"$HOME/Library/Keychains/login.keychain-db\" >/dev/null 2>&1 || true; fi\n"
        "exit 0\n";
    const int rc = runner(root, vm, script);
    if (rc != 0) {
        if (rc >= 11 && rc <= 14) {
            const bool cleared =
                clear_pending_password_record(pending);
            error = rc == 12 ? "The runtime account can't make changes right now. Restart the runtime and try again."
                             : "The password could not be changed. Start the runtime and try again.";
            if (!cleared)
                error += " " +
                         password_pending_clear_error(
                             false);
        } else {
            error = "The connection to the runtime was interrupted. LSM will check which password macOS accepted the next time you open or change it.";
        }
        return false;
    }
    if (!MoveFileExA(pending.c_str(),
                    runtime_password_path(root, vm).c_str(),
                    MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
        error = "macOS accepted the new password, but LSM could not save it. It will be saved the next time you open Settings.";
        return false;
    }
    if (!tighten_secret_path(runtime_password_path(root, vm),
                             0600)) {
        error = secret_permissions_error(
            "saved password of " + vm);
        return false;
    }
    return true;
}

bool change_runtime_password(const std::string& root, const std::string& vm,
                             const std::string& password, std::string& error) {
    return change_runtime_password_with_runner(root, vm, password, error,
                                               run_guest_script);
}

bool reconcile_runtime_password(const std::string& root, const std::string& vm,
                                std::string& error) {
    return reconcile_runtime_password_with_runner(root, vm, error,
                                                  run_guest_script);
}
} // namespace lsm::runtime
