// Default QMP socket resolution (parity item 42). Linux resolved
// the default QMP target from the VM name (LSM_VM_NAME/WSM_VM_NAME)
// and accepted both LSM_QMP_SOCKET and WSM_QMP_SOCKET overrides,
// but the Windows client hardcoded the lsm-default VM folder and
// read only LSM_QMP_SOCKET: after selecting another VM and
// restarting the daemon, `lsm qmp-status`/`qmp-type`, the daemon's
// default-QMP paths, WindowMode input/capture and USB attach still
// drove lsm-default. These tests pin the shared resolution rules
// and, per platform, the default-constructed client's socket path.
#include "lsm/qmp_unix.hpp"
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>
#ifdef _WIN32
#include <windows.h>
#else
#include <unistd.h>
#endif
static int failures = 0;
#define CHECK(x) do { if (!(x)) { std::cerr << "FAIL " << __LINE__ << ": " #x "\n"; ++failures; } } while (0)

namespace fs = std::filesystem;
using namespace lsm::core;

static void set_env(const char* name, const std::string& value) {
#ifdef _WIN32
  SetEnvironmentVariableA(name, value.empty() ? nullptr : value.c_str());
#else
  if (value.empty()) unsetenv(name);
  else setenv(name, value.c_str(), 1);
#endif
}

static std::string generic(const std::string& p) {
  return fs::path(p).generic_string();
}

int main() {
  // Shared override rule: primary spelling wins, alias is the
  // fallback, an empty value counts as unset.
  CHECK(qmp_socket_env_override("/a.sock", "/b.sock") == "/a.sock");
  CHECK(qmp_socket_env_override("", "/b.sock") == "/b.sock");
  CHECK(qmp_socket_env_override(nullptr, "/b.sock") == "/b.sock");
  CHECK(qmp_socket_env_override("/a.sock", "") == "/a.sock");
  CHECK(qmp_socket_env_override("", "").empty());
  CHECK(qmp_socket_env_override(nullptr, nullptr).empty());
  CHECK(qmp_socket_in_vm_dir("/root/vms/vm1", '/') ==
        "/root/vms/vm1/qmp.sock");
  CHECK(qmp_socket_in_vm_dir("C:\\root\\vms\\vm1", '\\') ==
        "C:\\root\\vms\\vm1\\qmp.sock");

  // Isolated root + a VM name no real install uses, so the
  // missing-socket fallback scan can never match a live socket.
  const fs::path root = fs::temp_directory_path() /
      ("lsm-qmp-socket-path-test-" +
#ifdef _WIN32
       std::to_string(GetCurrentProcessId())
#else
       std::to_string(::getpid())
#endif
      );
  std::error_code ec;
  fs::remove_all(root, ec);
  fs::create_directories(root / "runtime" / "reims-ctl" / "vms" /
                             "parity-vm-42",
                         ec);
  fs::create_directories(root / "runtime" / "config", ec);

  set_env("WSM_QMP_SOCKET", "");
  set_env("LSM_QMP_SOCKET", "");
#ifdef _WIN32
  set_env("WSM_ROOT", root.string());
  set_env("LSM_ROOT", "");
  set_env("WSM_VM_NAME", "parity-vm-42");
  set_env("LSM_VM_NAME", "");
#else
  set_env("LSM_ROOT", root.string());
  set_env("WSM_ROOT", "");
  set_env("LSM_VM_NAME", "parity-vm-42");
  set_env("WSM_VM_NAME", "");
#endif

  // Default target follows the resolved VM, not lsm-default.
  {
    QmpUnixClient qmp;
    CHECK(generic(qmp.socket_path()) ==
          generic((root / "runtime" / "reims-ctl" / "vms" /
                   "parity-vm-42" / "qmp.sock").string()));
  }

#ifdef _WIN32
  // Persisted Manager selection (selected-vm) is honoured when no
  // VM name is in the environment, like the daemon's current VM.
  set_env("WSM_VM_NAME", "");
  {
    std::ofstream(root / "runtime" / "config" / "selected-vm")
        << "parity-vm-42\n";
    QmpUnixClient qmp;
    CHECK(generic(qmp.socket_path()) ==
          generic((root / "runtime" / "reims-ctl" / "vms" /
                   "parity-vm-42" / "qmp.sock").string()));
  }
  fs::remove(root / "runtime" / "config" / "selected-vm", ec);

  // WSM_QMP_SOCKET is the Windows primary spelling; LSM_ stays as
  // the compatibility alias.
  const std::string custom =
      (root / "custom-qmp-target.sock").string();
  set_env("WSM_QMP_SOCKET", custom);
  {
    QmpUnixClient qmp;
    CHECK(qmp.socket_path() == custom);
  }
  set_env("WSM_QMP_SOCKET", "");
  set_env("LSM_QMP_SOCKET", custom);
  {
    QmpUnixClient qmp;
    CHECK(qmp.socket_path() == custom);
  }
#else
  // Linux spellings unchanged: LSM_QMP_SOCKET primary, WSM_ alias.
  const std::string custom =
      (root / "custom-qmp-target.sock").string();
  set_env("LSM_QMP_SOCKET", custom);
  {
    QmpUnixClient qmp;
    CHECK(qmp.socket_path() == custom);
  }
  set_env("LSM_QMP_SOCKET", "");
  set_env("WSM_QMP_SOCKET", custom);
  {
    QmpUnixClient qmp;
    CHECK(qmp.socket_path() == custom);
  }
#endif

  set_env("WSM_QMP_SOCKET", "");
  set_env("LSM_QMP_SOCKET", "");
  set_env("WSM_VM_NAME", "");
  set_env("LSM_VM_NAME", "");
  set_env("WSM_ROOT", "");
  set_env("LSM_ROOT", "");
  fs::remove_all(root, ec);
  if (failures) std::cerr << failures << " failure(s)\n";
  return failures ? 1 : 0;
}
