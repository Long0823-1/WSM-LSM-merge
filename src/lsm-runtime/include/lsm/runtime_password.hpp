#pragma once
#include <string>

namespace lsm::runtime {
bool read_runtime_password(const std::string& root, std::string& password, std::string& error);
// vm is the daemon's served VM (parity item 56): the guest account
// and vm.toml ssh_port come from it, never from a fresh selected-vm
// resolution that may already name the next start's VM.
bool change_runtime_password(const std::string& root, const std::string& vm,
                             const std::string& password, std::string& error);
// True while an interrupted change left password.pending behind.
bool runtime_password_pending(const std::string& root);
// Asks macOS which password it accepts and keeps that one (needs the runtime awake).
bool reconcile_runtime_password(const std::string& root, const std::string& vm,
                                std::string& error);
}
