# WSM on Windows (WSM-LSM-merge)

This repository merges the Linux feature set back onto a Windows
host target. The goal is feature parity with the Linux build, completed
on Windows itself: **Windows-complete** is the rule. Host-side
processing that Linux does in `sh`/`bash` is replaced with PowerShell
(`.ps1`) or batch (`.bat`) on Windows wherever possible; WSL2 is not a
default dependency of the installer or of any feature, and where it
(or MSYS2) remains the reason is documented and the surface kept
minimal. Scripts that run **inside macOS** (guest agent, provisioning,
`install.command`) stay `sh` — that is correct there. Nothing in the
Windows path may require a separate Linux machine. The full feature
inventory and the one-at-a-time porting queue live in
`docs/WINDOWS-PARITY.md`.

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
  this VM, WindowMode (rootless) window streaming, and ISO `build`/`mount`.
  CI success means "compiles and unit tests pass", nothing more.
- A Windows installer (Inno Setup) exists and CI builds it, silently
  installs it, verifies the payload/shortcuts/PATH, runs the first-run
  setup in check-only mode, and silently uninstalls it on
  `windows-latest`, uploading `WSM-Setup-<version>-x64.exe` as a CI
  artifact. That is **not a release**: no winget package or published
  release exists yet, and the full first-run environment setup (WSL2
  enable + reboot resume, WebView2/VC++ installation on a clean
  machine, the QEMU/reims-vgpu runtime build through the installer)
  is not yet verified on real Windows hardware. See "Installer"
  below.
- **WindowMode standard:** displaying macOS apps as individual
  windows -- WindowMode (rootless) -- follows the **LSM
  implementation standard** (macOSのアプリをウィンドウで表示する機能
  = WindowMode（rootless）はLSM実装基準). The Windows port does not
  redefine WindowMode behavior; it carries the LSM implementation
  over, and the installer payload includes the WindowMode assets
  (guest agent prebuilts, Manager UI, provisioning scripts) so they
  are never dropped by packaging.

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

## Installer

Technology: **Inno Setup 6** (`packaging/windows/wsm.iss`), chosen
because it builds on `windows-latest` CI (installed there with
Chocolatey), supports silent install/uninstall, an install-folder
page, task checkboxes, Start menu/Desktop shortcuts, and a real
uninstaller, without a separate signing/MSIX packaging chain.

Build it from a Release build (above):

```powershell
powershell -ExecutionPolicy Bypass -File scripts\build-wsm-installer.ps1
# -InstallInno fetches Inno Setup via winget where missing;
# -StageOnly stages the payload + SHA-256 manifest without compiling.
# output: build\windows-installer\out\WSM-Setup-<version>-x64.exe
```

### Code signing

Authenticode signing is wired into the installer build (parity items
37-39) but no public release certificate exists yet, so no published
build is signed with a trusted chain and SmartScreen behaviour is
still unverified. Signing is opt-in and explicit:

```powershell
# Certificate-store thumbprint (primary route; CurrentUser\My or
# LocalMachine\My, private key required):
powershell -ExecutionPolicy Bypass -File scripts\build-wsm-installer.ps1 `
    -SignCertThumbprint <40-hex-thumbprint> `
    -SignTimestampUrl http://timestamp.digicert.com `
    -RequireValidSignature
# Environment equivalents: WSM_SIGN_CERT_THUMBPRINT,
# WSM_SIGN_TIMESTAMP_URL, WSM_SIGNTOOL (explicit signtool.exe path).
# PFX route: -SignPfxPath <file.pfx> (WSM_SIGN_PFX_PATH); the password
# is read only from WSM_SIGN_PFX_PASSWORD, the PFX is imported
# non-exportable into CurrentUser\My for the build and removed after
# (a certificate that already lived in the store is left in place),
# and the password never appears in an argument or log. A wrong
# password or a missing WSM_SIGN_PFX_PASSWORD fails the build.
```

When a certificate is configured, every staged payload `.exe`/`.dll`
(today the four `bin\` executables; the macOS guest-agent prebuilts
are Mach-O and are never Authenticode-signed) is signed with
`signtool.exe` (Windows SDK, discovered on `PATH` or under
`Windows Kits\10\bin`) **before** the payload manifest hashes it, the
embedded uninstaller is signed by Inno Setup (`SignedUninstaller`),
and the final `WSM-Setup-<version>-x64.exe` is signed last. Each
signature is verified with `Get-AuthenticodeSignature` (signer
thumbprint must match; `-RequireValidSignature` also demands a
trusted-chain `Valid` status for release builds). A missing
signtool/certificate/private key, an expired or non-code-signing
certificate, or a failed signature **fails the build** — it never
silently falls back to unsigned. With no certificate configured the
build still works for development but prints an `UNSIGNED BUILD`
warning, and such a build must not be published as a release.

CI proves the wiring with a **self-signed** certificate created in
the runner's `CurrentUser` store: the installer, the staged and
installed payload executables, and the installed uninstaller must all
carry that signer's signature, an unsigned build must warn, and a
bogus thumbprint must fail. CI also builds the installer through the
PFX route (parity item 38): a second self-signed certificate is
exported to a PFX under a CI-generated password and deleted from the
store, so the build's temporary import is the only copy; the same
signer assertions run on that installer, its staged/installed
payload, and its uninstaller, the imported certificate must be gone
from `CurrentUser\My` after the build, the password must not appear
in the build output, and a wrong or missing PFX password must fail
the build loudly. CI also proves (parity item 39) that a copy of the PFX
certificate already in `CurrentUser\My` before the build survives
the build's cleanup with its private key, and that
`-SignTimestampUrl` is validated before any staging or import: it
must be a plain absolute http(s) URL (no whitespace, quotes or shell
metacharacters -- it is interpolated into Inno Setup's `SignTool`
command), and setting it without a certificate fails instead of
being silently ignored. A self-signed CI signature is not a
release signature (untrusted chain); signing a public release with a
real certificate and checking SmartScreen remains to be done before
the first public release.

Payload layout under the install folder (default
`C:\Program Files\WSM`, selectable in the wizard or with `/DIR=`):
`bin\{lsm,lsmd,LsmManager,lsmlaunch}.exe`, `ui\` (Manager web UI;
`ui\index.html` is the install-root anchor the path resolver looks
for), `scripts\` (`build-wsm-runtime.ps1`,
`wsm-first-run-setup.ps1`, `provision-guest.ps1`),
`share\lsm\` (agent-iso and GoldenGate provisioning scripts,
macrecovery, `guest\` and `guest-agent\` assets including both
guest-agent prebuilts -- the WindowMode/rootless assets),
`assets\brand\lsm.ico` (the WSM standard icon used by the installer
and every shortcut), licenses/notices, and `payload-manifest.txt`
(SHA-256 of every staged file). Shortcuts say **WSM**: Start menu
`WSM`, `WSM Setup (environment setup)`, `WSM Command Prompt`,
`Uninstall WSM`, plus an optional Desktop `WSM`. An optional task
adds `bin\` to the system PATH (removed again on uninstall).

The custom QEMU / reims-vgpu runtime is **not bundled**: its build
peaks at roughly 20 GB and needs MSYS2, so bundling it would make a
multi-GB installer that still could not skip the toolchain. Instead
the installer's first-run setup step
(`scripts\wsm-first-run-setup.ps1`, re-runnable any time from the
Start menu "WSM Setup" entry) completes the environment, detecting
each piece first and skipping what is already present:

1. **Data root** pinned in `%LOCALAPPDATA%\LSM\root.txt` (only when
   absent; an existing pin is never overwritten without `-ForceRoot`,
   and a differing `-WsmRoot` or `WSM_ROOT`/`LSM_ROOT` in the setup
   environment keeps the existing pin instead of building the runtime
   into a root the pin does not name — parity item 54; CI runs the
   installed setup `-CheckOnly` against a fake pin and a differing
   `WSM_ROOT`, with and without `-ForceRoot`).
   Default data root is `%LOCALAPPDATA%\LSM` (compatibility name),
   separate from the install folder, holding `runtime\reims-ctl`
   (QEMU, VMs), logs, and `setup-status.json`. The installed
   PowerShell entry points (`agent-iso.ps1`, `provision-guest.ps1`,
   `goldengate-install.ps1`, `build-wsm-runtime.ps1`) resolve the
   root in the daemon/CLI order — explicit parameter,
   `WSM_ROOT`/`LSM_ROOT`, the `root.txt` pin, an install-tree
   ancestor holding the Manager UI, then `%LOCALAPPDATA%\LSM` —
   instead of env-or-default, so a direct script run follows a
   pinned custom root (parity item 53; CI runs them against a
   fake `root.txt` pin and the install-ancestor fallback).
   The guest agent scripts the daemon copies into macOS
   (`lsm-install.sh`, `lsm-trim.sh`, `lsm-shrink.sh`) likewise
   resolve from the installed `share\lsm\guest` payload, not a
   source-checkout `src\lsm-guest\agent` tree under the data
   root (parity item 55; CI asserts the three scripts in the
   installed payload).
2. **Dependencies**: WebView2 Runtime (official Evergreen
   bootstrapper, silent) for the Manager GUI; Visual C++ 2015-2022
   x64 redistributable (`aka.ms` download, quiet) for the native
   exes; OpenSSH client Windows capability (best effort; needed for
   guest-session/apps-sync SSH).
3. **WHPX**: enables the Windows Hypervisor Platform feature where
   disabled. Firmware virtualization (VT-x/AMD-V) must also be on;
   `lsm doctor` reports the partition probe.
4. **WSL2 (optional, off by default)**: WSM does not need WSL2 —
   host processing is Windows-native PowerShell, including
   `agent-iso.ps1`. The optional task exists only for the legacy
   WSL2 fallback in pre-native installs and for running the Linux
   packaging scripts. Where selected and no distribution exists, it
   runs `wsl --install -d Ubuntu` (with `--no-launch` where
   supported). Enabling WSL2/the hypervisor feature can require a
   **reboot**;
   setup then registers a one-time resume (HKCU `RunOnce`, at most
   two attempts) and exits with code 2, so after reboot and sign-in
   it continues by itself. A fresh Ubuntu still needs **one
   interactive first launch** from the Start menu to create its user
   account -- setup detects and reports that (exit code 3) instead of
   faking it.
5. **QEMU / reims-vgpu runtime**: clones
   `steelbrain/reims-vgpu` at the pinned reference in
   `THIRD_PARTY_NOTICES.md` into `<data root>\upstream\reims-vgpu`
   (Git is installed via winget where missing; an existing checkout
   is kept as-is, never overwritten) and builds/places it with the
   existing `scripts\build-wsm-runtime.ps1` (MSYS2 CLANG64, MSYS2 via
   winget where missing; 30 GB free required). Placement is verified:
   the QEMU must list both `whpx` and `reims-graphics-pci`. If a
   verified runtime is already placed, this step is skipped, which
   also makes the post-reboot resume cheap.
6. **`lsm doctor`** probe (read-only, non-fatal).

Wizard task checkboxes select steps 2+3 (`setupdeps`), 4
(`setupwsl`, **off by default** — optional, see above), 5
(`setupruntime`), PATH, and the Desktop shortcut; the other setup
tasks default on. A setup failure never fails the install
itself: the summary lands in `<data root>\setup-status.json`, the
transcript in `<data root>\logs\`, and "WSM Setup" re-runs it.
macOS is never bundled; it is downloaded from Apple during VM setup.

Silent install / uninstall (verification and deployment):

```powershell
WSM-Setup-<version>-x64.exe /VERYSILENT /SUPPRESSMSGBOXES /NORESTART `
    /DIR="C:\Program Files\WSM" /TASKS="desktopicon,addtopath"
# /MERGETASKS="!setupruntime" skips one setup step while keeping the
# other defaults; /WSMROOT="D:\WSM-data" chooses the data root.
& "C:\Program Files\WSM\unins000.exe" /VERYSILENT /SUPPRESSMSGBOXES /NORESTART
# Check-only environment report (changes nothing):
powershell -ExecutionPolicy Bypass -File `
    "C:\Program Files\WSM\scripts\wsm-first-run-setup.ps1" -CheckOnly
```

Uninstall removes the program files, shortcuts, registry entry, and
PATH entry. It deliberately **keeps** the data root (VMs, runtime,
settings), WSL2/Ubuntu, MSYS2, WebView2, and the VC++
redistributable; delete the data root manually to remove those.

Installer completion conditions: silent install exit 0 with the full
payload, WSM shortcuts, and PATH entry present; installed
`lsm.exe --version` runs; setup `-CheckOnly` reports every component
(webview2, vc-redist, openssh-client, whpx, wsl2, qemu-runtime,
doctor); silent uninstall removes payload, shortcuts, and PATH.
CI verifies exactly that on `windows-latest` and uploads the
installer as the `wsm-windows-installer` artifact. **Not yet
verified** (needs real Windows hardware, ideally a clean machine):
the interactive wizard flow, WebView2/VC++ installation where
absent, WHPX feature enable, WSL2 enable + reboot + resume, Ubuntu
first launch, the runtime clone/build through the installer, and
Manager launch after setup. No release is published until that
verification is reported.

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

## Windows-complete / native-first policy

- Native Windows first: daemon (`lsmd`), CLI (`lsm`), Manager
  (WebView2), app launcher (`lsmlaunch`), QEMU with WHPX
  acceleration, shell integration (Start menu / Desktop shortcuts),
  and PowerShell (`.ps1`) / batch (`.bat`) for host-side scripting.
- **Replace `sh` with `.ps1`/`.bat` wherever possible.** Anything
  that today exists only as a Linux `packaging/linux/*.sh` host
  script gets a native PowerShell/C++ equivalent before it is
  claimed on Windows (example: `agent-iso.sh` →
  `scripts/agent-iso.ps1`, IMAPI2FS, no WSL2). A WSL2 invocation is
  only a documented legacy fallback, never the primary path.
- **Guest-side scripts stay `sh`:** anything running inside macOS
  (guest agent, session policy, provisioning, `install.command`,
  offline repair) is correct as `sh` and is not ported.
- **WSL2 is optional and minimized:** not required by the installer
  (task off by default), the daemon, the Manager, or any feature.
  Remaining uses, with reasons: the legacy agent-iso fallback for
  installs predating `agent-iso.ps1`, and running Linux packaging
  scripts for development. MSYS2 is separate: it is the build
  toolchain for the upstream reims-vgpu/QEMU build
  (`install-ctl.sh` is upstream's script; forking it into PowerShell
  would diverge from upstream), installed by setup, not a runtime
  dependency.
- **Porting process:** LSM features are inventoried in
  `docs/WINDOWS-PARITY.md` and ported autonomously one at a time —
  implement, verify (CI + scripted checks; real-hardware claims only
  when actually tested), merge, update the inventory — in queue
  order.

## Feature parity

Legend: ✅ present in tree · ⚠️ partial / older upstream implementation ·
❌ missing on Windows · 🔬 unverified on real hardware (all Windows
rows are 🔬 until a Windows machine test happens).

| Feature | Linux | Windows |
|---|---|---|
| CLI (`lsm`) | ✅ full command set | ⚠️ upstream commands plus Linux-era `smbios`, `disk`, `vm inspect\|import\|export\|delete`, `agent-iso` (native PowerShell), `display-mode`, `launch`, `share`, `usb list\|attach\|detach`, `guest-agent btm-profile`, `vm catalog`, `vm sip show|apply|restore`, `guest-session`, `apps-sync`, `setup`/`setup-progress` and `vm install` (account/locale options, password prompted on the terminal), `help`/`--version`; `display-backend [auto|x11|wayland]` answers like Linux with auto = DirectComposition and x11/wayland refused 409 (parity item 77), `display-scale` ported (parity item 11); `setup-progress [--watch]` prints the Linux human stage report and exits 1 on a failed job instead of dumping raw JSON and exiting 0 (parity item 80); the progress guidance lines after `setup` / `vm install` / `guest-agent offline-repair` likewise follow the Linux contract (`Setup started. Progress: lsm manager --setup`, `Install started in the background. Progress: lsm setup-progress --watch`, `Repair running; progress: lsm setup-progress --watch`, shared `lsm/setup_progress_cli.hpp`) instead of naming setup-progress after setup and pointing install/repair at the raw `GET /api/setup/progress` endpoint (parity item 150); the CLI result lines likewise follow the Linux contract (shared `lsm/cli_result_lines.hpp`): the `apps-sync` success line keeps its next-step guidance (`use 'lsm app-shortcut <bundle-id>' or the Manager context menu for one app`), an offline `vm delete` names the deleted size in GiB, a failed `qmp-status` answers `QMP query failed:` instead of `QMP AF_UNIX query failed:`, and `bench` exits 1 when either pass presented no frame instead of always exiting 0 (parity item 151); an offline `vm delete` of the current VM likewise answers `Current VM: <next>` (or `(none)`) before the deleted line and persists the next VM as the selection, instead of moving `selected-vm` silently and, with none persisted, neither naming nor recording the next VM (parity item 152); an unknown top-level command, or a known command missing its required argument, exits 2 (the usage-error code every subcommand handler already returns) instead of the runtime-failure 1, so a script can tell a typo from a failed run (parity item 103) |
| Daemon (`lsmd`) | ✅ | ✅ upstream implementation; the reims-ctl registry isolation treats any existing VM (`vm.toml` in any VM folder) as a legacy installation on the shared registry instead of only `wsm-default`, and `lsm runtime ...` applies the same `REIMS_CTL_CONFIG_DIR` decision as the daemon (parity item 47); the `runtime\\config\\setup-running` marker that gates runtime start/streamer/idle while setup drives the VM now records its owner (daemon pid + process creation time + VM, shared `lsm/setup_lock.hpp`), so a marker left by a daemon that died mid-setup is recognised as stale and cleared instead of failing every later start with "macOS is still being set up" forever, and a legacy ownerless marker is cleared at daemon start only when no other daemon answers on the Manager port (parity item 63); JSON string fields in request bodies are read with the Linux reader (shared `lsm/daemon_json_string.hpp`), so `\n`/`\t`/`\r`/`\uXXXX` escapes decode (a script's ASCII-escaped JSON names the same folder/VM as the Manager's raw UTF-8) and a non-string value reads as empty instead of stealing the next string in the body (parity item 106); query strings are read with the Linux reader (shared `lsm/daemon_query.hpp`), so only `%XX` with two hex digits decodes (`%zz` stays literal instead of throwing out of the handler, `%2G` no longer reads as byte 0x02) and the key matches literally (parity item 107); JSON boolean/number fields in request bodies are read with the Linux readers (shared `lsm/daemon_json_value.hpp`), so a quoted `"agent_iso":"false"` / `"include_runtime":"false"` still disables the option instead of falling back to enabled, and an overflowing `cpus`/`memory_mib` falls back to the default instead of saturating and failing the range check (parity item 108); HTTP requests are read with the Linux reader (shared `lsm/daemon_http_request.hpp`), so headers share the 128 KiB budget with a 431 "headers too large" answer past it, Content-Length comes from the header of that exact name (an `X-Content-Length` or a mention in a value/target no longer wins, an overflowing length is ignored instead of saturating), bodies are no longer truncated at a combined 256 KiB cap, the receive timeout is the Linux 15 s instead of 2 s, and a connection dying mid-headers runs no handler (parity item 109). The daemon arguments likewise follow the Linux contract: `lsmd --root <dir> --port <n>` (forwarded by `lsm daemon ...`) serves that root on that port, recorded in the environment so the root/port resolvers and child processes follow, instead of ignoring the arguments and serving the default root/port (parity item 110). HTTP responses likewise carry the Linux head (shared `lsm/daemon_http_response.hpp`): reason phrase always "X", Content-Length first, a charset-carrying `application/json; charset=utf-8` default, and CORS limited to the Manager origin with methods GET, POST, OPTIONS, instead of a spelled-out reason, a charset-less JSON default, `Access-Control-Allow-Origin: *` and DELETE among the allowed methods (parity item 111); `/ui/` static files likewise follow the Linux contract (shared `lsm/daemon_ui_file.hpp`): one flat UI-folder file, ".." or "/" in the name is a 400 "bad ui path", types are .css/.js/.png else `application/octet-stream`, and a missing or empty file is a 404 text/plain "UI file not found: <name>", instead of nested paths, .svg/.webp image types, the unknown-route JSON, or a 200 empty body for a missing setup.js/styles.css/app.js (parity item 112); `GET /api/setup/plan` likewise follows the Linux contract (shared `lsm/setup_plan_answers.hpp`): both readiness spellings (`whpx_ready` and `kvm_ready`, the same value) and the Linux escaping, instead of no `kvm_ready` and Windows escaping that dropped carriage returns/control characters and escaped tabs, keeping the real Windows `drive_kind`/`fast_drive` values (parity item 113); the runtime command answers (`/api/runtime/doctor|list|show|command` and the `/api/reims/*` aliases) likewise follow the Linux contract (shared `lsm/runtime_command_answers.hpp`): `{"ok":...,"exit_code":N,"output":"..."}` with the Linux escaping, so CRLF/tabbed runtime output reads back as printed, instead of Windows escaping that dropped carriage returns/control characters and escaped tabs, keeping the GET requirement, VM-name validation and the WSM Setup not-installed remedy (parity item 114); the VM install catalog answer (`GET /api/vm/install/catalog`) likewise follows the Linux contract (shared `lsm/vm_install_catalog_answers.hpp`): `ok`/`free_bytes`/`storage_path`/`existing_vms` and the `os` catalog (installable rule, suggested names, legacy profiles) with the Linux escaping, instead of Windows escaping that dropped carriage returns/control characters and escaped tabs, keeping each OS's own Golden Gate required-bytes figure (parity item 115); the USB devices answer (`GET /api/usb/devices`) likewise follows the Linux contract (shared `lsm/usb_devices_answers.hpp`): vendor before product, `speed`/`port` fields, `present:false` only on a remembered selection whose device is absent, and the Linux escaping, instead of swapped vendor/product, no `speed`/`port`, `present:true` on plugged-in devices, an unescaped `kind` and Windows escaping that dropped carriage returns/control characters and escaped tabs, keeping empty Windows `speed`/`port`, `writable:true` and `permission_needed:false` (parity item 116); the VM settings answer (`GET /api/vm/settings`) likewise follows the Linux contract (shared `lsm/vm_settings_answers.hpp`): name/current/state/running/headless, display mode, rootless backend/scale, guest performance, cpu pinning, guest resolution/refresh, scales, monitors, cpus/memory, disk, smbios, sip, agent ISO, guest session, import, delete inspection and applies with the Linux escaping, and the delete block reads `running` only when the inspection itself succeeded, instead of Windows escaping that dropped carriage returns/control characters and escaped tabs and a delete-running fallback to the VM flag, keeping the Windows backend/applies/install-route values, scale formatting and sorted imported-file order (parity item 117); the VM export/delete answers (`GET /api/vm/export-info`, `POST /api/vm/export`, `GET /api/vm/export/progress`, `GET /api/vm/delete-info`) likewise follow the Linux contract (shared `lsm/vm_export_delete_answers.hpp`): the same fields in the Linux order with the Linux escaping, instead of Windows escaping that dropped carriage returns/control characters and escaped tabs in paths, warnings and progress detail (parity item 118); the VM SIP answers (`GET /api/vm/sip`, `POST /api/vm/sip`, `POST /api/vm/sip/restore`, including the sip status object embedded in VM settings) likewise follow the Linux contract (shared `lsm/vm_sip_answers.hpp`): the same fields in the Linux order with the Linux escaping, instead of Windows escaping that dropped carriage returns/control characters and escaped tabs in boot_args, backup_path and errors (parity item 119); the VM delete answer (`POST /api/vm/delete`, including its 409 needs_stop refusal) likewise follows the Linux contract (shared `lsm/vm_export_delete_answers.hpp`): deleted/bytes/was_current/current/remaining/warnings with the Linux escaping (Windows `restart_required` kept after current), instead of Windows escaping that dropped carriage returns/control characters and escaped tabs in names and warnings (parity item 120); the agent-ISO/disk answers (`POST /api/vm/agent-iso`, `POST /api/disk/import`, `POST /api/disk/resize`) likewise follow the Linux contract (shared `lsm/disk_answers.hpp`): the same fields in the Linux order with the Linux escaping, the install routes SSH-first, and an import next_step naming both routes (keeping the Windows `WSM_GUEST_SSH_TARGET` name), instead of Windows escaping that dropped carriage returns/control characters and escaped tabs in script output and paths, an ISO-first route list, and an ISO-only import next_step (parity item 121); the VM select answers (`POST /api/vm/select`) likewise follow the Linux contract (shared `lsm/vm_select_answers.hpp`): ok/current with the Linux escaping, instead of Windows escaping that dropped carriage returns/control characters and escaped tabs in VM names, keeping the Windows 409 `restart_required` answer for selecting another VM (parity item 122); the apps shortcut/remove answers (`POST /api/apps/shortcut`, `POST /api/apps/remove`) likewise follow the Linux contract (shared `lsm/apps_shortcut_remove_answers.hpp`): ok/path/vm_name, ok/vm_name and the invalid-VM, not-registered and create-failed ok/error refusals with the Linux escaping, instead of Windows escaping that dropped carriage returns/control characters and escaped tabs in shortcut paths and VM names, keeping the Windows 409 refusal for a shortcut naming another VM (parity item 123); the setup storage answers (`POST /api/setup/storage/validate`, `POST /api/setup/storage`, `POST /api/setup/import/inspect` and `/api/vm/import/inspect`) likewise follow the Linux contract (shared `lsm/setup_storage_answers.hpp`): ok/storage (error first on validate failure), ok/storage_path/storage, and ok/kind/candidates or ok/kind/info/required_bytes followed by storage/storage_path, with the empty-path and inspect/change ok/error refusals, all with the Linux escaping, instead of Windows escaping that dropped carriage returns/control characters and escaped tabs in storage paths and errors, keeping each OS's own storage inspection, picker, busy guard and switch mechanics (parity item 124); the path answers (`POST /api/diagnostics/export` and the success answer of `POST /api/dialog/pick-app`) likewise follow the Linux contract (shared `lsm/path_answers.hpp`): ok/path with the Linux escaping, instead of Windows escaping that dropped carriage returns/control characters and escaped tabs in paths, keeping each OS's own export and picker mechanics, the Windows diagnostics ok false, and the item 102 picker cancelled answer (parity item 125); the VM install answers (the success answers of `POST /api/vm/install` and `POST /api/guest/offline-repair`) likewise follow the Linux contract (shared `lsm/vm_install_answers.hpp`): ok/vm_name/progress and ok/repair/progress with the Linux escaping, instead of Windows escaping that dropped carriage returns/control characters and escaped tabs in VM names and a literal repair answer, keeping each OS's own install and repair mechanics, error answers and status codes (parity item 126); the generic daemon error answer likewise follows the Linux contract (shared `lsm/daemon_error_answers.hpp`): {"ok":false,"error":"..."} with the Linux escaping, instead of Windows escaping that dropped carriage returns/control characters and escaped tabs in error messages (tool output, paths, VM names), in the err_json lambda and its inline copies, keeping each OS's own error texts and status codes (parity item 127); the last answers still built with the Windows escaping likewise follow the Linux contract (shared `lsm/daemon_misc_answers.hpp`): the virtual-HDD settings note and the system storage answer, plus the Windows-only import-progress ready/failed/source_kind, VM-status legacy_state/headless/reims_vgpu/compositor_gpu/audio_device, setup-frame error and stream input-test action echo, with the Linux escaping (the storage bus now escaped too), instead of Windows escaping that dropped carriage returns/control characters and escaped tabs, keeping each OS's own values, mechanics and status codes (parity item 128); the share answers (`GET /api/share`, `POST /api/share`) likewise follow the Linux contract (shared `lsm/share_answers.hpp`): enabled/mac_path/guest_url and ok/enabled with the Linux escaping, instead of a GET answer with no `guest_url` field, keeping each OS's own mac_path value (~/Linux, ~/Windows), share mechanics and status codes (parity item 129); the app-launch VM gate (`POST /api/apps/launch`) likewise follows the Linux contract (shared `lsm/app_launch_status.hpp`): an invalid VM name is the 400 {"ok":false,"error":"invalid VM name"} every per-VM apps route gives, decided before the other-VM answer, instead of falling into the 409 `restart_required` that told the caller to select and restart into a VM that cannot exist, keeping the Windows 409 for a valid name naming another VM (parity item 130); the daemon route methods likewise follow the Linux contract (shared `lsm/daemon_route_methods.hpp`): the path-only read routes (health, system, system storage, setup plan, guest permissions, the VM list/status/log/cmdline, the app install status, the update status, USB devices, the SMBIOS models/generate/show/esp-show answers, disk inspect and stream status) read with any method, and the settings routes and share write on POST and answer their read answer for every other method, instead of requiring GET and answering a 404 unknown route for the same request with another method, keeping each OS's own handlers, answers and status codes and the method-specific routes (including the runtime command GET requirement, item 114) (parity item 131). The compositor test-window answers likewise follow the Linux contract: `POST /api/compositor/test-window` answers `{"ok":true}` once the synthetic rootless window is created and a create/present failure is a 409 `{"ok":false,"error":...}` carrying why, instead of ignoring the create result and answering a failed present with 200 `{"ok":false}` and no error (parity item 132); the setup progress and window list route methods likewise follow the Linux contract (shared `lsm/daemon_route_methods.hpp`): `/api/setup/progress`, its `/api/provision/status` alias, `/api/windows` and its `/api/stream/windows` alias match on the path alone and read with any method, like the item 131 read routes, instead of requiring GET and answering a 404 unknown route for the same request with another method, keeping each OS's own handlers, answers and status codes (parity item 133); the daemon key=value bodies likewise follow the Linux contract (shared `lsm/daemon_kv.hpp`): read literally (first '=', no trimming of line, key or value, last value wins, one trailing carriage return dropped except on the SMBIOS apply and disk import/resize routes, which keep it), instead of trimming every line, key and value so "action = start" was accepted on Windows and refused on Linux (parity item 134); the license-accepted reading likewise follows the Linux contract (shared `lsm/vm_install_answers.hpp`): both spellings count on `POST /api/vm/install` (Tahoe and GoldenGate) and `POST /api/setup/begin` -- the Manager's JSON `"license_accepted":true` and the key=value `license_accepted=true` a script posts, as a substring match -- instead of vm/install reading only the JSON spelling so the same install body was refused for an unaccepted license on Windows, keeping each OS's own install and setup mechanics, error answers and status codes (parity item 135); the stream input-test action reading likewise follows the Linux contract (shared `lsm/daemon_misc_answers.hpp`): the first "\"action\":\"" in the body, up to the next quote, with no whitespace tolerated around the colon and no escape decoding, instead of the general JSON string reader (item 106) tolerating the spacing a script's spaced JSON carries and decoding escapes, so the same body ran the action on Windows and was refused as unknown on Linux, keeping the item 106 reader for the text field and each OS's own input mechanics, answers and status codes (parity item 136); the SMBIOS esp-apply target selection likewise follows the Linux contract (shared `lsm/smbios_apply_answers.hpp`): a present `vm=` wins over `path=` (an empty `vm=` is the 400) and a present-but-empty `path=` is the literal empty image, instead of reading both by non-empty value and letting `path=` win so the same body changed a different image, keeping the item 105 non-ESP apply vm= targeting (parity item 137); the disk import target selection likewise follows the Linux contract (shared `lsm/disk_answers.hpp`): a present `dest=`/`name=` is the destination folder / imported name, present-but-empty included, and only an absent key takes the default (the served VM's imported folder / "imported"), instead of reading both by non-empty value so an empty `dest=` or `name=` silently imported into the served VM (parity item 138); the VM action gate (`POST /api/vm/action`) likewise follows the Linux contract (shared `lsm/vm_power_answers.hpp`): the VM name, then the action, and never the VM folder's existence, so stop on a VM that is not there is the 200 already_stopped, start/restart/desktop fail in the runtime as 409, and an unknown action is the 400, instead of a 404 "VM not found" for all three (parity item 139); the apps shortcut/remove body likewise follows the Linux contract (shared `lsm/apps_shortcut_remove_answers.hpp`): the body is the app id literally, matched exactly against the VM's library, so a body carrying a trailing newline or spaces names no registered app and the shortcut answers the 404 not-registered refusal, instead of trimming the shortcut body (but not the remove/launch bodies, which both daemons read literally) so the same body created the shortcut on Windows and was refused on Linux, keeping the Windows 409 refusal for a shortcut naming another VM (parity item 140); the USB attach/detach body likewise follows the Linux contract (shared `lsm/usb_daemon_answers.hpp`): trailing space/tab/CR/LF drop but only leading space/tab, so a body starting with a newline names no device and answers the 404 not-found refusal, instead of trimming leading CR/LF too so the same body attached or detached on Windows (parity item 141); the USB devices route dispatch likewise follows the Linux contract (shared `lsm/usb_daemon_answers.hpp`): `/api/usb/devices` reads the device list with any method and only `POST /api/usb/attach|detach` take the selector handling, instead of gating the list on GET so another method on `/api/usb/devices` fell through to detach -- POST with an empty body answered the 404 not-found refusal and PUT with a selected device key detached and forgot that selection (parity item 142); the VM settings integer values likewise follow the Linux contract (shared `lsm/daemon_kv.hpp`): `cpus`/`memory_mib`/`hdd_gib` in `POST /api/vm/settings` are read whole with no trimming, so a trailing space is the 400 integer refusal and an overflowing value fails instead of saturating into the range error, instead of trimming the value first so the same body was accepted on Windows (parity item 144), 🔬 |
| Manager GUI | ✅ Qt6 | ✅ WebView2 (`LsmManager.exe`); initial window size follows `WSM_MANAGER_WIDTH`/`WSM_MANAGER_HEIGHT` with the Linux `LSM_MANAGER_WIDTH`/`LSM_MANAGER_HEIGHT` spellings as aliases (below the Linux 420/480 minimums or invalid keeps the 1280x820 default, parity item 70), 🔬 |
| App launcher / shortcuts | ✅ `.desktop` | ✅ `lsmlaunch.exe` + shell integration; `POST /api/apps/shortcut` creates the Start-menu + Desktop VM-scoped `App (VM).lnk` for a registered app of the current VM, launching via `lsmlaunch --vm` (install/CLI shortcuts scoped the same way; CI-verified against a fake registered app incl. legacy-shortcut cleanup; other VM 409, clicking while another VM is served 409s `restart_required`); `lsm import`/`lsm open` register an app and create no shortcut, answering the Linux `Imported:` / `No shortcut created` lines instead of silently or announcedly adding a Start Menu shortcut (parity item 155); the Manager app-install job likewise records the app and its icon only, under the stage `Adding to library`, instead of also writing Start menu and Desktop shortcuts for every installed or scan-seeded built-in app (parity item 156); `lsm app-shortcut <bundle-id>` does the same from the resolved VM's library and `lsm desktop-shortcut` creates/updates the Manager `WSM.lnk` on the Desktop (installer name/icon/comment; a foreign `WSM.lnk` is never overwritten, `WSM (2).lnk` numbering like Linux; CI-verified from the installed payload); `lsm register-shell` registers the `lsmlaunch.exe --install` sibling of the running executable like the daemon, instead of a build-tree `lsm.exe` under the data root that an installed PC does not have (parity item 57); the per-bundle-id icon cache under `runtime\apps\icons` is shared across VMs, so removing an app (or deleting a VM) only deletes the cached `.ico`/`.png` when no remaining VM lists that bundle (parity item 58), 🔬 |
| Setup import / storage | ✅ import + storage validate | ✅ `POST /api/setup/storage/validate`, `/api/setup/import/inspect`, `/api/setup/import` (VM-folder copy and disk-image copy-convert, progress via `/api/setup/progress`); the import job is persisted to `runtime\config\install-job.state` (the Linux daemon's file/format) and restored across daemon restarts — a job running when the daemon stopped comes back failed + resumable ("Import interrupted"), a ready/failed job stays visible until the next job; csr/boot-args chosen for the import are applied to the imported VM's OpenCore inside the import job (temporary values restored after the first boot ends; a default `sip` choice does not touch the ESP); every import route (daemon job, `POST /api/disk/import` with `imported_state_recorded`, `lsm vm import`, `lsm disk import`) records the imported origin per-VM (`fresh-install-<vm>.state`) and the per-VM settings JSON reports it (`import.origin`/`phase`, legacy unscoped state for the current VM only) instead of a hardcoded `unknown`, so the Manager session note shows the imported-disk guidance as on Linux (parity item 79); the storage change gate (`POST /api/setup/storage`) likewise follows the Linux contract (shared `lsm/setup_storage_answers.hpp`): the path comes first -- the picker opens when no path is given and a cancel answers cancelled -- and only then does the gate refuse, naming setup, the import or macOS in that order, instead of one combined busy check before the picker answering every refusal with the setup wording, keeping the Windows setup lock folded into the setup input and each OS's own picker and switch mechanics (parity item 153), imported VM boot 🔬 |
| SMBIOS identity | ✅ models/generate/apply | ✅ `/api/smbios/*` endpoints over the ported `smbios.cpp` (Manager model picker + generate + esp-apply with backup). The apply request likewise follows the Linux contract: `POST /api/smbios/apply` / `/api/smbios/esp-apply` read the key=value body by presence, so an empty override clears the generated field and an empty or unknown `model=` is a 400 instead of being skipped or answered with the apply-failure 409 (parity item 105); real ESP apply 🔬 |
| Additional VM install | ✅ catalog + install | ✅ `/api/vm/install/catalog`, `/api/vm/install`, `lsm vm install --os tahoe|goldengate` with the same account/locale options as Linux (csr/boot-args on the Tahoe route); Tahoe and Golden Gate installable, legacy catalog-only (parity item 35); the install gate in front of `POST /api/vm/install` likewise follows the Linux contract (shared `lsm/vm_install_answers.hpp`): for every OS kind alike, setup running, then an import/install running, then an unusable storage location refuse the request in that order and wording, and a planned (legacy) kind is refused only by the shared install check, instead of a legacy-first refusal in Windows wording, one combined Tahoe busy wording, and a Tahoe storage-inspection failure being ignored (parity item 154); real install 🔬 |
| Guest permissions / repair | ✅ TCC state + Recovery repair | ⚠️ `/api/guest/permissions` reports `unknown`/`required:false` (WindowMode uses QMP, not guest TCC); `/api/guest/offline-repair` runs first-boot repair; `POST /api/setup/repair` defaults to the served VM and its `vm.toml` `ssh_port` (not hardcoded 2222, parity item 45), and the unused legacy `/api/provision/deploy-agent` is retired with 410 towards `lsm guest-agent install`; `lsm guest-agent install` copies + registers the agent over SSH (`ssh.exe`/`scp.exe`) when `WSM_GUEST_SSH_TARGET` is set, like Linux (parity item 30; no Screen Recording grant cycle — WindowMode uses QMP, not guest TCC), and stages the ISO otherwise, real repair/install 🔬 |
| VM export/delete/action, disk, agent-ISO | ✅ | ✅ `/api/vm/export|delete|action|agent-iso`, `/api/disk/*` over the ported helpers; deleting a VM (daemon or `lsm vm delete`) also removes its identity state (`guest-ssh-<vm>.conf`, `fresh-install-<vm>.state`, `sip\<vm>.conf`, plus the legacy unscoped files when they name that VM) and the `runtime-ready.json` marker when it names the deleted VM, so a recreated same-name VM cannot inherit the deleted VM's guest account, stale install phase or queued CSR relaxation and an empty root no longer counts as configured (parity item 66); a plain start (served VM via RuntimeHost, other VM via the daemon) first restores a repair-temporary OpenCore picker (ShowPicker=true, Timeout=0, e.g. imported from a Linux root) to its saved/auto-boot value via the shared `opencore_ensure_autoboot`, as on Linux, so the VM does not sit at the picker forever (parity item 67), and a plain `lsm runtime start <vm>` passthrough runs the same guard before reims-ctl, as the Linux CLI does, reporting the restore or the Linux failure line and starting anyway (parity item 84); other-VM desktop raise current-VM only; `lsm vm delete` follows the Linux CLI (`--confirm NAME [--stop]`, unknown arguments refused, type-the-name prompt on a terminal, delegation to the running daemon with `stop_if_running`, offline reims-ctl stop then the same full per-VM state cleanup as the daemon, and the persisted selection moved off a deleted VM) instead of silently ignoring `--stop` and deleting under the daemon (parity item 78), real VM 🔬 |
| VM engine | QEMU/KVM | QEMU/WHPX (`-accel whpx`), 🔬 |
| WindowMode (rootless app windows) | ✅ verified | ⚠️ `window_streamer.cpp` + DirectComposition compositor present, 🔬 live pixels/input. WindowMode is the LSM implementation standard (see Status); Windows carries that implementation over and the installer ships its guest-agent/UI assets. `GET/POST /api/settings/display-mode`, `POST /api/desktop/open`, and `lsm display-mode` now match the Linux contract (CI-toggled against the installed daemon); per-VM settings (`/api/vms`, `/api/vm/select`, `/api/vm/settings`, Linux `lsm-settings.conf` format) now match the Manager contract in CI against fake VM folders — selecting another VM persists `runtime\config\selected-vm` for the next daemon start and answers 409 `restart_required` because the daemon still serves one VM at a time — and that served VM is now pinned in the streamer, the provisioner's restore point and the shared-folder mount, so a selection cannot retarget SSH/QMP mid-run (parity item 52); per-VM `guest_performance` is applied into the guest over the streamer shell session with the same preference set the Linux in-guest agent writes (POST for the current VM, tick + guest-reconnect re-apply, marker dedup; another VM's mode applies when that VM is served), 🔬 real-guest visual change; `cpu_pinning` is the global Linux setting (default on, `runtime\config\cpu-pinning`): QEMU vCPU threads are pinned to their own host cores and emulator/IO threads to the reserved tail cores with the Linux arithmetic, applied on POST and on the daemon tick, 🔬 real thread affinity/FPS; The display-mode endpoint body likewise follows the Linux contract (shared `lsm/display_mode_answers.hpp`): the bare mode only, trailing newline/CR/space dropped, so the per-VM settings form's `display_mode=window` spelling posted to `/api/settings/display-mode` is refused 400 like Linux instead of switching the mode on Windows (parity item 146); the display-scale and display-backend endpoint bodies likewise follow the Linux contract (shared `lsm/display_scale_answers.hpp` / `lsm/display_backend.hpp`): the bare value only, trailing newline/CR/space dropped, so the per-VM settings form's `rootless_scale=1.5` / `rootless_backend=auto` spellings posted to `/api/settings/display-scale` / `/api/settings/display-backend` are refused 400 like Linux instead of setting the scale / being accepted on Windows (parity item 147); the per-VM settings form's `rootless_backend` value is likewise decided exactly (shared `lsm/display_backend.hpp`), so `rootless_backend=auto ` with a trailing space posted to `/api/vm/settings` is refused 400 like Linux instead of being trimmed into acceptance by the endpoint's body reading (parity item 148). IME/scale verification is queued in `docs/WINDOWS-PARITY.md` |
| Desktop mode | ✅ verified | ⚠️ present via compositor, 🔬. The QEMU window is kept (`REIMS_VGPU_WINDOW=1`, parked off-screen in WindowMode) so Desktop mode can unpark it; Dock visibility follows the mode over the streamer shell session (visible on the desktop, autohide with a day-long delay in WindowMode, `~/.lsm-dock-mode` marker the trim respects) instead of the trim's autohide leaving the desktop with no Dock |
| Clipboard sharing | ✅ verified | ⚠️ services code present, 🔬 |
| Fresh macOS install / setup assistant | ✅ verified | ⚠️ `setup_assistant.cpp` + `provisioner.cpp` present; the Linux fresh-install account/locale flow is applied on Windows too (shared `fresh_install_linux.cpp` payload/state, guest `lsm-offline-setup.sh` creates the chosen account, SSH verified as that user, `guest-ssh-<vm>.conf` recorded; password held in memory only until the payload is written, then wiped — a resume re-enters the settings). No account fields keeps the historical fixed `lsm` account. csr/boot-args chosen for setup are applied by the provisioner before the installer boots and temporary values are restored after setup or on failure (a default `sip` choice does not touch the ESP). Stage 1 repairs missing runtime components from another complete WSM root on the PC (sibling root, the recorded storage root, or `WSM_RUNTIME_SOURCE_ROOT`), as on Linux, instead of failing with a reinstall message. The boot-recovery wait wakes a slept Recovery display (pointer + Shift every 30 s while dark), and the guest provisioning scripts are looked up in the installed `share\lsm\guest` payload (Linux candidate order, shared header) instead of only a source checkout's `src\lsm-guest\provision`. The provisioner is re-pointed at the served VM (`set_vm_name(current_vm)`, parity item 48) instead of staying on its constructor's hardcoded `lsm-default`, so setup/resume drive the selected VM and creation prefers its configured `vm.toml` SSH forward. Real fresh install 🔬 |
| Golden Gate / ARM64 guest support | ✅ (hao-embed etc.) | ⚠️ `scripts\goldengate-install.ps1` host plumbing shipped in installer; the bundled Python boot driver's ESP `config.plist` edit is native FAT access with no `mcopy`/mtools needed (parity item 31); daemon `/api/vm/install` accepts Golden Gate like Linux (catalog installable, license + chosen account, offline payload, `goldengate-install.ps1` background job on `/api/setup/progress`, first-boot verification before ready; `WSM_GOLDENGATE_INSTALL_CMD` template override with `LSM_` alias, parity item 35; the Golden Gate inputs resolve `WSM_ROOT`/`WSM_GG_*` primary with `LSM_*` alias in both the daemon capacity check and `goldengate-install.ps1` instead of `LSM_GG_*`/`LSM_ROOT` only, parity item 49; a stale installer kit is rebuilt automatically when `WSM_GG_KIT_UPDATE_CMD` (`LSM_` alias) is set, like Linux, and `WSM_GG_*` values are mirrored onto `LSM_GG_*` for the shared Python boot driver / kit checker children, parity item 71), real assembly 🔬. The guest-side helpers `lsm-electron-launch.sh`, `lsm-vscode-cli-jitless.sh` and `lsm-homebrew-arm64.sh` run inside macOS only, stay `sh` (no host PowerShell equivalent; Electron jitless/`--no-sandbox` flags are applied by the in-guest preparer), and ship in the installer under `share\lsm\guest\` |
| SMBIOS editing | ✅ | ✅ `smbios.cpp` compiled on Windows: generate/validate plus `config.plist` read/apply (with backup). ESP-in-qcow2 access uses the bundled runtime `qemu-img.exe` (`runtime\reims-ctl\qemu\current\bin`, PATH fallback) plus native FAT access (`lsm/fat_esp.hpp`, parity item 28) — no `mcopy`/mtools needed, 🔬 |
| Disk-image / VM import-export | ✅ | ⚠️ `disk_import.cpp` compiled on Windows: inspect/import/resize, conversion via the bundled runtime `qemu-img.exe` (`runtime\reims-ctl\qemu\current\bin`, PATH fallback; no QEMU install needed). Gzip-compressed images are decompressed natively (`lsm/gzip_inflate.hpp`: multi-member, CRC/ISIZE verified, sparse output) — Windows ships no `gzip.exe` and none is needed on `PATH` (Linux keeps using the system gzip). `vm_import.cpp` (VM folder import/export/delete) compiled on Windows with `lsm vm inspect|import|export|delete`: disk copied as-is (sparse-aware), runtime assets carried from the source root by linking directory trees (junctions, the Windows counterpart of the Linux symlink carry; no privilege needed, parity item 36) and copying files, merge-copying when the destination already holds files, running-VM detection via `qemu.pid`/disk lock instead of a `/proc` scan. The daemon serves the Linux VM import/export/delete HTTP contract (`POST /api/setup/import` + `/api/vm/import` aliases, inspect, `GET /api/vm/export-info`, `POST /api/vm/export`, `GET /api/vm/export/progress`, delete-info/delete) with the same JSON, status codes and error text (shared `lsm/vm_import_export_contract.hpp`, parity item 32; CI round-trips export → re-import → delete on fake VM folders). The CLI option scan likewise follows the Linux contract (shared `lsm/cli_opt_scan.hpp`): `smbios` options scan from argv[3], `disk import` / `vm import` options and flags from argv[4] and `disk resize` / `smbios esp-restore` flags from argv[5], after each command's positional arguments, so a positional spelled like a flag (an image named `--dest`, a resize image named `--allow-shrink`, an esp-restore backup named `--allow-running-replace`) is never read as that option or flag, instead of scanning from argv[2] for every command so the same command line imported into the folder after the image name or allowed the shrink / running-VM ESP replace on Windows (parity item 145), 🔬 |
| Shared folders | ✅ | ⚠️ The Windows daemon serves the per-VM shared-folder configuration (`lsm share list\|add\|remove`, same config file/format as Linux) over WebDAV under the VM's own token at `~/Linux/<name>` in the guest (mount name retained for guest LaunchAgent compatibility; the Windows home is `~/Linux/home`, the drives stay at `~/Windows`), with the same `/api/vm/shared-folders` endpoints and JSON as Linux (shared helper in `shared_folders_linux.cpp`; Linux text byte-identical) and a daemon tick that refreshes the mappings and re-applies the guest mount with Linux's retry backoff. The WebDAV port resolves like Linux (`WSM_WEBDAV_PORT`, `LSM_WEBDAV_PORT` alias, default 17422; parity item 41) instead of being hardcoded, so an isolated instance can move it. Limits: the daemon serves/mounts one VM, so another VM's folders are saved-only via the API/CLI (`running`/`mounted` false; they mount when that VM becomes the daemon's VM), read-only shares refuse writes, and turning Windows drives off in Settings also stops the shared-folder WebDAV; the `lsm share add|remove` note names the daemon's served VM (read from `GET /api/vms`), not a fresh selection, so it is not backwards after selecting another VM (parity item 72); deleting a VM (daemon or `lsm vm delete`) removes its `shared-folders-<vm>.conf` and `webdav-token-<vm>.txt` and, for the served VM, clears its shares at once, so a recreated same-name VM cannot inherit the deleted VM's host folders or token (parity item 65), 🔬 |
| Guest-agent ISO | ✅ | ⚠️ `lsm agent-iso build\|mount\|unmount\|status` runs Windows-native `scripts/agent-iso.ps1` (PowerShell + IMAPI2FS; same manifest/stale/idempotent-mount semantics as the Linux script; CI builds the ISO from the installed payload and verifies contents + fresh status). The script resolves the VM like the daemon/CLI (`-Vm`, then `WSM_VM_NAME`/`LSM_VM_NAME`, then the persisted `selected-vm`, then `lsm-default`) instead of ignoring the Manager selection, and its share/reims-ctl overrides take the `WSM_AGENT_SHARE`/`WSM_RUNTIME_CTL`/`WSM_REIMS_CTL` spelling primary with the `LSM_*` alias (parity item 50; CI runs the installed script against a fake selected VM, an invalid env name, a fake `WSM_RUNTIME_CTL`, and a lone-copy build via `WSM_AGENT_SHARE`). The `lsm agent-iso` CLI likewise targets the daemon's served VM (read from `GET /api/vms`, explicit `WSM_VM_NAME`/`LSM_VM_NAME` still wins, no daemon answer falls back to the selection), like the daemon endpoint's default, instead of a fresh `selected-vm` resolution, so `guest-agent install`'s ISO staging agrees with its SSH route (parity item 76). The Linux `.sh` under WSL2 remains only as a fallback for installs predating the `.ps1`. `lsm disk import` and `lsm vm import` also build (if stale) and mount it automatically after a successful import, like Linux -- for the resolved VM (disk) or the destination VM (VM folder), not the daemon's served VM -- unless `--no-agent-iso` or the imported disk is a data disk; a mount failure warns with the retry command and the import still exits 0 (parity item 81). Joliet carries no Unix execute bit, so `install.command` double-click in the guest is 🔬 (SSH route unaffected); mount needs `reims-ctl.exe` from the runtime build, 🔬 The installed `scripts\provision-guest.ps1` likewise resolves the VM (`-VmName`, then `WSM_VM_NAME`/`LSM_VM_NAME`, then the persisted `selected-vm`, then `lsm-default`), the guest account (recorded `guest-ssh-<vm>.conf` / fresh-install state, then `lsm` — not the old hardcoded `"user"`), and the SSH port (explicit, then `WSM_SSH_PORT`/`LSM_SSH_PORT`, then the VM's `vm.toml` `ssh_port`, then 2222) like the daemon/CLI; `-DeployAgent` uses the installed `share\lsm\guest-agent` payload and fails loudly on `scp`/`ssh` errors, `create` applies the daemon's registry-isolation decision, and `-Check` prints the resolution without changing anything (parity item 51; CI runs `-Check` from the installed payload against a fake selected VM), real create/deploy 🔬 |
| USB passthrough | ✅ any device kind, remembered selection reconnects on VM start/replug, udev `grant-permission` | ⚠️ `lsm usb list\|attach\|detach <vvvv:pppp\|bus:address>` drives the Windows daemon's `/api/usb/*` endpoints, and the selection is now remembered in `runtime\config\usb-passthrough.txt` (same file/format as Linux): attach persists it (connecting at once when macOS runs, otherwise pending), a daemon tick re-attaches it on VM start/replug and drops the QEMU device on unplug, detach forgets it, and selected-but-absent devices stay listed. Enumeration covers every device kind like Linux (storage, HID, audio, camera, network, printer, Apple, Bluetooth, Wi-Fi, other; hubs, root hubs and USB-C Billboard devices are never offered, and composite devices are classified by interface class with the same kind strings as Linux). A vendor-specific Wi-Fi adapter is recognised from PnP evidence — Net setup class plus the driver-declared wireless NDIS medium (`*PhysicalMediaType` 1/9 or `*MediaType` 16, read-only; parity item 33), the counterpart of Linux's ieee80211 sysfs child; nothing is guessed from device names, and an adapter whose driver declares no medium keeps its descriptor kind. Device name/manufacturer come from the PnP friendly name/description/manufacturer read through SetupAPI without opening the device (parity item 29; generic class descriptions such as "USB Composite Device" are dropped, so those devices still show the kind label), and a remembered selection stores that label like Linux. Identity is the Linux serial form (`vvvv:pppp:s:<serial>`, or `05ac:ecid:<ECID>` for an Apple serial carrying an ECID) read from the PnP instance id (parity item 34; a generated location id is not a serial), assigned only when no same-vendor:product twin makes the assignment a guess -- beside a twin, or with no serial, the device keeps the vendor:product identity (`vvvv:pppp:vp`) and a vp selection beside twins is never auto-attached. Legacy vp selections and Linux-written serial/ECID selections match the same device (an ECID selection matches across DFU/Recovery product ids; in normal mode an Apple device reports its device serial instead, as on Linux); a Linux port (`p:`) selection never matches on Windows. Absent serial/ECID selections stay listed and can be forgotten even without libusb enumeration. A failed attach is recorded per selection and reported as the device `error` in `/api/usb/devices`, so the Manager row and `lsm usb list` show why a selected device is not connected instead of retrying silently; `lsm usb list` also prints the Linux not-running footer and accepts the `<key>` selector its usage now names (parity item 82). The attach/detach answers likewise follow the Linux contract: pending/attached/detached success JSON, 404 with the not-found or ambiguous text, 409 not-plugged-in for an absent remembered selection, and the `bus:address` selector form is accepted, instead of one generic 400 "Device unavailable. Refresh the list and start macOS." (parity item 90). The `lsm usb attach|detach` selector is read with the Linux daemon's trimming (shared `lsm/usb_cli.hpp` via `usb_body_selector`): trailing space/tab/CR/LF drop but only leading space/tab, so a selector starting with a newline names no device instead of being all-whitespace-trimmed and attaching/detaching on Windows (parity item 143). `usb grant-permission` is a Linux udev step: the Manager button stays hidden on Windows (`permission_needed:false`) and the endpoint answers an explicit 409 (attach needs a compatible WinUSB/UsbDk driver instead), 🔬 |
| VM catalog / SIP | ✅ `lsm vm catalog`, `lsm vm sip show\|apply\|restore` | ⚠️ `lsm vm catalog` prints the identical catalog (`vm_install.cpp` is plain C++ and now compiled on Windows; shared text via `lsm/vm_catalog_cli.hpp`) with a note that Tahoe/Golden Gate are installable and legacy releases are catalog-only. `lsm vm sip show\|apply\|restore <name>` match the Linux CLI (same options, output and exit codes): the temporary-CSR state layer was extracted verbatim into shared `setup_options_sip.cpp` (state under `runtime\config\sip\<vm>.conf`, whole-image backup beside `opencore.qcow2`, `--queue` while running applied by `RuntimeHost` before the next start); reading/editing the ESP inside `opencore.qcow2` uses the bundled runtime `qemu-img.exe` (PATH fallback) plus native FAT access (no `mcopy`/mtools, parity item 28). The daemon `/api/vm/sip` endpoint landed as parity queue item 9, 🔬 |
| Guest session (auto-login / keep-awake) | ✅ `lsm guest-session status\|script\|install-script\|enable\|disable\|verify\|remote-status` | ⚠️ same command and status JSON (`guest_session_policy_linux.cpp` is compiled on Windows; only `exe_dir` and the `WSM_*`-first environment names differ, `LSM_*` stays as alias). `install-script`/`enable`/`disable`/`verify` drive the Windows OpenSSH client (`ssh.exe`/`scp.exe`, clear error when the optional feature is missing); the account password is prompted for only inside macOS over the interactive SSH terminal. This is the imported-disk path (`WSM_GUEST_SSH_TARGET`/`WSM_GUEST_SSH_KEY`); a fresh install sets auto-login up itself with the chosen account. The Windows daemon serves `GET /api/guest-session/status` with the same host-only status JSON as Linux (so the Manager auto-login row shows when the policy script is present, with Windows-terminal wording), refuses `POST /api/guest-session/enable|disable` with 409 exactly as Linux does — passwords are never accepted by the API — and serves `POST /api/guest-session/verify` with the same check as Linux (connected guest agent, otherwise non-interactive SSH `verify-session` via the Windows OpenSSH client; `WSM_GUEST_USER`/`WSM_GUEST_SSH_TARGET` naming; the refusal/verify guidance carries the same fresh-install auto-login claim as Linux, parity item 40); the guest SSH port for `guest-agent install`, `guest-session` and daemon status/verify follows the served VM `vm.toml` `ssh_port` when `WSM_SSH_PORT`/`LSM_SSH_PORT` is unset or invalid (explicit valid env still wins, parity item 46) instead of a hardcoded 2222 fallback, 🔬; the Manager runtime-password reconcile/change likewise SSHes to the daemon's served VM (read from `GET /api/vms`) instead of re-resolving the persisted `selected-vm`, so selecting another VM for the next start cannot retarget the password session's guest account/`ssh_port` mid-run (parity item 56); the saved guest password itself is likewise per-VM (`runtime\\config\\guest\\password-<vm>` / `password-<vm>.pending`, so changing the served VM's password cannot overwrite another VM's saved password or reconcile its interrupted change against the wrong guest; the legacy shared `guest\\password` is claimed once by the first VM and never inherited by a later one, parity item 62); the `guest-session` CLI and the SSH route of `guest-agent install` likewise take their SSH port and best-effort QMP hostfwd target from the daemon's served VM (read from `GET /api/vms`, explicit `WSM_VM_NAME`/`LSM_VM_NAME` still wins, no daemon answer falls back to the selection) instead of a fresh `selected-vm` resolution, parity item 73) |
| Guest-agent BTM profile | ✅ `lsm guest-agent btm-profile` | ⚠️ same command, byte-identical profile text shared via `lsm/btm_profile.hpp`; the path in the wrote / already-exists / cannot-write lines is quoted as Linux streams the `std::filesystem` path (`Wrote "com.lsm.btm-notifications.mobileconfig"`, `"` and `\` escaped) instead of printed bare (parity item 149); manual install in macOS, never staged automatically, 🔬 |
| App sync / icons | ✅ verified | ⚠️ `lsm apps-sync` discovers guest apps over SSH with the same enumeration, icon archive and registry format (`guest_app_sync_linux.cpp` is compiled on Windows; `ssh.exe`/`scp.exe` from the Windows OpenSSH client, `tar.exe` for the icon archive, clear error when OpenSSH is missing). No shortcuts are created. Per-VM app libraries use the Linux layout (`runtime\config\apps\<vm>.json`); the legacy single `apps.json` is migrated once to the VM current at first start and never inherited by another VM. The WindowMode recent-apps list is likewise per-VM (`runtime\\config\\recent-apps-<vm>.txt` for the pinned served VM, so prewarm only warms that VM's recent apps; the legacy shared `recent-apps.txt` is copied once to the VM served at first start and recorded as that VM's, parity item 59). The legacy shared hidden-apps list is likewise claimed once by the VM served at first start (`runtime\\config\\.hidden-apps-legacy-owner`, or by the recorded legacy app-library owner), so a VM served later no longer copies it and inherits another VM's removed apps (parity item 69). The post-setup cleanup one-shot and the Settings compact request are likewise per-VM (`runtime\\config\\setup-cleaned-<vm>` / `compact-pending-<vm>` for the pinned served VM, so a VM provisioned after another VM's cleanup still gets its own and a compact asked for one VM cannot shut down another; each legacy shared marker is claimed once by the VM served at first start, parity item 60). The shared `runtime-ready.json` marker is likewise proof for the VM it names only (`runtime_ready_for_vm`), so provisioning `lsm-default` after another VM finished still runs its install I/O profile, free-space preflight and welcome restart, first-boot repair finishes the VM it repaired, and finishing a later VM records that VM in the marker (parity item 61); the remaining served-VM gates (warm boot, idle pause, app scan, streamer watch loop, RuntimeHost disk profile, provisioner snapshot) likewise ask `runtime_ready_for_vm` for the served VM instead of the global at-least-one-VM answer, so another VM's finished setup cannot warm-boot, idle-pause, app-scan, SSH into or switch to virtio a still-installing served VM, nor report it ready (parity item 64). The daemon's current VM is captured at startup from `WSM_VM_NAME`/`LSM_VM_NAME`, else the persisted `selected-vm`, else `lsm-default`. The default QMP target follows that same resolved VM (`WSM_QMP_SOCKET` override, `LSM_QMP_SOCKET` alias; parity item 42) instead of a hardcoded `lsm-default`, so the CLI `qmp` commands, WindowMode input/capture and USB attach drive the served VM after a selection switch + daemon restart. `lsm qmp-type <text>` likewise follows the Linux contract: every argument is joined with single spaces and typed exactly as given (no Ctrl+C prefix, no appended newline), usage exits 2 without text, and a typing failure exits 1 instead of claiming success (parity item 85). The app-install job answers likewise follow the Linux contract: `POST /api/apps/install` / `/api/apps/add-builtin` answer `{"ok":true,"job":N,"vm_name":"<vm>"}` (400 `path is required` for an empty body) and `GET /api/apps/install/status` reports its `vm_name`, so the Manager keeps the served VM's install job out of another selected VM's library instead of showing its progress/completion there (parity item 86). `POST /api/apps/import` likewise starts that same install job (job + `vm_name` answer, progress on the status endpoint, 400 `invalid VM name` before 400 `path is required`) instead of synchronously registering the bundle host-side with an `id`/`name` answer and never installing it into macOS (parity item 91). The WindowMode window list likewise follows the Linux contract: `GET /api/windows` and its `/api/stream/windows` alias answer the same window-summary array (`window_id`/`title`/geometry/focus/`frames_presented`/scale fields, titles escaped), empty outside window mode, while the rootless windows are hidden, or while the guest bridge is not connected for the named VM, instead of a smaller `id`/`frames` shape with unescaped titles that reported the served VM's windows for whichever VM was selected and in desktop mode too, and streamer debug JSON on the alias (parity item 92). The WindowMode stream status likewise follows the Linux contract: `GET /api/stream/status` answers `guest_connected`/`compositor_running`/`display_mode`/`rootless_visible`, the rootless backend/scale fields, `agent_version`, presented totals/fps, the guest-bridge and guest-agent counters, `physical_input` and `monitors` (Windows streamer `watching`/`launching`/`windows`/`frames`/`transport` fields after the Linux fields) instead of only the streamer shape (parity item 93). The VM status answer likewise follows the Linux contract: `GET /api/vm/status?name=<vm>` answers that VM's own `state`/`vm_name`/`current`/`installed`/`pid`/`vcpus`/`ram_mb`/`platform` (invalid name a 400, another VM's served-VM counters zeroed; Windows `legacy_state`/`headless`/`reims_vgpu`/`compositor_gpu`/`audio_device` diagnostics after the Linux fields for the served VM) instead of ignoring the name and reporting the served VM's state and memory for whichever VM was selected (parity item 94). The VM list/settings run state likewise follows the Linux contract: `GET /api/vms` and `GET /api/vm/settings` report a running WindowMode VM as `running_headless` (settings also `headless:true`) instead of always `running` with `headless:false`, so the Manager no longer shows it as "Running with desktop window" when the daemon hides the runtime windows (parity item 95). The setup progress answers likewise follow the Linux contract: `GET /api/setup/progress` reports fresh and import jobs with `stage_percent`/`indeterminate`, `vm_exists` (any VM with a disk) beside `job_vm_exists`, and `csr_pending_restore` (fresh also `origin`/`phase`/`reims_ctl`/`vm_dir`; import also `job_vm_name`/`runtime_vm_name`; Windows import `ready`/`failed`/`source_kind` after the Linux fields) instead of omitting them and reporting `vm_exists` as the job VM only, so the Manager's "Temporary SIP relaxation is active" notice can show on Windows (parity item 96). `GET /api/provision/status` likewise answers that same setup-progress JSON as the Linux alias (Windows legacy provision fields `legacy_running`/`legacy_stage`/`legacy_percent`/`exit_code`/`reims_ctl_ready`/`qemu_ready`/`logs` after the Linux fields) instead of only the legacy provision state, so the Manager status pill shows the installing stage during a fresh install/import (parity item 97). The desktop-open answers likewise follow the Linux contract: `POST /api/desktop/open` and the current-VM `desktop` action both answer `{"ok":true,"display_mode":"desktop","action":"started"|"already_open"}` (`already_open` with `raised`; Windows unparks the runtime window instead of Linux's headless `needs_restart`), and a start failure names the VM, instead of the vm/action answer omitting `display_mode` and both failure errors omitting the VM name (parity item 98). An unmatched daemon route likewise follows the Linux contract: an unknown path, or a known path with the wrong method, is a 404 `{"ok":false,"error":"unknown route: <method> <path>"}` naming the miss instead of a bare `{"error":"not_found"}` with no `ok` field (parity item 99). The daemon on/off toggles likewise follow the Linux contract: `POST /api/settings/auto-start`, `/api/settings/idle-shutdown` and `/api/update/auto` read a body containing "on" as on and anything else as off, answered `{"ok":true}` (GETs `{"enabled":...}`), instead of demanding exactly "on"/"off" with a bare 400 `{"ok":false}` -- so a script posting "on\n" works as on Linux -- and a failed auto-start apply keeps its 500 but now carries the error (parity item 100). The ui-scale answers likewise follow the Linux contract: `GET /api/settings/ui-scale` answers `{"setting":...,"scale":N}` with the setting escaped (Windows real scale and `windows` DPI field after the Linux fields) and `POST` reads an empty body as `auto` and a script's `auto\n` as the Manager's `auto`, answered `{"ok":true}`, instead of a bare 400 `{"ok":false}` -- the last one in the Windows daemon -- while `125\n` slipped through; a percent outside 50-300 stays a 400, now carrying the error (parity item 101). The daemon error answers likewise follow the Linux contract: `GET /api/apps/icon` naming an invalid VM is a 400 `{"ok":false,"error":"invalid VM name"}` like every other per-VM apps route instead of an empty 404 like a missing icon, and a cancelled picker (`POST /api/dialog/pick-app`, or `POST /api/setup/storage` with no path) answers `{"ok":false,"cancelled":true,"error":"..."}` naming the cancel / missing-picker remedy (Windows native-dialog wording, no zenity/kdialog) instead of a bare `{"ok":false,"cancelled":true}` (parity item 102). The app-launch answer likewise follows the Linux contract: `POST /api/apps/launch` answers `{"ok":true,"vm_name":"<vm>"}` (Windows `dispatched`/`ms`/`runtime_state` fields after the Linux fields) with the queued-launch starting hint the Manager toasts while macOS boots, and an unregistered app is a 409 naming the VM and the Refresh-apps remedy instead of 404 `App not found` (parity item 87). The daemon diagnostic answers likewise follow the Linux contract: `GET /api/health` reports the real build version and `platform:"windows"` (not hardcoded `0.1.0`), and `GET /api/vm/log` / `GET /api/vm/cmdline` answer plain text (last 200 QEMU log lines / raw command line) instead of JSON wrappers (parity item 88). The VM power answers likewise follow the Linux contract: `POST /api/vm/start|sleep|stop` answer `{"ok":true}` (Windows `state`/`ms` diagnostics after it) and failures are 409 `{"ok":false,"error":...}` instead of 500 -- and a failed sleep is no longer 200 `{"ok":false}` with the pause error discarded (parity item 89). The diagnostics export and `/api/vm/status` `vcpus`/`ram_mb` likewise describe the served VM (shared `lsm/diagnostic_output.hpp`; the export previously read a hardcoded `wsm-default` folder that no install creates, so its `vm.toml`/runtime-log sections were always "(missing)"; report title/filename are WSM-branded, parity item 43). The provision status alias follows the Linux setup-progress answer (parity item 97; its `vm_exists` is the any-VM-with-a-disk rule), `/api/system/storage`, `/api/setup/telemetry` and `/api/template/save` use the served VM's disk/NVRAM, and the unused `/api/provision/delete` (which force-killed every QEMU process and deleted hardcoded `lsm-default`) is retired with 410 in favour of `/api/vm/delete` (parity item 44). The SSH route may come from `WSM_GUEST_SSH_TARGET`/`WSM_GUEST_SSH_KEY` (`LSM_*` aliases accepted) for imported disks — a fresh install records `guest-ssh-<vm>.conf` with the chosen account, and that per-VM config file is honoured first, backfilled from `fresh-install-<vm>.state` when an older finish never wrote it, as on Linux (parity item 68). The Windows daemon serves `POST /api/apps/sync-guest`, `GET /api/apps/status`, `GET /api/apps` and `POST /api/apps/remove` per-VM (`?vm=`) with the same JSON as Linux (shared helpers in `guest_app_sync_linux.cpp`), so Manager Refresh apps works for the selected VM; it reads no request body (no password path). The `lsm apps-sync` CLI likewise targets the daemon's served VM (read from `GET /api/vms`, explicit `WSM_VM_NAME`/`LSM_VM_NAME` still wins, no daemon answer falls back to the selection) for both its SSH route and the per-VM library it writes, instead of a fresh `selected-vm` resolution, so selecting another VM cannot file the served guest's apps under the selected VM (parity item 74). The `lsm apps` / `app-shortcut` / `import` / `open` / `relink-shortcuts` CLI commands likewise target that same served VM's library (same rule: explicit `WSM_VM_NAME`/`LSM_VM_NAME` wins, no daemon answer falls back to the selection), and their shortcuts embed that VM, instead of opening the selected-but-not-served VM's library (parity item 75). The `lsm launch` CLI likewise targets that same VM (explicit `WSM_VM_NAME`/`LSM_VM_NAME` wins, then the served VM, then the selection) and sends `?vm=<target>` like Linux, instead of ignoring the named VM and launching the served VM's copy of the app (parity item 83). Launch/install/shortcut for a non-current VM answer 409 `restart_required` (the streamer/launcher serve one VM at a time); shortcuts are VM-scoped (`App (VM).lnk`, `lsmlaunch --vm`), 🔬 |
| Updater | ✅ | ⚠️ `updater.cpp` reads this repo's (`Long0823-1/WSM-LSM-merge`) releases and installs exactly the `WSM-Setup-<version>-x64.exe` asset with size/SHA-256 checks and a silent `/UPGRADE=1` run (repo path/asset name/JSON parsing pinned by both-OS `lsm_updater_release_tests`); no winget package exists, so `winget` stays `false` in the state JSON. The update status answer likewise follows the Linux contract: `GET /api/update/status` answers `platform:"windows"` before `error` and `error` before `checked_at`, with the Linux escaping, instead of omitting `platform`, swapping `error`/`checked_at` and dropping control characters (parity item 104). Real update install 🔬 (needs the first published release) |
| Installer | ✅ one-line `install.sh` | ⚠️ Inno Setup installer + first-run environment setup (dependencies, WHPX, optional WSL2 off by default, QEMU/reims-vgpu runtime build); CI silent install/uninstall verified, full setup 🔬, no release published yet. Authenticode code-signing wiring ✅ (parity item 37: payload exes + uninstaller + installer signed/verified when a certificate is configured, unsigned builds warn, bogus certificates fail; CI uses a self-signed certificate, not a release certificate), real-certificate signing + SmartScreen 🔬 (see Installer) |

Parity work remaining, in rough order: the rest of the Linux-era CLI
and daemon features, and real-hardware
verification of the installer first-run setup and of a real fresh
install with a chosen account/locale — each verified on real
Windows hardware before it is claimed.

## Naming

On Windows the product is **WSM** (Windows Subsystem for macOS); new
user-facing text says WSM. Retained for compatibility with existing
installs and the shared Linux code, and not shown as branding: the
`lsm.exe`/`lsmd.exe`/`LsmManager.exe`/`lsmlaunch.exe` binary names, the
`LSM_*` environment variables (`WSM_ROOT`/`WSM_VM_NAME`/
`WSM_MANAGER_PORT` are accepted first on Windows), the
`%LOCALAPPDATA%\LSM` storage folder, the `LSM_WEBVIEW2_DIR` CMake
option, and internal `lsm::` namespaces / `src/lsm-*` paths.
