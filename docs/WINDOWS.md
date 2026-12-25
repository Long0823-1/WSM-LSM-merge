# WSM on Windows (WSM-LSM-merge)

This repository merges the Linux feature set back onto a Windows
host target. The goal is feature parity with the Linux build, completed
on Windows itself: **Windows-complete** is the rule, and POSIX shell
scripts (`sh`/`bash`) may run under **WSL2** where a native port would
be disproportionate. Nothing in the Windows path may require a separate
Linux machine.

## Status (honest)

- The Windows native targets build in CI on `windows-latest`
  (MSVC x64): `lsm.exe`, `lsmd.exe`, `LsmManager.exe` (WebView2),
  `lsmlaunch.exe`, plus the Windows unit tests via `ctest`.
- **Partially verified on real Windows hardware** (2026-12-25,
  dynabook G83/FP, Windows 11, i5-10210U, 16 GB): the native
  targets build, `lsm doctor` reports WHPX `dll_present=true` and
  `partition_create_verified=true`, `lsm vm-cmd` generates the
  QEMU/WHPX + reims-vgpu command, and the WSL2 agent-iso path
  (`wslpath` conversion plus `WSLENV` forwarding of the root/VM
  name) ran `agent-iso.sh status` successfully inside WSL2 Ubuntu.
  Later the same day the custom reims-vgpu QEMU was built and placed
  on that machine with `scripts/build-wsm-runtime.ps1` (upstream
  reims-vgpu `027047e`, MSYS2 CLANG64; the placed QEMU 11.2.0 lists
  both `whpx` and `reims-graphics-pci`), and a fresh Tahoe VM
  (`reims-ctl create Tahoe --macos tahoe`, 96G disk, 4 vCPUs, 8G)
  booted headless on WHPX into macOS Recovery in Japanese, where
  "Reinstall macOS Tahoe" was driven through the licence and disk
  selection into the installer, which began installing to
  Macintosh HD (its own estimate then was about 3 hours 20 minutes,
  mostly download). **Verified: Windows WHPX + reims-vgpu boot into
  Recovery and installer start.** Not yet verified: install
  completion, first desktop boot, the WebView2 Manager GUI driving
  this VM, rootless window streaming, and ISO `build`/`mount`.
  CI success means "compiles and unit tests pass", nothing more.
- No Windows installer, winget package, or release exists yet, and
  none is produced by CI.

## Build

Requirements: Windows 10/11 x64, Visual Studio 2022 (MSVC) or Build
Tools, CMake ≥ 3.25. The WebView2 SDK is not vendored in this
repository; CMake downloads the pinned `Microsoft.Web.WebView2`
NuGet package (version in `THIRD_PARTY_NOTICES.md`) at configure time
and verifies it by SHA-256. For an offline build, extract that package
yourself and pass `-DLSM_WEBVIEW2_DIR=<extracted SDK>`.

```powershell
cmake -S . -B build\windows -A x64
cmake --build build\windows --config Release --parallel
ctest --test-dir build\windows -C Release --output-on-failure
# binaries: build\windows\bin\Release\{lsm,lsmd,LsmManager,lsmlaunch}.exe
```

## QEMU / reims-vgpu placement

WSM on Windows uses the **custom reims-vgpu QEMU** -- the build
carrying the `reims-graphics-pci` device -- with WHPX acceleration.
Stock QEMU is not a substitute: it has no `reims-graphics-pci`
device (verified 2026-12-25 with stock QEMU 11.2.0 on the G83:
`whpx` present, `reims-graphics-pci` absent), so it cannot drive
the WSM GPU path at all.

Build and place the runtime (reims-vgpu library, custom QEMU,
`reims-ctl`) from the upstream checkout named in
`THIRD_PARTY_NOTICES.md`:

```powershell
powershell -ExecutionPolicy Bypass -File scripts\build-wsm-runtime.ps1 `
    -ReimsCheckout C:\work\reims-vgpu -WsmRoot C:\work\WSM-root
# -DryRun prints the plan and capacity check without changing anything.
```

This runs the upstream build in MSYS2's CLANG64 shell (MSYS2 is
installed with winget where missing) and verifies the result:
`qemu-system-x86_64.exe` must list both the `whpx` accelerator and
the `reims-graphics-pci` device, or the script fails. Layout under
the WSM root:

```text
cache\cargo\bin\reims-ctl.exe
runtime\reims-ctl\qemu\current\bin\qemu-system-x86_64.exe
runtime\reims-ctl\prebuilt\...
runtime\reims-ctl\vms\<vm>\{disk.qcow2,opencore.qcow2,OVMF_CODE.fd,OVMF_VARS.fd}
```

Naming / compatibility: new names are WSM (`%WSM_ROOT%`,
`%WSM_VM_NAME%`, `%WSM_QEMU_BINARY%`, `%WSM_SYSTEM_DISK%`,
`%WSM_OPENCORE_DISK%`, `%WSM_OVMF_CODE%`, `%WSM_OVMF_VARS%`).
Kept for compatibility with existing installs, and only for that:
the `%LSM_*%` aliases of those variables, the default root
`%LOCALAPPDATA%\LSM`, the `runtime\reims-ctl` layout, the default
VM folder name `lsm-default`, and the `lsm.exe`/`lsmd.exe` binary
names. `%WSM_VM_NAME%` selects another VM folder (for example a
copied `Tahoe`); copy a VM, never boot the original in place.

Capacity (measured 2026-12-25): G83 free space was ~149 GB. The
runtime build peaks at roughly 20 GB (script requires 30 GB free).
A macOS disk copy must fit on top of that: the Arch Tahoe VM's
`disk.qcow2` is 262 GiB of allocated data (282 GiB virtual), which
does **not** fit the G83 -- boot verification there used a fresh
install instead (above), not a plain copy. The GoldenGate disk
(42.3 GiB) would fit,
but Tahoe is verified first.

## Windows-complete / WSL2 policy

- Native Windows first: daemon (`lsmd`), CLI (`lsm`), Manager
  (WebView2), app launcher (`lsmlaunch`), QEMU with WHPX
  acceleration, shell integration (Start menu / Desktop shortcuts).
- Shell scripts are the exception: guest provisioning and packaging
  helpers written in `sh`/`bash` may run inside WSL2 on the same
  machine. WSL2 is a build/provisioning convenience, not a runtime
  dependency of the daemon or Manager, and never a second machine.
- Anything that today exists only as a Linux `packaging/linux/*.sh`
  script must, before it is claimed on Windows, either get a native
  (PowerShell/C++) equivalent or a documented WSL2 invocation.

## Feature parity

Legend: ✅ present in tree · ⚠️ partial / older upstream implementation ·
❌ missing on Windows · 🔬 unverified on real hardware (all Windows
rows are 🔬 until a Windows machine test happens).

| Feature | Linux | Windows |
|---|---|---|
| CLI (`lsm`) | ✅ full command set | ⚠️ upstream commands plus Linux-era `smbios`, `disk`, `vm inspect\|import\|export\|delete`, `agent-iso` (WSL2), `launch`, `share`, `usb list\|attach\|detach`, `guest-agent btm-profile`, `vm catalog`, `vm sip show`, `guest-session`, `apps-sync`, `help`/`--version`; `setup`, `vm install`, `vm sip apply\|restore`, `display-*`, `guest-agent install\|offline-repair` not yet ported (the unported `vm sip`/`guest-agent` actions fail with an explicit not-ported error) |
| Daemon (`lsmd`) | ✅ | ✅ upstream implementation, 🔬 |
| Manager GUI | ✅ Qt6 | ✅ WebView2 (`LsmManager.exe`), 🔬 |
| App launcher / shortcuts | ✅ `.desktop` | ✅ `lsmlaunch.exe` + shell integration, 🔬 |
| VM engine | QEMU/KVM | QEMU/WHPX (`-accel whpx`), 🔬 |
| Rootless app windows | ✅ verified | ⚠️ `window_streamer.cpp` present, 🔬 |
| Desktop mode | ✅ verified | ⚠️ present via compositor, 🔬 |
| Clipboard sharing | ✅ verified | ⚠️ services code present, 🔬 |
| Fresh macOS install / setup assistant | ✅ verified | ⚠️ `setup_assistant.cpp` + `provisioner.cpp` present; Linux-era fresh-install flow (`fresh_install_linux.cpp`) not ported |
| Golden Gate / ARM64 guest support | ✅ (hao-embed etc.) | ❌ Linux-only so far; guest-side pieces are OS-agnostic but host plumbing is not ported |
| SMBIOS editing | ✅ | ✅ `smbios.cpp` compiled on Windows: generate/validate plus `config.plist` read/apply (with backup). ESP-in-qcow2 access additionally needs `qemu-img` and `mcopy` (mtools) on `PATH`, 🔬 |
| Disk-image / VM import-export | ✅ | ⚠️ `disk_import.cpp` compiled on Windows: inspect/import/resize, conversion via `qemu-img` on `PATH`. Gzip-compressed images need `gzip.exe` on `PATH` — Windows does not ship gzip (and `tar.exe` only unpacks tar archives, not a bare gzip stream), so without it (e.g. from Git for Windows/MSYS2) they fail with a clear "gzip is not installed" error. `vm_import.cpp` (VM folder import/export/delete) compiled on Windows with `lsm vm inspect|import|export|delete`: disk copied as-is (sparse-aware), runtime assets carried from the source root by copying (directory symlinks need privileges on Windows), running-VM detection via `qemu.pid`/disk lock instead of a `/proc` scan. The Linux daemon's VM import/export HTTP endpoints are not yet wired into the Windows daemon, 🔬 |
| Shared folders | ✅ | ⚠️ WebDAV server present (`webdav_server.cpp`) and the per-VM shared-folder configuration layer is compiled on Windows with `lsm share list\|add\|remove` (same config format as Linux); the Windows daemon does not yet serve these folders or sync the guest mount, and the CLI says so on every change |
| Guest-agent ISO | ✅ | ⚠️ `lsm agent-iso build\|mount\|unmount\|status` runs `packaging/linux/agent-iso.sh` inside WSL2 on the same machine (paths via `wslpath`, `LSM_ROOT`/`LSM_VM_NAME` (compatibility names the script reads) via `WSLENV`); clear error without WSL2 or the script. Mount still needs the Linux runtime assets (`reims-ctl`) the script drives, 🔬 |
| USB passthrough | ✅ any device kind, remembered selection reconnects on VM start/replug, udev `grant-permission` | ⚠️ `lsm usb list\|attach\|detach <vvvv:pppp\|bus:address>` drives the Windows daemon's `/api/usb/*` endpoints, and the selection is now remembered in `runtime\config\usb-passthrough.txt` (same file/format as Linux): attach persists it (connecting at once when macOS runs, otherwise pending), a daemon tick re-attaches it on VM start/replug and drops the QEMU device on unplug, detach forgets it, and selected-but-absent devices stay listed. Limits: the daemon only enumerates Apple devices and Bluetooth adapters, and identity is vendor:product only (`vvvv:pppp:vp`, no serial/port), so two present devices sharing a vendor:product are never auto-attached and an Apple device that changes product id across DFU/Recovery/normal modes is a different selection. `usb grant-permission` is a Linux udev step and errors explicitly on Windows (attach needs a compatible WinUSB/UsbDk driver instead), 🔬 |
| VM catalog / SIP show | ✅ `lsm vm catalog`, `lsm vm sip show\|apply\|restore` | ⚠️ `lsm vm catalog` prints the identical catalog (`vm_install.cpp` is plain C++ and now compiled on Windows; shared text via `lsm/vm_catalog_cli.hpp`) with a note that `vm install` is not ported yet. `lsm vm sip show <name>` reads csr-active-config/boot-args from `opencore.qcow2` via the already-ported `smbios.cpp` (needs `qemu-img` and `mcopy`/mtools on `PATH`); `sip apply\|restore` fail with an explicit not-ported error because the temporary-CSR state layer is Linux-only, 🔬 |
| Guest session (auto-login / keep-awake) | ✅ `lsm guest-session status\|script\|install-script\|enable\|disable\|verify\|remote-status` | ⚠️ same command and status JSON (`guest_session_policy_linux.cpp` is compiled on Windows; only `exe_dir` and the `WSM_*`-first environment names differ, `LSM_*` stays as alias). `install-script`/`enable`/`disable`/`verify` drive the Windows OpenSSH client (`ssh.exe`/`scp.exe`, clear error when the optional feature is missing); the account password is prompted for only inside macOS over the interactive SSH terminal. This is the imported-disk path (`WSM_GUEST_SSH_TARGET`/`WSM_GUEST_SSH_KEY`): fresh-install automation is not ported yet. The Windows daemon serves `GET /api/guest-session/status` with the same host-only status JSON as Linux (so the Manager auto-login row shows when the policy script is present, with Windows-terminal wording), refuses `POST /api/guest-session/enable|disable` with 409 exactly as Linux does — passwords are never accepted by the API — and serves `POST /api/guest-session/verify` with the same check as Linux (connected guest agent, otherwise non-interactive SSH `verify-session` via the Windows OpenSSH client; `WSM_GUEST_USER`/`WSM_GUEST_SSH_TARGET` naming, no fresh-install claim), 🔬 |
| Guest-agent BTM profile | ✅ `lsm guest-agent btm-profile` | ⚠️ same command, byte-identical profile text shared via `lsm/btm_profile.hpp`; manual install in macOS, never staged automatically, 🔬 |
| App sync / icons | ✅ verified | ⚠️ `lsm apps-sync` discovers guest apps over SSH with the same enumeration, icon archive and registry format (`guest_app_sync_linux.cpp` is compiled on Windows; `ssh.exe`/`scp.exe` from the Windows OpenSSH client, `tar.exe` for the icon archive, clear error when OpenSSH is missing). No shortcuts are created. Differences: it writes the single `apps.json` the Windows CLI/daemon read (per-VM app libraries are not wired into the Windows daemon yet), and the SSH route may come from `WSM_GUEST_SSH_TARGET`/`WSM_GUEST_SSH_KEY` (`LSM_*` aliases accepted) because the fresh-install state layer that backfills `guest-ssh-<vm>.conf` is not ported — a copied per-VM config file is honoured first. The Windows daemon serves `POST /api/apps/sync-guest` and `GET /api/apps/status` with the same JSON as Linux (shared helpers in `guest_app_sync_linux.cpp`; the Linux daemon's status/success/error text is byte-identical), so Manager Refresh apps works for the daemon's VM: it drives the same sync core as the CLI, reads no request body (no password path), and a `?vm=` naming another VM is refused with 409 because per-VM app libraries are not wired into the Windows daemon yet, 🔬 |
| Updater | ✅ | ⚠️ `updater.cpp` present, 🔬 |
| Installer | ✅ one-line `install.sh` | ❌ none yet (no release) |

Parity work remaining, in rough order: the rest of the Linux-era CLI
(`setup`, `vm install`, `vm sip apply|restore`, `display-*`,
`guest-agent install|offline-repair`) and daemon features, fresh-install and Golden Gate
host plumbing, shared-folder sync wiring in the Windows daemon, then a
Windows installer — each verified on real Windows hardware before it
is claimed.

## Naming

On Windows the product is **WSM** (Windows Subsystem for macOS); new
user-facing text says WSM. Retained for compatibility with existing
installs and the shared Linux code, and not shown as branding: the
`lsm.exe`/`lsmd.exe`/`LsmManager.exe`/`lsmlaunch.exe` binary names, the
`LSM_*` environment variables (`WSM_ROOT`/`WSM_VM_NAME`/
`WSM_MANAGER_PORT` are accepted first on Windows), the
`%LOCALAPPDATA%\LSM` storage folder, the `LSM_WEBVIEW2_DIR` CMake
option, and internal `lsm::` namespaces / `src/lsm-*` paths.
