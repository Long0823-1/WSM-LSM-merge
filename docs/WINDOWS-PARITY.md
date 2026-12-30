# WSM Windows parity inventory (LSM feature porting queue)

This is the full inventory of LSM (Linux) features against the WSM
(Windows) port, and the queue for porting them **one at a time,
autonomously**: pick the next item, implement it, verify it, merge
it, update this inventory, repeat. `docs/WINDOWS.md` stays the
user-facing status/policy document; this file is the working queue
behind its parity table.

## Rules for every item

- **WindowMode standard:** displaying macOS apps as individual
  windows — WindowMode (rootless) — follows the LSM implementation
  standard (macOSのアプリをウィンドウで表示する機能 = WindowMode
  （rootless）はLSM実装基準). Windows carries that implementation
  over; it does not redefine WindowMode behavior, endpoints, or
  settings semantics.
- **Windows-native first:** host-side processing that Linux does in
  `sh`/`bash` is replaced with PowerShell (`.ps1`) or batch (`.bat`)
  on Windows wherever possible. WSL2 is not a default dependency of
  the installer or of any feature; where WSL2 (or MSYS2) remains, the
  reason is written down in the inventory row and in
  `docs/WINDOWS.md`, and the surface is kept minimal.
- **Guest-side scripts stay `sh`:** anything that runs inside macOS
  (guest agent, session policy, provisioning, `install.command`,
  offline repair, ARM64 preparer) is correct as `sh` and is not
  ported to PowerShell.
- **One item per PR**, in queue order unless a dependency forces a
  swap (note it here). Each PR: implementation + tests/CI coverage
  for the new surface + inventory row updated + `docs/WINDOWS.md`
  parity table updated when user-visible.
- **Verification levels, never blurred:** CI-green means compiles +
  unit/contract tests + the scripted silent-install/endpoint checks
  in CI. Real-hardware verification (booted macOS, Manager GUI,
  WindowMode pixels/input on a physical Windows machine) is recorded
  separately and only claimed when it actually happened.
- Existing installs keep working: compatibility names (`lsm.exe`,
  `LSM_*` env aliases, `%LOCALAPPDATA%\LSM`, `runtime\reims-ctl`
  layout) are not renamed by parity work.

## Status legend

- ✅ present on Windows (CI-verified at least; 🔬 = not yet verified
  on real Windows hardware)
- ⚠️ partial: present but missing pieces named in the row
- ❌ missing on Windows
- 🐧 Linux-only by design (no Windows equivalent needed; reason in row)
- 🍎 guest-side (runs in macOS; `sh` stays)

## WindowMode audit (2026-12-25)

How WindowMode works on Windows today, and where it diverges from
the LSM standard:

- **Acquisition path (取得経路):** `window_streamer.cpp` obtains the
  guest window list over SSH to the guest and pixels/input over QMP;
  `lsm-compositor` (DirectComposition) presents each Mac app as a
  native Windows window. The guest agent + Screen Recording grant
  path is the LSM one. 🔬 live pixels/input on real hardware after
  the Tahoe Recovery boot are not yet verified.
- **`display_mode` endpoint was missing:** the Manager calls
  `GET/POST /api/settings/display-mode` and `POST /api/desktop/open`,
  and Linux has `lsm display-mode`; the Windows daemon had neither,
  so the Manager's Window/Desktop toggle could not work. **Fixed in
  the same change that added this inventory:** daemon endpoint with
  the Linux contract (`window` default, persisted
  `runtime\config\display-mode`, `rootless_visible`/`applies`
  fields), `POST /api/desktop/open` (already-open raise / start /
  409 not-installed), QEMU window unparking in desktop mode and
  re-parking in WindowMode, compositor `set_windows_visible` wired
  to the mode, and `lsm display-mode [window|desktop]` CLI. CI
  toggles the endpoint + CLI against the installed daemon. 🔬 the
  actual desktop window raise / rootless hide on a booted VM.
- **Settings around WindowMode:** per-VM settings
  (`/api/vm/settings`, incl. per-VM `display_mode` and
  `guest_performance` in the Linux `lsm-settings.conf` format) and
  VM list/select (`/api/vms`, `/api/vm/select`) are implemented
  (queue item 2). Selecting another VM persists
  `runtime\config\selected-vm` and answers 409 `restart_required`:
  the Windows daemon still serves one VM at a time
  (provisioner/streamer), so the switch takes effect on
  the next daemon start instead of pretending to switch live.
  `guest_performance` is saved per-VM and applied into the guest
  (item 16); `cpu_pinning` pins QEMU vCPU threads like Linux
  (item 18); x11/wayland `rootless_backend` answers an explicit 409, and
  `display-backend` / `/api/settings/display-backend` answer the
  same way instead of unknown-command/404 (item 77);
  `display-scale` semantics are ported (queue item 11, exact manual
  multiplier, `ui-scale` kept as legacy alias).
- **Diagnostics:** `/api/diagnostics/export`, `/api/stream/status`,
  `/api/stream/windows`, compositor test endpoints and
  `/api/stream/input-test` (item 14) exist on Windows.
  `lsm doctor` reports WHPX/Vulkan.
- **IME / scale:** the QEMU window parking code already skips IME
  windows (`IME`/`MSCTFIME UI` classes); compositor input goes
  through `InputCallbacks` to the streamer. Japanese IME composition
  in rootless windows, per-monitor DPI scale changes while windows
  are open, and mixed-DPI multi-monitor behavior are 🔬 unverified —
  queue item 12 (verification + fixes as found).

## Inventory

### CLI (`lsm`)

| Command | Linux | Windows | Notes / queue |
|---|---|---|---|
| `doctor`, `vm-cmd`, `inspect`, `apps`, `apps-sync`, `import`, `open`, `launch`, `register-shell`, `bench`, `compositor-verify`, `audio-verify`, `qmp-reset-hold` | ✅ | ✅ 🔬 | upstream Windows commands |
| `smbios …`, `disk inspect\|import\|resize`, `vm inspect\|import\|export\|delete`, `vm catalog`, `vm sip show`, `share …`, `usb list\|attach\|detach`, `guest-agent btm-profile`, `guest-session …` | ✅ | ✅/⚠️ 🔬 | ported; limits in `docs/WINDOWS.md` table (shared-folder daemon sync) |
| `agent-iso build\|mount\|unmount\|status` | ✅ sh | ✅ 🔬 | **ported to `scripts/agent-iso.ps1`** (IMAPI2FS, no WSL2); `.sh`+WSL2 is fallback only for pre-native installs. Joliet has no Unix exec bit: `install.command` double-click 🔬, SSH route unaffected; `disk import`/`vm import` mount it automatically like Linux — item 81 |
| `display-mode [window\|desktop]` | ✅ | ✅ 🔬 | added with this inventory (daemon endpoint + CLI) |
| `display-backend [auto\|x11\|wayland]` | ✅ | ✅ 🔬 | auto = DirectComposition; x11/wayland refused 409 like the settings form — item 77 |
| `display-scale` | ✅ | ✅ 🔬 | exact manual multiplier 0.5–3, `ui-scale` percent migrated/kept as legacy alias — item 11 |
| `setup`, `setup-progress` | ✅ | ✅ 🔬 | fresh-install CLI with account/locale options (password prompted, never an argument); no account options keeps the fixed-account setup — item 13; setup-progress human report + failed exit code like Linux — item 80 |
| `vm install` | ✅ | ✅ 🔬 | Tahoe + Golden Gate; account/locale options applied like Linux — items 6, 13, 35 |
| `vm sip apply\|restore` | ✅ | ✅ 🔬 | state layer extracted verbatim to shared `setup_options_sip.cpp`; same options/output/exit codes as Linux, `--queue` applied by `RuntimeHost` before next start; daemon `/api/vm/sip` endpoint landed as item 9 |
| `guest-agent install`, `guest-agent offline-repair` | ✅ | ✅ 🔬 | install copies + registers over SSH when `WSM_GUEST_SSH_TARGET` is set (item 30), else stages the agent ISO; offline-repair runs first-boot repair via daemon — item 7 |
| `app-shortcut`, `desktop-shortcut` | ✅ | ✅ 🔬 | CLI ported (item 23): VM-scoped `App (VM).lnk` from the resolved VM's library; Manager `WSM.lnk` (installer name), foreign file never overwritten |
| `manager`, `daemon` | ✅ | ✅ 🔬 | CLI launchers ported — item 14 |
| `qmp`, `qmp-status`, `qmp-type` | ✅ | ✅ 🔬 | raw QMP CLI (already existed; confirmed item 14); `qmp-type` joins all arguments and types them exactly as given, exit code = typing result — item 85; no text falls through to the generic usage print, exit 2 — item 190 |
| `runtime <args…>` | ✅ | ✅ 🔬 | `lsm runtime` passthrough (reims alias) — item 14 |
| `usb grant-permission` | ✅ | 🐧 | udev rule; Windows needs WinUSB/UsbDk driver, CLI errors explicitly |

### Daemon endpoints (Manager-facing)

Present on Windows: apps (+add-builtin/import/install/status/
sync-guest/icon/launch/remove), compositor test, diagnostics/export,
dialog/pick-app, disk/inspect+import+resize, fs/open, guest-session,
health, provision, reims/* + runtime/* (compat aliases),
settings/auto-start, settings/display-mode, settings/display-scale,
settings/idle-shutdown, vms, vm/select, vm/settings,
settings/resources, settings/ui-scale, setup/begin+plan+progress+
repair+storage+csr/restore (+click/frame/key/telemetry Windows setup
driving), share, stream/dump+input-test+key+latency+status+windows,
system(+storage), update, usb attach/detach/devices,
vm/action+agent-iso+cmdline+compact+delete(+info)+export
(+info/progress)+import(+inspect)+log+shared-folders
(+add/pick/remove)+sip(+restore)+sleep+start+status+stop, windows,
desktop/open (items 8–11, 14).

| Missing endpoint | Manager uses it | Queue |
|---|---|---|
| `/api/usb/grant-permission` | yes | 🐧 (Manager button hidden on Windows: `permission_needed:false`; endpoint answers explicit 409) |

Per-VM app libraries are wired (item 19): `?vm=` names that VM's
library for list/status/icon/sync/remove, like Linux. VM
list/settings cover every VM folder, and select persists the
next-start VM (`selected-vm`, env `WSM_VM_NAME`/`LSM_VM_NAME`
still wins); immediate live switching of the served VM
(provisioner/streamer/launcher) remains unwired, so
launch/install/shortcut for another VM answer an explicit 409.
Shortcuts are VM-scoped (item 20): `App (VM).lnk` via
`lsmlaunch --vm`, so the same app in two VMs never collides and
clicking one while another VM is served 409s explicitly instead
of opening the wrong VM's app.

### Host scripts: `sh` → PowerShell inventory

| Script | Runs where | Windows status |
|---|---|---|
| `packaging/linux/agent-iso.sh` | Linux host | ✅ replaced by `scripts/agent-iso.ps1` on Windows; `.sh` kept for Linux + WSL2 fallback |
| `scripts/build-wsm-runtime.ps1` + upstream `install-ctl.sh` | Windows host | ⚠️ wrapper is PowerShell; upstream reims-vgpu build itself is `sh` under **MSYS2** (not WSL2). Reason kept: forking upstream's QEMU/reims build logic into PowerShell would diverge from upstream; revisit only if upstream ships a native build. MSYS2 is a build toolchain, installed by setup, not a runtime dependency |
| `scripts/wsm-first-run-setup.ps1`, `scripts/build-wsm-installer.ps1`, `scripts/provision-guest.ps1` | Windows host | ✅ PowerShell native |
| `packaging/linux/install*.sh`, `installer.sh`, `build-user.sh`, `preserve-settings.sh` | Linux host | 🐧 Linux install path; Windows equivalent is the Inno Setup installer + first-run setup |
| `packaging/linux/goldengate-*.sh/.py`, `fetch-hao-embed-toolchain.sh` | Linux host | ⚠️ host entry ported as `scripts/goldengate-install.ps1` (item 15); bundled Python boot driver + guest sh remain; real assembly 🔬 |
| `src/lsm-guest/**`, `src/lsm-guest-agent/install-in-guest*.sh`, ISO `install.command` | 🍎 macOS guest | ✅ `sh` stays |
| `scripts/lsm-*.sh` (electron/vscode/homebrew launchers) | 🍎 macOS guest (audited, item 26) | ✅ all three run inside the guest only, so `sh` stays and no host `ps1` equivalent exists; the Windows installer ships them under `share\lsm\guest\` |

WSL2 remaining surface after the agent-iso port: **none required**.
Optional installer task (off by default) for the legacy fallback and
Linux packaging scripts only.

### Other feature areas

| Area | Windows | Queue / notes |
|---|---|---|
| Fresh macOS install / setup assistant | ✅ account/locale flow applied like Linux (item 13) 🔬 | real fresh install 🔬 |
| Golden Gate / ARM64 guest (hao-embed, identity bridge) | ⚠️ PowerShell host plumbing shipped (item 15), boot driver ESP edit native FAT with no mcopy/mtools (item 31), daemon install wired like Linux (item 35); real assembly 🔬 | 35 ✅ 🔬 |
| Shared folders | ⚠️ daemon serving + guest mount sync wired (served VM mounts; other VM config saved-only, item 22) 🔬 | 10 ✅, 22 ✅ |
| Clipboard, audio | ✅ code present 🔬 | verify on hardware (item 12) |
| USB passthrough | ⚠️ any device kind enumerated (hubs/Billboard excluded, Linux kind strings incl. `wifi` from PnP Net-class/NDIS-medium evidence, item 33), PnP device name/manufacturer reported (item 29), serial/ECID remembered identity from the PnP instance id (item 34) 🔬; attach/detach answers follow the Linux contract (404 not-found/ambiguous, 409 not-plugged-in, `bus:address` accepted, item 90) | real-device attach per kind (item 12) |
| Updater | ✅ wired to this repo's releases (item 24) 🔬; installer is the delivery vehicle | verify with first release |
| Installer | ✅ Inno Setup + first-run setup; CI silent install/uninstall; no release yet | real-hardware setup verification pending (`docs/WINDOWS.md`) |
| Code signing | ⚠️ wiring ✅ (items 37-39): `build-wsm-installer.ps1` signs staged payload `.exe`/`.dll` (before the manifest hashes them), the Inno Setup uninstaller (`SignedUninstaller`), and the final installer with Windows SDK `signtool` when a certificate is configured (`-SignCertThumbprint`/`WSM_SIGN_CERT_THUMBPRINT`, or `-SignPfxPath` with the password only in `WSM_SIGN_PFX_PASSWORD`), verifies each signature's signer, and fails loudly on a missing signtool/certificate or failed signature; no certificate = explicit `UNSIGNED BUILD` warning. CI signs with a self-signed CurrentUser certificate (not a release certificate) and asserts signer identity on installer + staged/installed payload + uninstaller, plus the unsigned warning and bogus-thumbprint failure; CI also builds through the PFX route (`WSM_SIGN_PFX_PATH` + `WSM_SIGN_PFX_PASSWORD`, CI-generated password) from a self-signed PFX whose certificate was deleted from the store first, asserts the same signer identity, that the temporarily imported certificate is removed from `CurrentUser\My` after the build, and that a wrong or missing PFX password fails loudly (item 38); CI also proves a pre-existing store copy of the PFX certificate survives the build's cleanup and that an invalid or certificate-less `-SignTimestampUrl` fails before any import (item 39) | real public-release certificate signing + SmartScreen evaluation 🔬 before any public release |

## Queue (one at a time, in order)

1. ✅ Windows-native agent-iso (`agent-iso.ps1`) + display-mode
   endpoint/CLI + WSL2 optional in installer + this inventory.
2. ✅ `/api/vms`, `/api/vm/select`, `/api/vm/settings` (per-VM
   display_mode/guest_performance/resources, Linux
   `lsm-settings.conf` format). Limits kept explicit: select of
   another VM persists `selected-vm` + 409 `restart_required`
   (one-VM daemon; live switching unwired, per-VM app libraries
   landed later as item 19),
   guest_performance delivery landed later as item 16,
   cpu_pinning landed later as item 18, x11/wayland backend explicit
   409, SIP object reports
   queue item 9. CI exercises list/settings/select + daemon restart
   against fake VM folders; real-VM behavior 🔬.
3. ✅ `/api/apps/shortcut` (Start menu + Desktop `.lnk` via
   `lsmlaunch.exe`, current VM only; other VM 409); Linux-only
   Manager actions hidden/disabled on Windows (USB grant button via
   `permission_needed:false` + explicit 409 endpoint, x11/wayland
   backend select disabled when the daemon reports
   DirectComposition; the CPU-pinning select was disabled while it
   reported not-implemented and is enabled since item 18). CI exercises the
   shortcut endpoint against a fake registered app and the USB 409;
   real Desktop/Start-menu appearance 🔬.
4. ✅ `/api/setup/import` (+inspect, `/api/vm/import` aliases),
   `/api/setup/storage/validate` (Windows `inspect_storage_path`:
   NTFS/ReFS, network/removable warnings, writable probe, free space).
   Import runs as a background job reported by `/api/setup/progress`
   (`mode:"import"`): VM-folder copy via `vm_import_copy`, disk-image
   copy-convert via `disk_import` + `reims-ctl create`, agent ISO via
   `agent-iso.ps1`, imported VM selected for next start. Limits:
   csr/boot-args chosen for the import are applied to the imported
   VM's OpenCore (item 25); real imported VM boot 🔬. CI imports a
   fake VM end to end. (Import job
   persistence across daemon restarts landed as item 17.)
5. ✅ `/api/smbios/*` endpoints (models/generate/show/apply/esp-show/
   esp-apply) over the ported `smbios.cpp`, same shapes and
   `confirm=apply` guard as Linux. CI covers models/generate and
   config.plist show/apply with backup; ESP apply against a real
   opencore.qcow2 🔬 (bundled runtime qemu-img since item 27;
   native ESP FAT access since item 28, no mcopy/mtools).
6. ✅ `/api/vm/install` + catalog; `lsm vm install --os tahoe`.
   Catalog lists every OS with honest support; Tahoe and Golden
   Gate are installable on Windows (Golden Gate item 35, legacy
   planned).
   Provisioner VM name parameterised (`begin_additional`), allocated
   SSH port, existing VMs never overwritten, progress via
   `/api/setup/progress`. Account/locale fields are applied like
   Linux (item 13): the chosen account is created offline, SSH is
   verified as that user, and `guest-ssh-<vm>.conf` records it.
   Limit: real additional-VM install 🔬.
   CI checks catalog + refusal paths (no real install). Tahoe
   `required_bytes` is 70 GiB on both OSes (measured install peak:
   19.7 GB installer download + ~40 GB sparse disk growth +
   installer image/margin), not the 128 GiB virtual disk size; the
   old 140 GiB blocked a G83 install with 133.8 GB free.
7. ✅ `/api/guest/permissions` (honest `unknown` + `required:false`:
   Windows WindowMode uses QMP, not guest TCC; Manager banner hidden),
   `/api/guest/offline-repair` (first-boot repair via provisioner,
   progress on `/api/setup/progress`); `lsm guest-agent install`
   stages the agent ISO natively (SSH route landed as item 30),
   `offline-repair` posts to the daemon. Limits: TCC state not read
   on Windows; Recovery TCC grant path not ported; real repair 🔬.
8. ✅ `/api/vm/export|delete` (+info/progress; import landed item 4),
   `/api/disk/inspect|import|resize`, `/api/vm/action`,
   `/api/vm/agent-iso` (native `agent-iso.ps1`). Limits: other-VM
   desktop raise is current-VM only; deleting the current VM selects
   the next VM for restart (`restart_required`); real VM
   export/delete/action 🔬. CI exports/deletes fake VMs.
9. ✅ SIP apply/restore state layer + CLI (PR #25) and daemon
   `/api/vm/sip` GET/POST + `/api/vm/sip/restore` +
   `/api/setup/csr/restore`; VM settings `sip` object is the real
   Linux-shaped status. Queue-while-running and restore-from-backup
   mirror Linux. csr during setup/install/import landed as item
   25; real OpenCore apply 🔬.
10. ✅ Shared-folder daemon serving + guest mount sync;
    `/api/vm/shared-folders*` (served VM mounts, other VM config
    saved-only since item 22; real-hardware 🔬).
11. ✅ `display-scale` semantics: `/api/settings/display-scale` +
    `lsm display-scale`, exact manual multiplier 0.5–3 (below 100%
    allowed, no 25% rounding), persisted `runtime\config\display-scale`
    with `ui-scale` percent migrated/kept as legacy alias; guest
    density reports real frame density. Limit: auto follows the
    primary monitor only (per-window monitor DPI is item 12 🔬).
12. ⚠️ WindowMode audit fixes landed, real-hardware pass still 🔬:
    Windows IME detached from rootless windows (guest macOS IME
    composes; `VK_PROCESSKEY` dropped), `WM_DPICHANGED` adopts the
    new monitor DPI in auto display-scale and re-places windows.
    Still unverified on hardware: IME composition end-to-end,
    mixed-DPI/multi-monitor moves, clipboard/audio, desktop
    raise/park on a booted VM.
13. ✅ Fresh-install flow parity: `lsm setup` (account/locale
    options, password prompted on the terminal, never an argument) +
    `lsm setup-progress [--watch]`; `/api/setup/begin` and
    `/api/vm/install` parse FreshInstallSettings like Linux. The
    chosen account/locale is applied by the shared offline payload
    (`prepare_fresh_install_payload` → guest `lsm-offline-setup.sh`),
    first sign-in is verified over SSH as that user, and the account
    is recorded per-VM (`guest-ssh-<vm>.conf` + fresh-install state,
    no password) for the streamer, apps sync and runtime-password
    change. The password is held in memory only until the payload is
    written, then wiped with the payload; a resume re-enters the
    settings. No account fields keeps the historical fixed `lsm`
    account install. csr/boot-args chosen for setup/install are
    applied by the provisioner (item 25). Real fresh install 🔬.
    G83 fresh-install fixes (2026-12-25): the boot-recovery wait
    now wakes a slept Recovery display (pointer move + Shift
    every 30 s while dark, shared `lsm/recovery_screen_wake.hpp`;
    Linux `wait_verdict`/settle/booting waits got the same wake),
    and the guest scripts (`lsm-stage-installer.sh`,
    `lsm-offline-setup.sh`) are searched with the Linux candidate
    list (shared `lsm/guest_script_lookup.hpp`:
    `LSM_`/`WSM_FRESH_INSTALL_ASSET_DIR`, `share\lsm\guest` then
    compat `share\wsm\guest` beside the exe/root/home, then the
    source-checkout `src\lsm-guest\provision`) instead of only
    `<root>\src\...`, which an installed payload does not have.
    Script file names and the `share\lsm` tree stay as
    compatibility names; the missing-script failures now say WSM.
    Both-OS `lsm_guest_script_lookup_tests` pin the candidate
    order and the wake rule. Resume on G83 🔬.
14. ✅ CLI/daemon leftovers: `lsm manager|daemon|runtime` (reims
    alias), `/api/runtime/*` + `/api/reims/*` compat aliases,
    `/api/stream/input-test` over the Windows compositor callback
    path (text via guest clipboard). `qmp*` already existed.
15. ✅ GoldenGate/ARM64 host plumbing: `scripts/goldengate-install.ps1`
    (PowerShell port of `goldengate-install.sh`: same inputs, progress
    lines, exit 3 on missing inputs, never overwrites an existing
    disk), shipped in the installer beside the bundled Python boot
    driver. Daemon `/api/vm/install` accepts Golden Gate since
    item 35; a real assembly on Windows is 🔬.
16. ✅ `guest_performance` delivery into the guest. Linux sends
    SetGuestPerformance to the in-guest agent over the bridge; the
    Windows daemon does not run that bridge (streamer SSH/QMP
    path), so it applies the same preference set the agent writes
    (`lsm/guest_performance.hpp`, guest-side `sh` over the streamer
    shell session, marker-file dedup so an unchanged mode restarts
    nothing): on settings POST for the current VM, on a 5 s tick
    when the saved mode differs, and forced once when the guest
    (re)appears, with shared-folder-style retry backoff. Another
    VM's mode stays saved-only until that VM is served, like
    Linux. `applies.guest_performance` now reports `immediately`
    (Linux value). Real-guest visual-effect change 🔬.
17. ✅ Import job persistence across daemon restarts (item 4's
    remaining limit). The Windows daemon writes the import job to
    `runtime\config\install-job.state` — the Linux daemon's file
    and key=value format, via the shared header-only
    `lsm/import_job_state.hpp` (Linux daemon unchanged; both-OS
    tests assert the serialized bytes and Linux restore strings
    byte for byte) — on job start, every stage change, failure and
    ready, and restores it at startup: a job running when lsmd
    stopped comes back `failed` + resumable ("Import interrupted",
    source untouched), a ready/failed job stays the
    `/api/setup/progress` record until the next job, with Linux's
    newer-record-wins routing against the provisioner record.
    `resumable` is now reported in the progress JSON like Linux.
    CI imports a fake VM, restarts the daemon and checks the ready
    record survives, then restarts over a running-state record and
    checks the interrupted restore. Real imported VM boot 🔬
    (item 4).
18. ✅ `cpu_pinning` (item 2's remaining limit). Global setting,
    default on, like Linux (`runtime\config\cpu-pinning` on
    Windows): each QEMU vCPU thread (identified by QEMU's
    `CPU <n>/<accel>` thread names) is pinned to its own host core
    and the emulator/reims/IO threads to the reserved tail cores,
    with the Linux arithmetic in shared `lsm/cpu_pinning.hpp`
    (both-OS tests assert the plan, the thread-name parse and the
    persisted `on`/`off` bytes); off restores the process affinity
    mask. Applied on settings POST and re-applied on the 5 s tick
    for threads reims spawns while running; processor-group aware
    for >64-CPU hosts; if no vCPU thread can be identified nothing
    is pinned. `applies.cpu_pinning` now reports `immediately`
    (Linux value) and the Manager select is enabled. CI checks
    the endpoint contract (default on, global across VMs, persisted
    file, Linux 400 string); real QEMU thread affinity/FPS 🔬.

19. ✅ Per-VM app libraries (the app-library half of item 2's
    remaining limit). Windows uses the Linux layout
    `runtime\config\apps\<vm>.json` (+ `<vm>\icons`): the legacy
    single `apps.json` is migrated once to the VM current at first
    start (`.legacy-owner` recorded, other VMs never inherit it),
    `hidden-apps.txt` became `hidden-apps-<vm>.txt`, and the
    daemon/CLI read and write the named VM's library —
    `GET /api/apps`, `/api/apps/status`, `/api/apps/icon`,
    `POST /api/apps/sync-guest` (that VM's SSH route) and
    `/api/apps/remove` honour `?vm=` like Linux; VM delete removes
    that VM's library/icons/hidden list (shortcuts only for apps
    no remaining library lists). Limits: launch/install/shortcut
    for another VM still 409 (streamer/launcher serve the current
    VM; live switching unwired); VM-scoped shortcut naming landed
    as item 20. CI seeds a legacy library + a second VM's
    library and checks migration, isolation, status, remove and
    the 409s; both-OS tests cover the shared status/sync routing.
    Real multi-VM Manager use 🔬.

20. ✅ VM-scoped Windows shortcut naming (item 19's remaining
    limit). Every Windows per-app shortcut — Manager
    `POST /api/apps/shortcut`, app install/import, CLI
    `import`/`open`/`relink-shortcuts` — is now `App (VM).lnk`
    on the Start menu + Desktop, launching through
    `lsmlaunch.exe --vm <vm> <bundle>` with a per-VM taskbar
    identity (`LSM.App.<vm>.<bundle>`), mirroring Linux's per-VM
    `lsm-<vm>-<bundle>.desktop`; the same app in two VMs keeps
    two shortcuts. The legacy no-VM shortcut form is
    byte-identical, so existing shortcuts keep working; clicking
    a per-VM shortcut while another VM is served answers the
    explicit `restart_required` 409 instead of opening the wrong
    VM's app (launch/install/shortcut creation for another VM
    still 409 — live switching is a separate item). Removing an
    app (or deleting its VM) removes that VM's scoped shortcut,
    and the legacy file only when no other VM's library still
    lists the app; `relink-shortcuts` recreates scoped files and
    drops the legacy ones. Shared `lsm/shortcut_naming.hpp` pins
    file name / launcher args / AUMID / arg parsing in both-OS
    tests; CI creates a scoped shortcut against a fake app,
    forges a legacy `.lnk`, and checks both are removed with the
    app while other-VM shortcut creation still 409s. Real
    Desktop/Start-menu appearance 🔬.

21. ✅ Native gzip decompression for disk import (the `gzip.exe`
    dependency in the disk-import row). Windows ships no gzip and
    `tar.exe` only unpacks tar archives, so `.img.gz` import/inspect
    used to fail without gzip on PATH; the Windows branch now uses
    the OS-free `lsm/gzip_inflate.hpp` (RFC 1952/1951: stored, fixed
    and dynamic Huffman blocks, multi-member streams, FEXTRA/FNAME/
    FCOMMENT/FHCRC headers, CRC32+ISIZE verification, trailing
    garbage refused, sparse zero-chunk output and the same prefix
    limit semantics as stopping the gzip child). Linux keeps using
    the system gzip binary, byte-identical. Both-OS
    `lsm_gzip_inflate_tests` pin the decoder against zlib-generated
    fixtures (stored/dynamic/fixed/multi-member/flagged headers,
    limit, corrupt CRC, truncation, trailing garbage), and the
    Windows disk-import test now requires gzip inspect to succeed
    with no gzip.exe present. Real `.img.gz` import on hardware 🔬.

22. ✅ Shared-folder config for another VM (item 10's remaining
    limit). `/api/vm/shared-folders*` with `?name=` naming a
    non-served VM now reads/writes that VM's saved config
    (`shared-folders-<vm>.conf`, same file/format and JSON as
    Linux) instead of answering 409, like its per-VM app library
    (item 19): `running`/`mounted` stay false and the exact Linux
    not-running message is returned, so nothing claims the other
    guest can see the folders, and the Windows daemon's
    running/mounted/on-change callbacks are VM-guarded so another
    VM's folders are never served into the current guest. They
    mount when that VM becomes the daemon's VM (live switching of
    the served VM remains a separate item). Both-OS
    `lsm_shared_folders_tests` pin the saved-only status/message
    bytes and per-VM isolation; Windows CI adds/removes a folder
    for the non-current VM against the real daemon and checks the
    persisted config and the current VM's isolation. Real
    multi-VM Manager use 🔬.

23. ✅ `lsm app-shortcut <bundle-id>` + `lsm desktop-shortcut`
    CLI (the CLI row's remaining ⚠️; the endpoint landed as
    item 3, VM-scoped naming as item 20). `app-shortcut` mirrors
    Linux: the app must be registered in the resolved VM's
    per-VM library (same "app is not registered yet; run 'lsm
    apps-sync' first." error), then the VM-scoped
    `App (VM).lnk` is created on the Start menu + Desktop via
    `lsmlaunch --vm`; apps-sync/launch still create no shortcuts.
    `desktop-shortcut` replaces the Windows stub in
    `create_manager_desktop_shortcut`: `WSM.lnk` on the user's
    Desktop opening `LsmManager.exe` beside `lsm.exe`, with the
    installer's icon (`assets\brand\lsm.ico`), working directory
    and comment text; ours is updated in place, a foreign
    `WSM.lnk` is never overwritten and the Linux numbering
    (`WSM (2).lnk`, …) is used instead, pinned with the comment
    text in shared `lsm/shortcut_naming.hpp` (both-OS tests).
    Windows CI runs both commands from the installed payload
    against the fake registered app, checks the unknown-app
    failure, forges a foreign `WSM.lnk`, and checks the numbered
    Manager shortcut, its target, foreign-file preservation and
    idempotent re-run. Real Desktop appearance 🔬.

24. ✅ Updater release target (the Updater row's remaining ⚠️). The
    Windows updater still read the Linux repo's releases
    (`Long0823-1/Linux-Subsystem-for-macOS`), looked for an
    `LSM-Setup-<version>.exe` asset this repo never produces, and
    offered a `winget upgrade --id mxhm11cr.LSM` path for a package
    that is not this product — so no WSM update could ever be found
    or installed. It now reads `Long0823-1/WSM-LSM-merge` releases
    and installs exactly `WSM-Setup-<version>-x64.exe` (the Inno
    Setup output name), with the existing size/SHA-256 checks and
    silent `/UPGRADE=1` run; the winget path is removed (`winget`
    stays `false` in the state JSON for Manager compatibility, as
    no winget package exists). Repo path, asset name and the
    release-JSON parsing live in shared `lsm/updater_release.hpp`,
    pinned by both-OS `lsm_updater_release_tests` (decoy
    `LSM-Setup` asset, checksum-file asset and foreign-host asset
    all refused; size/digest extraction). The Linux updater still
    reads its own repo, unchanged. Real update install 🔬 (needs
    the first published release; none published by this item).

25. ✅ csr-active-config/boot-args during setup, additional-VM
    install and import (the remaining limit of items 4/9/13). The
    three Windows paths parse/validate with the shared
    `parse_csr_options_json` and answer the Linux validation strings
    with HTTP 400: `/api/setup/begin` (account and fixed-account
    paths) and `/api/vm/install` hand the options to the Windows
    provisioner, which applies them to the new VM's OpenCore after
    runtime creation and before the installer boots, restores
    temporary values after setup (shutdown, restore, restart,
    desktop re-verified) or on setup failure, and keeps permanent
    values by explicit choice — the Linux provisioner's stages and
    failure strings. `/api/setup/import` (VM-folder and disk-image)
    applies them inside the import job after the copy/conversion
    and VM creation, failing the job with the Linux
    "Could not apply the selected OpenCore csr options: …" text
    when the ESP cannot be edited. A daemon tick mirroring Linux's
    `csr_restore_tick` restores temporary values after the first
    boot ends (queued changes apply once stopped). A default "sip"
    choice or no csr fields does not touch the ESP, preserving the
    historical Windows behaviour for existing VMs/installs (same end
    state as Linux's temporary default + restore). Both-OS
    `lsm_csr_setup_tests` pin the parsing, the default/non-default
    decision, the error strings and apply-failure on a fake
    OpenCore; Windows CI probes bogus-profile 400s on all three
    endpoints, non-default csr reaching license/existing-VM
    validation, and a fake-VM oclp import failing at the csr-apply
    stage. Real ESP apply + first-boot restore on hardware 🔬.

26. ✅ `scripts/lsm-*.sh` audit (the Host scripts table's remaining
    ⚠️). All three helpers run inside the macOS guest only:
    `lsm-electron-launch.sh` (PlistBuddy/codesign, jitless +
    VS Code `--no-sandbox` flags — the same flags the in-guest
    preparer already applies via `electron_launch_args`, so host
    app launch needs no equivalent), `lsm-vscode-cli-jitless.sh`
    (guest VS Code CLI as jitless Node) and
    `lsm-homebrew-arm64.sh` (installs/repairs ARM64 Homebrew in
    the guest). No Manager/daemon/CLI code calls them on either
    OS; they are manual in-guest helpers, so they stay `sh` and
    no PowerShell port is made (excluded by design, not pending).
    The one Windows gap was distribution: Linux users take them
    from the repo checkout, but the Windows installer did not
    ship them at all. The installer now stages all three under
    `share\lsm\guest\` with required-payload anchors, CI
    syntax-checks all three, and the contract test pins the
    guest-only markers so a future host-side use reopens the
    audit. Running them in a real guest 🔬 (unchanged from Linux).

27. ✅ Bundled qemu-img resolution (the `qemu-img` on PATH
    dependency in the disk-import / SMBIOS rows, the same shape as
    item 21's gzip.exe). The Windows runtime build places
    `qemu-img.exe` under
    `<root>\runtime\reims-ctl\qemu\current\bin` — the path the
    provisioner, RuntimeHost and `goldengate-install.ps1` already
    use — but disk inspect/import/resize and the SMBIOS ESP paths
    invoked a bare `qemu-img`, so they only worked when the user
    happened to have QEMU on PATH. Shared `lsm/qemu_img.hpp`
    prefers the bundled copy (it matches the QEMU that runs the
    VM) and falls back to the PATH name when the runtime has not
    been built yet; the missing-tool error now names both places
    searched. Linux keeps the bare PATH name byte-identical (its
    qemu-img is a system package). Both-OS `lsm_qemu_img_tests`
    pin the candidate path, the fallback and the messages;
    Windows CI plants a stub `qemu-img.exe` in the runtime layout
    and requires disk inspect to report its distinctive
    virtual-size. `mcopy`/mtools for the ESP edit were removed by
    item 28. Real disk import / ESP apply on hardware 🔬.

28. ✅ Native FAT ESP access (the `mcopy`/mtools PATH dependency
    left by items 5/27, the same shape as item 21's gzip.exe and
    item 27's qemu-img). Reading/writing `EFI/OC/config.plist` in
    the converted OpenCore raw image now uses shared header-only
    `lsm/fat_esp.hpp` on both OSes: FAT12/16/32 BPB parsing,
    directory walk (8.3 + LFN with sequence/checksum validation),
    file read, and file replace with cluster-chain reallocation
    (old clusters reused, extras allocated, surplus freed, every
    maintained FAT copy updated, FAT32 FSInfo free count kept).
    Anything structurally unexpected — implausible BPB, mirrored
    FATs disagreeing, a chain that loops / leaves the data region /
    runs through a free or bad cluster, size larger than its chain,
    insufficient free space — is an explicit error before any byte
    is written, so a refused edit leaves the copy unchanged; the
    existing whole-image backup + re-read verification in
    `smbios.cpp` is unchanged. Linux behaviour change, explicitly:
    the ESP error strings no longer mention mtools (e.g. a missing
    config now reads `could not read EFI/OC/config.plist from ESP:
    EFI/OC/config.plist not found in the ESP: config.plist`), and
    a volume whose mirrored FATs disagree is refused instead of
    edited. Both-OS `lsm_fat_esp_tests` build synthetic FAT12/16/32
    ESPs in-test (LFN config.plist, same-size/grow/shrink/to-zero/
    regrow, FSInfo delta, FAT-mirror equality, insufficient space
    and corrupt-FAT refusal with the image byte-identical).
    The remaining `mcopy` user excluded from this item (the
    GoldenGate boot-install driver) was removed by item 31.
    Real ESP apply on hardware 🔬.

29. ✅ Windows USB device name/manufacturer (the USB row's remaining
    limit: "Device name strings are not read, so the list shows the
    kind label instead of a product name"). The Linux daemon reports
    the sysfs product/manufacturer strings; Windows enumeration must
    not open the device (libusb listing is cache-only and opening
    would need a driver), so the daemon now reads the PnP friendly
    name / device description / manufacturer through SetupAPI
    (`SetupDiGetClassDevsW` over present USB nodes, read-only: no
    open, rebind, or driver change) and matches them to the libusb
    enumeration by vendor:product. The matching/cleanup rules are
    shared header-only `lsm/usb_device_name.hpp`: hardware-id parsing
    (`VID_`/`PID_`/`MI_xx`), the device node wins over composite
    interface nodes (lowest MI_xx otherwise), friendly name over
    class description, generic class descriptions ("USB Composite
    Device", "USB Input Device", …) and placeholder manufacturers
    ("(Standard …)") dropped so the Manager/CLI keep their kind-label
    fallback, a manufacturer already carried by the name is not
    repeated, and two different names under one vendor:product are
    never guessed (empty fields, like the duplicate-attach refusal).
    `/api/usb/devices` now emits the real `name`/`manufacturer`, and
    a remembered selection stores the "manufacturer name" label like
    Linux (kind label only when PnP has nothing better; selections
    stored by earlier builds are unchanged). Both-OS
    `lsm_usb_cli_tests` pin the parsing/choice/cleanup/label rules;
    the contract test pins the SetupAPI wiring. Linux enumeration and
    JSON are unchanged. Real-device names in the Manager/CLI 🔬.

30. ✅ `guest-agent install` SSH route (the CLI row's remaining ⚠️:
    Windows only staged the agent ISO, so an imported disk with
    Remote Login enabled still needed the in-guest double-click,
    while Linux copies the payload over SSH and runs the in-guest
    installer). With `WSM_GUEST_SSH_TARGET` set (`LSM_*` alias
    accepted, `WSM_GUEST_SSH_KEY`/`WSM_SSH_PORT` likewise), the
    Windows CLI now does the Linux route through the Windows OpenSSH
    client (`ssh.exe`/`scp.exe`, clear error when the optional
    feature is missing): best-effort loopback hostfwd, `mkdir` +
    per-file `scp` of the same 16-file payload from the installed
    `share\lsm\guest-agent` (source-checkout alternates probed like
    Linux), then the interactive `ssh -tt` in-guest installer (the
    macOS admin password is prompted for inside the guest only).
    Without an SSH target the native ISO staging remains, now
    naming the SSH route. No Screen Recording grant cycle: Windows
    WindowMode uses QMP, not guest TCC (item 7), so there is no
    temporary csr boot to run. The file list, alternate-location
    set, env preference, and argv shapes are shared header-only
    `lsm/guest_agent_install.hpp`; the Linux CLI adopts the same
    list/argv (behavior unchanged, `LSM_*` still preferred there).
    Both-OS `lsm_guest_agent_install_tests` pin the shared pieces;
    Windows CI stubs `ssh.exe`/`scp.exe` on PATH and asserts the
    mkdir/scp/run sequence against the installed payload. The
    daemon `install_routes` text no longer claims the SSH route is
    unported. Compatibility names kept: `share\lsm\guest-agent`,
    in-guest `~/.local/share/lsm/guest-agent`, `LSM_AGENT` volume,
    guest script names. Real-guest SSH install 🔬.

31. ✅ Native FAT ESP access in the GoldenGate boot driver (the last
    `mcopy`/mtools user, left by item 28). The bundled Python driver
    (`packaging/linux/goldengate-boot-install.py`, shipped in the
    Windows installer and run by `goldengate-install.ps1`) shelled
    out to `mcopy` to strip `amfi_force_policy` from the assembled
    ESP's `EFI/OC/config.plist`; Windows has no system mtools and
    the PowerShell host never checked for it, so the finalize step
    could not complete there, and Linux kept mtools as a documented
    dependency for this one path. The driver now carries a
    pure-Python port of `lsm/fat_esp.hpp` with the same safety
    contract (FAT12/16/32 BPB validation, LFN with sequence/checksum
    validation, mirrored-FAT agreement, chain validation,
    cluster-chain reallocation with every maintained FAT copy
    updated, FAT32 FSInfo free count kept, refused edits leave the
    image byte-identical, re-read verification). The strip's
    behaviour is unchanged (same token removed, same warning +
    continue on an unreadable ESP, same verify-by-re-reading);
    `mtools` is dropped from `install.sh`'s dependency check and
    package lists and from the README requirements. Both-OS
    `tests/test_goldengate_fat_esp.py` builds synthetic FAT12/16/32
    ESPs in-test (no mkfs/mcopy needed) and pins read,
    same-size/grow/shrink/to-zero/regrow, FSInfo delta, mirror
    equality, corrupt/insufficient refusal with the image
    unchanged, the strip end to end, and that the driver never
    shells out to mcopy; CI runs it on Linux and Windows Python.
    Real GoldenGate assembly/finalize on hardware 🔬 (item 15).


32. ✅ VM import/export/delete daemon contract (the
    `docs/WINDOWS.md` disk-image / VM import-export row's remaining
    claim: "The Linux daemon's VM import/export HTTP endpoints are
    not yet wired into the Windows daemon"). Audit result: the
    endpoints themselves landed as items 4 and 8
    (`POST /api/setup/import|inspect` + `/api/vm/import|inspect`
    aliases, `GET /api/vm/export-info`, `POST /api/vm/export`,
    `GET /api/vm/export/progress`, `GET /api/vm/delete-info`,
    `POST /api/vm/delete`) and CI already imported/exported/deleted
    fake VMs through them; the row was stale and the remaining
    contract drift was in the details. Windows now matches Linux
    exactly there: delete answers the Linux decision order, status
    codes and error text (confirm mismatch, importing-this-VM,
    setup-busy, missing VM 404 instead of 409, running VM 409 with
    `needs_stop:true`); import answers the Linux invalid-name and
    no-path errors and resolves display_mode/agent_iso defaults
    from the source VM candidate before the daemon setting, like
    `start_vm_import`. The gate, strings and default resolution
    are shared header-only `lsm/vm_import_export_contract.hpp`;
    Linux code, behaviour and strings are unchanged. Both-OS
    `lsm_vm_import_export_contract_tests` pin the contract;
    Windows CI probes the `/api/vm/import(+inspect)` aliases, the
    error cases, and an export → re-import → delete round trip
    against the installed daemon. Real VM import/export/delete on
    hardware 🔬 (unchanged).

33. ✅ Windows USB Wi-Fi kind (the USB row's remaining
    classification limit: "except Wi-Fi, which Linux recognises from
    sysfs, so a vendor-specific Wi-Fi adapter reads as `other`
    here"). Descriptors cannot distinguish a vendor-specific Wi-Fi
    adapter, so the Windows daemon now uses the evidence its own
    network stack does, read through the same read-only SetupAPI
    pass as item 29: the PnP node is in the Net setup class
    (`SPDRP_CLASS`) and its driver declares a wireless NDIS medium
    in the driver registry key (`*PhysicalMediaType` 1/9, or
    `*MediaType` 16 when no physical medium is declared) — the
    counterpart of Linux's ieee80211 sysfs child. The rules are
    shared header-only `usb_pnp_is_wifi`/`usb_kind_with_pnp_wifi`
    in `lsm/usb_device_name.hpp`: nothing is guessed from device
    names, a Net node declaring a wired medium (physical 14 /
    media 0) or no medium keeps the descriptor kind, conflicting
    definitive evidence under one vendor:product is not guessed,
    and precedence matches Linux `usb_kind()` (Apple, then Wi-Fi —
    a combo Wi-Fi/Bluetooth adapter reads `wifi` — else the
    descriptor kind). `usb_kind_label("wifi")` is now
    "Wi-Fi adapter" (the Manager's existing string), so a
    remembered selection without a PnP name stores that instead of
    "USB device". Both-OS `lsm_usb_cli_tests` pin the evidence
    rules and precedence; the contract test pins the SetupAPI
    wiring. Linux enumeration and JSON are unchanged. A Wi-Fi
    adapter whose driver declares no medium still reads as its
    descriptor kind, and real-device Wi-Fi listing 🔬.

34. ✅ Windows USB serial/ECID identity (the USB row's remaining
    identity limit: "identity is vendor:product only
    (`vvvv:pppp:vp`, no serial/port), so two present devices sharing
    a vendor:product are never auto-attached and an Apple device
    that changes product id across DFU/Recovery/normal modes is a
    different selection"). The device node's PnP instance id
    carries the USB serial as its last segment when the device
    reports one (a generated location id, recognisable by its `&`
    separators, is not a serial), read through the same read-only
    SetupAPI pass as items 29/33. Assignment is by vendor:product,
    so a serial is assigned only when exactly one present device
    carries the pair and the device nodes agree on it
    (`usb_pnp_instance_serial`/`usb_choose_device_serial` in
    `lsm/usb_device_name.hpp`); beside a twin both keep the vp
    identity and nothing is guessed. The minted key is the Linux
    form -- `vvvv:pppp:s:<serial>`, or `05ac:ecid:<ECID>` when an
    Apple serial carries an ECID -- with the serial-meaningfulness
    and ECID rules moved verbatim into shared
    `lsm/usb_selection.hpp` so both daemons judge a serial the same
    way (Linux enumeration/JSON/strings unchanged). Matching
    (`usb_selection_matches_present`) covers exact serial/ECID,
    legacy vp selections, and the same ECID across Apple modes; a
    Linux port (`p:`) key still never matches on Windows. The
    re-attach plan attaches a serial selection beside its twin,
    keeps a vp selection beside twins ambiguous, and never detaches
    a working attach merely because a twin made the serial
    unassignable this tick. `/api/usb/devices` reports the Linux
    `serial` field and lists absent serial/ECID selections (not
    only vp), attach stores the serial key, and detach forgets an
    absent selection even when libusb enumeration is unavailable.
    Both-OS `lsm_usb_cli_tests` pin the instance-id, assignment,
    key-minting, matching and planning rules; Windows CI seeds
    serial/ECID selections and detaches the absent ECID one
    against the installed daemon. Remaining limits: a device with
    no serial, or beside a same-vendor:product twin, still reads
    as the vp identity; an Apple device in normal mode reports its
    device serial, not an ECID, so a DFU/Recovery ECID selection
    does not match it there (the same as Linux); real-device
    serial listing/attach 🔬.

35. ✅ Golden Gate daemon install (item 15's remaining limit:
    "Daemon `/api/vm/install` still refuses Golden Gate"). The
    Windows daemon now runs the Linux Golden Gate route end to
    end: catalog reports Golden Gate installable with the
    effective `required_bytes` (160 GiB generic; 60 GiB with a
    prepared installer image + `LSM_GG_WORK_DIR` offload, mirroring
    `goldengate_required_bytes()`; explicit operator override
    `WSM_GOLDENGATE_REQUIRED_BYTES`, `LSM_` alias), install
    requires license + the user-chosen account/locale (no fixed
    account, like Linux), the offline payload carries the
    password only until assembly ends, and
    `scripts/goldengate-install.ps1` (root `share\lsm` copy wins,
    then the installed payload) runs as a background job on the
    shared import/install progress record (`os_kind=goldengate`,
    persisted in `install-job.state`, restored across restarts
    with the Linux interrupted wording + resume hint).
    `LSM_PROGRESS2` lines map onto the 10 stages; missing inputs
    are the ps1's explicit preflight exit 3 surfaced as a failed
    job with the Linux resume hint, never a silent success.
    Resume (assembled disk + work disk + vm.toml, no
    opencore.qcow2) re-enters at account creation
    (`-ResumeAccount`), like Linux. After assembly,
    `Provisioner::finish_goldengate_first_boot` (Windows) boots
    the VM, verifies auto-login desktop + guest agent over SSH,
    syncs apps, records ready state and stops the VM (ACPI
    first) before the job may report ready; differences from
    Linux are explicit: no TCC auto-grant attempt (grant status
    reported `unknown`, never faked; WindowMode uses QMP), no
    hostfwd re-adding, and the VM folder always lands under
    `runtime\reims-ctl\vms` (`LSM_GG_VM_DIR`/secondary-mount
    placement do not exist on Windows; `LSM_GG_WORK_DIR` still
    offloads the work disk). `WSM_GOLDENGATE_INSTALL_CMD`
    template override (`LSM_` alias, `{vm} {root} {disk}
    {account_payload}`, PowerShell-quoted) mirrors the Linux
    resolution order. Decision/wording/command construction is
    shared header-only `lsm/goldengate_install.hpp`; Linux
    behaviour and strings are unchanged (pinned byte for byte).
    `lsm vm install --os goldengate` prompts for the account
    password like Linux; the Manager already rendered the
    account fields for Golden Gate and now gets
    `installable:true`. Both-OS
    `lsm_goldengate_daemon_install_tests` pin quoting, template
    substitution, resume eligibility, candidate order, capacity
    and wording; Windows CI drives the installed daemon with a
    stub installer command (preflight refusals, exit-3
    missing-inputs failure, stub assembly failing first-boot
    verification by name instead of reporting ready, payload
    erased, job persisted). Real Golden Gate assembly +
    first-boot verification on Windows hardware 🔬.

36. ✅ Runtime-asset carry links instead of copying (the
    disk-image/VM import row's "directory symlinks need
    privileges" limit). Linux carries each runtime asset into a
    fresh destination root as a symlink, so importing a VM never
    duplicates the multi-GB QEMU tree; Windows copied the whole
    tree (and charged its size against the import free-space
    check) because directory symlinks need a privilege there. A
    directory junction needs none, so Windows now junctions an
    absent/empty destination tree to the canonical source like
    Linux symlinks it, merge-copies when the destination already
    holds files (existing entries win), replaces a dangling
    link, and falls back to copying if a junction is refused
    (e.g. a network destination). The import free-space check no
    longer counts the carried runtime, matching Linux. The
    Windows carry list also covers `runtime/reims-ctl/installers`
    and every reims-ctl location the completeness check accepts
    (`runtime/reims-ctl/bin`, `bin`), which the old copy list
    missed: a source root complete only via `bin\reims-ctl.exe`
    could not repair a destination. Decision table + asset list
    are shared header-only `lsm/runtime_asset_carry.hpp`; Linux
    carry behaviour and strings are unchanged. Both-OS
    `lsm_runtime_asset_carry_tests` pin the decision table and
    list; both-OS `lsm_vm_import_tests` repair an empty root and
    assert the trees arrive as links (junction on Windows),
    merge-copy keeps destination entries, and a bin-only source
    root repairs a destination. Real import into a fresh root on
    Windows hardware 🔬.

37. ✅ Authenticode code-signing wiring for the Windows installer
    (the "Code signing ❌" row). `scripts/build-wsm-installer.ps1`
    takes `-SignCertThumbprint` (`WSM_SIGN_CERT_THUMBPRINT`; store
    certificate with private key, `CurrentUser\My` or
    `LocalMachine\My` via signtool `/sm`) or `-SignPfxPath`
    (`WSM_SIGN_PFX_PATH`; password only from
    `WSM_SIGN_PFX_PASSWORD`, imported non-exportable into
    `CurrentUser\My` for the build and removed afterwards, never in
    an argument or log), plus optional `-SignTimestampUrl`
    (`WSM_SIGN_TIMESTAMP_URL`, RFC 3161) and `-SignToolPath`
    (`WSM_SIGNTOOL`; otherwise `signtool.exe` is discovered on `PATH`
    or under `Windows Kits\10\bin`, newest SDK first, like the
    `Find-Iscc` search). Scope: every staged payload `.exe`/`.dll`
    (today the four `bin\` executables; guest-agent Mach-O prebuilts
    are never Authenticode-signed) signed **before** the payload
    manifest is hashed, the embedded uninstaller signed by Inno
    Setup (`SignTool`/`SignedUninstaller` in `wsm.iss` under
    `#ifdef SignUninstaller`, command carries only the thumbprint),
    and the final installer signed last. Every signature is verified
    with `Get-AuthenticodeSignature` (signer thumbprint must match;
    `-RequireValidSignature` additionally demands trusted-chain
    `Valid` for release builds). Missing signtool/certificate/private
    key, expired or non-code-signing-EKU certificate, and failed
    signatures fail the build loudly; with no certificate configured
    the build is explicitly `UNSIGNED BUILD` (warning + final line),
    never silently successful. Windows CI creates a **self-signed**
    code-signing certificate in the runner's `CurrentUser` store
    (explicitly not a release certificate), builds the installer
    signed with it, and asserts that signer on the installer, the
    staged and installed payload executables, and the installed
    `unins000.exe`; it also asserts the unsigned-build warning and
    that a bogus thumbprint fails (both via Windows PowerShell 5.1
    subprocesses, so the signing code is exercised there too). The
    existing silent install/uninstall verification is unchanged and
    now runs against the signed installer. Linux behaviour and
    strings are unchanged. Real public-release certificate signing,
    timestamping against a public TSA, and SmartScreen evaluation
    🔬 before any public release.

38. ✅ PFX code-signing route verified in Windows CI (item 37's
    unexercised half). The thumbprint route was CI-proven, but
    `-SignPfxPath` / `WSM_SIGN_PFX_PATH` (password only from
    `WSM_SIGN_PFX_PASSWORD`, non-exportable temporary import into
    `CurrentUser\My`, removal on completion/failure) had never run.
    Windows CI now exports a second self-signed code-signing
    certificate (explicitly not a release certificate) to a PFX
    under a CI-generated throwaway password, deletes the certificate
    from the store so the PFX file is the only copy, and builds the
    full installer through the PFX route via Windows PowerShell 5.1.
    The password lives only in that step's process environment: it
    is never printed or persisted, and the step asserts it does not
    appear in the build or failure output. Asserted: the build
    reports the temporary import; the imported certificate is gone
    from `CurrentUser\My` after the build; installer, staged and
    installed payload executables, and the installed `unins000.exe`
    all carry the PFX certificate as signer (silent install/
    uninstall of the PFX-built installer included); a wrong PFX
    password fails loudly (`failed to import signing PFX`) and
    leaves no certificate in the store; a missing
    `WSM_SIGN_PFX_PASSWORD` fails loudly too. Two
    `build-wsm-installer.ps1` fixes came with it: cleanup now removes
    only certificates the import actually added, so a PFX whose
    certificate already lives in the store no longer deletes the
    user's pre-existing copy afterwards; and a failed import removes
    any chain certificates it added before throwing, then fails with
    a named message (never the password) instead of the raw OS
    error. Linux behaviour and strings are unchanged; no host
    `sh`/WSL2 added. Real public-release certificate signing (store
    or PFX), timestamping against a public TSA, and SmartScreen
    evaluation 🔬 before any public release.

39. ✅ Signing residuals: pre-existing store copy kept + timestamp-URL
    validation (item 38's CI-unexercised cleanup fix and item 37's
    unvalidated `-SignTimestampUrl` wiring). The PFX cleanup already
    removed only certificates the import added, but no CI run had a
    copy of the same certificate in `CurrentUser\My` before the
    build; Windows CI now imports the PFX certificate into the store
    first (the user's own copy), builds through the PFX route
    (`-StageOnly`), and asserts the staged payload is signed by it
    and the pre-existing copy survives cleanup with its private key.
    `-SignTimestampUrl` / `WSM_SIGN_TIMESTAMP_URL` is now validated
    in `build-wsm-installer.ps1` before any staging or PFX import: it
    must be a plain absolute http(s) URL with no whitespace, quotes or
    shell metacharacters (it is interpolated unquoted into Inno
    Setup's `SignTool` command for the embedded uninstaller, so a
    crafted value could break or hijack that command), no userinfo or
    fragment, and setting it without a certificate fails loudly
    instead of being silently ignored on an unsigned build. CI
    asserts all three failure paths (no certificate; quote/space
    injection, non-http scheme, and schemeless values) fail with the
    named message, import nothing, and leak no PFX password. The
    first CI run also caught the cleanup `trap` firing for these
    early validation throws before its function was defined, masking
    the real message; the cleanup function/trap now precede the
    validation. Linux
    behaviour and strings are unchanged; no host `sh`/WSL2 added.
    Real public-release certificate signing (store or PFX),
    timestamping against a public TSA, and SmartScreen evaluation
    🔬 before any public release.

40. ✅ Windows fresh-install guidance (stale-string audit after
    items 7/13). The Windows branches of the guest-session refusal,
    the logged-in-session verify failure, both app-sync
    not-connected errors, and the `lsm guest-session`
    status/not-configured messages still claimed fresh-install
    automation was not ported to Windows and sent every user to
    manual `WSM_GUEST_SSH_TARGET` setup. That stopped being true
    with item 13 (the shared offline payload sets
    autoLoginUser/kcpassword and keep-awake, and the chosen account
    is recorded in `guest-ssh-<vm>.conf`) and item 7 (first-boot
    repair via `/api/guest/offline-repair`). The Windows strings now
    carry the same fresh-install claim as Linux (terminal name and
    `WSM_*`-first env naming stay Windows), the verify failure text
    is byte-identical on both OSes, and the app-sync errors name
    `lsm guest-agent offline-repair` — the Windows counterpart of
    the Manager's Repair guest integration, whose banner stays
    hidden on Windows — beside the imported-disk Remote Login
    route. Both-OS unit tests pin the exact strings and a contract
    test forbids the stale claim returning. Linux behaviour and
    strings are unchanged; no host `sh`/WSL2 added. Real
    fresh-install/repair guidance on hardware 🔬.

41. ✅ Windows WebDAV share port (isolation-override audit). Linux
    resolves the shared-folder/Windows-drives WebDAV port from
    `LSM_WEBDAV_PORT` (`WSM_WEBDAV_PORT` alias, default 17422,
    `resolve_webdav_port()`), so a second instance beside the
    default one moves every port. The Windows daemon hardcoded
    17422 — the same defect previously fixed for the Manager port —
    so an isolated Windows instance, or a host already using 17422,
    could not move the share and the guest mount URL always named
    17422. Windows now has the same resolver (`WSM_WEBDAV_PORT`
    first, `LSM_WEBDAV_PORT` compatibility alias, same 1024–65535
    validation and 17422 default) and the daemon passes it to
    `WebDavServer`; `guest_url()`/`guest_url_for()` already carry
    the bound port into the streamer share and the shared-folder
    guest mount script, like Linux. CI starts the installed daemon
    with `WSM_WEBDAV_PORT=17522` and requires the share to answer
    there; a contract test pins the resolver, the daemon wiring,
    and the CI probe, and the Linux test now also pins the
    `WSM_WEBDAV_PORT` alias. The Linux test also exposed that
    Linux's own `WSM_*` port alias was dead (`resolve_env_port`
    rebuilt the `LSM_*` name and passed it as both primary and
    alias, for all four ports); it now derives the `WSM_*`
    spelling, restoring the documented alias with `LSM_*` still
    primary — the one intentional Linux behaviour change, strings
    unchanged. No host `sh`/WSL2 added. Real-guest mount on a moved
    port 🔬.
42. ✅ Windows QMP target follows the selected VM (VM-selection
    audit). Linux resolves the default QMP socket from the VM name
    (`LSM_VM_NAME`/`WSM_VM_NAME`) and accepts both
    `LSM_QMP_SOCKET` and `WSM_QMP_SOCKET` overrides, but the
    Windows `QmpUnixClient` hardcoded the `lsm-default` VM folder
    and read only `LSM_QMP_SOCKET`. After selecting another VM and
    restarting the daemon (the documented switch point), the CLI
    `qmp`/`qmp-status`/`qmp-type`/`qmp-dump` commands, guest-session
    hostfwd, the daemon's default-QMP paths, WindowMode
    input/capture/setup-assistant clicking (`window_streamer.cpp`
    hardcoded `vms\lsm-default` in three places) and USB attach
    (QMP + `qemu.pid` in `lsmd.cpp`) all still drove `lsm-default`
    — the wrong VM, silently. The Windows default now resolves
    like Linux and like the daemon's current VM
    (`WSM_VM_NAME`/`LSM_VM_NAME`, then the persisted `selected-vm`),
    `WSM_QMP_SOCKET` is the primary override spelling with
    `LSM_QMP_SOCKET` as compatibility alias (empty counts as
    unset), the streamer and USB paths use the served VM, and the
    setup-wizard frame/click/key endpoints name the provisioner's
    VM explicitly so the wizard keeps driving the VM being
    installed. Resolution rules are shared header-only helpers in
    `lsm/qmp_unix.hpp`; both-OS `lsm_qmp_socket_path_tests` pin
    them plus each platform's default-constructed socket path
    (Windows: env name, persisted selection, both override
    spellings; Linux spellings/behaviour unchanged), and a
    contract test forbids the hardcoded `lsm-default` QMP paths
    returning. No host `sh`/WSL2 added. Real-hardware
    WindowMode/USB behaviour with a non-default VM selected 🔬.

43. ✅ Windows diagnostics/status follow the served VM (VM-selection
    audit, continuing item 42). The diagnostics export read its
    `vm.toml` and runtime log from a hardcoded `wsm-default` folder
    — a name no install creates (the compatibility default is
    `lsm-default`) — so both sections were always "(missing)", and
    its daemon qemu/serial logs plus `/api/vm/status`'s
    `vcpus`/`ram_mb` came from hardcoded `lsm-default` even after
    selecting another VM and restarting the daemon;
    `POST /api/setup/repair` with an empty body likewise defaulted
    to `wsm-default` despite its comment naming `lsm-default`.
    Linux diagnostics/status follow its configured VM. The export,
    the status size and the repair default now use the daemon's
    current VM, the first two through shared
    header-only helpers in `lsm/diagnostic_output.hpp`
    (`diagnostic_vm_paths`, `parse_runtime_size_toml` with the
    historical 4/4096 defaults), the runtime log is the served
    VM's `qemu.log` (where `RuntimeHost` reads it), and the report
    title/filename follow WSM branding (`WSM diagnostic report`,
    `WSM-diagnostics-<stamp>.txt`; the `<vm>-qemu.log` daemon log
    names are retained for compatibility). Both-OS
    `lsm_diagnostic_output_tests` pin the paths/parsing/filename
    and a contract test forbids the hardcoded folders returning.
    Linux behaviour/strings unchanged; no host `sh`/WSL2 added.
    Real-hardware diagnostics export with a non-default VM
    selected 🔬.

44. ✅ Windows legacy provision/storage endpoints follow the served
    VM (VM-selection audit, continuing items 42-43). The legacy
    `GET /api/provision/status` reported `vm_exists` only for
    `lsm-default/vm.toml`, so a root whose only VM has another name
    reported no VM installed (Linux reports any VM folder holding
    `disk.qcow2`); `GET /api/system/storage` probed and
    `GET /api/setup/telemetry` measured hardcoded `lsm-default`'s
    disk, and `POST /api/template/save` copied `lsm-default`'s disk
    and NVRAM, whatever VM was selected. Worst, the unused
    `POST /api/provision/delete` force-killed every
    `qemu-system-x86_64` process on the host and deleted hardcoded
    `lsm-default`. `vm_exists` now uses the Linux any-VM rule
    (shared `any_vm_installed` in `lsm/diagnostic_output.hpp`),
    storage/telemetry/template use the served VM's disk/NVRAM via
    `diagnostic_vm_paths`, and `provision/delete` is retired with
    410 like `provision/start`, pointing at `POST /api/vm/delete`
    (the item 32 contract: named VM, confirmation, gates); Linux
    has no such endpoint and the Manager never called it. Both-OS
    `lsm_diagnostic_output_tests` pin the disk/NVRAM paths and the
    any-VM rule, and a contract test forbids the hardcoded paths
    and the blanket QEMU kill returning. Linux
    behaviour/strings unchanged; no host `sh`/WSL2 added.
    Real-hardware storage/telemetry/template behaviour with a
    non-default VM selected 🔬.

45. ✅ Windows repair/deploy SSH target follows the served VM
    (SSH-target audit, continuing items 42-44). `POST
    /api/setup/repair` defaulted its SSH port to hardcoded 2222
    although the served VM's `vm.toml` `[network] ssh_port` is the
    Windows source of truth (the forward moves to a free port when
    2222 is taken and everything else reads it back), so repairing
    a VM whose forward had moved dialled whatever else listened on
    2222; Linux defaults the same endpoint to its configured
    `ssh_forward_port`. The unused legacy `POST
    /api/provision/deploy-agent` (no Linux counterpart, no Manager
    caller) interpolated the raw request body into a PowerShell
    command line, defaulted the guest user to `user` at fixed
    2222, and pointed at `<root>\scripts\provision-guest.ps1`
    whose DeployAgent payload (`src\lsm-guest-agent`) exists only
    in a source checkout. `lsm vm import` also wrote the raw
    `atoi` of `WSM_SSH_PORT`/`LSM_SSH_PORT` into the imported
    VM's `vm.toml` (0, 22, 99999...), where Linux's validated
    resolver falls back to 2222. Repair now resolves the named
    VM's `vm.toml` port (explicit body port still wins) through
    shared header-only `lsm/setup_repair_contract.hpp` — which
    also backs `runtime_ssh_port` so the two readers cannot
    drift — `deploy-agent` is retired with 410 like
    `provision/start`/`delete`, pointing at the item 30 `lsm
    guest-agent install` route, and import uses the validated
    `resolve_ssh_port`. Both-OS
    `lsm_setup_repair_contract_tests` pin the parsing/resolution
    and a contract test forbids the raw-body PowerShell route and
    the unvalidated import port returning. Linux
    behaviour/strings unchanged; no host `sh`/WSL2 added.
    Real-hardware repair of a VM with a moved SSH forward 🔬.

46. ✅ Windows guest SSH port follows the served VM (SSH-target
    audit, continuing item 45). `lsm guest-agent install`, `lsm
    guest-session ...` and the daemon `GET
    /api/guest-session/status` / `POST /api/guest-session/verify`
    resolved their SSH port from `WSM_SSH_PORT`/`LSM_SSH_PORT`
    with a hardcoded 2222 fallback, ignoring the served VM's
    `vm.toml` `ssh_port` — the same moved-forward defect item 45
    fixed for `POST /api/setup/repair`, so those routes dialled
    whatever else listened on 2222. An explicit valid env port
    still wins (`WSM_*` first, `LSM_*` alias, 1024-65535 as
    before); unset or invalid env now falls back to the resolved
    VM's `vm.toml` port through shared `resolve_guest_ssh_port`
    in `lsm/setup_repair_contract.hpp`. Linux resolves its
    forward from its configured `ssh_forward_port`;
    behaviour/strings unchanged, no host `sh`/WSL2 added.
    Both-OS `lsm_setup_repair_contract_tests` pin the
    precedence and a contract test forbids the env-only
    resolution returning. Real-hardware guest-session/agent
    install against a VM with a moved SSH forward 🔬.

47. ✅ Windows reims-ctl registry isolation follows any existing VM
    (fixed-name audit, continuing items 42-46). The daemon keeps a
    legacy installation on reims-ctl's shared registry and isolates
    a new one under `runtime\config\reims-ctl`
    (`REIMS_CTL_CONFIG_DIR`), but "legacy" meant only a
    `wsm-default/vm.toml`: an existing root whose VM is
    `lsm-default` (what installs create) or any user-named VM was
    treated as new and silently switched to an empty isolated
    registry its VM is not registered in. Any VM folder holding a
    `vm.toml` now counts as an existing installation (the item 44
    any-VM rule); only a root with no VM yet isolates, and an
    already-isolated root stays isolated. The `lsm runtime ...`
    passthrough also never set `REIMS_CTL_CONFIG_DIR`, so it talked
    to the shared registry even for an isolated installation; it now
    applies the daemon's exact decision (an explicit
    `REIMS_CTL_CONFIG_DIR` still wins). Both-OS
    `lsm_reims_registry_tests` pin the decision and a contract test
    forbids the `wsm-default`-only check returning. Linux has no
    registry isolation; behaviour/strings unchanged, no host
    `sh`/WSL2 added. Real-hardware registry behaviour 🔬.


48. ✅ Windows provisioner follows the served VM
    (fixed-name audit, continuing items 42-47). The Linux daemon
    re-points the provisioner at the configured VM
    (`set_vm_name(current)`, a no-op while setup runs), but the
    Windows provisioner never got `set_vm_name` — it was declared,
    never defined or called — so it stayed on its constructor's
    hardcoded `lsm-default`, and the repair/additional-VM threads
    reset it to `lsm-default`/2222 when they finished. With
    another VM selected (env or persisted `selected-vm`) the main
    setup path created/resumed `lsm-default` instead of the
    served VM, and VM creation re-picked the SSH forward from
    2222, ignoring the VM's configured `vm.toml` port. The daemon
    now calls `set_vm_name(current_vm)` (folder + `vm.toml`
    `ssh_port` follow, snapshot recomputed), repair/additional
    jobs restore the served-VM target, and creation prefers the
    configured/allocated forward, moving only when it is taken.
    Pure target arithmetic is the shared header-only
    `lsm/provisioner_target.hpp`; both-OS
    `lsm_provisioner_target_tests` pin it and a contract test
    forbids the `lsm-default` reset returning. Linux behaviour/
    strings unchanged, no host `sh`/WSL2 added. Real-hardware
    setup/resume with a non-default VM selected 🔬.

49. ✅ Windows Golden Gate env spelling
    (env-alias audit, continuing items 42-48). Every other Windows
    setting is `WSM_*` primary with `LSM_*` as the alias
    (`WSM_ROOT`, `WSM_GOLDENGATE_INSTALL_CMD`, ports, ...), but the
    Golden Gate inputs were read under `LSM_GG_*` only — and
    `goldengate-install.ps1` resolved its root from `LSM_ROOT`
    only — so `WSM_ROOT` / `WSM_GG_INSTALLER_IMG` /
    `WSM_GG_WORK_DIR` set in the Windows spelling were silently
    ignored by both the daemon's capacity check and the ps1
    preflight. The ps1 now resolves `WSM_ROOT`, `WSM_GG_WORK_DIR`,
    `WSM_GG_INSTALLER_IMG`, `WSM_GG_BOOT_CMD`,
    `WSM_GG_ALLOW_STALE_KIT`, `WSM_GG_REPO`, `WSM_GG_CPUS`,
    `WSM_GG_MEMORY_MIB` and `WSM_GG_KEEP_WORK` WSM-first (`LSM_*`
    alias, empty = unset; preflight messages name the Windows
    spelling), the daemon capacity check reads
    `WSM_GG_INSTALLER_IMG` / `WSM_GG_WORK_DIR` the same way
    (shared header-only `goldengate_windows_env_value`, both-OS
    `lsm_goldengate_daemon_install_tests`), and the daemon sets
    both spellings of the assembly sizing so a stale user value
    cannot override it. Windows CI runs the installed ps1
    `-Check` with only the `WSM_*` spellings set (root, installer
    image, work disk must follow) and again with the `LSM_*`
    alias. Linux keeps reading `LSM_GG_*` only; behaviour/strings
    unchanged, no host `sh`/WSL2 added. Real Golden Gate assembly
    🔬.

50. ✅ Windows agent-iso follows the served VM
    (fixed-name/env-alias audit, continuing items 42-49). The
    daemon and CLI pass the resolved VM to `agent-iso.ps1`, but the
    installed script itself resolved only `-Vm` /
    `WSM_VM_NAME` / `LSM_VM_NAME` and otherwise fell back to
    `lsm-default`, ignoring the persisted Manager selection
    (`runtime\config\selected-vm`) that `resolve_vm_name` honours —
    so running the script directly after selecting another VM
    mounted, ejected, registered and reported `lsm-default`. An
    invalid env name was also used raw as a path component. The
    script now resolves exactly like the daemon/CLI (explicit
    `-Vm` validated, invalid env falls back to the compatibility
    default, then a valid `selected-vm` naming an existing VM
    folder, then `lsm-default`), and its share/reims-ctl overrides
    take the Windows spelling primary (`WSM_AGENT_SHARE`,
    `WSM_RUNTIME_CTL`, `WSM_REIMS_CTL`; `LSM_*` alias, empty =
    unset) instead of `LSM_*` only. Windows CI runs the installed
    script's `status` against a fake selected VM and an invalid
    `WSM_VM_NAME`, proves `WSM_RUNTIME_CTL` with a fake ctl, and
    builds from a lone script copy via `WSM_AGENT_SHARE`; a
    contract test pins the resolution and forbids the `LSM_*`-only
    reads returning. Linux behaviour/strings unchanged, no host
    `sh`/WSL2 added. Real-hardware mount/eject on a selected
    non-default VM 🔬.

51. ✅ Windows provision-guest follows the served VM
    (fixed-name/env-alias audit, continuing items 42-50). The
    installed `scripts/provision-guest.ps1` hardcoded the VM
    (`lsm-default`), the guest account (`"user"`, which no install
    creates — the recorded account or the historical `lsm` is
    correct), and the SSH port (2222, ignoring the served VM's
    `vm.toml` `ssh_port`); its `-DeployAgent` path looked for the
    agent sources in a source-checkout layout
    (`src\lsm-guest-agent`) the installed payload does not have
    (`share\lsm\guest-agent`), ignored `scp`/`ssh` exit codes and
    reported success regardless, looked for `reims-ctl` only under
    `cache\cargo\bin`, and `create` applied no registry isolation
    (parity item 47), so a VM it created could land in a registry
    the daemon never looks at. The script now resolves the VM
    exactly like the daemon/CLI (explicit `-VmName` validated,
    invalid `WSM_VM_NAME`/`LSM_VM_NAME` falls back to the
    compatibility default, then a valid `selected-vm`, then
    `lsm-default`), the account like `resolve_guest_user`
    (`guest-ssh-<vm>.conf`, legacy unscoped config only when its
    `vm=` matches, fresh-install state, then `lsm`), and the port
    like the CLI (explicit, then valid `WSM_SSH_PORT`/`LSM_SSH_PORT`,
    then `vm.toml` `ssh_port`, then 2222); `-DeployAgent` finds the
    installed `share\lsm\guest-agent` payload first and fails
    loudly on a missing OpenSSH client or a failed `scp`/`ssh`;
    `reims-ctl` lookup takes the `WSM_RUNTIME_CTL`/`WSM_REIMS_CTL`
    spelling primary (`LSM_*` alias) plus the runtime layouts and
    PATH; `create` sets `XDG_CONFIG_HOME` and the daemon's exact
    `REIMS_CTL_CONFIG_DIR` isolation decision. A new `-Check`
    prints the resolved VM/root/account/port/agent dir/reims-ctl/
    registry and changes nothing; Windows CI runs it from the
    installed payload against a fake selected VM with a recorded
    user and a moved `ssh_port`, an invalid `WSM_VM_NAME`, and
    explicit values with a fake `WSM_RUNTIME_CTL`; a contract test
    pins the resolution and forbids the hardcoded defaults
    returning. Linux behaviour/strings unchanged, no host
    `sh`/WSL2 added. Real-hardware create/deploy on a selected
    non-default VM 🔬.

52. ✅ Windows served VM pinned in the running daemon
    (fixed-name audit, continuing items 42-51). Selecting another
    VM persists `selected-vm` for the next daemon start and answers
    409 `restart_required` (live switching is not wired; the daemon
    serves one VM at a time, captured as `current_vm` at startup),
    but daemon-owned components re-resolved the selection: the
    WindowMode streamer resolved it for every SSH/scp call (guest
    account + `vm.toml` `ssh_port`, so app launch, clipboard, share
    mount and shutdown dialled the newly selected VM) and at
    input/capture/Setup-Assistant loop start (QMP socket), and the
    provisioner re-resolved it when a repair/additional job
    finished (item 48's restore point). After a selection the
    streamer/provisioner therefore silently drove the newly
    selected VM while the runtime, app registry and API still
    served the old one. The daemon now passes `current_vm` to the
    streamer constructor (pinned `vm_`; account lookup stays
    per-call so a just-finished install is seen), `set_vm_name`
    records the pinned served VM and `restore_served_target`
    returns to it, and the shared-folder mount uses `current_vm`
    instead of re-resolving. Pure pin arithmetic is the shared
    header-only `lsm/served_vm.hpp`; both-OS `lsm_served_vm_tests`
    pin it and a contract test forbids `resolve_vm_name` returning
    to the streamer/provisioner. Linux behaviour/strings unchanged,
    no host `sh`/WSL2 added. Real-hardware selection-then-use
    🔬.


53. ✅ Windows installed scripts follow the recorded data root
    (fixed-name audit, continuing items 42-52). The daemon/CLI
    resolve the data root as `WSM_ROOT`/`LSM_ROOT`, then the
    recorded storage root pinned in `%LOCALAPPDATA%\LSM\root.txt`
    (first-run setup / Manager choice), then an install-tree
    ancestor holding the Manager UI, then `%LOCALAPPDATA%\LSM`
    (`resolve_lsm_root`). The installed PowerShell entry points
    (`agent-iso.ps1`, `provision-guest.ps1`,
    `goldengate-install.ps1`, `build-wsm-runtime.ps1`) stopped at
    the env step and fell straight to `%LOCALAPPDATA%\LSM`, so
    running one directly on a PC whose root was pinned elsewhere
    silently operated on the empty default root — wrong VM
    selection, wrong registry, runtime built where the daemon
    never looks — while daemon/CLI invocations passed the root
    explicitly and masked it. All four scripts now mirror the
    daemon order exactly (explicit parameter first); the order
    itself is the shared header-only `lsm/root_resolution.hpp`
    that `paths.hpp` now delegates to, pinned by both-OS
    `lsm_root_resolution_tests`. Windows CI runs the installed
    scripts with a fake `LOCALAPPDATA` whose `root.txt` pins a
    fake root (provision `-Check`, agent-iso `status`, Golden
    Gate `-Check`, runtime-build `-DryRun` root line), proves
    env still beats the pin, and proves the install-ancestor
    fallback with no pin; a contract test forbids the
    env-or-default resolution returning. Linux
    behaviour/strings unchanged, no host `sh`/WSL2 added.
    Real-hardware direct script run against a pinned custom
    root 🔬.

54. ✅ Windows first-run setup keeps the recorded data-root pin
    (fixed-name audit, continuing items 42-53). First-run setup
    (`wsm-first-run-setup.ps1`) is the step that pins
    `%LOCALAPPDATA%\LSM\root.txt` and builds the runtime into the
    data root, so its choice must be the root later
    daemon/Manager launches resolve to. A differing `-WsmRoot`
    already kept an existing pin unless `-ForceRoot`, but a
    differing `WSM_ROOT`/`LSM_ROOT` in the setup process
    environment silently won for that run only: the runtime was
    built into the env root while `root.txt` still pinned the old
    root, so the next launch without the env served a root with
    no runtime. Env is now treated like the explicit parameter
    (differing candidate keeps the pin with a warning;
    `-ForceRoot` takes it and re-pins with a backup; comparison
    ignores case and trailing separators). The pin is also parsed
    first-line-only like the daemon (`parse_recorded_root`)
    instead of a whole-file trim that folded extra lines into
    the path, and an unset `LOCALAPPDATA` falls back to `C:\LSM`
    like the daemon instead of failing on a null join. The
    decision is the shared header-only `resolve_first_run_root`
    in `lsm/root_resolution.hpp`, pinned by both-OS
    `lsm_root_resolution_tests`; Windows CI runs the installed
    setup `-CheckOnly` with a fake `LOCALAPPDATA` pin (extra
    second line included) against a differing `WSM_ROOT`, proves
    the pin is kept, and proves `-ForceRoot` takes the env root.
    Linux behaviour/strings unchanged, no host `sh`/WSL2 added.
    Real-hardware setup against a pinned custom root 🔬.

55. ✅ Windows guest agent scripts resolve from the installed
    payload (fixed-name audit, continuing items 42-54). The guest
    agent scripts (`lsm-install.sh`, `lsm-trim.sh`,
    `lsm-shrink.sh`) ship in the installed payload under
    `share\lsm\guest` beside the provisioning scripts, and the
    provisioner already resolves its scripts from that tree
    (`lsm/guest_script_lookup.hpp`). The app installer, the
    WindowMode streamer and the daemon's idle-compact path still
    read only `<root>\src\lsm-guest\agent\...`, the
    source-checkout layout: on an installed PC (data root
    separate from the install folder, no `src` tree) app installs
    failed with "The installer couldn't be copied into the macOS
    runtime", and the post-setup leftover cleanup and trim/shrink
    silently never ran. All three now resolve through the shared
    lookup (installed `share\lsm\guest` first, source
    `src\lsm-guest\agent` as the checkout fallback), with the
    Windows search construction shared in
    `lsm/guest_script_windows.hpp` so the four callers cannot
    drift apart again. Both-OS `lsm_guest_script_lookup_tests`
    pin the agent candidate order and the installed-layout
    resolution; Windows CI asserts the three scripts in the
    installed payload, and the installer staging anchors require
    them. Linux behaviour/strings unchanged (provisioning
    candidate order identical), no host `sh`/WSL2 added.
    Real-hardware app install / post-setup cleanup from an
    installed payload 🔬.

56. ✅ Windows runtime-password SSH targets the served VM
    (fixed-name audit, continuing items 42-55). The Manager's
    runtime-password reconcile/change wakes the runtime through
    the daemon (which serves its pinned VM, item 52) but then
    resolved the guest account and `vm.toml` `ssh_port` from a
    fresh `resolve_vm_name()` — the persisted `selected-vm`. After
    selecting another VM (recorded for the next start,
    `restart_required`), the password session SSHed with the newly
    selected VM's account/port against the still-served guest.
    The Manager now reads the daemon's served VM from
    `GET /api/vms` (`current`) and passes it explicitly into
    `change/reconcile_runtime_password`; `runtime_password.cpp`
    no longer resolves a VM itself. An unanswered daemon falls
    back to the persisted selection, which is what the next start
    serves. The parse/target arithmetic is the shared header-only
    `lsm/served_vm.hpp` (`served_vm_from_vms_json`,
    `password_target_vm`), pinned by both-OS
    `lsm_served_vm_tests`; the Windows password-transaction tests
    assert the served VM reaches the SSH runner. Linux
    behaviour/strings unchanged, no host `sh`/WSL2 added.
    Real-hardware password change after a VM selection 🔬.

57. ✅ Windows `register-shell` targets the installed launcher
    (fixed-name audit, continuing items 42-56). The Explorer
    double-click handler for .dmg/.pkg/.app is
    `lsmlaunch.exe --install "%1"` — the GUI launcher beside
    `lsm.exe`/`lsmd.exe`, which is what the daemon registers.
    The CLI `lsm register-shell` instead registered
    `<data root>\build\native\bin\lsm.exe --install "%1"`: an
    installed PC's data root has no build tree, and `lsm.exe`
    does not handle `--install` at all, so running the CLI
    overwrote the daemon's working associations with a handler
    that cannot run. The CLI now derives the `lsmlaunch.exe`
    sibling of its own executable, refuses (without touching the
    registry) when that launcher is missing, and prints the
    registered target. The derivation is the shared header-only
    `lsm/shell_association_target.hpp`, also used by the daemon's
    association/startup registration and the shortcut launcher
    path so the three cannot drift apart again, pinned by
    both-OS `lsm_shell_association_target_tests` and a contract
    test forbidding the build-tree path returning. Linux
    behaviour/strings unchanged (its XDG handler runs `lsm
    open`), no host `sh`/WSL2 added. Real-hardware Explorer
    double-click after `register-shell` 🔬.

58. ✅ Windows shared app icon cache is reference-guarded
    (fixed-name audit, continuing items 42-57). App libraries and
    `App (VM).lnk` shortcuts are per-VM (items 19/20), but the
    icon cache is not: one `<root>\runtime\apps\icons\<id>.ico`
    (plus `.png`) per bundle id, shared by every VM listing that
    app. `POST /api/apps/remove` on the served VM deleted the
    shared icon files unconditionally -- the legacy-shortcut
    removal beside it was already guarded by
    `app_listed_in_other_vm`, the icon deletion was not -- so the
    same app's shortcut in another VM lost its icon. VM deletion
    likewise left the deleted VM's orphaned icons behind forever.
    Removal now goes through the shared header-only
    `lsm/app_icon_cache.hpp`: the cache path derivation (with a
    bundle id that could escape the cache directory refused),
    `app_icon_cache_removable(listed_in_other_vm)` for app
    removal, and `app_icon_cache_orphan_ids(gone, kept)` for VM
    deletion, pinned by both-OS `lsm_app_icon_cache_tests` and a
    contract test forbidding open-coded icon-cache paths in the
    Windows callers (daemon, CLI, app installer, WindowMode
    streamer). Linux behaviour/strings unchanged, no host
    `sh`/WSL2 added. Real-hardware icon survival across VMs 🔬.

59. ✅ Windows WindowMode recent apps are per-VM (fixed-name
    audit, continuing items 42-58). The app library and
    `hidden-apps-<vm>.txt` are per-VM (item 19), but the
    streamer's recent-apps list was one file shared by every VM,
    `<root>\runtime\config\recent-apps.txt`: launching an app in
    the served VM wrote its bundle id there, and `prewarm_apps`
    read the same list when another VM was served, warming the
    previous VM's recent apps in that VM's guest. The list is now
    `recent-apps-<vm>.txt` for the streamer's pinned served VM
    (item 52), derived through the shared header-only
    `lsm/recent_apps.hpp` (a VM name that could escape the config
    directory is refused). At daemon start the legacy shared list
    is copied once to the VM served at first start -- the same
    copy `hidden-apps.txt` used -- only when that VM has no
    per-VM list yet, and the claiming VM is recorded in
    `.recent-apps-legacy-owner` so a VM served later never
    inherits it. Deleting a VM removes its
    `recent-apps-<name>.txt`, and the legacy file (with its owner
    marker) only when the deleted VM owns it -- the recorded
    claim, or, unclaimed, the legacy app-library owner, the same
    condition that removes legacy `hidden-apps.txt`. Pinned by
    both-OS `lsm_recent_apps_tests` and a contract test forbidding
    the shared `recent-apps.txt` path returning in the streamer.
    Linux behaviour/strings unchanged, no host `sh`/WSL2 added.
    Real-hardware recent/prewarm isolation across VMs 🔬.

60. ✅ Windows post-setup cleanup and compact request are
    per-VM (fixed-name audit, continuing items 42-59). The
    streamer's one-shot post-setup cleanup (the installer's
    17 GB guest leftovers plus the downloaded installer images)
    was gated on one marker shared by every VM,
    `<root>\runtime\config\setup-cleaned`, so once it had run --
    or an adopted existing VM had armed it to skip cleanup --
    a VM provisioned later never got its own cleanup. The
    Settings compact request was likewise the shared
    `compact-pending`: asked while one VM was served, it was
    consumed by whichever VM was served at the idle tick,
    shutting that VM down to compact it instead. Both markers
    are per-VM now (`setup-cleaned-<vm>`, `compact-pending-<vm>`
    for the pinned served VM, item 52), derived through the
    shared header-only `lsm/post_setup_cleanup.hpp` (a VM name
    that could escape the config directory is refused), and
    adopting an existing VM arms only that VM's
    `setup-cleaned-<vm>`. At daemon start each legacy shared
    marker is copied once to the VM served at first start --
    the same claim `recent-apps.txt` used (item 59) -- only
    when that VM has no per-VM marker yet, and the claiming VM
    is recorded in `.<marker>-legacy-owner` so a VM served
    later never inherits it. Deleting a VM removes its own
    markers, and each legacy marker (with its owner file) only
    when the deleted VM owns it -- the recorded claim, or,
    unclaimed, the legacy app-library owner, the same condition
    that removes legacy `hidden-apps.txt`. Pinned by both-OS
    `lsm_post_setup_cleanup_tests` and a contract test
    forbidding the shared marker paths returning in the
    streamer/daemon. Linux behaviour/strings unchanged, no
    host `sh`/WSL2 added. Real-hardware cleanup/compact
    isolation across VMs 🔬.


61. ✅ Windows runtime-ready marker is per-VM proof
    (fixed-name audit, continuing items 42-60).
    `runtime\config\runtime-ready.json` is shared by every VM
    and names the VM whose setup finished, but the provisioner
    used its mere existence as proof that `lsm-default` had
    finished (and first-boot repair used it for any VM), so a
    root where another VM finished first treated a
    still-installing `lsm-default` as already set up: the
    install I/O profile, the free-space preflight, the
    legacy-resume marker and the welcome restart were skipped,
    and repair never ran its finish step for the VM it had
    just repaired. The streamer's post-setup cleanup was
    likewise gated on the shared marker. Those decisions now
    go through `runtime_ready_for_vm` in the shared header-only
    `lsm/runtime_ready.hpp`: a VM still installing is never
    ready (even when an older marker names it, i.e. a
    reinstall), a complete VM on disk is ready even when the
    marker names another VM, and a legacy marker with no `vm`
    field counts for `lsm-default` alone. Finishing a later VM
    now records that VM in the marker instead of keeping the
    first VM's name forever; the earlier VM stays recognised
    from its complete folder. The global `runtime_ready`
    (at least one VM finished, Manager wizard vs main UI) is
    unchanged. Pinned by both-OS `lsm_runtime_ready_tests`
    and a contract test forbidding open-coded
    `runtime-ready.json` paths returning in the
    provisioner/streamer. Linux behaviour/strings unchanged,
    no host `sh`/WSL2 added. Real-hardware multi-VM
    provisioning order 🔬.

62. ✅ Windows saved guest password is per-VM
    (shared-resource audit, continuing items 42-61). The saved
    guest-account password was one file shared by every VM,
    `runtime\config\guest\password` plus its `password.pending`
    transaction, even though the Manager password session already
    targets the served VM's account and `ssh_port` (item 56) and
    the guest account is recorded per-VM
    (`guest-ssh-<vm>.conf`). Changing the password while one VM
    was served overwrote every other VM's saved password: the
    Manager then showed a password the other guest does not
    accept, its keychain step used the wrong old password, and an
    interrupted change's pending file was reconciled against
    whichever VM was served next, deleting the record of a change
    the first guest had accepted. A custom-account fresh install
    likewise deleted the shared file, taking another VM's saved
    password with it, and the legacy provisioner payload reused
    the shared password for whichever VM it set up. The saved
    password is per-VM now (`password-<vm>` /
    `password-<vm>.pending` beside the shared SSH key), derived
    through the shared header-only
    `lsm/runtime_password_paths.hpp` (a VM name that could escape
    the guest directory is refused); the Manager get path
    resolves the served VM before reading or reconciling. The
    legacy shared files are copied once to the VM that first
    claims them (daemon start, provisioner payload, or a Manager
    password read/change) and recorded in
    `.password-legacy-owner`, so a VM served later never inherits
    another VM's password -- it has none saved, and a change
    still works through the passwordless-sudo reset. A
    custom-account install removes only its own VM's saved
    password (plus the legacy files when it is their recorded
    owner), and deleting a VM removes its own files and the
    legacy ones only when it owns them (recorded claim, or
    unclaimed, the legacy app-library owner). Pinned by both-OS
    `lsm_runtime_password_paths_tests`, the Windows password
    transaction tests (legacy claim, cross-VM isolation), and a
    contract test forbidding open-coded shared password paths
    returning. Linux behaviour/strings unchanged, no host
    `sh`/WSL2 added. Real-hardware multi-VM password
    show/change/reconcile 🔬.

63. ✅ Windows stale setup-running marker no longer blocks
    everything (shared-state audit, continuing items 42-62).
    While setup drives the runtime the provisioner leaves
    `runtime\config\setup-running` behind and every other actor
    (RuntimeHost start/set-resources, the WindowMode streamer,
    warm boot, idle pause/shutdown, the updater, storage change)
    refuses to touch the runtime while it exists. The marker
    contained only the word `setup`, so a daemon killed or
    crashed mid-setup left it behind with no owner to check:
    every later start failed forever with "macOS is still being
    set up", the streamer never reconnected, and deleting the
    file by hand was the only recovery. Linux has no such marker
    (it gates on the in-process `provisioner.busy()`). The marker
    now records its owner through the shared header-only
    `lsm/setup_lock.hpp` (daemon pid, that process's creation
    time so a recycled pid is not mistaken for the owner, and
    the VM being set up; the first line stays the historical
    `setup`). All readers go through `setup_lock_active`, which
    treats a dead/recycled owner's marker as absent and removes
    it; the provisioner removes the marker on exit only while
    it is still its own. A legacy ownerless marker is cleared
    at daemon start only when no other daemon answers on the
    Manager port, so a live daemon's setup is never cleared
    from under it. Pinned by both-OS `lsm_setup_lock_tests`
    (parse/decision arithmetic, plus the file behaviour on
    Windows) and a contract test forbidding open-coded
    `setup-running` paths returning. Linux behaviour/strings
    unchanged, no host `sh`/WSL2 added. Real-hardware
    crash-mid-setup recovery 🔬.

64. ✅ Windows runtime-ready gates are per served VM
    (shared-state audit, continuing items 42-63). Item 61 made
    `runtime-ready.json` proof for the VM it names in the
    provisioner and the streamer's post-setup cleanup, but the
    remaining gates that act on the served VM still used the
    global `runtime_ready()` (at least one VM finished): the
    daemon's warm boot, idle pause and app scan, the streamer's
    watch loop, RuntimeHost's disk profile (`REIMS_VGPU_WINDOW=0`
    and the virtio trial, which must wait until setup ejects the
    installer), and the provisioner snapshot. On a root where
    another VM finished first, a still-installing served VM was
    therefore warm-booted and idle-paused, app-scanned, SSHed
    into by the streamer once no setup lock was held (interrupted
    setup, daemon restarted), switched to virtio early, and
    reported "macOS is ready" at 100%. Every such gate now asks
    `runtime_ready_for_vm` for its own VM (the pinned served VM,
    item 52); the global answer remains only for the Manager
    wizard-vs-main-UI choice, and the legacy provision-status
    `vm_exists` any-VM rule (item 44) is unchanged. Pinned by
    both-OS `lsm_runtime_ready_tests` (globally ready root,
    absent/installing served VM not ready until its own
    `lsm-installing` marker goes away) and a contract test
    forbidding the global call returning in the daemon,
    provisioner, RuntimeHost and streamer. Linux
    behaviour/strings unchanged, no host `sh`/WSL2 added.
    Real-hardware multi-VM warm boot / streamer gating 🔬.
65. ✅ Windows VM delete removes shared-folder state
    (shared-state audit, continuing items 42-64). Deleting a VM
    removed its app library, hidden/recent apps, cleanup/compact
    markers and saved password (items 58-62), but not its
    per-VM shared-folder config
    (`runtime\config\shared-folders-<vm>.conf`, item 22) or its
    WebDAV token (`runtime\config\webdav-token-<vm>.txt`) --
    in neither the daemon's `/api/vm/delete` nor `lsm vm
    delete`, unlike the Linux daemon, which removes both and
    clears the served shares. A VM later created under the same
    name therefore silently inherited the deleted VM's host
    folders and token, and deleting the served VM kept its
    folders (plus the home share) served under the old token
    until the daemon restarted, because the tick reloaded the
    surviving config. Both Windows delete paths now remove the
    cleanup set from the shared header-only
    `lsm/shared_folder_cleanup.hpp` (invalid VM names yield no
    paths, so delete cannot be aimed outside the config
    directory); deleting the pinned served VM also clears its
    WebDAV shares immediately and the tick no longer re-serves
    them, while deleting a saved-only VM leaves the served
    shares untouched. Pinned by both-OS
    `lsm_shared_folders_tests` (cleanup set, another VM's files
    excluded, path-escape names empty, stop-serving decision)
    and a contract test. Linux behaviour/strings unchanged, no
    host `sh`/WSL2 added. Real-hardware delete/recreate 🔬.

66. ✅ Windows VM delete removes identity state
    (shared-state audit, continuing items 42-65). Deleting a VM
    removed its app library, hidden/recent apps,
    cleanup/compact markers, saved password and shared-folder
    state (items 58-62, 65), but left its identity state
    behind in both the daemon's `/api/vm/delete` and `lsm vm
    delete`: `runtime\config\guest-ssh-<vm>.conf` (the recorded
    guest account/SSH target; the Linux daemon and CLI both
    remove it), `runtime\config\fresh-install-<vm>.state` (the
    account/locale chosen at install and the setup phase) and
    `runtime\config\sip\<vm>.conf` (the temporary-CSR state,
    including a queued pending apply). A VM later created or
    imported under the same name therefore inherited the
    deleted VM's guest account for SSH and the
    runtime-password session, a stale not-ready phase could
    refuse the legacy setup path demanding the deleted VM's
    account be re-entered, and a queued CSR relaxation could
    be applied to -- or the recorded originals restored over
    -- the new VM's OpenCore image. The shared
    `runtime-ready.json` marker also kept naming the deleted
    VM, so a root with no VM left still counted as configured
    and the marker remained that name's per-VM proof
    (item 61). Both Windows delete paths now remove the
    cleanup set from the shared header-only
    `lsm/vm_delete_cleanup.hpp` (invalid VM names yield no
    paths) plus the existing legacy-aware
    `remove_guest_ssh_config` / `clear_temporary_csr_state`
    (unscoped files drop only when their `vm=` field names the
    deleted VM); the runtime-ready marker goes only when it
    names the deleted VM, or is a legacy no-`vm` marker for
    `lsm-default`, so a remaining VM's proof and a
    still-installing VM's not-ready state are untouched.
    Pinned by both-OS `lsm_shared_folders_tests` (cleanup set,
    another VM's files excluded, path-escape names empty,
    marker decision) and a contract test. Linux
    behaviour/strings unchanged, no host `sh`/WSL2 added.
    Real-hardware delete/recreate 🔬.

67. ✅ Windows normal start restores a repair-temporary
    OpenCore picker (shared-state audit, continuing items
    42-66). Offline repair on Linux temporarily sets
    ShowPicker=true with Timeout=0 (the picker waits forever)
    and records the original in
    `runtime/config/picker/<vm>.conf`; before any plain start
    the Linux provisioner and CLI run the shared
    `opencore_ensure_autoboot` so a VM left at that temporary
    value -- repair interrupted, or a VM folder imported from
    a Linux root -- restores its saved picker value (or the
    auto-boot default) instead of sitting at the OpenCore
    picker forever. No Windows start path ran the guard:
    neither RuntimeHost (the served VM's `ensure_running`,
    both its normal and paused-restart starts) nor
    `Provisioner::reims` (the daemon's other-VM
    start/restart and non-setup repair resumes), so such a
    VM never booted macOS on Windows and nothing logged why.
    Both now run the guard before a plain start, parsing the
    target VM from the start arguments via the shared
    header-only `lsm/picker_autoboot.hpp` (invalid names
    yield no target); starts issued while setup/repair is
    running are never guarded, as on Linux, and a guard
    failure logs the Linux text and starts anyway. Pinned by
    both-OS `lsm_shared_folders_tests` (start-target parsing,
    setup-running and non-start exclusion, path-escape names
    empty) and a contract test. Linux behaviour/strings
    unchanged, no host `sh`/WSL2 added. Real-hardware start
    of a picker-temporary VM 🔬.

68. ✅ Windows app sync runs the fresh-install SSH backfill
    (shared-state audit, continuing items 42-67). The Linux
    daemon and CLI resolve a VM's guest SSH route with
    `load_or_backfill_guest_ssh_config`: a finish that never
    wrote `runtime/config/guest-ssh-<vm>.conf` (an older
    GoldenGate finish) still recorded the chosen account in
    `runtime/config/fresh-install-<vm>.state`, and the scoped
    conf is recreated from it. The shared Windows route
    (`resolve_guest_apps_sync_route`, used by the daemon's
    `POST /api/apps/sync-guest` and `lsm apps-sync`) only read
    the conf, so such a VM -- including one imported from a
    Linux root -- was reported not connected on Windows (or
    fell through to the environment route) while Linux synced
    it. The route now runs the same backfill, strictly per-VM:
    the legacy unscoped state/conf are never attributed to a
    VM and a not-ready phase does not backfill. Pinned by
    both-OS `lsm_guest_app_sync_tests` (backfill ahead of the
    environment route, conf recreated, legacy/not-ready fall
    through) and a contract test. Linux behaviour/strings
    unchanged, no host `sh`/WSL2 added. Real-hardware sync of
    a backfilled VM 🔬.

69. ✅ Windows legacy hidden-apps list is claimed once
    (shared-state audit, continuing items 42-68). The hidden-apps
    list (apps taken off a VM's library, which the app scan/sync
    must not bring back) has been per-VM since item 19
    (`hidden-apps-<vm>.txt`), but the legacy shared
    `hidden-apps.txt` was copied into whichever VM was served at
    daemon start with no owner recorded, and the legacy file
    stayed in place -- so every VM served later that had no
    per-VM list yet copied it too, and apps removed from one VM
    stayed hidden in every other VM. The legacy list is now
    claimed once, by the VM served at first start after the
    upgrade, and recorded in `.hidden-apps-legacy-owner` (shared
    header-only `lsm/hidden_apps.hpp`, like recent-apps item 59);
    when the legacy app library already names its owner VM, only
    that VM may claim the hidden list, and a library owner whose
    VM folder is gone no longer blocks later VMs. Deleting a VM
    removes the legacy list and its claim only when that VM owns
    it (recorded claim, or unclaimed the legacy app-library
    owner, the pre-item-69 condition). Pinned by both-OS
    `lsm_hidden_apps_tests` (paths, path-escape names, claim /
    migrate / removable decisions) and a contract test. Linux
    behaviour/strings unchanged, no host `sh`/WSL2 added.
    Real-hardware multi-VM hidden-apps 🔬.

70. ✅ Windows Manager window size follows the environment
    (env-alias audit, continuing items 42-69). The Linux Manager
    honours `LSM_MANAGER_WIDTH` / `LSM_MANAGER_HEIGHT` for its
    initial window size (a value below 420 / 480, or none, keeps
    the default), but the Windows WebView2 Manager ignored both
    and always opened at a fixed 1280x820, so the environment
    that sizes the Manager on Linux did nothing on Windows. It
    now reads `WSM_MANAGER_WIDTH` / `WSM_MANAGER_HEIGHT` first
    with the `LSM_*` spellings as aliases (shared header-only
    `lsm/manager_window_size.hpp`): per dimension, an unset,
    non-numeric or below-minimum value keeps the Windows
    default, and an invalid primary does not fall through to
    the alias, matching the `WSM_*`/`LSM_*` port resolution.
    Pinned by both-OS `lsm_manager_window_size_tests` and a
    contract test. Linux behaviour/strings unchanged, no host
    `sh`/WSL2 added. Real-hardware Manager sizing 🔬.

71. ✅ Windows Golden Gate kit update command and driver env
    (env-alias audit, continuing items 42-70). Two Golden Gate
    residuals from item 49: `goldengate-install.sh` rebuilds a
    stale installer kit automatically when
    `LSM_GG_KIT_UPDATE_CMD` is set (never in check mode) and
    rechecks it before creating anything, but
    `goldengate-install.ps1` stopped at the stale-kit error even
    with the command configured; and the shared Python boot
    driver / kit checker read `LSM_GG_*` only (display, physical
    input, recovery storage, OCR language, timeouts, CPU/memory
    sizing, hao freshness inputs), so `WSM_GG_DISPLAY` /
    `WSM_GG_CPUS` / ... set for a direct ps1 run never reached
    them (the daemon route masked the sizing by setting both
    spellings). The ps1 now runs `WSM_GG_KIT_UPDATE_CMD`
    (`LSM_` alias, PowerShell, progress line like Linux,
    recheck, still-stale is the missing input) and mirrors
    every non-empty `WSM_GG_*` onto its `LSM_GG_*` name for
    its children, `WSM_*` winning and empty counting as unset;
    the boot-command account payload is set under both
    spellings. Windows CI runs the installed ps1 against a
    manifest-less (stale) fixture image with an update command
    that records the mirrored `LSM_GG_DISPLAY` (WSM `none`
    over a stale LSM `gtk`) and requires the run, the
    still-stale exit 3, and the mirrored value; a contract
    test pins the wiring. Linux behaviour/strings unchanged,
    no host `sh`/WSL2 added. Real kit rebuild + assembly 🔬.

72. ✅ Windows share CLI note follows the served VM
    (served-VM audit, continuing items 42-71). The daemon
    serves/mounts shared folders for its pinned VM (item 52),
    but `lsm share add|remove` named the daemon's VM from a
    fresh `selected-vm` resolution, so after selecting another
    VM (`restart_required`) its note was backwards: a folder
    added for the still-served VM was reported saved-only while
    the daemon tick mounted it, and one added for the
    selected-but-not-served VM was reported as picked up within
    seconds while nothing mounted it. The CLI now reads the
    served VM from `GET /api/vms` (quietly; no daemon answer
    falls back to the resolution the next start serves), like
    the Manager password target (item 56), through the shared
    header-only `lsm/served_vm.hpp`
    (`shared_folder_daemon_vm` / `shared_folder_cli_note`, note
    text unchanged). Pinned by both-OS `lsm_served_vm_tests`
    and a contract test. Linux behaviour/strings unchanged, no
    host `sh`/WSL2 added. Real-hardware multi-VM share note 🔬.

73. ✅ Windows guest SSH CLI target follows the served VM
    (served-VM audit, continuing items 42-72). `lsm
    guest-session` and the SSH route of `lsm guest-agent
    install` talk to the booted guest, but their SSH port came
    from the `vm.toml` of a fresh `selected-vm` resolution
    (item 46 named it "for the served VM" without asking the
    daemon) and their best-effort QMP hostfwd used the same
    fresh resolution, so after selecting another VM
    (`restart_required`) both SSHed to the
    selected-but-not-served VM's forwarded port while the
    daemon's guest-session status/verify used the pinned
    served VM's. The CLI now reads the served VM from
    `GET /api/vms` (quietly; no daemon answer falls back to
    the resolution the next start serves), like the share
    note (item 72), through the shared header-only
    `lsm/served_vm.hpp` (`guest_ssh_target_vm`); an explicit
    `WSM_VM_NAME` / `LSM_VM_NAME` still names the target
    directly and wins, and the `WSM_QMP_SOCKET` /
    `LSM_QMP_SOCKET` dev override still wins for the hostfwd.
    Pinned by both-OS `lsm_served_vm_tests` and a contract
    test. Linux behaviour/strings unchanged, no host
    `sh`/WSL2 added. Real-hardware multi-VM guest-session
    🔬.

74. ✅ Windows apps-sync CLI target follows the served VM
    (served-VM audit, continuing items 42-73). `lsm apps-sync`
    SSHes into the booted guest and writes that guest's apps
    into a per-VM library, but both the SSH route
    (`guest-ssh-<vm>.conf` / `vm.toml` `ssh_port`) and the
    library came from a fresh `selected-vm` resolution, so
    after selecting another VM (`restart_required`) it synced
    with the selected-but-not-served VM's account/port and,
    when that route reached the still-served guest, filed the
    served guest's apps under the selected VM, while the
    daemon's `/api/apps/sync-guest` defaults to the pinned
    served VM. The CLI now reads the served VM from
    `GET /api/vms` (quietly; no daemon answer falls back to
    the resolution the next start serves), like items 72/73,
    through the shared header-only `lsm/served_vm.hpp`
    (`apps_sync_target_vm`); an explicit `WSM_VM_NAME` /
    `LSM_VM_NAME` still names the target directly and wins.
    Pinned by both-OS `lsm_served_vm_tests` and a contract
    test. Linux behaviour/strings unchanged, no host
    `sh`/WSL2 added. Real-hardware multi-VM apps-sync 🔬.

75. ✅ Windows app-library CLI target follows the served VM
    (served-VM audit, continuing items 42-74). `lsm apps`,
    `app-shortcut`, `import`, `open` and `relink-shortcuts`
    opened the per-VM library of a fresh `selected-vm`
    resolution, while `apps-sync` (item 74) writes and the
    daemon's `/api/apps` serves the pinned served VM's
    library — so after selecting another VM
    (`restart_required`) `lsm apps` listed the selected VM's
    library instead of the one just synced, and
    `app-shortcut` told the user to run `apps-sync` first for
    an app the sync had just filed under the served VM. The
    whole library command set now reads the served VM from
    `GET /api/vms` (quietly; no daemon answer falls back to
    the resolution the next start serves), like items 72-74,
    through the shared header-only `lsm/served_vm.hpp`
    (`app_library_target_vm`); an explicit `WSM_VM_NAME` /
    `LSM_VM_NAME` still names the target directly and wins,
    and shortcuts embed that same VM (`lsmlaunch --vm`)
    instead of a second resolution. Pinned by both-OS
    `lsm_served_vm_tests` and a contract test. Linux
    behaviour/strings unchanged, no host `sh`/WSL2 added.
    Real-hardware multi-VM app-library CLI 🔬.

76. ✅ Windows agent-iso CLI target follows the served VM
    (served-VM audit, continuing items 42-75). `lsm agent-iso
    build|mount|unmount|status` handed `agent-iso.ps1` a fresh
    `selected-vm` resolution as `WSM_VM_NAME` (the WSL2
    fallback likewise as `LSM_VM_NAME`), while the daemon's
    `/api/vm/agent-iso` defaults to the pinned served VM — so
    after selecting another VM (`restart_required`) the CLI
    built, mounted, ejected and reported the
    selected-but-not-served VM's ISO. The ISO-staging route
    of `lsm guest-agent install` calls the same CLI path, so
    it staged the ISO for a VM that is not booted while its
    SSH route already targets the served VM (item 73). The
    CLI now reads the served VM from `GET /api/vms` (quietly;
    no daemon answer falls back to the resolution the next
    start serves), like items 72-75, through the shared
    header-only `lsm/served_vm.hpp` (`agent_iso_target_vm`);
    an explicit `WSM_VM_NAME` / `LSM_VM_NAME` still names the
    target directly and wins. Running `agent-iso.ps1`
    directly keeps its item 50 resolution (explicit `-Vm`,
    env, persisted selection), since a script run has no
    daemon to ask. Pinned by both-OS `lsm_served_vm_tests`
    and a contract test. Linux behaviour/strings unchanged,
    no host `sh`/WSL2 added. Real-hardware multi-VM
    agent-iso CLI 🔬.

77. ✅ Windows display-backend CLI and endpoint
    (endpoint/CLI audit, continuing items 42-76). Linux exposes
    the rootless display backend as `lsm display-backend
    [auto|x11|wayland]` over `GET/POST
    /api/settings/display-backend`, but Windows had neither: the
    only surface was the per-VM settings form's
    `rootless_backend` field, so following the Linux command on
    Windows got unknown-command/404 instead of the answer the
    daemon already reports elsewhere (`auto`, active
    `directcomposition`). Both now exist with the Linux shape:
    GET returns `rootless_backend`/`active`/`note`/`backends`,
    POST `auto` succeeds (`applies: immediately`), `x11`/`wayland`
    keep the settings form's explicit 409 wording, and anything
    else is the Linux 400; the CLI keeps the Linux validation
    message and exit code 2. The decision is shared header-only
    `lsm/display_backend.hpp`, also used by the settings form.
    WindowMode stays the LSM standard; only the host compositor
    backend is DirectComposition. Pinned by both-OS
    `lsm_display_backend_tests` and a contract test. Linux
    behaviour/strings unchanged, no host `sh`/WSL2 added.
    Real-hardware display-backend CLI 🔬.


78. ✅ Windows `vm delete` CLI follows the Linux contract
    (endpoint/CLI audit, continuing items 42-77). The Windows
    CLI parsed only `--confirm` (scanning argv), so `--stop`
    and every other unknown argument were silently ignored
    and a running VM was refused with "stop it first" where
    Linux stops and deletes; it never delegated to a running
    daemon, so deleting the served/selected VM bypassed the
    daemon's stop mechanics, full per-VM cleanup (items
    58-69) and selected-vm fixup while the daemon kept
    serving it; offline it removed only the shared-folder
    and identity state (items 65/66); and a missing
    `--confirm` was refused instead of Linux's
    type-the-name terminal prompt. The CLI now parses
    strictly with the Linux strings/exit codes, prompts on a
    terminal, delegates to `POST /api/vm/delete` with
    `stop_if_running` when the daemon answers (with a
    timeout that covers the stop + delete), and offline
    stops a running VM through reims-ctl (`--force` after
    the graceful wait, as on Linux) before deleting. The
    daemon's full state cleanup is extracted to the shared
    header-only `lsm/vm_delete_state_cleanup.hpp` so both
    delete paths run exactly it, and a persisted selection
    naming the deleted VM moves to the first remaining VM
    or is removed on both paths (previously the daemon only
    fixed the selection when the served VM was deleted).
    Argument/confirmation/body/fixup arithmetic is shared
    header-only `lsm/vm_delete_cleanup.hpp`. Pinned by
    both-OS `lsm_shared_folders_tests` (incl. the cleanup
    itself on Windows) and a contract test. Linux
    behaviour/strings unchanged, no host `sh`/WSL2 added.
    Real-hardware `vm delete --stop` 🔬.

79. ✅ Windows records and reports the VM origin
    (endpoint/CLI audit, continuing items 42-78). Every Linux
    import route records the origin (`mark_imported_install`:
    `origin=imported`, `phase=manual`) and the per-VM settings
    JSON reports the recorded state, which drives the Manager's
    session note (fresh-install note vs imported-disk guidance:
    agent ISO / guest-session enable, fresh-install automation
    does not overwrite the existing account). No Windows import
    route recorded anything and the settings JSON hardcoded
    `import.origin: "unknown"`, so the Manager always showed
    "Origin unknown"; `POST /api/disk/import` also lacked
    Linux's `imported_state_recorded`. All Windows routes now
    record per-VM (`fresh-install-<vm>.state`, so importing one
    VM never re-marks another; an in-progress fresh install is
    refused exactly as on Linux): the daemon import job
    (VM-folder and disk-image), `POST /api/disk/import` (served
    VM, with `imported_state_recorded` in the response),
    `lsm vm import` (destination VM) and `lsm disk import`
    (resolved VM, Linux note when recording fails). The
    settings JSON reports the VM's own state, else the legacy
    unscoped state for the current VM only (the Linux report
    rule), else `unknown`. Decision arithmetic is shared
    header-only `lsm/vm_origin.hpp`. Pinned by both-OS
    `lsm_fresh_install_tests` and a contract test. Linux
    behaviour/strings unchanged, no host `sh`/WSL2 added.
    Real-hardware import origin 🔬.


80. ✅ Windows `setup-progress` CLI follows the Linux report
    (endpoint/CLI audit, continuing items 42-79). Linux formats
    `GET /api/setup/progress` as a human stage report (bar,
    stage x/10, elapsed, title/detail, measured bytes,
    indeterminate note, error + resumable on failure), exits 1
    on a failed job watched or not, and `--watch` polls every
    5 s until ready/idle/failed. Windows dumped the raw JSON,
    polled every 2 s, and decided failure by a `"failed":true`
    field the provisioner progress JSON never emits (it reports
    `state:"failed"`; only the import record carries
    `failed:true`), so a failed fresh install watched on
    Windows exited 0 and an unwatched one always exited 0. The
    formatting/exit arithmetic is extracted verbatim to the
    shared header-only `lsm/setup_progress_cli.hpp` and used by
    both CLIs; the daemon-not-running line is the Linux one.
    Pinned by both-OS `lsm_setup_progress_cli_tests` (running /
    failed provisioner / failed import / ready / idle reports
    and exit codes) and a contract test. Linux
    behaviour/strings unchanged, no host `sh`/WSL2 added.
    Real-hardware setup-progress 🔬.

81. ✅ Windows import CLIs mount the guest-agent ISO
    (endpoint/CLI audit, continuing items 42-80). Linux
    `lsm disk import` and `lsm vm import` build (if stale) and
    mount the guest-agent ISO automatically after a successful
    import -- for the resolved VM (disk) or the destination VM
    (VM folder) -- unless `--no-agent-iso` or, for a disk, the
    imported disk is a data disk; a mount failure is a warning
    with the retry command and the exit code stays 0, and the
    disk route prints the next-steps line. Windows only printed
    "run 'lsm agent-iso mount'" and mounted nothing (the code
    still called it the WSL2 agent-iso command, although
    `agent-iso.ps1` has been native since item 1 and the daemon
    import routes already mount on both OSes), so a CLI import
    on Windows booted without the agent ISO present. Both CLIs
    now mount through the native script for the same target VM
    as Linux -- explicitly not the daemon's served VM (item 76),
    since the imported VM is not served yet -- with the Linux
    skipped/warning/next-steps lines (`WSM_GUEST_SSH_TARGET`
    spelling on Windows). The decision/message arithmetic is
    shared header-only `lsm/import_agent_iso_cli.hpp`. Pinned
    by both-OS `lsm_import_agent_iso_cli_tests` and a contract
    test. Linux behaviour/strings unchanged, no host
    `sh`/WSL2 added. Real-hardware import mount 🔬.

82. ✅ Windows USB attach failures are recorded and shown
    (endpoint/CLI audit, continuing items 42-81). The Linux
    daemon records the last attach failure per selection key
    (`usb_errors`) and reports it as the device `error` field,
    which the shared Manager row and `lsm usb list` display.
    The Windows daemon only logged the QMP failure and retried
    every 30 s, so a selected device that could not connect
    (missing WinUSB driver, in use by Windows) showed as merely
    "selected" forever with no reason; the Windows CLI also
    ignored the daemon's `vm_running` flag (Linux prints
    "macOS is not running; selected devices connect when it
    starts."), claimed only Apple/Bluetooth devices are listed
    (stale since item 33), and its usage omitted the `<key>`
    selector form it already accepted. The Windows daemon now
    records/clears `usb_errors` like Linux (set on attach
    failure, cleared on success, detach/forget and VM change)
    and emits `error`; the shared header-only `lsm/usb_cli.hpp`
    parses `error`/`writable`, formats the Linux
    `(no permission)` / `error:` lines and the list footer,
    and holds the Windows attach-error message (the attach
    409 now carries the same text, with WSM branding). Pinned
    by both-OS `lsm_usb_cli_tests` and a contract test. Linux
    behaviour/strings unchanged, no host `sh`/WSL2 added.
    Real-hardware USB attach failure 🔬.

83. ✅ Windows `launch` CLI target follows the named/served VM
    (endpoint/CLI audit, continuing items 42-82). Linux
    `lsm launch <bundle-id>` selects its CLI VM and posts
    `/api/apps/launch?vm=<that VM>`; the Windows CLI posted
    with no VM at all, so an explicit `WSM_VM_NAME` /
    `LSM_VM_NAME` was silently ignored and the still-served
    VM's copy of the app launched instead -- while `lsm apps`
    (item 75) had just listed the named VM's library and that
    VM's shortcut (`lsmlaunch --vm`) answers the daemon's
    explicit 409 `restart_required`. The CLI now targets the
    item 73-76 rule (explicit env wins, then the daemon's
    served VM from `GET /api/vms`, then the resolution the
    next start serves) and always sends `?vm=<target>` like
    Linux, so a non-served target gets the 409 instead of
    launching the wrong VM's app. Decision/path are the
    shared header-only `lsm/served_vm.hpp`
    (`launch_target_vm`/`launch_cli_path`). Pinned by
    both-OS `lsm_served_vm_tests` and a contract test.
    Linux behaviour/strings unchanged, no host `sh`/WSL2
    added. Real-hardware launch after VM selection 🔬.

84. ✅ Windows `runtime start` CLI runs the picker auto-boot guard
    (endpoint/CLI audit, continuing items 42-83). Item 67
    guarded the Windows daemon start paths (RuntimeHost,
    Provisioner::reims), but a plain `lsm runtime start
    <vm>` passthrough -- a normal start too -- still ran no
    OpenCore picker auto-boot guard on Windows, while the
    Linux CLI runs `opencore_ensure_autoboot` before handing
    `start` to reims-ctl. A VM left at the offline-repair
    temporary picker value (ShowPicker=true, Timeout=0), or
    imported from a Linux root, sat at the picker forever
    when started from the CLI. The passthrough now runs the
    guard first, reporting the restore detail or the Linux
    CLI's failure line verbatim and starting anyway. Target
    decision/message are the shared header-only
    `lsm/picker_autoboot.hpp`
    (`picker_autoboot_cli_start_target`/
    `picker_autoboot_cli_failure_message`). Pinned by
    both-OS `lsm_shared_folders_tests` and a contract test.
    Linux behaviour/strings unchanged, no host `sh`/WSL2
    added. Real-hardware CLI start of a picker-temporary VM
    🔬.

85. ✅ Windows `qmp-type` CLI follows the Linux contract
    (endpoint/CLI audit, continuing items 42-84). Linux
    `lsm qmp-type <text>` joins every argument with single
    spaces and types it exactly as given -- no leading
    Ctrl+C, no trailing newline -- and its exit code is the
    `type_ascii_text` result. The Windows CLI was a leftover
    dev aid: it sent Ctrl+C first (clearing whatever partial
    line the guest had), typed only `argv[2]` plus a newline
    so `lsm qmp-type hello world` typed `hello` and pressed
    Enter, printed "Cleared prompt and typed command into
    guest via AF_UNIX QMP." and exited 0 even when QMP was
    unreachable and nothing was typed; the Windows usage also
    omitted the `qmp`/`qmp-status`/`qmp-type` lines entirely.
    Windows now joins and types exactly like Linux, reports
    usage with exit 2 when no text is given, and exits 1
    with a failure line when typing fails. The text join is
    the shared header-only `lsm/qmp_type_cli.hpp`, used by
    both CLIs. Pinned by both-OS `lsm_qmp_type_cli_tests`
    and a contract test. Linux behaviour/strings unchanged,
    no host `sh`/WSL2 added. Real-hardware `qmp-type` 🔬.

86. ✅ Windows app-install job answers name their VM
    (endpoint/CLI audit, continuing items 42-85). The Linux
    daemon answers `POST /api/apps/install` /
    `/api/apps/add-builtin` with
    `{"ok":true,"job":N,"vm_name":"<vm>"}` (400
    `path is required` for an empty body) and
    `GET /api/apps/install/status` reports the job with its
    `vm_name`, which the Manager's `pollInstall` uses to keep
    another VM's install job out of the selected VM's
    library. The Windows daemon omitted `vm_name` from both
    answers, so that guard never fired on Windows and the
    served VM's install progress/completion (toast,
    just-installed marks) was shown in whichever VM library
    was selected; an empty install body also started a job
    that then failed instead of answering 400. Both answers
    now follow the Linux contract via the shared header-only
    `lsm/app_install_status.hpp` (Linux escaping/field order
    verbatim, so Linux bytes are unchanged). Pinned by
    both-OS `lsm_app_install_status_tests` and a contract
    test. Linux behaviour/strings unchanged, no host
    `sh`/WSL2 added. Real-hardware app install with another
    VM selected 🔬.

87. ✅ Windows app-launch answer names its VM
    (endpoint/CLI audit, continuing items 42-86). The Linux
    daemon answers `POST /api/apps/launch` with
    `{"ok":true,"vm_name":"<vm>"}` plus a `hint` the Manager
    toasts when the launch is queued behind a starting macOS
    (`macOS is starting; <app> will open when the guest agent
    connects.`), and an unregistered app is a 409 naming the
    VM and the Refresh-apps remedy. The Windows daemon
    omitted `vm_name`, never sent the starting hint (a
    cold-boot launch queued in the background answered
    silently, so the Manager showed nothing while macOS
    booted), and answered an unregistered app with 404
    `App not found`. The answer now follows the Linux
    contract via the shared header-only
    `lsm/app_launch_status.hpp` (Linux escaping/field order
    verbatim, so Linux bytes are unchanged); Windows keeps
    its `dispatched`/`ms`/`runtime_state` fields after the
    Linux fields and its Xcode low-memory hint when the
    launch was dispatched at once. Pinned by both-OS
    `lsm_app_launch_status_tests` and a contract test. Linux
    behaviour/strings unchanged, no host `sh`/WSL2 added.
    Real-hardware cold-boot launch hint 🔬.

88. ✅ Windows daemon diagnostic answers follow the
    Linux contract (endpoint/CLI audit, continuing
    items 42-87). The Linux daemon answers
    `GET /api/health` with
    `{"status":"ok","version":"<kLsmVersion>",
    "service":"lsmd","platform":"linux"}`, and
    `GET /api/vm/log` / `GET /api/vm/cmdline` as plain
    text (`text/plain; charset=utf-8`): the last 200
    QEMU log lines and the raw QEMU command line. The
    Windows daemon hardcoded health version `0.1.0`
    with no platform, and wrapped log/cmdline in JSON
    (`{"log":...}` with only 100 lines,
    `{"cmdline":...}`), so a version probe read a
    stale build and the fetch that prints the
    log/command on Linux printed escaped JSON on
    Windows. The answers now follow the Linux contract
    via the shared header-only
    `lsm/daemon_diagnostic_answers.hpp` (Linux bytes
    unchanged; Windows reports platform `windows`).
    Pinned by both-OS
    `lsm_daemon_diagnostic_answers_tests` and a
    contract test. Linux behaviour/strings unchanged,
    no host `sh`/WSL2 added. Real-hardware diagnostic
    fetch 🔬.

89. ✅ Windows VM power answers follow the Linux
    contract (endpoint/CLI audit, continuing
    items 42-88). The Linux daemon answers
    `POST /api/vm/start`, `/api/vm/sleep` and
    `/api/vm/stop` with `{"ok":true}` on success
    (start adds its `action`/`display_mode`/
    `agent_forward` fields) and 409
    `{"ok":false,"error":...}` on failure, which is
    what the Manager's toast path reads. The Windows
    daemon answered start/stop failures with 500,
    and a failed sleep with 200 `{"ok":false}` and
    no error at all -- the pause error was
    discarded, so a sleep that never happened
    looked like a success to any caller checking
    the status code. The answers now follow the
    Linux contract via the shared header-only
    `lsm/vm_power_answers.hpp` (Linux bytes
    unchanged; Windows keeps its `state`/`ms`
    diagnostics after the Linux fields and its own
    failure detail text). Pinned by both-OS
    `lsm_vm_power_answers_tests` and a contract
    test. Linux behaviour/strings unchanged, no
    host `sh`/WSL2 added. Real-hardware power
    answers 🔬.

90. ✅ Windows USB attach/detach answers follow the
    Linux contract (endpoint/CLI audit, continuing
    items 42-89). The Linux daemon resolves the
    `POST /api/usb/attach` / `/api/usb/detach`
    selector (persistent key, `vvvv:pppp`,
    `bus:address`, or the legacy numeric form) and
    answers the pending/attached/detached success
    JSON, 404 with the not-found or ambiguous text
    (the Manager toasts `error`), and 409 "That USB
    device is not plugged in right now." when
    attaching a remembered selection whose device
    is absent. The Windows daemon answered every
    resolution failure with one 400 "Device
    unavailable. Refresh the list and start
    macOS." -- starting macOS is never required
    (attach is remembered and pending while the VM
    is stopped, on both OSes) and an ambiguous
    selector needs the full key, not a refresh --
    and never accepted the `bus:address` form its
    own CLI usage names. The answers now follow
    the Linux contract via the shared header-only
    `lsm/usb_daemon_answers.hpp` (Linux bytes
    unchanged; Windows keeps its item 82 attach
    detail text). Pinned by both-OS
    `lsm_usb_daemon_answers_tests` and a contract
    test. Linux behaviour/strings unchanged, no
    host `sh`/WSL2 added. Real-hardware USB
    attach/detach answers 🔬.

91. ✅ Windows app import is the install job
    (endpoint/CLI audit, continuing items 42-90). On
    Linux `POST /api/apps/import` is an alias of
    `POST /api/apps/install`: one handler for
    install/import/add-builtin answering
    `{"ok":true,"job":N,"vm_name":"<vm>"}` (400
    `invalid VM name` before 400 `path is required`),
    with progress on `GET /api/apps/install/status`.
    The Windows daemon instead ran import
    synchronously and host-side only: it registered
    the bundle, created a Start-menu shortcut, and
    answered `{"ok":true,"id":...,"name":...}` (or a
    400 register error) -- no job for a Linux-contract
    caller to poll, and the app was listed without
    ever being installed into macOS; an invalid VM
    name on install/add-builtin also answered the
    other-VM 409 instead of the Linux 400. Import now
    starts the same Windows install job as install,
    via the shared header-only endpoint
    classification in `lsm/app_install_status.hpp`
    (Linux bytes unchanged; the Windows other-VM 409
    `restart_required` and busy-install 409 stay).
    Pinned by both-OS `lsm_app_install_status_tests`
    and a contract test. Linux behaviour/strings
    unchanged, no host `sh`/WSL2 added.
    Real-hardware app import 🔬.
92. ✅ Windows window list answers follow the Linux
    contract (endpoint/CLI audit, continuing items
    42-91). On Linux `GET /api/windows` and its alias
    `GET /api/stream/windows` answer the same JSON
    array of WindowMode window summaries
    (`window_id`, `pid`, `title`, `x`, `y`, `width`,
    `height`, `visible`, `focused`,
    `frames_presented`, `monitor`, `host_scale`,
    `zoom`, `minimized`, `frame_width`,
    `frame_height`), empty unless the display mode
    is window, the rootless windows are visible, and
    the guest bridge is connected for the named VM
    (`?vm=` / `?name=`, else the served VM). The
    Windows daemon instead answered `/api/windows`
    with its own smaller shape (`id`/`frames`, no
    geometry or focus), interpolated the title
    unescaped (a quote in a window title broke the
    JSON the Manager parses for its running-apps
    set), ignored the named VM and the display mode
    (the served VM's windows were reported for
    whichever VM was selected, and in desktop mode
    too), and answered the `/api/stream/windows`
    alias with streamer debug JSON. Both endpoints
    now share the header-only contract in
    `lsm/window_list_answers.hpp` (Linux escaping,
    field order, number formatting and gating
    verbatim; Linux bytes unchanged). Pinned by
    both-OS `lsm_window_list_answers_tests` and a
    contract test. Linux behaviour/strings
    unchanged, no host `sh`/WSL2 added.
    Real-hardware window list 🔬.

93. ✅ Windows stream status answers follow the Linux
    contract (endpoint/CLI audit, continuing
    items 42-92). On Linux `GET /api/stream/status`
    answers `guest_connected`, `compositor_running`,
    `display_mode`, `rootless_visible`, the rootless
    backend/scale fields, `agent_version`,
    `presented_total`/`present_rejected_total`/
    `presented_fps`, the guest-bridge frame/event
    and guest-agent pipeline counters,
    `physical_input` and `monitors`. The Windows
    daemon instead answered only its streamer shape
    (`watching`/`launching`/`setup_active`/
    `setup_needs_attention`/`windows`/`frames`/
    `transport`), so a diagnostic fetch that reads
    the Linux fields found them absent on Windows
    even though the Windows guest bridge and
    compositor track the same counters. The answer
    now follows the Linux contract via the shared
    header-only `lsm/stream_status_answers.hpp`
    (Linux escaping, field order and number
    formatting verbatim; Linux bytes unchanged;
    Windows keeps its streamer fields after the
    Linux fields, and its presented total is the
    streamer's). Pinned by both-OS
    `lsm_stream_status_answers_tests` and a contract
    test. Linux behaviour/strings unchanged, no
    host `sh`/WSL2 added. Real-hardware stream
    status 🔬.

94. ✅ Windows VM status answers follow the Linux
    contract (endpoint/CLI audit, continuing
    items 42-93). On Linux `GET /api/vm/status`
    with `?name=<vm>` (or `?vm=`) answers that
    VM's own `state`, `vm_name`, `current`,
    `installed`, `pid`, `exit_code`, `uptime_ms`,
    `qmp_reachable`, `guest_connected`,
    `open_windows`, `last_error`, `qemu_log_tail`,
    `vcpus`, `ram_mb`, `working_set_mb` and
    `platform` (an invalid VM name is a 400; a
    non-current VM's served-VM counters are
    zeroed), and the Manager asks for the
    selected VM by name and treats the answer as
    that VM's own status. The Windows daemon
    instead ignored the name and always answered
    the served VM's status, without
    `vm_name`/`current`/`installed`/`platform`,
    so selecting another VM showed the served
    VM's state and memory as the selected VM's.
    The answer now follows the Linux contract via
    the shared header-only
    `lsm/vm_status_answers.hpp` (Linux escaping,
    field order and state decision verbatim; Linux
    bytes unchanged; Windows keeps its
    `legacy_state`/`headless`/`reims_vgpu`/
    `compositor_gpu`/`audio_device` diagnostics
    after the Linux fields for the served VM, and
    its richer served-VM state vocabulary).
    Pinned by both-OS `lsm_vm_status_answers_tests`
    and a contract test. Linux behaviour/strings
    unchanged, no host `sh`/WSL2 added.
    Real-hardware VM status 🔬.

95. ✅ Windows VM list/settings state follows the Linux
    contract (endpoint/CLI audit, continuing
    items 42-94). On Linux `GET /api/vms` and
    `GET /api/vm/settings` report a running VM
    without its desktop window as
    `running_headless` (the settings answer also
    carries `headless:true`), and the Manager
    renders that as "Running headless (rootless
    apps)" in the VM selector and the settings
    header, versus "Running with desktop window"
    for `running`. The Windows daemon instead
    always answered `running` in both places and
    hardcoded `headless:false` in the settings
    answer, so a WindowMode VM -- whose runtime
    windows the daemon hides -- was shown as
    running with a desktop window that does not
    exist. The state now follows the Linux
    contract via the shared header-only
    `lsm/vm_list_answers.hpp` (Linux escaping,
    field order and state decision verbatim;
    Linux bytes unchanged; Windows keeps its
    sorted VM order and derives headless from the
    VM's display mode: window mode hides the
    runtime windows, desktop mode shows them).
    Pinned by both-OS `lsm_vm_list_answers_tests`
    and a contract test. Linux behaviour/strings
    unchanged, no host `sh`/WSL2 added.
    Real-hardware VM list state 🔬.

96. ✅ Windows setup progress answers follow the Linux
    contract (endpoint/CLI audit, continuing
    items 42-95). On Linux `GET /api/setup/progress`
    (and its `/api/provision/status` alias) reports
    the fresh-install job with `stage_percent` /
    `indeterminate`, `vm_exists` (any VM with a
    disk) beside `job_vm_exists`, and the tail
    fields `platform` / `reims_ctl` / `vm_dir` /
    `origin` / `phase` / `mode:"fresh"` /
    `vm_name` / `csr_pending_restore`; an import
    job reports the same head with `mode:"import"`
    / `vm_name` / `job_vm_name` /
    `runtime_vm_name` / `csr_pending_restore`. The
    Manager reads `csr_pending_restore` to show
    the "Temporary SIP relaxation is active"
    notice and `indeterminate` for the progress
    ring. The Windows answers omitted
    `csr_pending_restore` (fresh and import),
    `origin`/`phase`/`reims_ctl`/`vm_dir` (fresh)
    and `stage_percent`/`indeterminate`/
    `job_vm_exists`/`runtime_vm_name` (import),
    and reported `vm_exists` as the job VM only,
    so the SIP-relaxation notice never showed on
    Windows and an import into a second VM looked
    like no VM existed. The answers now follow the
    Linux contract via the shared header-only
    `lsm/setup_progress_answers.hpp` (Linux
    escaping, field order and strings verbatim;
    Linux bytes unchanged; Windows keeps its
    import `ready`/`failed`/`source_kind` fields
    after the Linux fields). Pinned by both-OS
    `lsm_setup_progress_answers_tests` and a
    contract test. Linux behaviour/strings
    unchanged, no host `sh`/WSL2 added.
    Real-hardware setup progress 🔬.

97. ✅ Windows provision status alias follows the Linux
    contract (endpoint/CLI audit, continuing
    items 42-96). On Linux
    `GET /api/provision/status` is the alias of
    `GET /api/setup/progress` -- one handler
    answers both with the item 96 setup progress
    JSON -- and the Manager's status pill reads
    `running` / `stage_index` / `stage_total` /
    `stage_name` / `title` from the alias to show
    "Installing - stage x/y". The Windows daemon
    instead answered the alias from its legacy
    provision state (`running` / `stage` /
    `percent` / `exit_code` / `reims_ctl_ready` /
    `qemu_ready` / `vm_exists` / `logs`), which
    only the template-save job drives, so during
    a fresh install or import the pill never
    showed the installing stage and the alias
    disagreed with `/api/setup/progress`. Both
    daemons now classify the two paths through
    the shared header-only
    `lsm/provision_status_answers.hpp` (Linux
    bytes unchanged); Windows keeps its legacy
    fields after the Linux fields
    (`legacy_running` / `legacy_stage` /
    `legacy_percent`, `exit_code` /
    `reims_ctl_ready` / `qemu_ready` / `logs`)
    so the template-save job stays observable,
    and the unreachable legacy
    `POST /api/provision/start` 410 handler is
    removed (`provision/start` already routed
    to the setup/begin handler, as on Linux).
    Pinned by both-OS
    `lsm_provision_status_answers_tests` and a
    contract test. Linux behaviour/strings
    unchanged, no host `sh`/WSL2 added.
    Real-hardware installing-stage pill 🔬.

98. ✅ Windows desktop-open answers follow the
    Linux contract (endpoint/CLI audit,
    continuing items 42-97). On Linux
    `POST /api/desktop/open` answers
    `{"ok":true,"display_mode":"desktop",
    "action":"started"|"restarted"|
    "already_open"}` (`already_open` also
    carries `raised`; a headless VM not asked
    to restart is a 409 `needs_restart` answer
    naming `display_mode` too), and the
    current-VM `desktop` action routes through
    that same handler, so the per-VM settings
    page press gets the same answer. The
    Windows `/api/desktop/open` answer carried
    `display_mode`, but its current-VM
    `/api/vm/action` desktop answer omitted it,
    so the two Windows routes disagreed with
    each other and with Linux; and both Windows
    start-failure errors omitted the VM name
    ("Could not start the macOS desktop: ..."
    where Linux says "... desktop for <vm>:
    ..."), so the failure toast did not say
    which VM failed to start. Both daemons now
    build these answers through the shared
    header-only `lsm/desktop_open_answers.hpp`
    (Linux bytes unchanged); Windows keeps its
    seamless unpark (`already_open` for a
    running VM, no `needs_restart`) because it
    can show the runtime window without a
    restart. Pinned by both-OS
    `lsm_desktop_open_answers_tests` and a
    contract test. Linux behaviour/strings
    unchanged, no host `sh`/WSL2 added.
    Real-hardware desktop open 🔬.

99. ✅ Windows daemon unknown-route answers follow
    the Linux contract (endpoint/CLI audit,
    continuing items 42-98). On Linux an
    unmatched daemon route -- an unknown path,
    or a known path with the wrong method --
    is a 404 `{"ok":false,"error":"unknown
    route: <method> <path>"}`, so a caller
    hitting a mistyped or not-yet-existing
    endpoint learns which route missed. The
    Windows daemon instead answered a bare
    `{"error":"not_found"}`: no `ok` field for
    the Manager's error handling and no
    method/path naming the miss, so its toast
    could only say "not_found". Both daemons
    now build the answer through the shared
    header-only
    `lsm/daemon_unknown_route_answers.hpp`
    (Linux bytes unchanged, including its
    escaping). Pinned by both-OS
    `lsm_daemon_unknown_route_answers_tests`
    and a contract test. Linux
    behaviour/strings unchanged, no host
    `sh`/WSL2 added. Real-hardware
    unknown-route answer 🔬.

100. ✅ Windows daemon on/off toggle
    answers follow the Linux contract
    (endpoint/CLI audit, continuing items
    42-99). On Linux the three on/off
    setting toggles --
    `POST /api/settings/auto-start`,
    `/api/settings/idle-shutdown` and
    `/api/update/auto` -- read the body
    as: containing "on" switches the
    setting on, anything else switches
    it off, answered `{"ok":true}` (the
    GETs answer `{"enabled":...}`, idle
    also `host_mib`). The Manager posts
    exactly "on"/"off", but a script
    posting "on\n" worked on Linux and
    was a bare 400 `{"ok":false}` -- no
    error field -- on Windows, which
    demanded the exact body; a failed
    Windows auto-start apply was likewise
    a bare 500 `{"ok":false}`. Both
    daemons now parse and answer through
    the shared header-only
    `lsm/daemon_toggle_answers.hpp`
    (Linux bytes unchanged, including its
    escaping); Windows keeps its 500 for
    an auto-start apply failure, now
    carrying the error. Pinned by both-OS
    `lsm_daemon_toggle_answers_tests` and
    a contract test. Linux
    behaviour/strings unchanged, no host
    `sh`/WSL2 added. Real-hardware
    toggle answers 🔬.

101. ✅ Windows ui-scale answers
    follow the Linux contract
    (endpoint/CLI audit, continuing items
    42-100). On Linux the Mac app size
    setting -- `GET`/`POST
    /api/settings/ui-scale` -- answers
    `{"setting":"<auto|percent>",
    "scale":100}` with the setting
    escaped, reads an empty POST body as
    "auto", and answers `{"ok":true}`.
    The Manager posts exactly the select
    values, but a script posting
    "auto\n" (echo) or an empty body
    worked on Linux and was a bare 400
    `{"ok":false}` -- no error field, the
    last one in the Windows daemon -- on
    Windows, which demanded the exact
    body; "125\n" slipped through atoi,
    so the two spellings of the same
    request disagreed, and the GET
    interpolated the setting unescaped.
    Both daemons now parse and answer
    through the shared header-only
    `lsm/ui_scale_answers.hpp` (Linux
    bytes unchanged, including its fixed
    `scale:100`); Windows keeps reporting
    its real scale and its `windows` DPI
    field after the Linux fields, and
    keeps rejecting percents outside
    50-300 (the display-scale endpoint's
    0.5-3 range), now carrying the
    error. Pinned by both-OS
    `lsm_ui_scale_answers_tests` and a
    contract test. Linux
    behaviour/strings unchanged, no host
    `sh`/WSL2 added. Real-hardware
    ui-scale answers 🔬.

102. ✅ Windows daemon error
    answers follow the Linux contract
    (endpoint/CLI audit, continuing items
    42-101). On Linux an app-icon
    request naming an invalid VM
    (`GET /api/apps/icon?vm=...`) is a
    400 `{"ok":false,"error":"invalid
    VM name"}` -- the same answer every
    other per-VM apps route gives --
    and a cancelled picker (`POST
    /api/dialog/pick-app`, or `POST
    /api/setup/storage` with no path, so
    the daemon opens its folder picker)
    answers `{"ok":false,
    "cancelled":true,"error":"..."}`
    naming the cancel / missing-picker
    remedy. The Windows icon route was
    the only per-VM apps route without
    the 400, answering an empty 404
    indistinguishable from a missing
    icon, and both Windows pickers
    answered a bare
    `{"ok":false,"cancelled":true}`, so
    a caller could not tell a cancel
    from a picker that never opened.
    Both daemons now answer through the
    shared header-only
    `lsm/daemon_error_answers.hpp`
    (Linux bytes unchanged, including
    its zenity/kdialog wording; the
    Windows picker is the native dialog,
    so its wording drops the Linux
    picker names but keeps the shape and
    the type-the-path remedy). Pinned by
    both-OS
    `lsm_daemon_error_answers_tests` and
    a contract test. Linux
    behaviour/strings unchanged, no host
    `sh`/WSL2 added. Real-hardware
    icon/picker answers 🔬.


103. ✅ Windows CLI usage exit code
    follows the Linux contract
    (endpoint/CLI audit, continuing items
    42-102). On Linux an unknown
    top-level command -- and a known
    command missing its required
    argument (`lsm launch` with no
    bundle id, `lsm inspect` with no
    path), which falls through to the
    same usage print -- exits 2, the
    usage-error code every subcommand
    handler on both OSes already
    returns for bad arguments, while
    `help`/`--help`/`-h` and no command
    exit 0. The Windows CLI printed the
    same usage but exited 1, the
    runtime-failure code, so a script
    could not tell a typo'd command
    from a command that ran and
    failed. Both CLIs now decide
    through the shared header-only
    `lsm/cli_usage_answers.hpp` (Linux
    behaviour unchanged; Windows keeps
    its extra `--version`/`version`
    command, answered before the usage
    fall-through). Pinned by both-OS
    `lsm_cli_usage_answers_tests` and a
    contract test. Linux
    behaviour/strings unchanged, no host
    `sh`/WSL2 added. Real-hardware CLI
    usage exit 🔬.


104. ✅ Windows update status
    answer follows the Linux contract
    (endpoint/CLI audit, continuing items
    42-103). On Linux
    `GET /api/update/status` answers
    current/latest/available/checking/
    installing/automatic/winget, then
    `platform:"linux"`, then `error`
    and `checked_at`, with the Linux
    escaping (a newline in the error
    becomes \n). The Windows updater
    answered the same fields without
    `platform`, with `checked_at`
    before `error`, and dropped
    control characters instead of
    escaping them, so the two
    daemons' status JSON did not have
    the same shape. Both updaters now
    build the answer through the
    shared header-only
    `lsm/update_status_answers.hpp`
    (Linux bytes unchanged, including
    its hardcoded installing/winget
    false; Windows keeps its real
    installing/winget values and
    answers `platform:"windows"`).
    Pinned by both-OS
    `lsm_update_status_answers_tests`
    and a contract test. Linux
    behaviour/strings unchanged, no host
    `sh`/WSL2 added. Real-hardware
    update status answer 🔬.

105. ✅ Windows SMBIOS apply
    request follows the Linux contract
    (endpoint/CLI audit, continuing items
    42-104). On Linux
    `POST /api/smbios/apply` and
    `POST /api/smbios/esp-apply` read
    the key=value body by presence: a
    `model=` line generates the identity
    for that model (an empty or unknown
    model is a 400), and each
    `product=`/`serial=`/`mlb=`/`uuid=`/
    `rom=`/`board_product=` line
    overrides the generated value even
    when empty, so a field can be
    cleared. The Windows daemon read
    the same body by non-empty value
    instead: `model=` was skipped, an
    unknown model was a 409 (the
    apply-failure code) instead of
    Linux's 400, and an empty override
    kept the generated value instead of
    clearing it, so the same request
    produced a different identity on
    Windows. Both daemons now build the
    identity and the success answer
    through the shared header-only
    `lsm/smbios_apply_answers.hpp`
    (Linux bytes unchanged; Windows
    keeps its `vm=` targeting, trimmed
    key=value parsing and read-back
    500). Pinned by both-OS
    `lsm_smbios_apply_answers_tests`
    and a contract test. Linux
    behaviour/strings unchanged, no host
    `sh`/WSL2 added. Real-hardware
    SMBIOS apply answer 🔬.

106. ✅ Windows daemon JSON string
    fields follow the Linux contract
    (endpoint/CLI audit, continuing items
    42-105). On Linux every endpoint
    that reads a string field from a
    JSON request body (storage path,
    VM name, account fields, SIP
    `apply_when`, stream input text,
    ...) decodes the JSON escapes:
    `\n`, `\t` and `\r` become the
    control characters and `\uXXXX`
    becomes UTF-8, so a script that
    sends ASCII-escaped JSON (Python
    `json.dumps` by default) names
    the same folder or VM as the
    Manager's raw UTF-8, and a
    non-string value reads as empty.
    The Windows daemon had its own
    reader that copied the character
    after a backslash verbatim (`\n`
    read as "n", `\u30c7` as
    "u30c7") and, for a non-string
    value, skipped ahead to the next
    string in the body and returned
    that instead, so the same request
    could validate a different
    folder, select a different VM or
    read a password field as present
    on Windows. Both daemons now read
    string fields through the shared
    header-only
    `lsm/daemon_json_string.hpp`
    (the Linux reader verbatim,
    quirks included: an invalid
    `\u` escape emits nothing and
    skips four characters, a
    surrogate pair encodes as two
    three-byte sequences). Pinned by
    both-OS
    `lsm_daemon_json_string_tests`
    and a contract test. Linux
    behaviour/strings unchanged, no
    host `sh`/WSL2 added.
    Real-hardware daemon JSON field
    answers 🔬.


107. ✅ Windows daemon query strings
    follow the Linux contract
    (endpoint/CLI audit, continuing items
    42-106). On Linux a query value is
    percent-decoded only when both
    characters after '%' are hex digits
    ('+' reads as a space); anything
    else stays literal and the key is
    matched literally, so '?name=%zz'
    names the VM "%zz" and
    '?%6eame=X' selects nothing. The
    Windows daemon decoded the key as
    well and fed the two characters
    after '%' to std::stoi unchecked:
    '%zz' threw out of the request
    handler and '%2G' silently read as
    byte 0x02, so the same request
    could kill the daemon or select a
    different VM, path or app than on
    Linux. Both daemons now read query
    strings through the shared
    header-only `lsm/daemon_query.hpp`
    (the Linux reader verbatim).
    Pinned by both-OS
    `lsm_daemon_query_tests` and a
    contract test. Linux
    behaviour/strings unchanged, no
    host `sh`/WSL2 added.
    Real-hardware daemon query answers
    🔬.

108. ✅ Windows daemon JSON boolean/
    number fields follow the Linux
    contract (endpoint/CLI audit,
    continuing items 42-107). On Linux
    a boolean field (`agent_iso`,
    `include_runtime`) is read by
    scanning the first four characters
    after the colon for "true"/"false",
    so a stringly typed
    `"agent_iso":"false"` still
    disables the option, and a number
    field (`cpus`, `memory_mib`) that
    overflows long long falls back to
    the default. The Windows daemon
    had its own readers: a quoted
    "false" read as the fallback (the
    agent ISO stayed mounted, the
    export still included the
    runtime), exactly four spaces
    before true read as true where
    Linux falls back, and an
    overflowing cpus/memory_mib
    saturated to LLONG_MAX and was
    rejected as out of range where
    Linux proceeds with the default.
    Both daemons now read boolean and
    number fields through the shared
    header-only
    `lsm/daemon_json_value.hpp` (the
    Linux readers verbatim). Pinned by
    both-OS
    `lsm_daemon_json_value_tests` and
    a contract test. Linux
    behaviour/strings unchanged, no
    host `sh`/WSL2 added.
    Real-hardware daemon JSON field
    answers 🔬.

109. ✅ Windows daemon HTTP request
    parsing follows the Linux
    contract (endpoint/CLI audit,
    continuing items 42-108). On
    Linux a request is read until
    the header terminator within a
    128 KiB header budget (past
    that, 431 "headers too large";
    a connection that dies or
    stalls mid-headers for 15 s is
    closed without running a
    handler), then exactly
    Content-Length body bytes are
    read, with the length taken
    from the header of that exact
    name (case-insensitive, the
    last valid value wins, an
    invalid or overflowing value
    keeps the previous one). The
    Windows daemon had its own
    reader: it searched the whole
    header block for the substring
    "content-length:" (an
    X-Content-Length header, a
    header value or the request
    target mentioning it won over
    the real header, and the first
    match won), saturated an
    overflowing length instead of
    ignoring it, capped headers
    and body together at 256 KiB
    (a larger body was silently
    truncated, oversized headers
    ran the handler with an empty
    body instead of answering
    431), gave up after 2 s, and
    ran the handler on a partial
    request when the connection
    died mid-headers, so the same
    request could run a different
    action, or run at all, on
    Windows. Both daemons now
    parse the request head through
    the shared header-only
    `lsm/daemon_http_request.hpp`
    (the Linux parser verbatim)
    and share the header budget,
    the 431 answer and the receive
    timeout. Pinned by both-OS
    `lsm_daemon_http_request_tests`
    and a contract test. Linux
    behaviour/strings unchanged,
    no host `sh`/WSL2 added.
    Real-hardware daemon HTTP
    request answers 🔬.

110. ✅ Windows daemon arguments follow
    the Linux contract (endpoint/CLI
    audit, continuing items 42-109).
    On Linux `lsmd --root <dir>
    --port <n>` (also forwarded by
    `lsm daemon --root <dir> --port
    <n>`) serves that root on that
    port: the last occurrence wins, a
    flag with no following value is
    ignored, the value is consumed
    even when it looks like another
    flag, unknown arguments are
    ignored, and the port is
    std::stoi narrowed to uint16_t.
    The Windows daemon took no
    arguments at all, so the same
    command silently served the
    default root on the default port
    instead -- a daemon meant for an
    isolated root could act on the
    user's real VM. Both daemons now
    parse the arguments through the
    shared header-only
    `lsm/daemon_args.hpp` (the Linux
    parser verbatim); Windows also
    records an explicit root/port in
    the environment so its root/port
    resolvers and child processes
    follow the same choice. Pinned
    by both-OS `lsm_daemon_args_tests`
    and a contract test. Linux
    behaviour/strings unchanged, no
    host `sh`/WSL2 added.
    Real-hardware daemon argument
    handling 🔬.

111. ✅ Windows daemon HTTP response
    head follows the Linux contract
    (endpoint/CLI audit, continuing
    items 42-110). On Linux every
    daemon answer is "HTTP/1.1
    <code> X" with Content-Length
    first, a default Content-Type of
    "application/json;
    charset=utf-8", and CORS limited
    to the Manager origin
    (http://127.0.0.1:<manager port>,
    methods GET, POST, OPTIONS).
    The Windows daemon built its own
    head: a spelled-out reason
    phrase, Content-Type first with
    a charset-less
    "application/json" default (so a
    client decoding the body as text
    could mangle the UTF-8 in VM/app
    names), Access-Control-Allow-
    Origin "*" (any web page the
    user had open could read the
    daemon's answers cross-origin),
    and DELETE among the allowed
    methods even though no route
    answers it. Both daemons now
    build the response through the
    shared header-only
    `lsm/daemon_http_response.hpp`
    (the Linux head verbatim); the
    Manager is served from the
    daemon's own origin, so the
    narrower CORS changes nothing
    for it, and the origin port
    follows an explicit --port
    (item 110). Pinned by both-OS
    `lsm_daemon_http_response_tests`
    and a contract test. Linux
    behaviour/strings unchanged, no
    host `sh`/WSL2 added.
    Real-hardware daemon HTTP
    response head 🔬.

112. ✅ Windows daemon /ui/ static
    files follow the Linux contract
    (endpoint/CLI audit, continuing
    items 42-111). On Linux GET
    /ui/<name> serves one flat file
    of the Manager UI folder: a name
    containing ".." or "/" is a 400
    "bad ui path", the type comes
    from the extension (.css/.js/
    .png, else application/
    octet-stream), and a missing or
    empty file is a 404 text/plain
    "UI file not found: <name>".
    The Windows daemon served nested
    paths under the UI folder, typed
    .svg/.webp as images, answered a
    missing file with the
    unknown-route JSON, and answered
    a missing or empty setup.js/
    styles.css/app.js with 200 and an
    empty body, so a broken install
    looked like a blank Manager
    instead of a missing file. Both
    daemons now decide the name, type
    and error answers through the
    shared header-only
    `lsm/daemon_ui_file.hpp` (the
    Linux rules verbatim); Windows
    keeps its WSM branding rewrite of
    .js/.html bodies and its HTML
    page for a missing index/setup,
    and a backslash, colon or
    trailing dot/space in the name
    takes the same 404 instead of
    naming a nested, alternate-stream
    or stripped file. Pinned by
    both-OS `lsm_daemon_ui_file_tests`
    and a contract test. Linux
    behaviour/strings unchanged, no
    host `sh`/WSL2 added.
    Real-hardware daemon /ui/ static
    files 🔬.

113. ✅ Windows setup plan
    answer follows the Linux
    contract (endpoint/CLI audit,
    continuing items 42-112). On
    Linux `GET /api/setup/plan`
    carries both readiness
    spellings -- `whpx_ready` and
    `kvm_ready`, the same value --
    then the macOS name, sizes,
    drive, storage path, estimate,
    VM name, resources, display
    mode and the storage object,
    with the Linux escaping
    (quote, backslash, newline and
    carriage return; a tab or
    another control character
    stays raw). The Windows daemon
    answered the same fields
    without `kvm_ready` and
    escaped its strings its own
    way (a carriage return or a
    control character dropped, a
    tab escaped), so the two
    daemons' plan JSON did not
    have the same shape. Both
    daemons now build the answer
    through the shared header-only
    `lsm/setup_plan_answers.hpp`
    (the Linux bytes verbatim);
    Windows keeps its real
    `drive_kind`/`fast_drive`
    values, where Linux answers
    the empty kind and no fast
    drive. Pinned by both-OS
    `lsm_setup_plan_answers_tests`
    and a contract test. Linux
    behaviour/strings unchanged,
    no host `sh`/WSL2 added.
    Real-hardware setup plan
    answer 🔬.

114. ✅ Windows daemon runtime
    command answers follow the
    Linux contract (endpoint/CLI
    audit, continuing items
    42-113). On Linux
    `/api/runtime/doctor|list|
    show|command` (and the
    `/api/reims/*` compat
    aliases) answer
    `{"ok":...,"exit_code":N,
    "output":"..."}` with the
    Linux escaping (quote,
    backslash, newline and
    carriage return; a tab or
    another control character
    stays raw), so the runtime
    tool's own output -- CRLF
    line ends and tabbed tables
    included -- reaches the
    caller as printed, and a
    missing runtime is a 409
    naming the Linux installer
    script. The Windows daemon
    built the same fields but
    escaped the output its own
    way (a carriage return or a
    control character dropped, a
    tab escaped), so the same
    command's output did not
    read back the same on
    Windows. Both daemons now
    classify the endpoint, build
    the runtime arguments
    (doctor/list take no VM,
    show/command name it) and
    build the answer through the
    shared header-only
    `lsm/runtime_command_answers.hpp`
    (the Linux bytes verbatim);
    Linux still rebrands the
    output to LSM first, and
    Windows keeps its GET
    requirement, its VM-name
    validation and its WSM Setup
    not-installed remedy. Pinned
    by both-OS
    `lsm_runtime_command_answers_tests`
    and a contract test. Linux
    behaviour/strings unchanged,
    no host `sh`/WSL2 added.
    Real-hardware runtime
    command answers 🔬.

115. ✅ Windows VM install
    catalog answer follows the
    Linux contract (endpoint/CLI
    audit, continuing items
    42-114). On Linux
    `GET /api/vm/install/catalog`
    answers `ok`, `free_bytes`,
    `storage_path`,
    `existing_vms` and the `os`
    catalog (id, label, version,
    support, installable,
    suggested_name,
    required_bytes, smbios, cpu,
    gpu, guest_agent, route,
    note, macrecovery_command
    and, for planned releases,
    the legacy_profile object)
    with the Linux escaping
    (quote, backslash, newline
    and carriage return; a tab
    or another control character
    stays raw). The Windows
    daemon built the same fields
    but escaped its strings its
    own way (a carriage return
    or a control character
    dropped, a tab escaped), so
    a storage path or VM name
    containing those bytes did
    not read back the same on
    Windows. Both daemons now
    build the answer through the
    shared header-only
    `lsm/vm_install_catalog_answers.hpp`
    (the Linux bytes verbatim);
    each keeps its own Golden
    Gate required-bytes figure
    (the Linux root-aware one,
    the Windows env-aware one).
    Pinned by both-OS
    `lsm_vm_install_catalog_answers_tests`
    and a contract test. Linux
    behaviour/strings unchanged,
    no host `sh`/WSL2 added.
    Real-hardware VM install
    catalog answer 🔬.

116. ✅ Windows USB devices
    answer follows the Linux
    contract (endpoint/CLI
    audit, continuing items
    42-115). On Linux
    `GET /api/usb/devices`
    answers each device with
    bus, address, vendor,
    product, kind, name,
    manufacturer, serial,
    speed, port, key, writable,
    selected and attached (plus
    error when the last attach
    failed), keeps a remembered
    selection whose device is
    absent listed with
    present:false, and closes
    with permission_needed, all
    with the Linux escaping
    (quote, backslash, newline
    and carriage return; a tab
    or another control character
    stays raw). The Windows
    daemon swapped vendor and
    product, omitted speed and
    port, added present:true to
    plugged-in devices, left
    kind unescaped and escaped
    its other strings its own
    way (a carriage return or a
    control character dropped, a
    tab escaped), so the same
    device did not read back the
    same on Windows. Both
    daemons now build the answer
    through the shared
    header-only
    `lsm/usb_devices_answers.hpp`
    (the Linux bytes verbatim);
    Windows passes empty
    speed/port (no sysfs),
    writable:true and
    permission_needed:false, as
    before. Pinned by both-OS
    `lsm_usb_devices_answers_tests`
    and a contract test. Linux
    behaviour/strings unchanged,
    no host `sh`/WSL2 added.
    Real-hardware USB devices
    answer 🔬.

117. ✅ Windows VM settings
    answer follows the Linux
    contract (endpoint/CLI
    audit, continuing items
    42-116). On Linux
    `GET /api/vm/settings`
    answers name/current/state/
    running/headless, display
    mode, rootless backend/
    scale, guest performance,
    cpu pinning, guest
    resolution/refresh, host/
    effective scale, guest
    density, monitors, cpus/
    memory, disk path/size/
    format, smbios, sip, agent
    ISO, guest session, import
    origin/phase/files, delete
    inspection and per-setting
    applies, with the Linux
    escaping (quote, backslash,
    newline and carriage
    return; a tab or another
    control character stays
    raw), and the delete block
    reads running only when
    the inspection itself
    succeeded. The Windows
    daemon escaped its strings
    its own way (a carriage
    return or a control
    character dropped, a tab
    escaped) and fell back to
    the VM's running flag when
    the delete inspection
    failed, so the same VM did
    not read back the same on
    Windows. Both daemons now
    build the answer through
    the shared header-only
    `lsm/vm_settings_answers.hpp`
    (the Linux bytes verbatim);
    Windows keeps its own
    backend/applies/install-
    route values, its scale
    formatting and its sorted
    imported-file order. Pinned
    by both-OS
    `lsm_vm_settings_answers_tests`
    and a contract test. Linux
    behaviour/strings unchanged,
    no host `sh`/WSL2 added.
    Real-hardware VM settings
    answer 🔬.

118. ✅ Windows VM export/delete
    answers follow the Linux
    contract (endpoint/CLI
    audit, continuing items
    42-117). On Linux
    `GET /api/vm/export-info`
    answers name, source/dest
    dirs, required/free bytes,
    include_runtime, running
    and warnings,
    `POST /api/vm/export`
    answers dest_dir and
    required/free bytes,
    `GET /api/vm/export/progress`
    answers active/running/
    ready/failed, vm_name,
    dest_dir, title, detail,
    error and elapsed_sec, and
    `GET /api/vm/delete-info`
    answers name, path, bytes,
    running, current and
    warnings, all with the
    Linux escaping (quote,
    backslash, newline and
    carriage return; a tab or
    another control character
    stays raw). The Windows
    daemon answered the same
    fields in the same order
    but escaped its strings its
    own way (a carriage return
    or a control character
    dropped, a tab escaped), so
    a path or warning carrying
    one did not read back the
    same on Windows. Both
    daemons now build the
    answers through the shared
    header-only
    `lsm/vm_export_delete_answers.hpp`
    (the Linux bytes verbatim);
    each keeps its own
    inspection and running
    decision. Pinned by both-OS
    `lsm_vm_export_delete_answers_tests`
    and a contract test. Linux
    behaviour/strings unchanged,
    no host `sh`/WSL2 added.
    Real-hardware VM
    export/delete answers 🔬.

119. ✅ Windows VM SIP
    answers follow the Linux
    contract (endpoint/CLI
    audit, continuing items
    42-118). On Linux
    `GET /api/vm/sip` answers
    the VM name and the sip
    status object (ok, error,
    csr value/hex, csr_present,
    profile, boot_args,
    running, temporary/pending
    flags, pending/original
    csr hex, original_boot_args,
    backup_path, can_restore,
    options, applies; the same
    object the VM settings
    answer embeds),
    `POST /api/vm/sip` answers
    the queued or applied
    (backup_path) result,
    `POST /api/vm/sip/restore`
    answers the queued or
    restored result, and
    apply_when=now on a running
    VM is the 409 needs_stop
    refusal, all with the
    Linux escaping (quote,
    backslash, newline and
    carriage return; a tab or
    another control character
    stays raw). The Windows
    daemon answered the same
    fields in the same order
    but escaped its strings its
    own way (a carriage return
    or a control character
    dropped, a tab escaped), so
    a boot_args, backup_path or
    error carrying one did not
    read back the same on
    Windows. Both daemons now
    build the answers through
    the shared header-only
    `lsm/vm_sip_answers.hpp`
    (the Linux bytes verbatim);
    each keeps its own
    OpenCore inspection and
    running decision. Pinned by
    both-OS
    `lsm_vm_sip_answers_tests`
    and a contract test. Linux
    behaviour/strings unchanged,
    no host `sh`/WSL2 added.
    Real-hardware VM SIP
    answers 🔬.

120. ✅ Windows VM delete
    answers follow the Linux
    contract (endpoint/CLI
    audit, continuing items
    42-119). On Linux
    `POST /api/vm/delete`
    answers the deleted VM
    (deleted, bytes,
    was_current, current,
    remaining, warnings) and a
    running VM without
    stop_if_running is the 409
    needs_stop refusal, both
    with the Linux escaping
    (quote, backslash, newline
    and carriage return; a tab
    or another control
    character stays raw). The
    Windows daemon answered the
    same fields in the same
    order (plus its
    restart_required field
    after current, as the
    served VM only changes at
    the next daemon start) but
    escaped its strings its own
    way (a carriage return or
    a control character
    dropped, a tab escaped), so
    a name or warning carrying
    one did not read back the
    same on Windows. Both
    daemons now build the
    answers through the shared
    header-only
    `lsm/vm_export_delete_answers.hpp`
    (the Linux bytes verbatim;
    restart_required is passed
    in only on Windows); each
    keeps its own stop and
    cleanup mechanics. Pinned
    by both-OS
    `lsm_vm_export_delete_answers_tests`
    and a contract test. Linux
    behaviour/strings
    unchanged, no host
    `sh`/WSL2 added.
    Real-hardware VM delete
    answers 🔬.

121. ✅ Windows agent-ISO/disk
    answers follow the Linux
    contract (endpoint/CLI
    audit, continuing items
    42-120). On Linux
    `POST /api/vm/agent-iso`
    answers the action and
    script output with the
    install routes (SSH first,
    then the ISO),
    `POST /api/disk/import`
    answers mode, output,
    wrapped, note,
    imported_state_recorded,
    the agent_iso block, a
    next_step naming both the
    SSH and ISO routes, and
    info, and
    `POST /api/disk/resize`
    answers the note, all with
    the Linux escaping (quote,
    backslash, newline and
    carriage return; a tab or
    another control character
    stays raw). The Windows
    daemon answered the same
    fields in the same order
    but escaped its strings its
    own way (a carriage return
    or a control character
    dropped, a tab escaped),
    listed the ISO route first
    with different SSH wording,
    and its import next_step
    named only the ISO route,
    so CRLF/tabbed script
    output and paths did not
    read back the same and the
    SSH route was missing from
    the import guidance. Both
    daemons now build the
    answers through the shared
    header-only
    `lsm/disk_answers.hpp`
    (the Linux bytes verbatim,
    with each OS's own
    SSH-target environment name
    passed in:
    `LSM_GUEST_SSH_TARGET` on
    Linux,
    `WSM_GUEST_SSH_TARGET` on
    Windows); each keeps its
    own ISO/import/resize
    mechanics. Pinned by
    both-OS
    `lsm_disk_answers_tests`
    and a contract test. Linux
    behaviour/strings
    unchanged, no host
    `sh`/WSL2 added.
    Real-hardware agent-ISO/
    disk answers 🔬.

122. ✅ Windows VM select
    answers follow the Linux
    contract (endpoint/CLI
    audit, continuing items
    42-121). On Linux
    `POST /api/vm/select`
    answers ok and current
    with the Linux escaping
    (quote, backslash, newline
    and carriage return; a tab
    or another control
    character stays raw). The
    Windows daemon answered the
    same fields in the same
    order but escaped its
    strings its own way (a
    carriage return or a
    control character dropped,
    a tab escaped), so a VM
    name carrying one did not
    read back the same on
    Windows. Both daemons now
    build the answers through
    the shared header-only
    `lsm/vm_select_answers.hpp`
    (the Linux bytes
    verbatim); Windows keeps
    its 409 restart_required
    answer (error, current,
    selected, restart_required)
    for selecting another VM,
    as the daemon still serves
    one VM at a time and live
    switching stays excluded.
    Pinned by both-OS
    `lsm_vm_select_answers_tests`
    and a contract test. Linux
    behaviour/strings
    unchanged, no host
    `sh`/WSL2 added.
    Real-hardware VM select
    answers 🔬.

123. ✅ Windows apps
    shortcut/remove answers
    follow the Linux contract
    (endpoint/CLI audit,
    continuing items 42-122). On
    Linux `POST
    /api/apps/shortcut` answers
    ok, path and vm_name, `POST
    /api/apps/remove` answers ok
    and vm_name, and the
    invalid-VM, not-registered
    and create-failed refusals
    answer ok and error, all
    with the Linux escaping
    (quote, backslash, newline
    and carriage return; a tab
    or another control character
    stays raw). The Windows
    daemon answered the same
    fields in the same order but
    escaped its strings its own
    way (a carriage return or a
    control character dropped, a
    tab escaped), so a shortcut
    path or VM name carrying one
    did not read back the same
    on Windows. Both daemons now
    build the answers through
    the shared header-only
    `lsm/apps_shortcut_remove_answers.hpp`
    (the Linux bytes verbatim);
    Windows keeps its 409
    refusal for a shortcut
    naming another VM, as the
    daemon still serves one VM
    at a time and live switching
    stays excluded. Pinned by
    both-OS
    `lsm_apps_shortcut_remove_answers_tests`
    and a contract test. Linux
    behaviour/strings unchanged,
    no host `sh`/WSL2 added.
    Real-hardware apps
    shortcut/remove answers 🔬.

124. ✅ Windows setup storage
    answers follow the Linux
    contract (endpoint/CLI
    audit, continuing items
    42-123). On Linux
    `POST /api/setup/storage/validate`
    answers ok and storage (the
    failure also carries error
    first), `POST /api/setup/storage`
    answers ok, storage_path and
    storage, and `POST
    /api/setup/import/inspect`
    (also `/api/vm/import/inspect`)
    answers ok, kind and
    candidates, or ok, kind,
    info and required_bytes,
    both followed by storage and
    storage_path; the empty-path
    and inspect/change refusals
    answer ok and error, all
    with the Linux escaping
    (quote, backslash, newline
    and carriage return; a tab
    or another control character
    stays raw). The Windows
    daemon answered the same
    fields in the same order but
    escaped its strings its own
    way (a carriage return or a
    control character dropped, a
    tab escaped), so a storage
    path or error carrying one
    did not read back the same
    on Windows. Both daemons now
    build the answers through
    the shared header-only
    `lsm/setup_storage_answers.hpp`
    (the Linux bytes verbatim);
    each keeps its own storage
    inspection, picker, busy
    guard and switch mechanics,
    and the storage, candidates
    and info objects keep coming
    from their shared builders.
    Pinned by both-OS
    `lsm_setup_storage_answers_tests`
    and a contract test. Linux
    behaviour/strings unchanged,
    no host `sh`/WSL2 added.
    Real-hardware setup storage
    answers 🔬.

125. ✅ Windows path answers
    follow the Linux contract
    (endpoint/CLI audit,
    continuing items 42-124).
    On Linux
    `POST /api/diagnostics/export`
    and the success answer of
    `POST /api/dialog/pick-app`
    both answer ok and path,
    with the Linux escaping
    (quote, backslash, newline
    and carriage return; a tab
    or another control character
    stays raw). The Windows
    daemon answered the same
    fields in the same order but
    escaped its path its own
    way (a carriage return or a
    control character dropped,
    a tab escaped), so a path
    carrying one did not read
    back the same on Windows.
    Both daemons now build the
    answers through the shared
    header-only
    `lsm/path_answers.hpp`
    (the Linux bytes verbatim);
    each keeps its own export
    and picker mechanics, the
    Windows diagnostics failure
    still answers ok false, and
    the picker cancelled answer
    stays with item 102. Pinned
    by both-OS
    `lsm_path_answers_tests`
    and a contract test. Linux
    behaviour/strings unchanged,
    no host `sh`/WSL2 added.
    Real-hardware path answers
    🔬.

126. ✅ Windows VM install answers
    follow the Linux contract
    (endpoint/CLI audit,
    continuing items 42-125).
    On Linux the success answer
    of `POST /api/vm/install`
    carries ok, vm_name and
    progress="/api/setup/progress",
    with the Linux escaping
    (quote, backslash, newline
    and carriage return; a tab
    or another control character
    stays raw), and the success
    answer of
    `POST /api/guest/offline-repair`
    carries ok, repair="started"
    and the same progress. The
    Windows daemon answered the
    same fields in the same
    order but escaped its
    vm_name its own way (a
    carriage return or a
    control character dropped,
    a tab escaped), so a VM name
    carrying one did not read
    back the same on Windows,
    and built the repair answer
    as a literal string. Both
    daemons now build the
    answers through the shared
    header-only
    `lsm/vm_install_answers.hpp`
    (the Linux bytes verbatim);
    each keeps its own install
    and repair mechanics, error
    answers and status codes.
    Pinned by both-OS
    `lsm_vm_install_answers_tests`
    and a contract test. Linux
    behaviour/strings unchanged,
    no host `sh`/WSL2 added.
    Real-hardware VM install
    answers 🔬.

127. ✅ Windows daemon error answers
    follow the Linux contract
    (endpoint/CLI audit,
    continuing items 42-126).
    On Linux every route refusal
    built through err_json() is
    {"ok":false,"error":"..."}
    with the Linux escaping
    (quote, backslash, newline
    and carriage return; a tab
    or another control character
    stays raw). The Windows
    daemon built the same shape
    but escaped its message its
    own way (a carriage return
    or a control character
    dropped, a tab escaped), in
    its err_json lambda and in
    the inline copies of it
    (first-boot repair,
    guest-session refusal/verify,
    resources, update install,
    fs/open), so an error
    carrying one (tool output,
    a path, a VM name) did not
    read back the same on
    Windows. Both daemons now
    build the answer through
    the shared header-only
    `lsm/daemon_error_answers.hpp`
    (the Linux bytes verbatim);
    each keeps its own error
    texts and status codes.
    Pinned by both-OS
    `lsm_daemon_error_answers_tests`
    and a contract test. Linux
    behaviour/strings unchanged,
    no host `sh`/WSL2 added.
    Real-hardware daemon error
    answers 🔬.


128. ✅ Windows daemon misc answers
    follow the Linux contract
    (endpoint/CLI audit,
    continuing items 42-127).
    On Linux the virtual-HDD
    settings answer
    (POST /api/vm/settings with
    hdd_gib) and the storage
    answer (GET /api/system/storage)
    carry the Linux escaping
    (quote, backslash, newline
    and carriage return; a tab
    or another control character
    stays raw). The Windows
    daemon answered the same
    fields in the same order
    but escaped its strings its
    own way (a carriage return
    or a control character
    dropped, a tab escaped), in
    those two answers and in
    its Windows-only extras:
    the import progress
    ready/failed/source_kind
    fields, the VM status
    legacy_state/headless/
    reims_vgpu/compositor_gpu/
    audio_device fields, the
    setup frame error, and the
    stream input-test action
    echo; its storage bus was
    not escaped at all. Both
    daemons now build the
    answers through the shared
    header-only
    `lsm/daemon_misc_answers.hpp`
    (the Linux bytes verbatim);
    each keeps its own values,
    mechanics and status codes,
    and the Windows
    json_escape_str is gone.
    Pinned by both-OS
    `lsm_daemon_misc_answers_tests`
    and a contract test. Linux
    behaviour/strings unchanged,
    no host `sh`/WSL2 added.
    Real-hardware daemon misc
    answers 🔬.

129. ✅ Windows share answers
    follow the Linux contract
    (endpoint/CLI audit,
    continuing items 42-128).
    On Linux GET /api/share
    answers enabled/mac_path/
    guest_url with the Linux
    escaping (quote, backslash,
    newline and carriage
    return; a tab or another
    control character stays
    raw), the guest_url empty
    when its WebDAV server is
    not up, and POST /api/share
    answers ok/enabled. The
    Windows daemon answered
    the POST the same way but
    its GET dropped the
    guest_url field entirely,
    so a client reading the
    share state the Linux way
    found no guest mount URL
    on Windows. Both daemons
    now build the answers
    through the shared
    header-only
    `lsm/share_answers.hpp`
    (the Linux bytes verbatim);
    each keeps its own
    mac_path value (~/Linux,
    ~/Windows), share mechanics
    and status codes. Pinned by
    both-OS
    `lsm_share_answers_tests`
    and a contract test. Linux
    behaviour/strings unchanged,
    no host `sh`/WSL2 added.
    Real-hardware share
    answers 🔬.

130. ✅ Windows app launch
    invalid-VM refusal follows
    the Linux contract
    (endpoint/CLI audit,
    continuing items 42-129).
    On Linux POST
    /api/apps/launch validates
    the named VM first: an
    invalid name is a 400
    {"ok":false,"error":
    "invalid VM name"}, the
    answer every per-VM apps
    route gives, and a valid
    name launches in that VM.
    The Windows daemon serves
    one VM at a time, so a
    valid name naming another
    VM keeps its 409
    restart_required answer,
    but it never validated the
    name: an invalid name fell
    into that 409, telling the
    caller to select and
    restart into a VM that
    cannot exist (the install
    and add-builtin routes
    already validate before
    their restart_required
    answer). Both daemons now
    decide through the shared
    header-only
    `lsm/app_launch_status.hpp`
    gate (invalid first; Linux
    passes served=true, so its
    behaviour/bytes are
    unchanged), and the 400
    answer is the Linux bytes
    verbatim. Pinned by both-OS
    `lsm_app_launch_status_tests`
    and a contract test. Linux
    behaviour/strings unchanged,
    no host `sh`/WSL2 added.
    Real-hardware app launch
    refusal 🔬.

131. ✅ Windows daemon route
    methods follow the Linux
    contract (endpoint/CLI
    audit, continuing items
    42-130). On Linux a group
    of read routes is matched
    on the path alone -- any
    method (OPTIONS is answered
    204 before routing on both
    daemons) reads health,
    system, system storage,
    setup plan, guest
    permissions, the VM
    list/status/log/cmdline,
    the app install status, the
    update status, USB devices,
    the SMBIOS
    models/generate/show/
    esp-show answers, disk
    inspect and stream status
    -- and the settings routes
    and share write on POST
    and answer their read
    answer for every other
    method. The Windows daemon
    required GET for all of
    them, so the same request
    with another method (a
    script probing health with
    POST, a PUT reading a
    setting back) was a 404
    unknown route on Windows
    and the read answer on
    Linux. Both daemons now
    classify the routes through
    the shared header-only
    `lsm/daemon_route_methods.hpp`
    (the Linux path list
    verbatim); each keeps its
    own handlers, answers and
    status codes, and the
    method-specific routes
    (including the runtime
    command GET requirement,
    item 114) are unchanged.
    Pinned by both-OS
    `lsm_daemon_route_methods_tests`
    and a contract test. Linux
    behaviour/strings unchanged,
    no host `sh`/WSL2 added.
    Real-hardware daemon route
    methods 🔬.


132. ✅ Windows compositor
    test-window answers follow
    the Linux contract
    (endpoint/CLI audit,
    continuing items 42-131).
    On Linux POST
    /api/compositor/test-window
    answers {"ok":true} once
    the synthetic rootless
    window is created, and a
    failure to start the
    compositor or create the
    window is a 409
    {"ok":false,"error":"..."}
    carrying why. The Windows
    daemon ignored the
    create_or_update_window
    result entirely and
    answered a failed frame
    present with 200
    {"ok":false} and no error,
    so a script probing the
    rootless surface could not
    tell a broken compositor
    from a working one by the
    status code, and got no
    reason either way. Both
    daemons now answer through
    the shared header-only
    `lsm/compositor_test_answers.hpp`
    (the Linux bytes verbatim,
    close-test included); each
    keeps its own window
    mechanics and error texts.
    Pinned by both-OS
    `lsm_compositor_test_answers_tests`
    and a contract test. Linux
    behaviour/strings unchanged,
    no host `sh`/WSL2 added.
    Real-hardware compositor
    test-window answers 🔬.

133. ✅ Windows setup progress
    and window list route
    methods follow the Linux
    contract (endpoint/CLI
    audit, continuing items
    42-132). On Linux the
    setup progress routes
    (/api/setup/progress and
    its /api/provision/status
    alias) and the window list
    routes (/api/windows and
    its /api/stream/windows
    alias) are matched on the
    path alone, like the
    item 131 read routes: any
    method (OPTIONS is answered
    204 before routing on both
    daemons) reads the setup
    progress and the window
    list. The Windows daemon
    required GET for all four,
    so the same request with
    another method (a script
    polling progress with POST,
    a HEAD reading the window
    list) was a 404 unknown
    route on Windows and the
    read answer on Linux. Both
    daemons now classify the
    four routes through the
    shared header-only
    `lsm/daemon_route_methods.hpp`
    (the Linux path list
    verbatim); each keeps its
    own handlers, answers and
    status codes, and the
    method-specific routes
    (including the runtime
    command GET requirement,
    item 114) are unchanged.
    Pinned by both-OS
    `lsm_daemon_route_methods_tests`
    and a contract test. Linux
    behaviour/strings unchanged,
    no host `sh`/WSL2 added.
    Real-hardware setup
    progress and window list
    route methods 🔬.

134. ✅ Windows daemon
    key=value bodies follow
    the Linux contract
    (endpoint/CLI audit,
    continuing items 42-133).
    On Linux the key=value
    request bodies (VM
    settings/action/delete/
    agent-iso/select, SMBIOS
    apply/esp-apply, disk
    import/resize) are read
    literally: a line splits at
    its first '=', key and
    value keep their spaces and
    tabs, a line without '=' is
    ignored, and a repeated key
    takes the last value. One
    trailing carriage return
    per line is dropped, except
    on the SMBIOS apply and
    disk import/resize routes,
    which keep it. The Windows
    daemon trimmed every line,
    key and value, so the same
    body ("action = start",
    "action=start ",
    "confirm_name= Tahoe ") was
    accepted there and refused,
    or read as another VM, on
    Linux. Both daemons now
    read the bodies through the
    shared header-only
    `lsm/daemon_kv.hpp` (the
    Linux readers verbatim);
    each keeps its own
    handlers, answers and
    status codes. Pinned by
    both-OS
    `lsm_daemon_kv_tests` and a
    contract test. Linux
    behaviour/strings unchanged,
    no host `sh`/WSL2 added.
    Real-hardware daemon
    key=value bodies 🔬.

135. ✅ Windows daemon
    license-accepted reading
    follows the Linux contract
    (endpoint/CLI audit,
    continuing items 42-134).
    On Linux both spellings
    count everywhere the flag
    is read (POST
    /api/vm/install for Tahoe
    and GoldenGate, and POST
    /api/setup/begin with its
    /api/provision/start
    alias): the Manager's JSON
    "\"license_accepted\":true"
    and the key=value form
    "license_accepted=true" a
    script posts, as a
    substring match (spacing
    variants such as
    "\"license_accepted\": true"
    or "license_accepted = true"
    do not count). The Windows
    daemon read both spellings
    on setup/begin but only the
    JSON spelling on
    vm/install, so the same
    install body was accepted
    on Linux and refused for an
    unaccepted license on
    Windows. Both daemons now
    read the flag through the
    shared header-only
    `lsm/vm_install_answers.hpp`
    (the Linux rule verbatim);
    each keeps its own install
    and setup mechanics, error
    answers and status codes.
    Pinned by both-OS
    `lsm_vm_install_answers_tests`
    and a contract test. Linux
    behaviour/strings unchanged,
    no host `sh`/WSL2 added.
    Real-hardware daemon
    license-accepted reading 🔬.
136. ✅ Windows stream
    input-test action reading
    follows the Linux contract
    (endpoint/CLI audit,
    continuing items 42-135).
    On Linux POST
    /api/stream/input-test
    reads its action literally:
    the first "\"action\":\""
    in the body, up to the next
    quote, with no whitespace
    tolerated around the colon
    and no escape decoding, so
    the spaced JSON a script
    posts ("{\"action\":
    \"text\"}", Python
    json.dumps by default)
    reads as no action and is
    refused as unknown. The
    Windows daemon read the
    action with the general
    JSON string reader (item
    106), which tolerates the
    spacing and decodes
    escapes, so the same body
    ran the action on Windows
    and was refused on Linux.
    Both daemons now read the
    action through the shared
    header-only
    `lsm/daemon_misc_answers.hpp`
    (the Linux reader
    verbatim); the text field
    keeps the item 106 reader
    on both, and each keeps its
    own input mechanics,
    answers and status codes.
    Pinned by both-OS
    `lsm_daemon_misc_answers_tests`
    and a contract test. Linux
    behaviour/strings unchanged,
    no host `sh`/WSL2 added.
    Real-hardware stream
    input-test action reading
    🔬.

137. ✅ Windows SMBIOS
    esp-apply target selection
    follows the Linux contract
    (endpoint/CLI audit,
    continuing items 42-136).
    On Linux POST
    /api/smbios/esp-apply selects
    its target by presence: a
    present `path=` is the image
    (present-but-empty included),
    and a present `vm=` then wins
    over it, naming that VM's
    opencore.qcow2, with an empty
    or otherwise invalid `vm=` a
    400. The Windows daemon read
    both by non-empty value and
    let `path=` win over `vm=`,
    so the same body changed a
    different image on Windows,
    and an empty `vm=` or `path=`
    silently fell back to the
    served VM. Both daemons now
    select the target through the
    shared header-only
    `lsm/smbios_apply_answers.hpp`
    (the Linux rule verbatim); the
    non-ESP apply route keeps the
    item 105 Windows vm=
    targeting, and each keeps its
    own apply mechanics, answers
    and status codes. Pinned by
    both-OS
    `lsm_smbios_apply_answers_tests`
    and a contract test. Linux
    behaviour/strings unchanged,
    no host `sh`/WSL2 added.
    Real-hardware SMBIOS
    esp-apply target selection
    🔬.

138. ✅ Windows disk
    import target selection
    follows the Linux contract
    (endpoint/CLI audit,
    continuing items 42-137).
    On Linux POST
    /api/disk/import reads its
    target by presence: a
    present `dest=` is the
    destination folder and a
    present `name=` is the
    imported name,
    present-but-empty included,
    and only an absent key
    takes the default (the
    served VM's imported folder
    / "imported"). The Windows
    daemon read both by
    non-empty value, so a body
    carrying `dest=` or `name=`
    empty silently imported
    into the served VM's
    imported folder under the
    name "imported" instead of
    the literal empty target
    Linux passes to the import.
    Both daemons now select the
    target through the shared
    header-only
    `lsm/disk_answers.hpp`
    (the Linux rule verbatim);
    each keeps its own import
    mechanics, answers and
    status codes. Pinned by
    both-OS
    `lsm_disk_answers_tests`
    and a contract test. Linux
    behaviour/strings unchanged,
    no host `sh`/WSL2 added.
    Real-hardware disk import
    target selection 🔬.

139. ✅ Windows VM
    action gate follows the
    Linux contract
    (endpoint/CLI audit,
    continuing items 42-138).
    On Linux POST
    /api/vm/action validates
    the VM name, then the
    action, and never asks
    whether the VM folder
    exists: an action naming
    a VM that is not there
    still answers by state --
    stop is the 200
    already_stopped, start,
    restart and desktop reach
    the runtime and fail as
    the 409 "VM <action>
    failed for <name>: ...",
    and an unknown action is
    the 400 "action must be
    start, stop, restart, or
    desktop". The Windows
    daemon inserted a folder
    check between the name
    and action checks, so the
    same request answered 404
    "VM not found: <name>" --
    including stop, which
    Linux answers 200, and an
    unknown action, which
    Linux answers 400. Both
    daemons now decide
    through the shared
    header-only
    `lsm/vm_power_answers.hpp`
    gate (the Linux rule and
    texts verbatim, existence
    deliberately not an
    input); each keeps its
    own start/stop/desktop
    mechanics and answers,
    including the Windows 409
    `restart_required` for
    another VM's desktop.
    Pinned by both-OS
    `lsm_vm_power_answers_tests`
    and a contract test. Linux
    behaviour/strings unchanged,
    no host `sh`/WSL2 added.
    Real-hardware VM action
    gate 🔬.

140. ✅ Windows apps
    shortcut body follows the
    Linux contract
    (endpoint/CLI audit,
    continuing items 42-139).
    On Linux POST
    /api/apps/shortcut reads
    the body as the app id
    literally, matched exactly
    against the VM's library:
    a body carrying a trailing
    newline or spaces
    ("com.example.App\n")
    names no registered app
    and answers the 404
    not-registered refusal.
    The Windows daemon trimmed
    the shortcut body -- but
    not the remove or launch
    bodies, which both daemons
    read literally -- so the
    same body created the
    shortcut there and was
    refused on Linux. Both
    daemons now read the
    shortcut/remove app id
    through the shared
    header-only
    `lsm/apps_shortcut_remove_answers.hpp`
    (the Linux reading
    verbatim: the body as-is,
    nothing trimmed); each
    keeps its own shortcut
    mechanics, answers and
    status codes, including
    the Windows 409 refusal
    for a shortcut naming
    another VM. Pinned by
    both-OS
    `lsm_apps_shortcut_remove_answers_tests`
    and a contract test. Linux
    behaviour/strings unchanged,
    no host `sh`/WSL2 added.
    Real-hardware apps
    shortcut body 🔬.

141. ✅ Windows USB
    attach/detach body follows
    the Linux contract
    (endpoint/CLI audit,
    continuing items 42-140).
    On Linux POST
    /api/usb/attach and
    /api/usb/detach read the
    selector body with
    usb_trim(): trailing
    space/tab/CR/LF are
    dropped, but only leading
    space/tab -- a body
    starting with a newline
    ("\n05ac:1234") names no
    device and answers the 404
    not-found refusal. The
    Windows daemon trimmed
    leading CR/LF too (both
    the main handler and the
    no-enumeration detach
    path), so the same body
    attached or detached
    there. Both daemons now
    read the body through the
    shared header-only
    `lsm/usb_daemon_answers.hpp`
    (the Linux reading
    verbatim); each keeps its
    own enumeration, attach/
    detach mechanics, answers
    and status codes. Pinned
    by both-OS
    `lsm_usb_daemon_answers_tests`
    and a contract test. Linux
    behaviour/strings
    unchanged, no host
    `sh`/WSL2 added.
    Real-hardware USB
    attach/detach body 🔬.

142. ✅ Windows USB devices
    route dispatch follows
    the Linux contract
    (endpoint/CLI audit,
    continuing items 42-141).
    On Linux /api/usb/devices
    is matched on the path
    alone -- any method reads
    the device list (OPTIONS
    is answered 204 before
    routing on both daemons)
    -- and attach/detach are
    separate POST routes. The
    Windows daemon shared one
    branch for the three paths
    but gated the list on GET,
    so every other method on
    /api/usb/devices fell
    through to the detach
    handling: POST with an
    empty body answered the
    404 not-found refusal
    instead of the list, and
    PUT with a selected device
    key detached and forgot
    that selection. Both
    daemons now dispatch
    through the shared
    header-only
    `lsm/usb_daemon_answers.hpp`
    (the Linux dispatch
    verbatim); each keeps its
    own enumeration, attach/
    detach mechanics, answers
    and status codes,
    including the Windows 503
    when enumeration is
    unavailable. Pinned by
    both-OS
    `lsm_usb_daemon_answers_tests`
    and a contract test. Linux
    behaviour/strings
    unchanged, no host
    `sh`/WSL2 added.
    Real-hardware USB devices
    route dispatch 🔬.

143. ✅ Windows USB CLI
    selector trim follows
    the Linux contract
    (endpoint/CLI audit,
    continuing items 42-142).
    The Linux CLI passes the
    `lsm usb attach|detach`
    selector to the daemon
    raw, where usb_trim()
    drops trailing
    space/tab/CR/LF but only
    leading space/tab -- a
    selector starting with a
    newline ("\n05ac:1234")
    names no device and
    answers the not-found
    refusal (item 141). The
    Windows CLI resolves the
    selector locally and
    trimmed all whitespace at
    both ends, so that same
    selector (or one ending
    in a vertical tab/form
    feed) attached or
    detached there. The
    shared header-only
    `lsm/usb_cli.hpp` now
    reads the selector
    through the same
    `usb_body_selector`
    (shared
    `lsm/usb_daemon_answers.hpp`,
    the Linux reading
    verbatim); resolution
    forms, answers and exit
    codes are unchanged.
    Pinned by both-OS
    `lsm_usb_cli_tests` and
    a contract test. Linux
    behaviour/strings
    unchanged, no host
    `sh`/WSL2 added.
    Real-hardware USB CLI
    selector trim 🔬.

144. ✅ Windows VM settings
    integer values follow
    the Linux contract
    (endpoint/CLI audit,
    continuing items 42-143).
    The Linux daemon reads
    the `POST /api/vm/settings`
    integer values (`cpus`,
    `memory_mib`, `hdd_gib`)
    whole with its parse_ll:
    std::stoll must consume
    the entire value, so a
    trailing space or tab
    ("cpus=4 ", kept by the
    item 134 body reader) is
    the 400 "CPU and memory
    values must be integers"
    refusal and an
    overflowing value fails
    the same way. The Windows
    daemon trimmed the value
    first and used strtoll,
    so that same body was
    accepted there, and an
    overflowing value
    saturated into the range
    error instead. The shared
    header-only
    `lsm/daemon_kv.hpp` now
    carries `daemon_parse_ll`
    (the Linux reading
    verbatim) and both
    daemons read the integers
    through it; handlers,
    answers, range checks and
    status codes are
    unchanged. Pinned by
    both-OS
    `lsm_daemon_kv_tests` and
    a contract test. Linux
    behaviour/strings
    unchanged, no host
    `sh`/WSL2 added.
    Real-hardware VM settings
    integer values 🔬.

145. ✅ Windows CLI option
    scan start follows the
    Linux contract
    (endpoint/CLI audit,
    continuing items 42-144).
    The Linux CLI scans each
    subcommand's options only
    after its positional
    arguments: `smbios`
    options from argv[3],
    `disk import` / `vm import`
    options and flags from
    argv[4] (after the image /
    source positional),
    `disk resize` and
    `smbios esp-restore` flags
    from argv[5] (after
    image+size / image+backup).
    A positional spelled like
    a flag -- an image file
    literally named `--dest`,
    a resize image named
    `--allow-shrink`, an
    esp-restore backup named
    `--allow-running-replace`
    -- is therefore never read
    as that option or flag on
    Linux. The Windows CLI
    scanned from argv[2] for
    every command, so the same
    command line imported into
    the folder after the image
    name, allowed the shrink,
    or allowed replacing a
    running VM's ESP there.
    The shared header-only
    `lsm/cli_opt_scan.hpp` now
    carries the scan
    (`cli_opt_from` /
    `cli_flag_from`, the Linux
    reading verbatim) and both
    CLIs scan through it at
    the Linux start index for
    each command (the
    Windows-only `share`
    command likewise scans
    after its subcommand /
    folder positional);
    handlers, answers and
    exit codes are unchanged.
    Pinned by both-OS
    `lsm_cli_opt_scan_tests`
    and a contract test. Linux
    behaviour/strings
    unchanged, no host
    `sh`/WSL2 added.
    Real-hardware CLI option
    scan start 🔬.

146. ✅ Windows display-mode
    body follows the Linux
    contract (endpoint/CLI
    audit, continuing items
    42-145). Linux reads
    `POST /api/settings/display-mode`
    literally: the body is the
    bare mode (`window\n` from
    the CLI and the Manager),
    trailing newline / carriage
    return / space drop, and
    anything else is refused 400
    "display mode must be window
    or desktop" -- including the
    per-VM settings form's
    `display_mode=window`
    key=value spelling, which
    belongs to `/api/vm/settings`.
    The Windows daemon
    additionally stripped a
    `display_mode=` prefix, so
    the same body switched the
    mode there and was refused
    on Linux. The shared
    header-only
    `lsm/display_mode_answers.hpp`
    now carries the Linux reading
    verbatim (`display_mode_from_body`
    / `display_mode_valid`) and
    both daemons read through it;
    the per-VM settings form,
    answers and status codes are
    unchanged. Pinned by both-OS
    `lsm_display_mode_answers_tests`
    and a contract test. Linux
    behaviour/strings unchanged,
    no host `sh`/WSL2 added.
    Real-hardware display-mode
    body 🔬.

147. ✅ Windows display-scale /
    display-backend bodies follow
    the Linux contract
    (endpoint/CLI audit, continuing
    items 42-146). Linux reads
    `POST /api/settings/display-scale`
    and
    `POST /api/settings/display-backend`
    literally: the body is the bare
    value (`1.5\n` / `auto\n` from
    the CLI), trailing newline /
    carriage return / space drop,
    and anything else is refused
    400 -- including the per-VM
    settings form's
    `rootless_scale=1.5` /
    `rootless_backend=auto`
    key=value spellings, which
    belong to `/api/vm/settings`.
    The Windows daemon additionally
    stripped those prefixes, so the
    same bodies set the scale /
    were accepted (409 for
    x11/wayland) there and were
    refused on Linux; the Manager
    posts the key=value spellings
    to `/api/vm/settings`, not to
    these routes. The shared
    header-only
    `lsm/display_scale_answers.hpp`
    now carries the Linux scale
    reading verbatim
    (`display_scale_from_body` /
    `display_scale_valid`, atof
    range check included) and
    `lsm/display_backend.hpp`'s
    `display_backend_from_body` no
    longer strips its prefix; both
    daemons read through them. The
    per-VM settings form, answers
    and status codes are unchanged.
    Pinned by both-OS
    `lsm_display_scale_answers_tests`
    / `lsm_display_backend_tests`
    and a contract test. Linux
    behaviour/strings unchanged,
    no host `sh`/WSL2 added.
    Real-hardware display-scale /
    display-backend bodies 🔬.

148. ✅ Windows per-VM settings
    `rootless_backend` value
    follows the Linux contract
    (endpoint/CLI audit, continuing
    items 42-147). Linux reads
    `POST /api/vm/settings`
    literally: `parse_kv` keeps the
    value's spaces, so
    `rootless_backend=auto ` with a
    trailing space is refused 400
    "rootless backend must be auto,
    x11 or wayland" (and
    `rootless_backend=x11 ` is the
    same 400). The Windows form
    reused the
    `/api/settings/display-backend`
    endpoint decision, whose body
    reading drops trailing newline /
    carriage return / space (the
    bare value the CLI posts), so the
    same form value was accepted
    there -- 200 for `auto `, the
    DirectComposition 409 for
    `x11 `. The shared header-only
    `lsm/display_backend.hpp` now
    splits the decision:
    `display_backend_windows_decision_for_value`
    decides on the exact form value
    and the Windows form reads
    through it, while the endpoint
    keeps the Linux body reading;
    the Linux form checks through
    the same header's
    `display_backend_valid`. The
    endpoint, answers and status
    codes are unchanged. Pinned by
    both-OS
    `lsm_display_backend_tests`
    and a contract test. Linux
    behaviour/strings unchanged,
    no host `sh`/WSL2 added.
    Real-hardware per-VM settings
    `rootless_backend` value 🔬.

149. ✅ Windows `guest-agent
    btm-profile` path answers follow
    the Linux contract (endpoint/CLI
    audit, continuing items 42-148).
    Linux streams the
    `std::filesystem` path itself,
    which prints quoted
    (`std::quoted`: double quotes
    around it, `"` and `\` escaped),
    so it answers
    `Wrote "com.lsm.btm-notifications.mobileconfig"`
    and the same quoting in the
    already-exists and cannot-write
    error lines. The Windows command
    printed the path bare
    (`out.string()`), so a script
    reading the written path or the
    refusal saw a different line for
    the same command. The shared
    header-only `lsm/btm_profile.hpp`
    now formats all three lines
    (`btm_profile_path_display` /
    `btm_profile_exists_error` /
    `btm_profile_cannot_write_error` /
    `btm_profile_wrote_message`) and
    both CLIs print through it; the
    brand word stays each OS's own
    (LSM / WSM) and the profile text
    is unchanged. Pinned by both-OS
    `lsm_btm_profile_tests` and a
    contract test. Linux
    behaviour/strings unchanged,
    no host `sh`/WSL2 added.
    Real-hardware btm-profile path
    answers 🔬.

150. ✅ Windows progress guidance
    lines follow the Linux contract
    (endpoint/CLI audit, continuing
    items 42-149). The commands that
    start background work name the
    command that shows the progress
    on Linux: `setup` answers
    `Setup started. Progress: lsm manager --setup`,
    `vm install` answers
    `Install started in the background. Progress: lsm setup-progress --watch`,
    and `guest-agent offline-repair`
    answers
    `Repair running; progress: lsm setup-progress --watch`.
    Windows named `setup-progress`
    after setup instead of the
    Manager setup page, and pointed
    install/repair at the raw
    `GET /api/setup/progress`
    endpoint -- not a command a user
    can run -- so the same command's
    guidance line differed and two
    of them gave no runnable next
    step. The shared header-only
    `lsm/setup_progress_cli.hpp` now
    carries all three lines
    (`setup_started_message` /
    `install_started_message` /
    `repair_running_message`) and
    both CLIs print through it.
    Pinned by both-OS
    `lsm_setup_progress_cli_tests`
    and a contract test. Linux
    behaviour/strings unchanged,
    no host `sh`/WSL2 added.
    Real-hardware progress guidance
    lines 🔬.

151. ✅ Windows CLI result lines
    follow the Linux contract
    (endpoint/CLI audit, continuing
    items 42-150). Four commands
    answer with a result line (and,
    for bench, an exit code) on
    Linux: `apps-sync` ends
    `Synced N macOS apps for <vm>. No shortcuts created; use 'lsm app-shortcut <bundle-id>' or the Manager context menu for one app.`,
    an offline `vm delete` ends
    `Deleted VM '<name>' (<size> GiB). This cannot be undone.`,
    a failed `qmp-status` answers
    `QMP query failed: <resp>`, and
    `bench` exits 1 when no frame
    was presented. Windows dropped
    the apps-sync guidance and the
    deleted size, said
    `QMP AF_UNIX query failed:`
    instead, and exited 0 from bench
    even when nothing was
    presented, so the same
    command's result line -- and
    bench's success claim --
    differed. The shared
    header-only
    `lsm/cli_result_lines.hpp` now
    carries all four
    (`apps_sync_success_message` /
    `vm_delete_success_message` /
    `qmp_status_failure_message` /
    `bench_exit_code`, the Windows
    full-frame/dirty-rect passes
    either presenting nothing
    failing the command) and both
    CLIs answer through it. Pinned
    by both-OS
    `lsm_cli_result_lines_tests`
    and a contract test. Linux
    behaviour/strings unchanged,
    no host `sh`/WSL2 added.
    Real-hardware CLI result lines
    🔬.

152. ✅ Windows offline `vm delete`
    of the current VM answers
    `Current VM: <next>` like Linux
    (endpoint/CLI audit, continuing
    items 42-151). Linux prints
    `Current VM: <next>` -- the
    first remaining VM, or
    `(none)` -- before the deleted
    line when the offline delete
    removed the current VM: the
    persisted `current_vm=` names
    it, or none is persisted and
    the resolved VM (environment
    or the compatibility default)
    is the deleted one, and the
    next VM takes its place in the
    persisted value. Windows moved
    a persisted `selected-vm`
    naming the deleted VM silently
    and, with none persisted,
    neither named nor recorded the
    next VM, so the same command
    said less and the next start
    still resolved to the deleted
    default. The shared
    header-only
    `lsm/cli_result_lines.hpp` now
    also carries the was-current
    decision and the line
    (`vm_delete_was_current` /
    `vm_delete_current_message`)
    and both CLIs answer through
    it; Windows captures the
    resolved VM before the folder
    goes and persists the next VM
    as the selection. Pinned by
    both-OS
    `lsm_cli_result_lines_tests`
    and a contract test. Linux
    behaviour/strings unchanged,
    no host `sh`/WSL2 added.
    Real-hardware offline
    `vm delete` current line 🔬.

153. ✅ Windows storage change
    gate follows the Linux
    contract (endpoint/CLI audit,
    continuing items 42-152).
    Linux `POST /api/setup/storage`
    reads the path first -- the
    picker opens when no path is
    given and a cancel answers
    cancelled -- and only then
    refuses the change, naming
    what to stop in order:
    setup running, then an
    import running, then macOS
    running. Windows checked one
    combined busy condition
    before the picker and
    answered every refusal with
    the setup wording, so the
    same request during an
    import or with macOS running
    read as setup, and a
    path-less request never
    reached the picker. The
    shared header-only
    `lsm/setup_storage_answers.hpp`
    now also carries the gate
    (`setup_storage_gate`, Linux
    order and wording verbatim)
    and both daemons decide
    through it; Windows keeps
    its extra setup-lock input
    folded into the setup input,
    and each OS keeps its own
    picker and switch
    mechanics. Pinned by
    both-OS
    `lsm_setup_storage_answers_tests`
    and a contract test. Linux
    behaviour/strings unchanged,
    no host `sh`/WSL2 added.
    Real-hardware storage gate
    🔬.

154. ✅ Windows vm/install gate
    follows the Linux contract
    (endpoint/CLI audit,
    continuing items 42-153).
    Linux `POST /api/vm/install`
    parses the OS first and then
    refuses every OS kind alike
    in order: setup already
    running, then an import or
    install already running,
    then a storage location that
    cannot be used; only after
    that does the shared install
    check refuse a planned
    (legacy) kind, a bad or
    taken VM name, or too little
    free space. Windows refused
    a legacy kind first, in its
    own wording (no version,
    "by WSM", no trailing
    period), combined the Tahoe
    setup/import busy refusal
    into one wording, and
    ignored a failed storage
    inspection on the Tahoe path
    (the check then ran on a
    zero free-space figure), so
    the same install request was
    refused for a different
    reason, in different words.
    The shared header-only
    `lsm/vm_install_answers.hpp`
    now also carries the gate
    (`vm_install_gate`, Linux
    order and wording verbatim)
    and both daemons decide
    through it, each inspecting
    storage only when nothing is
    running, as Linux did; a
    planned kind reaches the
    shared install check on both
    OSes, and each OS keeps its
    own install mechanics.
    Pinned by both-OS
    `lsm_vm_install_answers_tests`
    and a contract test. Linux
    behaviour/strings unchanged,
    no host `sh`/WSL2 added.
    Real-hardware vm/install
    gate 🔬.


155. ✅ Windows CLI import/open
    create no shortcut, following
    the Linux contract
    (endpoint/CLI audit,
    continuing items 42-154).
    Linux `lsm import <path>` and
    `lsm open <path>` are one path:
    register the app, create no
    shortcut, and answer
    `Imported: <name> (<id>)
    [<arch>]` plus `No shortcut
    created; use 'lsm app-shortcut
    <id>' to place one on the
    desktop.` (failure is
    `Import failed:` for both).
    Windows created a Start Menu
    shortcut in both commands --
    announced as `Start Menu:
    <path>` by import, silent in
    open, which instead answered
    `Registered & ready to launch`
    and failed as `Open failed:` --
    so the same command left a
    shortcut behind on Windows
    only, against the rule that a
    shortcut is created only by
    the explicit per-app
    operation. The shared
    header-only
    `lsm/cli_result_lines.hpp`
    now also carries the success
    lines (`app_import_success_message`,
    Linux wording verbatim) and
    both CLIs answer through it,
    neither creating a shortcut
    here; the Windows usage line
    no longer promises one, and
    `lsm app-shortcut` /
    `relink-shortcuts` keep
    creating shortcuts on
    request. Pinned by both-OS
    `lsm_cli_result_lines_tests`
    and a contract test. Linux
    behaviour/strings unchanged,
    no host `sh`/WSL2 added.
    Real-hardware CLI import/open
    🔬.

156. ✅ Windows Manager app
    install creates no shortcut,
    following the Linux contract
    (endpoint/CLI audit,
    continuing items 42-155).
    The Linux install job
    (`POST /api/apps/install`,
    `/api/apps/import`,
    `/api/apps/add-builtin`)
    records the app and its icon
    only: no desktop shortcut on
    install or launch, only the
    Manager's per-app "Create
    desktop shortcut" creates
    one. The Windows job also
    wrote Start menu and Desktop
    shortcuts for every installed
    app -- and for every built-in
    app the daemon's app scan
    seeded through the same job --
    under the stage "Adding to
    Start menu and Desktop", so
    the same Manager install left
    shortcuts behind on Windows
    only, against the rule that a
    shortcut is created only by
    the explicit per-app
    operation. The shared
    header-only
    `lsm/app_install_status.hpp`
    now also carries that decision
    (`app_install_creates_shortcut`)
    and the recording stage
    (`app_install_library_stage`,
    "Adding to library"); the
    Windows job records the app
    and icon only, and the
    explicit per-app shortcut
    operation and `lsm
    app-shortcut` / `relink-shortcuts`
    keep creating shortcuts on
    request. Pinned by both-OS
    `lsm_app_install_status_tests`
    and a contract test. Linux
    behaviour/strings unchanged,
    no host `sh`/WSL2 added.
    Real-hardware Manager app
    install 🔬.

157. ✅ Windows offline-repair
    busy gate follows the Linux
    contract (endpoint/CLI audit,
    continuing items 42-156).
    The Linux daemon has no busy
    pre-check in front of
    `POST /api/guest/offline-repair`:
    the request reaches the
    provisioner, which refuses a
    setup or repair already
    running with "macOS
    setup/repair is already
    running" (no trailing
    period), and an import
    running on its own does not
    stop the repair from
    starting. The Windows daemon
    additionally refuses while
    an import runs -- a
    safety-side gate this item
    keeps, not loosens -- but
    answered both cases with one
    combined wording ("macOS
    setup or an import is
    already running."), so the
    same setup-busy request was
    refused in different words
    on Windows and neither case
    said which job was running.
    The shared header-only
    `lsm/vm_install_answers.hpp`
    now also carries the gate
    (`offline_repair_gate`):
    setup/repair busy keeps the
    Linux wording verbatim (the
    Linux provisioner answers
    through it), and the
    Windows-only import refusal
    names the import ("An import
    is already running.", the
    wording both daemons already
    use for a running import).
    Pinned by both-OS
    `lsm_vm_install_answers_tests`
    and a contract test. Linux
    behaviour/strings unchanged,
    no host `sh`/WSL2 added.
    Real-hardware offline-repair
    busy refusal 🔬.

158. ✅ Windows setup/import
    gate follows the Linux
    contract (endpoint/CLI audit,
    continuing items 42-157).
    On Linux `POST
    /api/setup/import` (and its
    `/api/vm/import` alias)
    validates the request first
    on both routes -- VM name,
    then CPU/memory range, then
    display mode -- and only
    then refuses for a setup or
    an import already running,
    in that order and wording;
    the disk-image route parses
    the csr options and the path
    first, the VM-folder route
    inspects the source and
    parses the csr options
    first. The Windows daemon
    refused a busy setup/import
    before any of that (and
    checked display mode before
    the CPU/memory range), so
    the same import request was
    refused for a different
    reason, in different words,
    on Windows. The shared
    header-only
    `lsm/vm_import_export_contract.hpp`
    now also carries the gate
    (`vm_import_gate`, the Linux
    order and wording verbatim)
    and both daemons decide
    through it, each evaluating
    the busy inputs only once
    validation passes and
    joining the previous import
    thread only once the gate
    has passed, as on Linux.
    Pinned by both-OS
    `lsm_vm_import_export_contract_tests`
    and a contract test. Linux
    behaviour/strings unchanged,
    no host `sh`/WSL2 added.
    Real-hardware setup/import
    busy refusal 🔬.

159. ✅ Windows setup/begin busy gate
    follows the Linux contract
    (endpoint/CLI audit, continuing
    items 42-158). On Linux `POST
    /api/setup/begin` (and its
    `/api/provision/start` alias)
    parses the request first -- the
    account and locale settings, then
    the csr options -- and only then
    does the provisioner refuse, in
    its own order: the unaccepted
    license, then a setup already
    running as "macOS setup is already
    running" (no trailing period); an
    import running on its own does not
    stop setup from starting. The
    Windows daemon refused a running
    import before any parsing, so the
    same malformed setup request was
    refused for a different reason on
    Windows, and its provisioner
    answered a setup already running
    as "Setup is already running.".
    The shared header-only
    `lsm/vm_install_answers.hpp` now
    also carries the gate
    (`setup_begin_gate`, the Linux
    wording verbatim) and both
    provisioners answer setup-busy
    through it; the Windows-only
    import refusal -- a safety-side
    gate this item keeps, not loosens
    -- names the import with the
    wording both daemons already use
    for a running import and is
    evaluated only after the request
    parses and the license is
    accepted, as the Linux order puts
    those first (the parsed password
    is wiped on that refusal). Pinned
    by both-OS
    `lsm_vm_install_answers_tests` and
    a contract test. Linux
    behaviour/strings unchanged, no
    host `sh`/WSL2 added. Real-
    hardware setup/begin busy refusal
    🔬.

160. ✅ Windows provisioner busy
    gates follow the Linux contract
    (endpoint/CLI audit, continuing
    items 42-159). Inside the
    provisioner, the Linux
    additional-VM install refuses a
    setup already running before
    anything else -- before the
    unaccepted license, the account
    validation, the VM name and the
    existing-VM check -- while the
    Windows provisioner checked all
    of those first, so a request
    that raced a running setup (the
    daemon gate had already passed)
    was refused for a different
    reason on Windows. For
    first-boot repair the Linux
    provisioner answers a setup
    already running as "setup
    already running" (no trailing
    period, no "macOS" prefix),
    while the Windows provisioner
    checked its SSH-tools
    prerequisite first and answered
    "Setup is already running.". The
    shared header-only
    `lsm/vm_install_answers.hpp` now
    also carries the repair gate
    (`setup_repair_gate`, the Linux
    wording verbatim) and both
    provisioners answer repair-busy
    through it; Windows refuses
    additional-install busy first
    through `setup_begin_gate`, and
    the Windows SSH-tools
    prerequisite -- kept, not
    loosened -- is evaluated only
    once the repair holds the
    running slot, releasing it again
    when the tools are missing. Each
    OS keeps its own repair
    mechanics (the Linux
    fresh-install state check, the
    Windows first-boot repair).
    Pinned by both-OS
    `lsm_vm_install_answers_tests`
    and a contract test. Linux
    behaviour/strings unchanged, no
    host `sh`/WSL2 added. Real-
    hardware provisioner busy
    refusal 🔬.

161. ✅ Windows additional-VM
    existing check follows the
    Linux contract
    (endpoint/CLI audit, continuing
    items 42-160). Inside the
    provisioner, the Linux
    additional-VM install counts
    the target folder as an
    existing VM when either marker
    is present -- `vm.toml` or
    `disk.qcow2` -- so a folder
    left behind with only the disk
    (`vm.toml` removed, an
    interrupted cleanup) is refused
    and the disk is not modified.
    The Windows provisioner checked
    `vm.toml` only, so that same
    leftover folder passed its
    second gate (the daemon's name
    check normally refuses the
    folder first; this gate is what
    stands when the folder appears
    after that check or the listing
    fails) and setup proceeded onto
    the existing disk. The shared
    header-only
    `lsm/vm_install_answers.hpp` now
    also carries the existing check
    (`additional_vm_exists_gate`,
    the Linux rule and wording
    verbatim) and both provisioners
    answer through it; an empty
    leftover folder with neither
    marker still proceeds on both
    OSes, as on Linux. Each OS
    keeps its own install mechanics.
    Pinned by both-OS
    `lsm_vm_install_answers_tests`
    and a contract test. Linux
    behaviour/strings unchanged, no
    host `sh`/WSL2 added. Real-
    hardware additional-VM existing
    refusal 🔬.

162. ✅ Windows additional-VM
    refusal order follows the
    Linux contract
    (endpoint/CLI audit, continuing
    items 42-161). Inside the
    provisioner, after the busy
    refusal of item 160, the Linux
    additional-VM install refuses
    the VM name and the
    existing-VM check (item 161)
    before the unaccepted license
    and the account validation,
    which `begin()` evaluates only
    once the provisioner points at
    the new VM. The Windows
    provisioner checked the
    license and the account fields
    first, so a request whose
    target folder appeared after
    the daemon's name check was
    refused for a different reason
    on Windows when the license
    was also unaccepted or the
    account fields also invalid;
    its name rule also let `.` and
    `..` through, which Linux
    refuses. The shared
    header-only
    `lsm/vm_install_answers.hpp` now
    also carries the refusal order
    (`additional_vm_begin_gate`, the
    Linux order and wording
    verbatim, the account error
    passing through unchanged) and
    both provisioners answer
    through it; the stricter
    Windows charset/length name
    rule and the legacy
    fixed-account install are kept,
    not loosened. Each OS keeps
    its own install mechanics.
    Pinned by both-OS
    `lsm_vm_install_answers_tests`
    and a contract test. Linux
    behaviour/strings unchanged, no
    host `sh`/WSL2 added. Real-
    hardware additional-VM refusal
    order 🔬.

163. ✅ Windows app-install
    body follows the
    Linux contract
    (endpoint/CLI audit, continuing
    items 42-162). The Linux
    install job
    (`POST /api/apps/install`,
    `/api/apps/import` and
    `/api/apps/add-builtin`, items
    86/91) takes the request body
    as the path literally: only a
    truly empty body is the 400
    "path is required", and a body
    carrying a trailing newline,
    spaces or quotes names that
    literal (missing) file, so the
    job fails; a whitespace-only
    body starts a job. The Windows
    daemon trimmed trailing
    CR/LF/space off the
    add-builtin body, so a
    whitespace-only body was the
    400 and a newline-terminated
    guest path installed, and the
    Windows install job trimmed
    leading/trailing space/quote
    and trailing CR/LF off the
    install/import body, so the
    same body installed on Windows
    and failed on Linux. The
    shared header-only
    `lsm/app_install_status.hpp`
    now also carries the body
    reading
    (`app_install_body_path` /
    `app_install_body_missing`,
    the Linux rule verbatim) and
    both daemons and the Windows
    install job answer through
    it; the Windows busy refusal
    and guest-path vetting are
    kept, not loosened, and the
    Manager's raw-path posts are
    unchanged. Pinned by both-OS
    `lsm_app_install_status_tests`
    and a contract test. Linux
    behaviour/strings unchanged,
    no host `sh`/WSL2 added.
    Real-hardware app-install
    body 🔬.

164. ✅ Windows SMBIOS
    apply read-back follows
    the Linux contract
    (endpoint/CLI audit, continuing
    items 42-163). The Linux
    non-ESP apply
    (`POST /api/smbios/apply`,
    items 105/137) ignores the
    result of reading the config
    back after a successful apply
    and answers the 200 success
    JSON (backup plus whatever
    identity read back) either
    way, while the ESP apply
    (`POST /api/smbios/esp-apply`)
    answers a failed read-back
    500. The Windows daemon
    answered a failed read-back
    500 on both routes, so the
    same externally disturbed
    config was a success on Linux
    and a 500 on Windows (the
    apply itself already re-reads
    and verifies, so a second
    read-back can only fail from
    outside). The shared
    header-only
    `lsm/smbios_apply_answers.hpp`
    now also carries the read-back
    rule
    (`smbios_apply_read_back_answers_500`,
    the Linux rule verbatim) and
    both daemons answer through
    it; the Windows confirm, vm=
    targeting and busy handling
    are kept, not loosened.
    Pinned by both-OS
    `lsm_smbios_apply_answers_tests`
    and a contract test. Linux
    behaviour/strings unchanged,
    no host `sh`/WSL2 added.
    Real-hardware SMBIOS apply
    read-back 🔬.

165. ✅ Windows desktop-open restart
    confirmation follows the Linux
    contract (endpoint/CLI audit,
    continuing items 42-164). A running
    VM with no desktop window to raise
    (started with REIMS_VGPU_WINDOW=0)
    answers 409 needs_restart on both
    OSes (item 98), and the Manager then
    confirms with the user and resends
    with restart_if_headless
    (`{"restart_if_headless":true}` to
    `POST /api/desktop/open`, or
    `restart_if_headless=true` to the
    current-VM `desktop` action). Linux
    restarts the VM into the desktop and
    answers 200 action "restarted"; the
    Windows daemon never read the flag
    on either route, so the confirmed
    resend got the same 409 forever and
    the desktop could not be opened from
    the Manager at all. The shared
    header-only
    `lsm/desktop_open_answers.hpp` now
    also carries the body reading
    (`desktop_open_restart_requested` /
    `desktop_open_restart_kv_requested`,
    the Linux literal spellings verbatim
    -- a spaced JSON spelling does not
    count, as on Linux) and the
    running-VM decision
    (`desktop_open_running_decision`),
    and both daemons answer through
    them. Windows keeps its seamless
    unpark when a window can be raised;
    only a windowless VM whose restart
    was confirmed is stopped and started
    again (the vm/action restart
    sequence), with the Linux stop/start
    failure wording naming the VM. A
    non-current VM's desktop action
    keeps the one-VM-served
    restart_required answer. Pinned by
    both-OS
    `lsm_desktop_open_answers_tests` and
    a contract test. Linux
    behaviour/strings unchanged, no
    host `sh`/WSL2 added. Real-hardware
    desktop-open restart 🔬.

166. ✅ Windows vm/settings form
    rootless_scale reading follows
    the Linux contract (endpoint/CLI
    audit, continuing items 42-165).
    Linux checks the per-VM settings
    form's rootless_scale value with
    atof() directly -- "auto", or a
    value whose atof() reading is
    not below 0.5 and not above 3 --
    so a numeric prefix with
    trailing junk ("1.5x", "1,5")
    posted to POST /api/vm/settings
    is accepted and stored verbatim,
    exactly as the display-scale
    endpoint already reads it (item
    147). The Windows daemon instead
    required the whole trimmed form
    value to parse as one number, so
    the same form was refused 400
    "rootless scale must be auto or
    0.5-3" there. The shared
    header-only
    `lsm/display_scale_answers.hpp`
    now also carries the form check
    (`vm_settings_rootless_scale_valid`,
    the Linux check verbatim -- a
    NaN reading is neither below
    0.5 nor above 3, so the form
    accepts "nan" as Linux does,
    unlike the endpoint check), and
    both daemons decide through it;
    the Windows validate-before-apply
    order and every other field gate
    are kept. Pinned by both-OS
    `lsm_display_scale_answers_tests`
    and a contract test. Linux
    behaviour/strings unchanged, no
    host `sh`/WSL2 added.
    Real-hardware vm/settings
    rootless_scale form 🔬.

167. ✅ Windows usb attach/detach
    missing-selector gate follows
    the Linux contract (endpoint/CLI
    audit, continuing items 42-166).
    Linux decides `lsm usb
    attach|detach` without a
    selector as the usage error
    (exit 2) before any device-list
    fetch. The Windows CLI fetched
    GET /api/usb/devices first, so
    with the daemon down or USB
    unavailable the same command
    answered that fetch's error
    (exit 1) instead of the usage
    line. The shared header-only
    `lsm/usb_cli.hpp` now carries
    the gate (`usb_cli_missing_
    selector`, `usb_cli_selector_
    usage`) and both CLIs decide
    through it; list needs no
    selector. Pinned by both-OS
    `lsm_usb_cli_tests` and a
    contract test. Linux
    behaviour/strings unchanged, no
    host `sh`/WSL2 added.
    Real-hardware usb
    missing-selector 🔬.

168. ✅ Windows vm sip CLI
    daemon delegation follows
    the Linux contract (endpoint/CLI
    audit, continuing items 42-167).
    With the daemon up, Linux
    `lsm vm sip show` prints the
    daemon JSON and `apply`/`restore`
    post apply_when=next_start, so a
    running VM queues the change for
    the next start even without
    --queue; only with no daemon
    does it run offline. The Windows
    CLI always ran the offline path,
    so `show` printed the offline
    text instead of the JSON and a
    running VM without --queue was
    refused instead of queued. The
    shared header-only
    `lsm/vm_sip_cli.hpp` now carries
    the Linux path, body and
    exit-code rules
    (`vm_sip_cli_daemon_path`,
    `vm_sip_cli_daemon_body`,
    `vm_sip_cli_daemon_exit_code`)
    and both CLIs delegate through
    them; the Windows offline path
    and its VM-name gate are kept.
    Pinned by both-OS
    `lsm_vm_catalog_cli_tests` and a
    contract test. Linux
    behaviour/strings unchanged, no
    host `sh`/WSL2 added.
    Real-hardware vm sip daemon
    delegation 🔬.

169. ✅ Windows smbios generate
    override flags follow the
    Linux contract (endpoint/CLI
    audit, continuing items 42-168).
    On Linux only `lsm smbios
    set|apply|esp-apply` read the
    --product/--serial/--mlb/
    --uuid/--rom/--board-product
    overrides; `generate` ignores
    them and does not validate,
    printing the generated identity
    as-is. The Windows CLI applied
    and validated them on
    `generate` too, so the same
    command printed an overridden
    identity -- or failed
    validation -- on Windows and
    the generated one on Linux. The
    shared header-only
    `lsm/smbios_apply_answers.hpp`
    now carries the Linux rule
    (`smbios_cli_accepts_overrides`)
    and both CLIs decide through
    it. Pinned by both-OS
    `lsm_smbios_apply_answers_tests`
    and a contract test. Linux
    behaviour/strings unchanged, no
    host `sh`/WSL2 added.
    Real-hardware smbios generate
    overrides 🔬.

170. ✅ Windows USB legacy numeric
    selector follows the Linux
    contract (endpoint/CLI audit,
    continuing items 42-169). The
    Linux daemon reads the legacy
    "<bus> <address> <product>
    [vendor]" attach/detach selector
    by stream extraction and nothing
    after it: a missing or
    non-numeric vendor defaults to
    Apple and further tokens are
    ignored, so "1 7 4779 1452
    extra" and "1 7 4779 junk" name
    the same device as "1 7 4779".
    The Windows daemon rejected the
    extra token and its failed
    vendor extraction left vendor 0,
    so both bodies answered the 404
    not-found refusal there, and
    the Windows CLI rejected the
    extra token too. The shared
    header-only
    `lsm/usb_daemon_answers.hpp`
    now carries the Linux reading
    (`usb_legacy_selector_parse`)
    and both daemons and the CLI
    resolve through it; the exact
    bus/address/product/vendor
    match against a present device
    and the Windows range checks
    are kept, not loosened. Pinned
    by both-OS
    `lsm_usb_daemon_answers_tests`
    and `lsm_usb_cli_tests` and a
    contract test. Linux
    behaviour/strings unchanged, no
    host `sh`/WSL2 added.
    Real-hardware USB legacy
    selector 🔬.

171. ✅ Windows VM settings target
    follows the Linux contract
    (endpoint/CLI audit, continuing
    items 42-170). On Linux
    GET/POST /api/vm/settings read
    the target VM from ?name= alone:
    an absent or empty name is the
    served VM and a ?vm= naming
    another VM is not read at all
    (the Manager posts ?name=, like
    every other per-VM route). The
    Windows daemon fell back to
    ?vm= when name was absent or
    empty, so the same request read
    -- and a POST wrote -- another
    VM's settings on Windows and
    the served VM's on Linux. The
    shared header-only
    `lsm/vm_settings_answers.hpp`
    now carries the Linux reading
    (`vm_settings_query_name`) and
    both daemons decide the target
    through it; each keeps its own
    settings mechanics and answers.
    Pinned by both-OS
    `lsm_vm_settings_answers_tests`
    and a contract test. Linux
    behaviour/strings unchanged, no
    host `sh`/WSL2 added.
    Real-hardware VM settings
    ?vm= target 🔬.

172. ✅ Windows setup/import agent_iso
    reading follows the Linux
    contract (endpoint/CLI audit,
    continuing items 42-171). On
    Linux POST /api/setup/import
    (and its /api/vm/import alias)
    reads agent_iso with the daemon
    JSON boolean reader against a
    route fallback -- the source
    VM's recorded mounted state on
    the VM-folder route, true on
    the disk-image route -- so an
    absent field, null, a number,
    or four or more spaces before
    false keeps that fallback. The
    Windows daemon treated the mere
    presence of "agent_iso" in the
    body as specified and read it
    against a fixed true fallback,
    so a VM-folder import whose
    source had no agent ISO mounted
    mounted one on Windows and not
    on Linux for e.g.
    "agent_iso":null. The shared
    header-only
    `lsm/vm_import_export_contract.hpp`
    now carries the Linux reading
    (`vm_import_agent_iso_from_body`)
    and both daemons read the field
    through it on both routes; each
    keeps its own import mechanics.
    Pinned by both-OS
    `lsm_vm_import_export_contract_tests`
    and a contract test. Linux
    behaviour/strings unchanged, no
    host `sh`/WSL2 added.
    Real-hardware setup/import
    agent_iso reading 🔬.

173. ✅ Windows smbios/apply target
    reading follows the Linux
    contract (endpoint/CLI audit,
    continuing items 42-172). On
    Linux POST /api/smbios/apply
    reads its target by presence:
    a present `path=` is the config
    (present-but-empty included,
    so the apply fails 409), the
    served VM's config only answers
    an absent `path=`, and `vm=`
    is not read at all. The Windows
    daemon read `path=` by non-empty
    value, so an empty `path=`
    silently applied to the
    vm=/current VM's config (200)
    instead of failing, and an
    invalid `vm=` beside a present
    `path=` was a 400 Linux never
    gives. The shared header-only
    `lsm/smbios_apply_answers.hpp`
    now carries the Linux reading
    (`smbios_apply_target`) and both
    daemons select the target
    through it; the Windows vm=
    targeting (item 105) answers
    only an absent `path=`. Pinned
    by both-OS
    `lsm_smbios_apply_answers_tests`
    and a contract test. Linux
    behaviour/strings unchanged, no
    host `sh`/WSL2 added.
    Real-hardware smbios/apply
    target reading 🔬.

174. ✅ Windows apps/icon cache
    fallback follows the Linux
    contract (endpoint/CLI audit,
    continuing items 42-173). On
    Linux GET /api/apps/icon ends
    at the cached `<id>.png`
    unconditionally: an id missing
    from the served VM's registry,
    or a registered app whose
    icon_path is empty/gone, still
    gets the cached PNG (200), and
    only a missing/empty cache
    file is the 404 (an invalid VM
    name stays the item 102 400).
    The Windows daemon only
    consulted the registry,
    extracting the PNG payload
    from the cached `.ico`, so an
    unregistered id 404'd despite
    the shared cache PNG the app
    installer wrote, and a
    registered app with no `.ico`
    and no usable icon_path did
    too. The shared header-only
    `lsm/app_icon_cache.hpp` now
    carries the fallback decision
    (`app_icon_cache_fallback_path`,
    registry membership is not an
    input, the traversal guard
    keeps an empty/invalid id at
    the previous 404) and the
    Windows route reads the cached
    PNG through it whenever the
    registry route yields none.
    Pinned by both-OS
    `lsm_app_icon_cache_tests` and
    a contract test. Linux
    behaviour/strings unchanged, no
    host `sh`/WSL2 added.
    Real-hardware apps/icon cache
    fallback 🔬.


175. ✅ Windows `lsm manager`
    launch/exit follows the Linux
    contract (endpoint/CLI audit,
    continuing items 42-174). On
    Linux `lsm manager [--setup]`
    forks, setsid()s and execs
    LsmManager detached, exiting 0
    as soon as the fork succeeds
    (1 when the app is missing or
    the fork fails); it never waits
    for the window to close and
    never reports the Manager's
    own exit code. The Windows CLI
    waited on LsmManager.exe and
    returned its exit code, so the
    same command blocked a script
    until the Manager closed. The
    shared header-only
    `lsm/manager_cli_answers.hpp`
    now carries the Linux decision
    (`manager_cli_setup_requested`,
    first-argument `--setup` only,
    and `manager_cli_exit_code`)
    and both CLIs answer through
    it; Windows starts the Manager
    detached (DETACHED_PROCESS)
    and keeps its extra argument
    forwarding (e.g.
    --setup-account, a Windows
    addition). Pinned by both-OS
    `lsm_manager_cli_answers_tests`
    and a contract test. Linux
    behaviour/strings unchanged, no
    host `sh`/WSL2 added.
    Real-hardware `lsm manager`
    detached launch/exit 🔬.

176. ✅ Windows legacy app
    registry owner follows the
    Linux contract (endpoint/CLI
    audit, continuing items
    42-175). The legacy single
    apps.json belonged to the VM
    that was current before
    per-VM libraries, so on Linux
    the CLI migrates it once to
    the persisted current VM
    (settings_current_vm) while
    opening the targeted VM's
    registry: an explicit
    LSM_VM_NAME naming another VM
    lists that VM's library and
    leaves the legacy apps with
    the current VM. The Windows
    CLI migrated it to the
    targeted VM itself, so the
    same explicit-target command
    (apps, app-shortcut, import,
    open, relink-shortcuts)
    before the daemon had
    migrated permanently
    assigned the legacy library,
    .legacy-owner included, to
    the named VM. The shared
    header-only
    `lsm/served_vm.hpp` now
    carries the Linux decision
    (`legacy_app_registry_owner_vm`,
    the persisted current VM,
    the resolution only when
    none is persisted, the
    targeted VM not an input)
    and both CLIs migrate
    through it; Windows reads
    its persisted current VM
    from selected-vm without
    the explicit-env step.
    Pinned by both-OS
    `lsm_served_vm_tests` and a
    contract test. Linux
    behaviour/strings unchanged,
    no host `sh`/WSL2 added.
    Real-hardware legacy
    registry owner 🔬.

177. ✅ Windows setup/storage
    success storage object
    follows the Linux contract
    (endpoint/CLI audit,
    continuing items 42-176).
    On Linux a successful
    POST /api/setup/storage
    answers storage_path as
    the new root and the
    storage object inspects
    that same new root
    (prepare_storage_root), so
    storage.path and
    free_bytes name the new
    drive. The Windows daemon
    answered
    storage_path=dest but
    inspected its old root, so
    storage.path and
    free_bytes still named the
    old drive being left. The
    shared header-only
    `lsm/setup_storage_answers.hpp`
    now carries the Linux rule
    (`setup_storage_changed_inspect_path`,
    the answered storage_path
    itself) and both daemons
    take the inspect target
    from it; each keeps its
    own picker, gate and
    switch mechanics. Pinned
    by both-OS
    `lsm_setup_storage_answers_tests`
    and a contract test. Linux
    behaviour/strings unchanged,
    no host `sh`/WSL2 added.
    Real-hardware setup/storage
    success storage object 🔬.

178. ✅ Windows vm/action
    queued SIP apply follows
    the Linux contract
    (endpoint/CLI audit,
    continuing items 42-177).
    On Linux POST
    /api/vm/action applies a
    queued SIP change before a
    stopped VM's start,
    desktop or restart --
    whichever VM it names --
    and a failure refuses the
    start as 409 "Queued SIP
    settings could not be
    applied before starting
    <name>: ..." instead of
    booting with the old
    settings. The Windows
    daemon applied it on the
    current VM's start path
    and in its periodic tick,
    but its other-VM branch
    started the VM directly,
    so a start issued before
    the tick booted that VM
    without the queued change
    and never answered the
    409. The shared
    header-only
    `lsm/vm_power_answers.hpp`
    now carries the Linux rule
    (`vm_action_applies_queued_sip`
    and
    `vm_action_queued_sip_error`,
    condition and text
    verbatim) and both daemons
    decide through it; a
    running VM and the stop
    action never apply here,
    and each OS keeps its own
    start mechanics. Pinned by
    both-OS
    `lsm_vm_power_answers_tests`
    and a contract test. Linux
    behaviour/strings unchanged,
    no host `sh`/WSL2 added.
    Real-hardware vm/action
    queued SIP apply 🔬.

179. ✅ Windows agent-iso CLI
    runtime-assets repair
    follows the Linux contract
    (endpoint/CLI audit,
    continuing items 42-178).
    On Linux `lsm agent-iso`
    repairs the reims runtime
    assets
    (ensure_reims_runtime_assets:
    carry from a sibling or
    complete root, fetch/build
    as a last resort) before
    running agent-iso.sh for
    every valid subcommand,
    status included, and a
    repair failure is
    "Error: <error>" exit 1
    before the script is even
    looked up. The Windows CLI
    ran agent-iso.ps1 directly,
    so a root missing runtime
    components (an isolated or
    fresh root beside a
    complete one) failed inside
    the script instead of
    self-repairing. The shared
    header-only
    `lsm/import_agent_iso_cli.hpp`
    now carries the Linux rule
    (`agent_iso_cli_valid_subcommand`,
    `agent_iso_cli_repairs_runtime_assets`
    and
    `agent_iso_cli_repair_error_line`,
    decision and text verbatim)
    and both CLIs decide
    through it; each keeps its
    own script (agent-iso.sh,
    agent-iso.ps1) and repair
    mechanics. Pinned by
    both-OS
    `lsm_import_agent_iso_cli_tests`
    and a contract test. Linux
    behaviour/strings unchanged,
    no host `sh`/WSL2 added.
    Real-hardware agent-iso
    runtime-assets repair 🔬.

180. ✅ Windows vm/select
    rejection code follows the
    Linux contract
    (endpoint/CLI audit,
    continuing items 42-179).
    On Linux
    `POST /api/vm/select`
    answers every rejection
    400: an invalid name is
    "invalid VM name" and a
    name with no VM folder is
    "VM not found: <name>".
    The Windows daemon
    answered the missing VM
    404, so the same request
    read back a different
    status on Windows. The
    shared header-only
    `lsm/vm_select_answers.hpp`
    now carries the Linux
    rejection decision
    (`vm_select_rejection`,
    name judged before the
    folder, code and error
    text verbatim) and both
    daemons decide through
    it; Windows keeps its 409
    `restart_required` answer
    for selecting another VM
    and its save-failure 500,
    which have no Linux
    counterpart. Pinned by
    both-OS
    `lsm_vm_select_answers_tests`
    and a contract test. Linux
    behaviour/strings
    unchanged, no host
    `sh`/WSL2 added.
    Real-hardware vm/select
    rejection 🔬.

181. ✅ Windows offline-repair
    `user` validation follows
    the Linux contract
    (endpoint/CLI audit,
    continuing items 42-180).
    On Linux
    `POST /api/guest/offline-repair`
    validates the `user` hint
    before the busy refusal:
    a non-empty user over 64
    characters or carrying a
    character outside
    [A-Za-z0-9._-] is the 400
    "macOS user name contains
    unsupported characters.",
    and an empty user
    proceeds. The Windows
    daemon never read the
    body, so the same request
    started the repair (or
    hit the busy refusal)
    instead. The shared
    header-only
    `lsm/vm_install_answers.hpp`
    now carries the Linux
    validation
    (`offline_repair_user_gate`,
    rule and wording
    verbatim) and both OSes
    decide through it;
    Windows reads `user` with
    the shared Linux JSON
    reader (item 106) and
    evaluates it before the
    item 157 busy gate,
    keeping the Windows-only
    import refusal.
    Consuming the hint in
    the Windows repair itself
    is a separate design.
    Pinned by both-OS
    `lsm_vm_install_answers_tests`
    and a contract test.
    Linux behaviour/strings
    unchanged, no host
    `sh`/WSL2 added.
    Real-hardware
    offline-repair `user`
    validation 🔬.

182. ✅ Windows setup progress import
    bytes_done follows the Linux
    contract (endpoint/CLI audit,
    continuing items 42-181).
    On Linux `GET /api/setup/progress`
    measures an import job's
    `bytes_done` at read time from
    the allocated size of the regular
    files under the job's `dest_dir`
    when no progress line recorded
    bytes -- which the VM-folder and
    disk-image imports never do -- so
    the Manager shows the copy /
    conversion growing, with
    `dest_dir` the VM folder on the
    VM-folder route and its
    `imported/` subfolder on the
    disk-image route. The Windows
    daemon persisted `dest_dir` but
    never read it for progress (and
    set it to the VM folder on both
    routes), so `bytes_done` stayed
    0 for the whole import. The
    shared header-only
    `lsm/setup_progress_answers.hpp`
    now carries the Linux measurement
    (`setup_progress_import_bytes_done`,
    `st_blocks` verbatim on POSIX and
    `GetCompressedFileSizeW` for the
    same sparse/compressed allocation
    on Windows, recorded bytes still
    winning) and the dest_dir rule
    (`setup_progress_import_dest_dir`),
    and both daemons answer through
    them. Pinned by both-OS
    `lsm_setup_progress_answers_tests`
    and a contract test. Linux
    behaviour/strings unchanged, no
    host `sh`/WSL2 added.
    Real-hardware import progress
    bytes_done 🔬.

183. ✅ Windows agent-iso daemon route
    repairs runtime assets like Linux
    (endpoint/CLI audit, continuing
    items 42-182). On Linux
    `POST /api/vm/agent-iso` repairs the
    reims runtime assets after the
    name/action validation and before
    the script lookup for every valid
    action, status included, and a
    repair failure is 409 with the
    repair error verbatim, so a root
    missing runtime components
    self-repairs from a complete
    sibling root. The Windows daemon
    ran agent-iso.ps1 directly, so the
    same root failed inside the script
    instead (the daemon side of item
    179, which fixed the CLI; the
    import routes' internal mount
    repairs on neither OS and is
    untouched). The shared header-only
    `lsm/import_agent_iso_cli.hpp` now
    carries the Linux decision/code
    (`agent_iso_daemon_repairs_runtime_assets`,
    `kAgentIsoDaemonRepairFailureHttpCode`)
    and both daemons answer through
    them. Pinned by both-OS
    `lsm_import_agent_iso_cli_tests`
    and a contract test. Linux
    behaviour/strings unchanged, no
    host `sh`/WSL2 added.
    Real-hardware agent-iso daemon
    repair 🔬.

184. ✅ Windows guest-agent usage line
    follows the Linux contract
    (endpoint/CLI audit, continuing
    items 42-183). On Linux an unknown
    or missing `guest-agent`
    subcommand answers the terse
    `usage: lsm guest-agent
    install|offline-repair|btm-profile`
    and exits 2; the per-subcommand
    usage lines, which do spell out
    `[--user USER]` and `[path]`,
    already matched. The Windows CLI
    expanded the top line with those
    argument details, so the same
    typo'd command answered a
    different usage line there. The
    shared header-only
    `lsm/cli_usage_answers.hpp` now
    carries the Linux line
    (`guest_agent_usage_line`) and
    both CLIs print through it.
    Pinned by both-OS
    `lsm_cli_usage_answers_tests` and
    a contract test. Linux
    behaviour/strings unchanged, no
    host `sh`/WSL2 added.
    Real-hardware guest-agent usage
    line 🔬.

185. ✅ Windows vm usage line
    follows the Linux contract
    (endpoint/CLI audit, continuing
    items 42-184). On Linux an unknown
    or missing `vm` subcommand answers
    the terse
    `usage: lsm vm
    catalog|install|inspect|import|
    export|delete|sip ...`
    and exits 2; the per-subcommand
    argument details live in the
    top-level help (the Windows help
    now carries the Linux
    inspect/import/export/delete
    lines, WSM-branded, instead of
    one generic line). The
    Windows CLI expanded the line into
    six per-subcommand lines, so the
    same typo'd command answered
    different usage there. The shared
    header-only
    `lsm/cli_usage_answers.hpp` now
    carries the Linux line
    (`vm_usage_line`) and both CLIs
    print through it. Pinned by
    both-OS
    `lsm_cli_usage_answers_tests` and
    a contract test. Linux
    behaviour/strings unchanged, no
    host `sh`/WSL2 added.
    Real-hardware vm usage line 🔬.

186. ✅ Windows setup/begin existing-disk gate
    follows the Linux contract
    (endpoint/CLI audit, continuing
    items 42-185). On Linux
    `POST /api/setup/begin` with
    account settings, after the
    license and the account
    validation and before the busy
    refusal, refuses a served VM
    whose `disk.qcow2` and
    `opencore.qcow2` both exist but
    which is not a fresh install
    (no fresh-install state, or an
    origin other than `fresh` -- an
    imported disk) unmodified, and
    answers a fresh install already
    at phase `ready` as ready
    without a job; a fresh install
    short of ready resumes. The
    Windows provisioner had no such
    gate, so the same request on an
    imported disk started a setup
    job and rewrote the state to
    origin `fresh`, and a ready
    fresh install was set up again.
    The shared header-only
    `lsm/vm_install_answers.hpp`
    now carries the Linux rule and
    wording (`setup_begin_disk_gate`)
    and both provisioners decide
    through it, keeping the legacy
    fixed-account begin and the
    additional-VM existing check on
    their own gates. Pinned by
    both-OS
    `lsm_vm_install_answers_tests`
    and a contract test. Linux
    behaviour/strings unchanged, no
    host `sh`/WSL2 added.
    Real-hardware setup/begin
    existing-disk refusal and ready
    answer 🔬.

187. ✅ Windows usb CLI
    raw selector follows the Linux contract
    (endpoint/CLI audit, continuing
    items 42-186). On Linux
    `lsm usb attach|detach` posts
    the selector raw to
    `/api/usb/<sub>` and answers
    the daemon JSON alone, exit 0
    only on `"ok":true`; only
    `list` fetches
    `/api/usb/devices`, and its
    entry carries the key line
    alone (manufacturer then
    name, `(unnamed device)` for
    an empty name). The Windows
    CLI fetched the list and
    resolved the selector locally
    first, so resolution failures
    answered a local stderr line
    with different wording,
    absent selected rows resolved
    by vendor:product / `0:0`,
    success gained a human line
    after the JSON, and a detach
    the daemon could serve
    without enumeration (a
    remembered key, or a
    remembered vp/ECID variant it
    matches itself) never reached
    it when enumeration was
    unavailable; its list entry
    also added a selector line
    and dropped the unnamed
    marker beside a manufacturer.
    The shared header-only
    `lsm/usb_cli.hpp` now carries
    the Linux shape
    (`usb_cli_fetches_device_list`,
    `usb_cli_response_exit_code`,
    the list layout) and both
    CLIs decide through it; the
    daemon-side resolution,
    ambiguity and range checks
    are unchanged. Pinned by
    both-OS `lsm_usb_cli_tests`
    and a contract test. Linux
    behaviour/strings unchanged,
    no host `sh`/WSL2 added.
    Real-hardware usb
    attach/detach raw selector
    and list layout 🔬.

188. ✅ Windows setup progress
    values follow the Linux contract
    (endpoint/CLI audit, continuing
    items 42-187). On Linux
    `GET /api/setup/progress` spells
    the state `preparing-disk` /
    `first-boot` (unknown reads
    `idle`), fabricates no percent (a
    state change reports -1 unless
    Ready's measured 100, a failure
    -1/-1, and the answer percent is
    the measured stage percent when
    one exists), and measures the
    bytes at read time: the allocated
    size of the largest in-progress
    installer (`.part` under
    `runtime/reims-ctl/installers`),
    else from stage 4 the allocated
    `disk.qcow2`, with the Tahoe
    offline installer size as the
    only stage-2 total while a
    `.part` grows. The Windows
    provisioner answered `disk` /
    `first_boot` / `unknown`, stored
    the caller's guessed percent
    (42/46/50/58... plus time and
    disk-growth ramps, kept after a
    failure), scanned no `.part`,
    reported the disk's logical size
    and had no stage-2 total, so a
    download showed `bytes_done` 0
    beside a guessed percent. The
    shared header-only
    `lsm/setup_progress_answers.hpp`
    now carries the Linux readings
    (`setup_progress_state_name`,
    `setup_progress_state_percent`,
    `setup_progress_answer_percent`,
    `setup_progress_measured_bytes`,
    `setup_progress_bytes_total`) and
    both provisioners decide through
    them; the provision log tags
    follow the Linux spellings and
    the legacy-resume reader accepts
    both. Pinned by both-OS
    `lsm_setup_progress_answers_tests`
    and a contract test. Linux
    behaviour/strings unchanged, no
    host `sh`/WSL2 added.
    Real-hardware setup progress
    bytes/percent/state during a
    fresh install 🔬.

189. ✅ Windows `vm catalog`
    output follows the Linux contract
    (endpoint/CLI audit, continuing
    items 42-188). On Linux
    `lsm vm catalog` prints the
    catalog text alone and exits 0.
    The Windows CLI appended a
    `Note: on Windows Tahoe and
    Golden Gate are installable
    ('lsm vm install --os
    tahoe|goldengate'); legacy
    releases are catalog information
    only.` line, so the same
    command's output differed by one
    line and a script reading the
    last line saw prose instead of a
    catalog entry. The shared
    header-only
    `lsm/vm_catalog_cli.hpp` now
    carries `vm_catalog_cli_output`
    (the catalog text alone, the
    Linux output verbatim) and both
    CLIs print it. Pinned by both-OS
    `lsm_vm_catalog_cli_tests` and a
    contract test. Linux
    behaviour/strings unchanged, no
    host `sh`/WSL2 added.
    Real-hardware `vm catalog`
    output 🔬.

190. ✅ Windows `qmp-type` no-text
    usage follows the Linux contract
    (endpoint/CLI audit, continuing
    items 42-189). On Linux
    `lsm qmp-type` with no text falls
    through the dispatch guard
    (`argc>=3`) to the generic usage
    print on stdout and exits 2,
    like `lsm qmp` with no JSON;
    there is no dedicated qmp-type
    usage line. The Windows CLI
    printed a dedicated
    `usage: lsm qmp-type <text>`
    line to stderr (also exit 2), so
    the same missing-argument
    command answered different
    output on a different stream.
    The shared header-only
    `lsm/qmp_type_cli.hpp` now
    carries `qmp_type_cli_has_text`
    (the Linux guard, verbatim) and
    both CLIs guard the dispatch
    with it, so the no-text case
    falls through to the generic
    usage print on both OSes (the
    item 85 usage pin is inverted).
    Pinned by both-OS
    `lsm_qmp_type_cli_tests` and a
    contract test. Linux
    behaviour/strings unchanged, no
    host `sh`/WSL2 added.
    Real-hardware `qmp-type` 🔬.

191. ✅ Windows setup progress
    failure snapshot, resume_hint
    and restart restore follow the
    Linux contract (continuing items
    42-190). On Linux a failed setup
    answers title "macOS setup
    failed" with the error as its
    detail and a resume_hint for the
    OS kind and stage that failed,
    persisted with the job; a daemon
    restart (or re-pointing at
    another VM) recomputes the
    initial snapshot from disk, so a
    VM with disk.qcow2 and
    opencore.qcow2 whose fresh
    install is not phase "ready"
    restores as failed and resumable
    -- "macOS setup needs your
    settings again", the recorded
    error, stage, resume_hint and
    start epochs, taking its place
    in the newer-of import/
    provisioner choice -- else a
    present disk is ready, else idle
    "macOS setup required". The
    Windows provisioner set no
    failure title, detail or
    resume_hint, persisted no hint,
    and restored only ready/idle
    from its runtime-ready proof, so
    a failed fresh install came back
    idle after a restart and the
    Manager reopened the wizard at
    the start. The shared header-only
    `lsm/setup_progress_answers.hpp`
    now carries
    `setup_progress_failure` and
    `setup_initial_snapshot` (the
    Linux decision and strings,
    verbatim) and both provisioners
    use them; Windows keeps its own
    ready proof (the disk pair
    without its lsm-installing
    marker, or runtime_ready_for_vm)
    so an interrupted legacy install
    is not suddenly ready. Pinned by
    both-OS
    `lsm_setup_progress_answers_tests`
    and a contract test. Linux
    behaviour/strings unchanged, no
    host `sh`/WSL2 added.
    Real-hardware failed-setup
    restore 🔬.

192. ✅ Windows permanent "sip" csr
    choice during setup, additional-VM
    install and import follows the
    Linux contract (continuing items
    42-191; the remaining limit of
    item 25). On Linux the chosen csr
    options are applied
    unconditionally, so `csr_profile`
    "sip" with `csr_temporary=false`
    (the Manager's "Temporary only"
    box unticked) writes csr 0
    permanently: an imported VM whose
    OpenCore was relaxed ends up
    SIP-enabled for good, exactly as
    the user chose. The Windows
    daemon/provisioner applied the
    options only when
    `csr_options_non_default` held --
    a relaxed value or boot-args --
    and never looked at `temporary`,
    so the explicit permanent
    SIP-enabled choice was silently
    dropped and the relaxed value
    stayed, with a success answer
    either way. The shared
    `csr_options_non_default`
    (`lsm/setup_options.hpp`) now
    also holds for a permanent
    choice; the temporary default
    (and no csr fields) still does
    not touch the ESP, matching the
    Linux end state after its
    temporary apply and restore.
    Pinned by both-OS
    `lsm_csr_setup_tests` and a
    contract test. Linux
    behaviour/strings unchanged, no
    host `sh`/WSL2 added.
    Real-hardware permanent-sip
    import/setup 🔬.

193. ✅ Windows `disk resize` size
    reading follows the Linux contract
    (endpoint/CLI audit, continuing
    items 42-192). On Linux
    `lsm disk resize <image> <gib>`
    reads the size with a plain
    `strtoull` and hands it straight
    to the shared `disk_resize`: a
    leading number is the size, so
    `64abc`, ` 64` and `+64` all
    resize to 64 GiB, and a size with
    no leading number (`abc`, `0`,
    `0x40`) reads 0 and is refused by
    `disk_resize` itself -- after the
    image inspect -- with
    `Error: new size must be > 0`,
    exit 1. The Windows CLI
    pre-validated the whole argument
    and refused anything but a bare
    positive number with
    `Error: size must be a positive
    number of GiB`, exit 2, before
    touching the image, so the same
    command line resized on Linux and
    was a usage error on Windows, and
    the zero-size refusal differed in
    wording, exit code and order. The
    shared header-only
    `lsm/disk_resize_cli.hpp` now
    carries the Linux reading
    (`disk_resize_cli_gib`,
    `disk_resize_cli_bytes`, the
    success line) and both CLIs read
    the size through it; the shared
    `disk_resize` guards (zero size,
    shrink without `--allow-shrink`)
    are unchanged. Pinned by both-OS
    `lsm_disk_resize_cli_tests` and a
    contract test. Linux
    behaviour/strings unchanged, no
    host `sh`/WSL2 added.
    Real-hardware `disk resize` size
    reading 🔬.

194. ✅ Windows `POST /api/update/install`
    refusal is decided before macOS is
    stopped, like Linux (endpoint/CLI
    audit, continuing items 42-193). On
    Linux the endpoint answers its
    refusal at once -- self-update
    install is not available there --
    and never touches the running
    macOS. The Windows daemon shut
    macOS down first (guest shutdown
    plus runtime shutdown) and only
    then asked the updater, so a
    request with no update available
    ("WSM is up to date.") or with an
    install already running ("The
    update is already being
    installed.") still stopped the
    user's macOS and then answered the
    same 409. The shared header-only
    `lsm/update_install_answers.hpp`
    now carries the gate
    (`update_install_gate`: unsupported
    platform, then no update, then
    already installing; both strings
    verbatim) and both daemons decide
    it before any shutdown, as do both
    updaters' `install()` (the Windows
    re-check covers an install started
    between the gate and the shutdown;
    the setup/app-install busy refusal
    still answers first). A download
    failure after a real update was
    available still happens after the
    shutdown, as before. Pinned by
    both-OS
    `lsm_update_install_answers_tests`
    and a contract test. Linux
    behaviour/strings unchanged, no
    host `sh`/WSL2 added.
    Real-hardware update-install
    refusal 🔬.

195. ✅ Windows `POST /api/apps/launch`
    refuses a macOS that cannot start,
    like Linux (endpoint/CLI audit,
    continuing items 42-194). On Linux
    the launch starts the VM when it is
    not running and a failed start --
    macOS not installed yet, queued SIP
    settings that could not be applied,
    or the runtime start itself -- is a
    409 naming the app ("macOS is not
    installed yet. Finish setup before
    opening <app>.", "Could not start
    macOS to open <app>: <detail>"),
    never the queued-launch starting
    hint. The Windows daemon discarded
    `ensure_running()`'s result and
    error, kicked the streamer, queued
    the background launch retry and
    answered 200 with the starting hint
    even when macOS could not start at
    all, so the Manager toasted "macOS
    is starting" for a launch that
    would never open. The shared
    header-only
    `lsm/app_launch_status.hpp` now
    carries the refusal (the Linux 409,
    `app_launch_not_installed_error`,
    `app_launch_start_error`, both texts
    verbatim) and both daemons answer
    through it; Windows decides
    not-installed before the start and
    only kicks the streamer / queues the
    retry after a start that succeeded
    (a running or starting macOS still
    queues behind the starting hint, as
    on Linux). Pinned by both-OS
    `lsm_app_launch_status_tests` and a
    contract test. Linux
    behaviour/strings unchanged, no
    host `sh`/WSL2 added.
    Real-hardware app-launch start
    failure 🔬.

196. ✅ Windows other-VM restart never starts
    a VM that has not stopped, like Linux
    (endpoint/CLI audit, continuing items
    42-195). On Linux `POST /api/vm/action`
    restart stops a running VM, waits up to
    100 s for it to actually stop, and only
    then starts it; a VM still running after
    the wait is a 409 ("VM did not stop in
    time; restart was not completed.") and no
    start is issued. The Windows daemon's
    other-VM branch waited at most 30 s and
    then issued the start unconditionally, so
    a slow-stopping VM got a start against
    the still-running instance and could
    answer 200 `{"ok":true,"action":"restart"}`
    for a restart that never happened. The
    shared header-only
    `lsm/vm_power_answers.hpp` now carries
    the rule (`kVmActionRestartStopWaitSeconds`,
    `vm_action_restart_stop_timeout`,
    `kVmActionRestartStopTimeoutError`, the
    Linux wait, condition and text verbatim)
    and both daemons decide through it; a
    restart of a stopped VM and a failed stop
    never reach the wait, as on Linux. Pinned
    by both-OS `lsm_vm_power_answers_tests`
    and a contract test. Linux
    behaviour/strings unchanged, no host
    `sh`/WSL2 added. Real-hardware other-VM
    restart stop timeout 🔬.

197. ✅ Windows Golden Gate assembly sizing
    subtracts the other running VMs, like Linux
    (endpoint/CLI audit, continuing items
    42-196). On Linux the Golden Gate assembly
    QEMU is sized from host resources minus the
    other running VMs (a Tahoe beside the
    assembly keeps its vm.toml cpus/memory_mib;
    the target itself and stopped VMs never
    count, and an unparseable value contributes
    nothing, each field on its own), with the
    host reserve and caps in the shared
    `choose_install_resources`. The Windows
    daemon passed a fixed 0/0 for the other-VM
    totals, so the assembly was sized as if the
    host were empty and could starve the VM
    running beside it. The shared
    `lsm/install_progress.hpp` now carries the
    rule (`other_vm_install_resources`, the
    Linux condition verbatim) and both daemons
    gather each VM's running state and vm.toml
    values and sum through it; the assembly log
    line carries the subtracted totals on both
    OSes. Pinned by both-OS
    `lsm_install_resources_tests` and a
    contract test. Linux behaviour/strings
    unchanged, no host `sh`/WSL2 added.
    Real-hardware Golden Gate assembly sizing
    beside a running VM 🔬.

198. ✅ Windows other-VM delete stops
    the VM the Linux way before deleting
    (endpoint/CLI audit, continuing items
    42-197). On Linux `POST /api/vm/delete`
    for a running VM other than the served
    one issues the graceful stop, waits up
    to 100 s for it to actually stop (only
    when the stop command itself succeeded;
    a failed stop goes straight to the
    force stop), then force-stops and waits
    up to 30 s more, and deletes only once
    the VM has stopped; a VM still running
    after that is a 409 ("Could not stop
    VM '<name>' before deletion: <detail>"
    when the graceful stop failed, "VM
    '<name>' did not stop in time; it was
    not deleted." when it merely outlasted
    the waits). The Windows daemon waited
    at most 30 s, never force-stopped and
    discarded the stop result, so a
    slow-stopping VM was refused deletion
    after 30 s with the timeout text even
    when the stop had failed outright. The
    shared header-only
    `lsm/vm_import_export_contract.hpp` now
    carries the rule
    (`kVmDeleteStopWaitSeconds`,
    `kVmDeleteForceStopWaitSeconds`,
    `vm_delete_waits_for_graceful_stop`,
    `vm_delete_force_stop_needed`,
    `vm_delete_stop_failure_error`, the
    Linux waits, condition and texts
    verbatim) and both daemons decide
    through it; the served VM's own
    shutdown mechanics stay per-OS, as
    before, and the Windows stop-failure
    detail is WSM-branded. Pinned by
    both-OS
    `lsm_vm_import_export_contract_tests`
    and a contract test. Linux
    behaviour/strings unchanged, no host
    `sh`/WSL2 added. Real-hardware
    other-VM delete stop timeout 🔬.

199. ✅ Windows `lsm share --vm` passes the
    Linux name/existence gate (endpoint/CLI
    audit, continuing items 42-198). On Linux
    the shared-folder contract is the daemon
    endpoint (`/api/vm/shared-folders*`): the
    named VM must pass the standard VM-name
    rule (400 "invalid VM name") and its VM
    folder must exist (404 "VM not found:
    <name>"), in that order, before any config
    is read or written. The Windows CLI read
    and wrote
    `runtime\config\shared-folders-<vm>.conf`
    for whatever `--vm` said, so a traversal
    name (`--vm ..\..\foo`) wrote outside the
    config folder and a nonexistent VM
    silently accumulated an orphan config no
    guest would ever mount. The shared
    header-only `lsm/share_cli.hpp` now carries
    the rule (`shared_folder_vm_gate` and the
    daemon/CLI answers, the Linux decision and
    texts verbatim); the daemon helper and the
    Windows CLI both decide through it. The CLI
    applies it to an explicit `--vm` only --
    the resolved default is already validated
    and keeps its pre-install empty answer --
    answering `Error: invalid VM name: <name>`
    (exit 2, as `lsm vm sip`) or `Error: VM not
    found: <name>` (exit 1). Pinned by both-OS
    `lsm_shared_folders_tests` and a contract
    test. Linux behaviour/strings unchanged, no
    host `sh`/WSL2 added. Real-hardware
    `lsm share --vm` refusal 🔬.

200. ✅ Windows `lsm qmp-reset-hold`
    validates before it resets and
    reports failure (endpoint/CLI audit,
    continuing items 42-199). The command
    is a Windows-only upstream dev aid
    (reset the runtime, keep a combo such
    as `meta_l+r` pressed through firmware
    start); Linux has no counterpart, so
    the contract is the one every other
    CLI command follows: validate first,
    never claim success for work that did
    not happen. The Windows CLI
    interpolated the combo into the
    send-key JSON unvalidated (an empty
    segment, a quote or a backslash
    produced invalid QMP), read the hold
    time with `atof` (junk became 0, a
    negative or huge value wrapped the
    DWORD deadline), issued `system_reset`
    before any of that was checked,
    discarded every QMP result, and
    printed `reset, held ...` with exit 0
    even when QMP was unreachable. The
    shared header-only
    `lsm/qmp_reset_hold_cli.hpp` now
    carries the parsing and answers
    (`qmp_reset_hold_parse_combo`,
    `qmp_reset_hold_parse_seconds`,
    `qmp_reset_hold_send_key_command`,
    `qmp_reset_hold_exit_code`): a
    malformed combo or hold time is the
    usage error (exit 2) before QMP is
    touched, a failed reset exits 1 with
    no key press after it, and exit 0
    requires every press accepted. QEMU
    stays the authority on whether a
    well-formed qcode name exists; a
    refused press is a reported failure.
    Pinned by both-OS
    `lsm_qmp_reset_hold_cli_tests` and a
    contract test. Linux
    behaviour/strings unchanged, no host
    `sh`/WSL2 added. Real-hardware
    `lsm qmp-reset-hold` refusal/failure
    🔬.

201. ✅ Windows app icon conversion
    accepts the apps-sync PNG and a
    stale cached `.ico` is rebuilt
    (endpoint/CLI audit, continuing
    items 42-200). A registered app's
    `icon_path` is usually a host-cached
    PNG (guest apps-sync installs
    `<id>.png` and records it; the app
    installer does the same), sometimes
    a local `.icns` from an imported
    bundle. The Linux
    `convert_icns_to_ico` accepts both
    (PNG copied or wrapped PNG-in-ICO
    by output extension, `.icns` best
    PNG chunk), but the Windows body
    demanded the `icns` magic, so every
    PNG `icon_path` failed conversion
    and `lsm app-shortcut`,
    `lsm relink-shortcuts`, the daemon
    shortcut route and the daemon icon
    route produced iconless shortcuts
    (or no icon) for exactly the apps
    apps-sync registered. Those routes
    also converted only when no cached
    `.ico` existed, so an icon
    refreshed by a later apps-sync
    never reached the shortcut. The
    shared header-only
    `lsm/app_icon_convert.hpp` now
    carries the conversion (the Linux
    logic verbatim;
    `app_icon_convert_bytes` /
    `app_icon_convert_file`) and the
    refresh decision
    (`app_icon_ico_needs_refresh` /
    `app_icon_ico_refresh_needed`:
    rebuild when the source exists and
    the `.ico` is missing, empty or
    older than the source; with no
    usable source an existing `.ico`
    stays the fallback). Both OSes'
    `convert_icns_to_ico` run the
    shared file conversion. Pinned by
    both-OS `lsm_app_icon_convert_tests`
    and a contract test. Linux
    behaviour/strings unchanged, no
    host `sh`/WSL2 added. Real-hardware
    app-shortcut/relink icon 🔬.

202. ✅ Windows CLI reims-ctl lookup searches
    home and PATH (endpoint/CLI audit,
    continuing items 42-201). The Linux CLI
    searches for reims-ctl in the root's
    `cache/cargo/bin`, `runtime/reims-ctl/bin`
    and `bin`, then `$HOME/.cargo/bin` and
    `$HOME/.local/bin`, and finally falls back
    to the bare name so execvp searches PATH,
    so a reims-ctl installed by cargo or by
    hand outside the LSM root is still found.
    The Windows CLI searched only the three
    root locations (with `bin` before
    `runtime/reims-ctl/bin`, the reverse of
    Linux), so `lsm runtime ...` -- and the
    offline `lsm vm delete` stop sharing the
    passthrough -- failed with "reims-ctl.exe
    not found under <root>" when reims-ctl.exe
    lives in `%USERPROFILE%\.cargo\bin` or on
    PATH, exactly where a cargo install puts
    it. The shared header-only
    `lsm/reims_ctl_lookup.hpp` now carries the
    Linux candidate list verbatim
    (`reims_ctl_candidates`), the PATH walk
    (`reims_ctl_path_candidates`: empty entry
    is the current directory, quoted Windows
    entries tolerated) and the not-found
    refusal naming every searched place with
    the WSM Setup remedy kept. Both CLIs run
    the shared search; Linux keeps its bare-
    name PATH fallback. Pinned by both-OS
    `lsm_reims_ctl_lookup_tests` and a
    contract test. Linux behaviour/strings
    unchanged, no host `sh`/WSL2 added. Real-
    hardware `lsm runtime` with reims-ctl only
    in the home folder / on PATH 🔬.


203. ✅ Windows-only CLI commands exit 1 on
    failure (endpoint/CLI audit, continuing
    items 42-202). `lsm relink-shortcuts`,
    `lsm qmp-dump <file>` and
    `lsm snap-manager <file>` have no Linux
    counterpart, so the contract is the one
    every other CLI command already follows
    (app-shortcut, register-shell,
    desktop-shortcut, qmp-status, qmp-type,
    bench, compositor-verify, audio-verify,
    and qmp-reset-hold since item 200):
    never claim success for work that did
    not happen. relink-shortcuts printed
    "FAILED  <app>" for each shortcut it
    could not recreate and still returned
    0, so an upgrade script could not tell
    a relink that linked nothing from one
    that linked everything. qmp-dump and
    snap-manager wrote their output through
    an unchecked std::ofstream and printed
    their success line with exit 0 even
    when the path was unwritable and no
    file was created; snap-manager also
    discarded every GDI result (device
    contexts, bitmap, BitBlt, GetDIBits)
    and sized its pixel buffer from
    unchecked window geometry. The shared
    header-only `lsm/windows_cli_exit.hpp`
    now carries the relink exit code (any
    FAILED is 1, an empty registry 0), the
    checked binary write both file commands
    use, the write-failure refusal naming
    the path, and snap-manager's geometry /
    capture checks. Pinned by both-OS
    `lsm_windows_cli_exit_tests` and a
    contract test. Linux behaviour/strings
    unchanged, no host `sh`/WSL2 added.
    Real-hardware relink/qmp-dump/
    snap-manager failure exits 🔬.

204. ✅ Windows daemon VM-folder listing
    requires vm.toml behind a link
    (endpoint/CLI audit, continuing items
    42-203). The Linux daemon's vm_names()
    listing -- behind the install catalog
    and existing-VM check, the SSH port
    allocation, the Golden Gate assembly
    other-VM resources, the temporary-CSR
    tick and the remaining-VMs answer
    after a delete -- counts a linked VM
    folder only when the link target holds
    vm.toml: a VM folder may live on a
    large secondary mount, linked back
    into runtime/reims-ctl/vms, and a
    stray link to some other folder is
    not a VM. The Windows daemon
    duplicated that enumeration at every
    one of those sites with no link check,
    so a junction/symlink to a folder
    without vm.toml counted as an existing
    VM there, blocking an install under
    that name, listing in the catalog and
    surviving as a "remaining" VM after a
    delete. The shared header-only
    `lsm/vm_folder_listing.hpp` now
    carries the listing (the Linux rule
    verbatim; on Windows a link is a
    symlink or any reparse point, since a
    junction is the usual way to link a VM
    folder there) and both daemons use
    it. The /api/vms answer keeps its own
    enumeration on both OSes, exactly as
    Linux has it. Pinned by both-OS
    `lsm_vm_folder_listing_tests` and a
    contract test. Linux behaviour/strings
    unchanged, no host `sh`/WSL2 added.
    Real-hardware junction VM-folder
    listing 🔬.


205. ✅ Windows setup/install account fields
    count by presence, not by value
    (endpoint/CLI audit, continuing items
    42-204). On Linux POST /api/setup/begin
    and the Tahoe POST /api/vm/install always
    parse the fresh-install settings, so a
    body whose account fields are present
    but empty ({"username":"","password":""},
    or an empty locale field alone) fails
    validation with a 400. Item 13 kept a
    Windows-only fixed-account install for a
    body with no account fields at all, but
    the Windows daemon decided "has account
    fields" by non-empty values, so
    present-but-empty (or non-string) fields
    read as absent and the same body started
    the fixed `lsm` account install instead
    of being refused -- an all-empty form, or
    a script sending empty strings, installed
    an account nobody chose. The shared
    header-only
    `lsm/fresh_install_account_fields.hpp`
    now carries the presence rule (any of
    the seven fields the settings parser
    reads, whatever its value) and the
    Windows daemon's two decisions use it;
    only a body with none of them keeps the
    fixed-account install. The Golden Gate
    install already parsed unconditionally
    on both OSes, and the CLI already counted
    an account option by presence. Pinned by
    both-OS
    `lsm_fresh_install_account_fields_tests`
    and a contract test. Linux
    behaviour/strings unchanged, no host
    `sh`/WSL2 added. Real-hardware
    present-but-empty setup/install refusal
    🔬.

206. ✅ Windows compact reservation refuses
    what it cannot fulfil
    (endpoint/CLI audit, continuing items
    42-205). On Linux POST /api/vm/compact
    compacts at once and refuses first: a
    running macOS is a 409 "Stop macOS
    before compacting its disk." and a
    missing qemu-img or macOS disk is a
    409 "qemu-img or macOS disk is
    missing.". Windows keeps its
    reservation (Settings > Free up space
    schedules the compact for the next
    idle stretch, so a running macOS
    still schedules), but the daemon
    answered 200 {"scheduled":true}
    unconditionally: with no disk or no
    qemu-img.exe the idle consumer could
    never compact, asked during
    setup/import/app-install the marker
    outlived the job and shut the VM down
    at some later idle stretch, and a
    marker that could not be written (no
    runtime\config yet) was still
    reported scheduled while nothing was
    queued. The shared header-only
    `lsm/vm_compact_answers.hpp` now
    carries both gates (Linux running/
    missing verbatim; Windows busy and
    the same missing refusal) and the
    checked marker write (parent created,
    failure a 500 "could not write
    compact request"), and both daemons
    use it. Pinned by both-OS
    `lsm_vm_compact_answers_tests` and a
    contract test. Linux
    behaviour/strings unchanged, no host
    `sh`/WSL2 added. Real-hardware
    compact refusal/schedule 🔬.

207. ✅ Windows current-VM stop failure
    text follows the Linux contract
    (endpoint/CLI audit, continuing items
    42-206). On Linux POST /api/vm/action
    stop on the current VM answers the bare
    409 "could not stop macOS" with no
    detail, while a restart whose stop
    fails answers the shared action
    failure "VM restart failed for <name>:
    <detail>", exactly like a failed
    start. The Windows daemon answered
    both with one shared "could not stop
    macOS: <detail>", so a stop leaked a
    detail Linux never sends and a restart
    named neither the action nor the VM.
    The shared header-only
    `lsm/vm_power_answers.hpp` now carries
    both texts (Linux verbatim) and both
    daemons use them; the other-VM branch
    and the start failures already used
    the shared action text and keep it
    through the same helper. Pinned by
    both-OS `lsm_vm_power_answers_tests`
    and a contract test. Linux
    behaviour/strings unchanged, no host
    `sh`/WSL2 added. Real-hardware
    current-VM stop/restart failure text
    🔬.

208. ✅ Windows `lsm share` parses its
    arguments strictly (endpoint/CLI audit,
    continuing items 42-207). `share` is
    Windows-only (the Linux contract is the
    daemon endpoint, item 199), so the
    contract is the one every other CLI
    subcommand follows on both OSes
    (`vm export`/`delete`/`sip`, `setup`,
    `vm install`, `guest-session`): an
    unknown argument is refused with
    `Error: unknown <cmd> argument: X`
    (exit 2) before any side effect. The
    Windows CLI only scanned for
    `--vm`/`--read-only` and ignored the
    rest, so a mistyped `--read-onlyy`
    shared the folder read-write (the
    guest could then change or delete the
    host files), a value-less `--vm` or
    the `--vm=NAME` spelling the scan never
    matched silently fell back to the
    resolved VM -- bypassing the item 199
    name/existence gate -- and the success
    line named neither the VM nor the
    access mode, so neither mistake was
    visible; `list`/`remove` likewise
    ignored unknown arguments and could
    read or remove the resolved VM's
    folders. The shared header-only
    `lsm/share_cli.hpp` now carries the
    strict reading (`parse_share_cli_args`:
    `--vm` takes the next argument
    literally, a missing value is the
    unknown argument as a missing
    `--confirm` value is for `vm delete`,
    a repeated `--vm` keeps the last
    value, `--read-only` belongs to `add`
    alone) and the Windows CLI decides
    through it before any config is read
    or written or the daemon is asked; the
    scan still starts after the subcommand
    / folder positional (item 145), so a
    folder or id spelled like a flag stays
    positional, and correctly spelled
    commands answer byte-identically.
    Pinned by both-OS
    `lsm_shared_folders_tests` and a
    contract test. Linux
    behaviour/strings unchanged, no host
    `sh`/WSL2 added. Real-hardware
    `lsm share` argument refusal 🔬.

209. ✅ Windows template save refuses
    what it cannot copy consistently
    (endpoint/CLI audit, continuing
    items 42-208). `POST
    /api/template/save` is Windows-only
    (Linux has no such route; the
    template is only read back as
    telemetry `has_template` and no
    Manager/CLI caller uses it, but
    item 44 kept the route on purpose,
    so it is gated, not retired). The
    daemon copied the served VM's
    disk/NVRAM over
    `runtime\templates\macos-base.qcow2`
    / `OVMF_VARS.fd` with `Copy-Item
    -Force` and no gate at all: a
    running macOS (an inconsistent
    copy -- the Linux export and
    compact gates refuse exactly that,
    items 118/206), a busy
    setup/import/app-install, a
    missing disk/NVRAM, or a legacy
    job already running all still
    started the overwrite, a copy that
    could not even start answered 200
    `{"ok":false}` with no error text,
    and paths embedded in PowerShell
    single quotes unescaped broke on a
    root containing `'`. The shared
    header-only
    `lsm/template_save_answers.hpp`
    now carries the gate (running --
    the export wording adapted to
    saving a template, VM named --
    then busy with the item 206
    wording, then missing disk/NVRAM,
    then the legacy job, all 409
    `{"ok":false,"error":...}` before
    the template directory is created
    or the copy started; a start
    failure is the same 409 shape
    instead of the bare 200) and the
    copy command with every path
    single-quoted and `'` doubled.
    The success answer 200
    `{"ok":true}` is unchanged.
    Pinned by both-OS
    `lsm_template_save_answers_tests`
    and a contract test. Linux
    behaviour/strings unchanged, no
    host `sh`/WSL2 added. Real-hardware
    template-save refusal 🔬.

210. ✅ Windows-only CLI commands refuse
    arguments past their documented form
    (endpoint/CLI audit, continuing
    items 42-209). `snap-manager
    <file>`, `qmp-reset-hold <combo>
    <seconds>`, `relink-shortcuts`,
    `hide-runtime-windows` and
    `qmp-dump <file>` are Windows-only
    (no Linux counterparts), so the
    contract is the one every other CLI
    subcommand follows on both OSes
    (`vm export`/`delete`/`sip`,
    `setup`, `vm install`,
    `guest-session`, `share` since
    item 208): an unknown argument is
    refused with `Error: unknown <cmd>
    argument: X` (exit 2) before any
    side effect. The five ignored
    every argument past their form and
    ran anyway -- `relink-shortcuts
    --dry-run` still deleted and
    recreated every shortcut,
    `qmp-reset-hold meta_l+r 5
    --dry-run` still reset the
    runtime, `hide-runtime-windows
    --list` still moved the QEMU
    windows off-screen, and an extra
    word after the snap-manager /
    qmp-dump output file was silently
    dropped. The shared header-only
    `lsm/windows_cli_args.hpp` now
    carries the fixed-arity reading
    (`windows_cli_unknown_argument`:
    the first argument past the
    documented count is the unknown
    argument; fewer arguments still
    fall through the existing guard to
    the generic usage print) and the
    Windows CLI decides through it
    before the window, QMP, the
    shortcut registry or the output
    file is touched, so correctly
    spelled commands answer
    byte-identically. Pinned by
    both-OS `lsm_windows_cli_args_tests`
    and a contract test. Linux
    behaviour/strings unchanged, no
    host `sh`/WSL2 added. Real-hardware
    extra-argument refusal 🔬.

211. ✅ Windows setup click/key validate
    before touching QMP
    (endpoint/CLI audit, continuing
    items 42-210). `POST
    /api/setup/click` and `POST
    /api/setup/key` are Windows-only
    (Linux has no such routes and no
    Manager/CLI caller uses them; with
    `GET /api/setup/frame` they are the
    manual setup-assist trio driving
    the provisioner VM over QMP). The
    daemon acted before it validated:
    a click body with no comma, or
    non-numeric halves, fell through
    `atoi` to a real click at 0,0 --
    the top-left corner of the
    installer screen -- and
    out-of-range coordinates went to
    QMP unchecked; a key body was
    embedded raw into the QMP
    input-send-event JSON, so a quote
    or brace in it broke (or bent) the
    command; and a failed click or key
    still answered 200 `{"ok":false}`
    with no error text, the shape items
    89/206/209 retired elsewhere. The
    shared header-only
    `lsm/setup_input_answers.hpp` now
    carries the parsing (click exactly
    `<x>,<y>` within the QMP
    absolute-axis range 0..32767, key
    exactly one QEMU qcode, surrounding
    whitespace trimmed as in item 100)
    and the refusal wording: a
    malformed body is a 400
    `invalid setup click coordinates` /
    `invalid setup key` before QMP is
    touched, and an undeliverable
    request is a 409 `could not send
    the setup click` / `could not send
    the setup key` instead of the bare
    200. The success answer 200
    `{"ok":true}` is unchanged. Pinned
    by both-OS
    `lsm_setup_input_answers_tests`
    and a contract test. Linux
    behaviour/strings unchanged, no
    host `sh`/WSL2 added. Real-hardware
    setup click/key refusal 🔬.

212. ✅ Windows add-builtin names its refusal
    (endpoint/CLI audit, continuing
    items 42-211). Linux runs
    `POST /api/apps/install`,
    `/api/apps/import` and
    `/api/apps/add-builtin` through one
    handler with no guest-path vetting and
    no busy refusal: any non-empty body
    starts a job that registers the path
    as a built-in. Windows keeps its
    guest-path vetting and one-job busy
    refusal (item 163), but
    `AppInstaller::start_builtin` returned
    0 for both refusals, so the daemon
    answered an invalid guest path (a host
    path, a traversal, a trailing newline
    under item 163) with the busy 409
    `LSM is busy adding another app. Try
    again when it finishes.` even when
    nothing was running -- a caller could
    not tell a bad path, which retrying
    never fixes, from a busy installer,
    which it does. The shared
    `lsm/app_install_status.hpp` now
    carries the start outcome
    (`app_builtin_start_gate` /
    `AppBuiltinStartResult`): the path is
    vetted before the busy state is
    claimed, an invalid guest path is a
    400 `invalid guest app path` (the
    common 400-invalid / 409-busy contract
    of the other routes; Linux has no such
    refusal to copy) whether or not a job
    is running, and only a vetted path
    refused by a running job is the busy
    409, wording unchanged. The app-scan
    seeding loop likewise breaks only on a
    started job, skipping an invalid
    seeded path. Pinned by both-OS
    `lsm_app_install_status_tests` and a
    contract test. Linux
    behaviour/strings unchanged, no host
    `sh`/WSL2 added. Real-hardware
    add-builtin refusal 🔬.


213. ✅ Windows provision stop names what it
    cannot stop (endpoint/CLI audit,
    continuing items 42-212).
    `POST /api/provision/stop` is
    Windows-only (Linux has no such route
    and no Manager/CLI caller uses it). It
    cancelled only the legacy provisioning
    job -- today only the template-save
    copy runs there -- discarded the
    `TerminateProcess` result, and answered
    200 `{"ok":true}` unconditionally,
    even while a real macOS setup, import
    or app installation was running, none
    of which this route can stop: the
    caller was told the work had stopped
    when it had not. The shared
    `lsm/provision_stop_answers.hpp` now
    carries the decision: the legacy job
    is still cancelled when it runs (its
    copy is independent of the real work,
    and the item 209 gate already refuses
    to start it while that work runs, so
    the overlap is a race), a cancel that
    fails is a 409 `could not stop the
    provisioning job`, and real work
    still running is a 409 naming it
    (`macOS setup is running and cannot
    be stopped from here.` / `An import
    is running and cannot be stopped from
    here.` / `An app installation is
    running and cannot be stopped from
    here.`, new wording because the
    existing busy refusals say work is
    running, not that this route cannot
    stop it) instead of the claiming
    200. Nothing running stays the
    idempotent 200 `{"ok":true}` -- the
    requested state already holds -- and
    the legacy reader thread now clears
    the process handle under the mutex
    before closing it, so the cancel
    check cannot read a closed handle.
    Pinned by both-OS
    `lsm_provision_stop_answers_tests`
    and a contract test. Linux
    behaviour/strings unchanged, no host
    `sh`/WSL2 added. Real-hardware
    provision-stop refusal 🔬.

214. ✅ Windows stream key validates before
    queueing (endpoint/CLI audit,
    continuing items 42-213).
    `POST /api/stream/key` is
    Windows-only diagnostics (Linux
    has no such route and no
    Manager/CLI caller uses it; the
    Linux input diagnostics route is
    `POST /api/stream/input-test`, a
    different JSON shape). The body is
    one QEMU qcode pressed through the
    real rootless input path, but the
    daemon answered 200 `{"ok":true}`
    before it validated: `debug_key`
    silently did nothing for a body
    with any non-alphanumeric
    character (a script's trailing
    newline included), an empty body
    queued an empty qcode press and
    release, and an uppercase body
    was queued verbatim for QMP to
    reject -- every one reported as
    success, the shape item 211
    retired for `POST /api/setup/key`.
    The shared
    `lsm/stream_key_answers.hpp` now
    refuses anything that is not one
    qcode with a 400 `invalid stream
    key` before anything is queued,
    reusing the item 211 qcode parser
    (lowercase letters, digits and
    underscores, surrounding
    whitespace trimmed, so `esc\n`
    now presses Esc instead of doing
    nothing). There is no 409
    counterpart: delivery runs through
    the streamer's asynchronous input
    queue (the input loop retries,
    logs and drops an undeliverable
    event), so the route can decide
    the body's validity, not its
    delivery, and gating on the SSH
    watcher would refuse boot-time
    diagnostics QMP could still
    deliver. The success answer 200
    `{"ok":true}` is unchanged.
    Pinned by both-OS
    `lsm_stream_key_answers_tests`
    and a contract test. Linux
    behaviour/strings unchanged, no
    host `sh`/WSL2 added.
    Real-hardware stream-key refusal
    🔬.
215. ✅ Windows stream dump validates its
    window id before lookup
    (endpoint/CLI audit, continuing
    items 42-214).
    `POST /api/stream/dump` is
    Windows-only diagnostics (Linux
    has no such route and no
    Manager/CLI caller uses it; a
    script posts a runtime window id
    and the daemon saves the frame
    last presented for it as a .bmp).
    The body went through `strtoul`
    unchecked: an empty or
    non-numeric body became window id
    0 and answered 404 `{"ok":false}`
    with no error text, `123abc` was
    truncated to 123 and could dump
    a different window than the one
    named, `-1` wrapped to the
    largest id, and an id past the
    32-bit range saturated onto it --
    the validation-before-answer
    shape items 211/214 retired. The
    shared
    `lsm/stream_dump_answers.hpp`
    now refuses anything that is not
    one uint32 window id (decimal
    digits only, surrounding
    whitespace trimmed, no sign, the
    whole uint32 range well-formed
    because the menu-bar strip id is
    0xFFFFFF01; zero stays
    well-formed and keeps the
    previous 404, since it names no
    window rather than no id) with a
    400 `invalid stream dump window
    id` before any frame is looked up
    or written. A well-formed id
    keeps the previous answers byte
    for byte: 200 `{"ok":true}` when
    the frame was saved, 404
    `{"ok":false}` when no presented
    frame is held for it.
    Pinned by both-OS
    `lsm_stream_dump_answers_tests`
    and a contract test. Linux
    behaviour/strings unchanged, no
    host `sh`/WSL2 added.
    Real-hardware stream-dump
    refusal 🔬.
216. ✅ Windows CLI auto-starts the
    daemon for the eight Linux
    ensure_daemon commands
    (endpoint/CLI audit, continuing
    items 42-215). On Linux `setup`,
    `vm install`, `launch`,
    `guest-agent offline-repair`,
    `usb list|attach|detach`,
    `display-mode`, `display-backend`
    and `display-scale` call
    ensure_daemon() before talking
    to lsmd, so they work with no
    daemon running (the ninth call
    site is the lsmlaunch argv0 form,
    which Windows lsmlaunch.exe
    already covers with
    ensure_service()). The Windows
    CLI spawned nothing: every one
    of those commands failed with
    `Error: lsmd is not running on
    127.0.0.1:<port>; start WSM
    Manager first.` exit 1, so a
    script -- or a fresh install that
    has not opened the Manager yet --
    could not use them at all. The
    shared
    `lsm/cli_daemon_autostart.hpp`
    now carries the Linux contract
    (the eight routes, the
    /api/health predicate, the
    `lsmd could not be started`
    exit-1 failure answer) and both
    CLIs use it: the Windows CLI
    spawns lsmd.exe beside itself
    detached with no window and no
    arguments, the exe folder as
    working directory -- the
    lsmlaunch.exe ensure_service()
    route; lsmd resolves its own
    root -- and waits on /api/health
    with the Linux predicate for the
    lsmlaunch budget (100 tries,
    100 ms apart), so something else
    listening on the port is not
    mistaken for lsmd. The spawn sits
    at the eight explicit command
    sites only, never inside the
    shared HTTP helper, so the quiet
    probes (served-VM reads, `vm
    sip`, `vm delete`) and
    `setup-progress` keep the Linux
    no-spawn behaviour; it happens
    only once the command is
    well-formed and, for `setup` /
    `vm install`, after the account
    password prompt and validation
    (the Linux order), with the held
    password wiped on a failed start,
    so a usage error or a refused
    password starts nothing. Pinned
    by both-OS
    `lsm_cli_daemon_autostart_tests`
    and a contract test. Linux
    behaviour/strings unchanged, no
    host `sh`/WSL2 added.
    Real-hardware CLI daemon
    auto-start 🔬.
217. ✅ Windows executables run
    with UTF-8 argv and paths
    (endpoint/CLI audit, continuing
    items 42-216). Linux argv and
    path strings are UTF-8 bytes,
    and the Windows side already
    spoke UTF-8 everywhere except
    the ANSI code page: the Manager
    and CLI send UTF-8 JSON bodies
    to lsmd, `root.txt` is written
    as UTF-8, and the app installer
    had to widen UTF-8 paths by hand
    because the narrow
    `std::filesystem` /
    `CreateProcessA` APIs read them
    in the system ANSI code page.
    So a character outside that page
    became `?` in CLI argv (a
    Japanese path on an en-US
    Windows), a Japanese VM name
    created from the Manager landed
    in a mojibake folder, and a
    Japanese data root pinned in
    `root.txt` resolved to a folder
    that does not exist. The four
    shipped executables (`lsm`,
    `lsmd`, `LsmManager`,
    `lsmlaunch`) now carry an
    `activeCodePage=UTF-8` manifest
    (`src/lsm-runtime/lsm.manifest`,
    merged with the linker manifest),
    so argv, the environment, narrow
    filesystem paths and
    `CreateProcessA` command lines
    are UTF-8 like Linux; the Qt
    Manager app is Linux-only and
    the unit-test executables are
    not shipped, so neither carries
    it. The CLI also switches its
    console input/output code pages
    to UTF-8 for its own lifetime
    and restores the saved pages on
    exit (shared
    `lsm/cli_console_codepage.hpp`),
    so UTF-8 output does not print
    as mojibake on a CP932 console
    and the parent shell's console
    is left as found. Pinned by
    both-OS
    `lsm_cli_console_codepage_tests`,
    a contract test, and a Windows
    CI step that checks the embedded
    manifest in all four executables
    and inspects a disk image under
    a Japanese folder through the
    CLI. Linux behaviour/strings
    unchanged, no host `sh`/WSL2
    added. Real-hardware non-ACP
    paths (Japanese VM name from the
    Manager, Japanese data root,
    CP932 console output) 🔬.
218. ✅ Windows daemon guest-connected
    answers follow the live streamer
    (endpoint/CLI audit, continuing
    items 42-217). On Linux the
    guest-connected signal is the
    started guest bridge: `/api/windows`
    lists only while it is connected
    for the named VM,
    `/api/stream/status` answers
    `guest_connected`,
    `/api/guest-session/status` answers
    `guest_bridge_connected`, and
    `/api/guest-session/verify` treats
    a connected guest as a ready
    logged-in session. The Windows
    daemon constructs its GuestBridge
    but never starts it (WindowMode
    pixels/input go over QMP, the
    window list over the streamer's
    SSH reporter), so those answers
    read a permanently-false
    `is_connected()`: `/api/windows`
    was always empty (the Manager's
    running-apps set never
    populated), stream/status
    `guest_connected` was always
    false, and guest-session verify
    never took the connected shortcut.
    They now read the shared
    `lsm/guest_connected_answers.hpp`
    predicate -- bridge or streamer
    watching (the reporter only runs
    for the logged-in console user,
    the signal vm/status, vm/settings
    and guest/permissions already
    answered) -- with the named-VM
    gating kept, so another VM is
    never reported connected. Linux
    passes no streamer signal and is
    unchanged; `agent_version` and the
    bridge counters in stream/status
    stay the bridge's (empty/0 on
    Windows, no other source). Pinned
    by both-OS
    `lsm_guest_connected_answers_tests`
    and a contract test. Linux
    behaviour/strings unchanged, no
    host `sh`/WSL2 added.
    Real-hardware Manager
    running-apps / stream-status /
    guest-session read-back 🔬.
219. ✅ Windows runtime build
    initialises a fresh MSYS2 pacman
    keyring (clean-machine install
    defect, ahead of the audit
    queue). On a machine where setup
    installed MSYS2 with winget and
    immediately ran the reims-vgpu
    build, `scripts/install-ctl.sh`
    ran pacman against a keyring that
    had never been initialised, so
    package signature verification
    failed and the QEMU runtime build
    could not complete on first
    install; running
    `pacman-key --init` and
    `pacman-key --populate msys2` by
    hand and re-running setup
    succeeded (measured 2026-12-28).
    `scripts/build-wsm-runtime.ps1`
    -- the single path first-run
    setup and the legacy
    `build-lsm-runtime.ps1` wrapper
    both take -- now checks
    `etc\pacman.d\gnupg\pubring.gpg`
    before the build: missing or
    under 16 KiB counts as
    uninitialised (a populated
    keyring measured 44,079 bytes;
    `--init` alone leaves only the
    local key, a few KB) and runs
    `pacman-key --init` then
    `--populate msys2` in the MSYS
    shell (the keyring is shared by
    every MSYSTEM; the build itself
    stays CLANG64), for a
    just-installed and an existing
    uninitialised MSYS2 alike. An
    already-populated keyring is not
    re-initialised. A pacman-key
    failure, or a pubring still
    missing/small afterwards, stops
    the script with a named error
    instead of falling into the
    signature failure, and `-DryRun`
    prints which of the two it would
    do. Pinned by a contract test.
    Linux behaviour/strings
    unchanged, no host `sh`/WSL2
    added. A from-scratch MSYS2
    re-run on real hardware 🔬.
220. ✅ Windows apps/remove
    cleans up only after the
    registry removal succeeds.
    On Linux `POST /api/apps/remove`
    removes the registry entry
    first and the desktop
    shortcuts only when that
    succeeded, so a failed
    registry save -- the entry is
    still on disk and a reload
    brings it back -- leaves the
    app exactly as it was. The
    Windows daemon deleted the
    shortcuts, the cached icon
    and, irreversibly in a
    detached thread, the guest
    bundle itself (`pkill` plus
    `sudo rm -rf`) before it
    touched the registry, so the
    same failed save answered
    `ok:false` with the app
    already destroyed in the
    guest and no hidden-apps
    record to keep the scan from
    re-adding what was left. Both
    daemons now decide the
    cleanup in the shared
    `lsm/apps_shortcut_remove_answers.hpp`
    (`apps_remove_cleanup`) after
    the registry removal: nothing
    is deleted unless the removal
    succeeded. Windows keeps its
    extra cleanup -- guest bundle
    (the non-Apple `/Applications/`
    guard moved to the header
    verbatim) and icon cache,
    current VM only, another
    VM's icon kept -- and its
    hidden-apps record, now gated
    on the same success. Pinned
    by both-OS
    `lsm_apps_shortcut_remove_answers_tests`
    and a contract test. Linux
    behaviour/strings unchanged,
    no host `sh`/WSL2 added.
    Real-hardware failed-save /
    normal-remove read-back 🔬.
221. ✅ Windows "installed"
    means both disks, not
    vm.toml alone. On Linux a VM
    is installed when
    `disk.qcow2` and
    `opencore.qcow2` are both
    there (`vm_installed()`):
    a not-running VM without
    both answers
    `state:"not_installed"`, and
    `POST /api/desktop/open`
    refuses with the
    not-installed 409 before
    rewriting `display_mode`
    (an app launch likewise,
    when not running). The
    Windows served-VM state and
    those refusals instead
    gated on RuntimeHost's
    NotInstalled, which meant
    only "vm.toml missing" --
    and reims-ctl writes
    vm.toml before macOS
    exists -- so a folder
    holding vm.toml but no (or
    one) disk answered
    `installed:false` with
    `state:"stopped"`, and the
    desktop press rewrote
    `display_mode` to "desktop"
    before the start failed
    generically. Both daemons
    now judge through the
    shared headers
    (`vm_disks_installed` /
    `vm_status_served_state`,
    `desktop_open_refuses_not_installed`,
    `app_launch_refuses_not_installed`);
    a running served VM keeps
    the Windows runtime
    vocabulary. Pinned by
    both-OS
    `lsm_vm_status_answers_tests`,
    `lsm_desktop_open_answers_tests`,
    `lsm_app_launch_status_tests`
    and a contract test. Linux
    behaviour/strings
    unchanged, no host
    `sh`/WSL2 added.
    Real-hardware diskless-VM
    status/desktop/launch
    read-back 🔬.
222. ✅ Windows daemon answers
    are sent in full, not by one
    send(). On Linux every daemon
    response goes through a
    send_all loop: a partial
    send() (a large answer -- the
    app list, an icon, a log --
    filling the socket buffer
    while the Manager is slow to
    read) is followed by sends of
    the remainder. The Windows
    daemon issued a single send()
    per answer at ten call sites
    and discarded the result, so
    a partial send truncated the
    response while the head still
    promised the full
    Content-Length, leaving the
    client hanging or failing on
    a short body. Both daemons
    now send through the shared
    header-only loop
    (`lsm/daemon_http_send.hpp`
    `daemon_http_send_all`, chunks
    capped at 1 MiB for Winsock's
    int length); neither daemon
    sets a send timeout, so none
    was added. Pinned by both-OS
    `lsm_daemon_http_send_tests`
    and a contract test. Linux
    behaviour/strings unchanged,
    no host `sh`/WSL2 added.
    Real-hardware large-answer
    read-back 🔬.
223. ✅ Clean-Windows fresh
    install preflight no longer
    requires ambrosia firmware.
    ambrosia/ is ARM64 UEFI
    firmware: the Windows
    runtime build never
    produces it and x86_64
    guests boot via
    OpenCore/OVMF, yet the
    Windows
    `missing_reims_runtime_assets`
    required it, so a clean
    machine that setup had
    fully placed still failed
    Stage 1/10 preflight
    (measured DESKTOP-AQUBLRL,
    2026-12-28). Windows now
    requires reims-ctl + QEMU +
    install.toml only (ambrosia
    still carried from a
    sibling root when present;
    Linux unchanged), and
    `build-wsm-runtime.ps1` /
    first-run setup verify
    install.toml too so setup
    cannot report success and
    then fail preflight. Pinned
    by a clean-root regression
    in `lsm_vm_import_tests`.
    Real-hardware fresh-install
    continuation 🔬.
224. ✅ Windows fs/open answers only
    an open that was dispatched.
    `POST /api/fs/open` is the
    Manager's "Show in Finder"
    button. On Linux the answer is
    decided synchronously: the
    shared folder is created, and
    when xdg-open is available the
    open is dispatched and the
    answer is 200 {"ok":true}; when
    it is not, the answer is 409
    `xdg-open is not available`.
    The Windows route opens Finder
    at the Windows drives inside
    macOS instead, so it first
    needs the share on and macOS
    running -- both already 409s
    naming the reason -- but then
    it answered 200 {"ok":true} at
    once and waited in a detached
    thread for the guest watcher,
    up to 60 s, silently discarding
    the request when the watcher
    never came up: the Manager saw
    success, no Finder opened, and
    no error was ever shown, and
    the reveal's own result was
    discarded the same way. The
    outcome is now decided before
    the answer through the shared
    header-only
    `lsm/fs_open_answers.hpp`
    (`fs_open_answer`): the same 60
    s guest-watcher wait and the
    reveal run in the request (like
    the other-VM restart's 100 s
    stop wait, item 196), a watcher
    that never comes up is a 409
    `macOS did not become ready in
    time to open Finder.`, a failed
    reveal is a 409 `could not open
    Finder at the Windows drives`,
    and only a dispatched open
    answers the unchanged 200
    {"ok":true}; the share-off and
    start refusals keep their
    wording and code. Pinned by
    both-OS
    `lsm_fs_open_answers_tests` and
    a contract test. Linux
    behaviour/strings unchanged, no
    host `sh`/WSL2 added.
    Real-hardware fs/open answers
    🔬.

225. ✅ Fresh-install `reims-ctl create` no longer passes a dropped
    `--prev-lang` flag. Older reims-ctl took
    `--prev-lang <language>:0` to seed the installer language and
    both provisioners passed it unconditionally; the pinned
    Windows runtime build (reims-vgpu 3731afd9) dropped the
    option, so a clean-Windows fresh install that passed Stage
    1/10 failed Stage 2/10 (download) instantly with clap's
    "unexpected argument '--prev-lang' found", before any
    download (measured DESKTOP-AQUBLRL, 2026-12-28, provision.log
    `lsm-runtime create ... --prev-lang ja-JP:0 ... -> 2`). Both
    provisioners now probe the installed binary's
    `create --help` and pass the flag only when still offered
    (shared header-only `lsm/reims_create_args.hpp`); the chosen
    locale is applied by offline provisioning either way and
    Setup Assistant recognition covers localized and
    default-language screens. Pinned by both-OS
    `lsm_fresh_install_tests`. Real-hardware fresh-install
    continuation 🔬.
226. ✅ Desktop shortcut at
    initial install. The
    installer's desktopicon
    task was unchecked by
    default and first-run
    setup created no
    shortcut, so a fresh
    install left the Manager
    unfindable (measured
    DESKTOP-AQUBLRL,
    2026-12-28: "where is
    it?"). The task now
    defaults on (uncheck or
    /MERGETASKS="!desktopicon"
    skips it, and the
    installer then passes
    -SkipDesktopShortcut),
    and wsm-first-run-setup.ps1
    creates the user-Desktop
    WSM.lnk itself for
    direct/source-tree runs:
    an existing shortcut to
    the same Manager (user or
    common Desktop) is kept,
    a foreign WSM.lnk is
    never overwritten
    (WSM (2).lnk numbering,
    like `lsm
    desktop-shortcut`), and
    -CheckOnly only reports.
    Pinned by a contract
    test; CI runs the
    installed setup against
    a fake install tree and
    asserts the created
    shortcut's target, and
    the silent install /
    uninstall shortcut checks
    are unchanged.
    Real-hardware fresh
    install read-back 🔬.
227. ✅ Windows `bench` counts only
    frames that were presented.
    Item 151 made `lsm bench` exit
    1 when no frame was presented,
    and the Linux benchmark
    returns zero frames when its
    window cannot be created, but
    the Windows benchmark
    discarded both the
    `create_or_update_window`
    result and every
    `present_bgra_frame` result and
    reported `frames` as the loop
    count: a full-frame or
    dirty-rect pass that presented
    nothing still claimed 120
    frames, printed latency
    figures for presents that
    never happened, and exited 0.
    A sample is now recorded only
    for a present that succeeded,
    through the shared header-only
    `lsm/bench_metrics.hpp`
    (`bench_record_sample` /
    `bench_metrics`, keeping the
    previous mean and p50/p99
    indices for the frames that
    did present), a window that
    cannot be created reports zero
    frames like Linux, and a pass
    with no presented frame is
    zero frames and zero figures,
    which the item 151 exit code
    answers with 1. Pinned by
    both-OS
    `lsm_bench_metrics_tests` and a
    contract test. Linux
    behaviour/strings unchanged,
    no host `sh`/WSL2 added.
    Real-hardware bench answers
    🔬.
228. ✅ Windows streamed windows
    retry a failed host-window
    sync on the next window list.
    On Linux the guest agent
    re-sends every window
    descriptor as a heartbeat
    (~every 2-4 s) and a failed
    create erases the compositor
    entry, so the next heartbeat
    creates the host window. The
    Windows streamer discarded
    the `create_or_update_window`
    result (compositor not
    running yet, no control
    window, or a full message
    queue), marked the window
    created anyway, started its
    taskbar identity thread for
    a window that did not exist,
    and only re-synced it when
    its guest geometry moved: a
    window that never moved
    never appeared on the
    Windows desktop. The menu
    bar strip had the same hole
    through its changed-geometry
    gate. A sync is now due when
    the window moved or its last
    sync did not go through
    (shared header-only
    `lsm/window_host_sync.hpp`:
    `window_host_sync_due` /
    `window_host_sync_record`),
    only a sync that went
    through counts as created,
    the identity thread starts
    on the first successful sync
    and is not restarted when a
    later move sync fails and is
    retried, and a failed
    `PostMessageW` no longer
    leaks its create payload
    (retries would have grown
    it per window list). Pinned
    by both-OS
    `lsm_window_host_sync_tests`
    and a contract test. Linux
    behaviour/strings unchanged,
    no host `sh`/WSL2 added.
    Real-hardware WindowMode
    retry 🔬.
229. ✅ Windows
    `hide-runtime-windows`
    counts only windows it
    actually parked and exits
    1 when it could not. It was
    the last Windows-only
    command parity item 203
    missed: every QEMU window
    visited was counted hidden
    and the run exited 0 with
    no Win32 result checked, so
    a failed process snapshot
    read as "Hidden 0 runtime
    window(s) across 0 runtime
    process(es)" and a window
    whose style write or
    off-screen move failed --
    still visible on the
    desktop -- was counted
    hidden. (The daemon's own
    400 ms parking loop
    retries, so only the
    one-shot CLI answer was
    false.) A window now counts
    hidden only when its class
    was read (the IME skip is
    known, not assumed), its
    extended style was read and
    written (the zero-return
    ambiguity resolved through
    `GetLastError`), its rect
    was read and the move went
    through; a window that
    closed mid-enumeration
    (`ERROR_INVALID_WINDOW_HANDLE`)
    is neither hidden nor
    failed, a partial process
    enumeration (a
    `Process32NextW` error other
    than `ERROR_NO_MORE_FILES`)
    and a failed `EnumWindows`
    are named refusals, and no
    runtime process at all
    stays the honest Hidden 0
    success (shared header-only
    `lsm/windows_cli_exit.hpp`:
    `hide_runtime_window_outcome`
    / `hide_runtime_windows_record`
    / `hide_runtime_windows_exit_code`
    / `hide_runtime_windows_failure_message`).
    The "Hidden N ..." summary
    line is unchanged. Pinned
    by both-OS
    `lsm_windows_cli_exit_tests`
    (extended) and a contract
    test. Linux has no
    counterpart command;
    behaviour/strings
    unchanged, no host
    `sh`/WSL2 added.
    Real-hardware
    hide-runtime-windows
    answers 🔬.
230. ✅ Windows doctor, setup
    plan and setup preflight
    gate on the Vulkan 1.3 floor
    reims-vgpu requires. The
    Windows GPU probe reported
    `vulkan_supported` for any
    enumerated Vulkan device and
    preflight never looked at the
    GPU at all, so a measured
    Vulkan 1.1.95 driver (Intel
    UHD Graphics 620, 2019
    driver) passed doctor and
    Stage 1/10, downloaded
    ~18 GB of macOS, and only
    failed at Stage 4/10 when
    the installer QEMU refused
    the device
    (`rt-refused-no-device`).
    The requirement now lives in
    shared `lsm/host_probe.hpp`
    (`vulkan_api_meets_requirement`
    / `gpu_vulkan_ready` /
    `vulkan_requirement_message`):
    the probe picks a device
    that meets the floor over a
    discrete one below it and
    reports `vulkan_supported`
    only at 1.3+, doctor answers
    `vulkan_required_api` /
    `vulkan_ready`, names the
    GPU and version found on
    stderr and exits 1 below the
    floor, `GET /api/setup/plan`
    carries `vulkan_ready` /
    `vulkan_api` / `gpu_name` so
    the review screen warns and
    disables Install before any
    download, and preflight
    stops at Stage 1/10 with the
    same wording (a VM already
    running is not gated, as
    with the memory check).
    Pinned by both-OS
    `lsm_host_probe_tests`, the
    setup-plan answer test and a
    contract test. Linux does
    not gate on a probed API
    version: its plan answers
    the ready default with empty
    strings, and its behaviour
    is otherwise unchanged; no
    host `sh`/WSL2 added.
    Real-hardware below-floor
    doctor/plan/preflight
    answers 🔬.
231. ✅ Windows
    `compositor-verify` judges
    each stage on its own
    result instead of
    discarding the create
    result and guessing with a
    fixed `Sleep(150)` that the
    compositor pump thread had
    created the window. On
    Linux the create is
    synchronous and checked
    ("window creation failed",
    exit 1, before any
    present); on Windows the
    create only queues a
    message to the pump thread,
    which inserts the window
    entry and can still fail
    `CreateWindowExW`,
    inserting nothing, so the
    fixed sleep misjudged both
    ways: a slow pump thread
    made a healthy compositor
    report "Presented hardware
    frame: FAIL" and exit 1,
    and a create that never
    queued (compositor not
    running, no control window,
    full message queue) or a
    window that never appeared
    was reported as that same
    generic present failure. The
    CLI now checks the create
    queued, polls the actual
    window list for the verify
    window (500 x 10 ms), and
    names the stage that failed
    -- could not create /
    window did not appear /
    could not present -- with
    exit 1 (shared header-only
    `lsm/compositor_verify_answers.hpp`:
    `compositor_verify_outcome`
    / `compositor_verify_exit_code`
    / `compositor_verify_failure_message`).
    The "Presented hardware
    frame: OK" success line is
    unchanged. Pinned by
    both-OS
    `lsm_compositor_verify_answers_tests`
    and a contract test. Linux
    behaviour/strings
    unchanged, no host
    `sh`/WSL2 added.
    Real-hardware
    compositor-verify answers
    🔬.
232. ✅ Guest provisioning and
    agent scripts resolve from a
    dev build inside a source
    checkout. The shared lookup
    (`lsm/guest_script_lookup.hpp`)
    searched the asset dir, the
    installed `share\lsm\guest`
    (then compat `share\wsm\guest`)
    trees beside the exe/root/home
    and fixed source-checkout
    paths, so `lsmd.exe` running
    from `build\windows\bin\Release`
    with the data root elsewhere
    (`%LOCALAPPDATA%\LSM`, no share
    tree) reached none of the
    checkout scripts and a fresh
    install died at Stage 4/10
    with "The installer
    preparation script is
    missing" (DESKTOP-AQUBLRL,
    2026-12-28). The lookup now
    also searches a share tree
    beside the exe itself and
    walks the exe_dir ancestors
    (bounded, never the
    filesystem root, deduped)
    for a share tree or the
    checkout `src\lsm-guest`
    tree, after every explicit
    installed-payload candidate,
    so installed payloads still
    win. Both provisioners and
    the agent-script callers
    share the change; Linux
    candidate order otherwise
    unchanged, no host
    `sh`/WSL2 added. Pinned by
    both-OS
    `lsm_guest_script_lookup_tests`
    (candidate order, dev-build
    layout, exe-side share
    shadowing) and a contract
    test. Real-hardware resume
    past Stage 4/10 🔬.
233. ✅ Windows shortcut icon
    conversion failures are
    reported instead of
    swallowed. Linux shortcuts
    name `icon_path` itself, so
    there is no conversion step
    to fail: an existing icon
    shows, and no icon at all
    still creates an iconless
    shortcut. Windows must
    convert `icon_path` to a
    cached `.ico` first, and
    `lsm relink-shortcuts`,
    `lsm app-shortcut` and the
    daemon `POST /api/apps/shortcut`
    route all discarded the
    conversion result, so an
    app whose source icon
    exists but does not convert
    (a corrupt cached PNG or
    `.icns`, an unwritable icon
    cache) got an iconless
    shortcut reported as
    "linked" / exit 0 / 200
    created. A needed
    conversion that fails with
    no usable `.ico` left is
    now judged by the shared
    header-only
    `lsm/app_icon_convert.hpp`
    (`app_icon_shortcut_icon` /
    `app_icon_ico_usable` /
    `app_icon_conversion_failure_message`):
    `app-shortcut` refuses by
    name (`Error: could not
    convert app icon.`, exit 1)
    and the daemon answers 500
    `could not convert app
    icon`
    (`apps_shortcut_icon_failed_json`)
    before any shortcut is
    created, while
    `relink-shortcuts` still
    recreates the shortcut but
    counts the app FAILED
    (exit 1) so an upgrade does
    not drop the launcher. A
    stale `.ico` kept as the
    item 201 fallback and the
    no-source-icon iconless
    shortcut are unchanged.
    Pinned by both-OS
    `lsm_app_icon_convert_tests`
    and
    `lsm_apps_shortcut_remove_answers_tests`
    and a contract test. Linux
    behaviour/strings
    unchanged, no host
    `sh`/WSL2 added.
    Real-hardware shortcut
    icon answers 🔬.
234. ✅ Linux `bench` counts only
    frames that were actually
    presented, closing the
    residual item 227 left. Item
    151 made `bench` exit 1 when
    no frame was presented and
    item 227 made the Windows
    benchmark count only
    presented frames, but the
    Linux benchmark still
    discarded every
    `present_bgra_frame` result
    and recorded a sample
    unconditionally, so a
    60-frame pass whose presents
    all failed claimed 60
    frames, printed latency
    figures for presents that
    never happened, and exited
    0. The Linux loop now
    records through the shared
    `lsm/bench_metrics.hpp`
    predicate and aggregates
    with `bench_metrics`, like
    Windows: no presented frame
    is zero frames with zero
    figures and exit 1, a
    partial pass counts only the
    frames that presented. The
    create-failure zero-frames
    answer, the mean / size/2
    p50 / 99% p99 indices and
    the Linux fps denominator
    (1e6/avg) are unchanged.
    Pinned by both-OS
    `lsm_bench_metrics_tests`
    and a contract test. No host
    `sh`/WSL2 added.
    Real-hardware bench answers
    on both OSes 🔬.
235. ✅ Fresh-install audit
    A+B provisioner/payload
    defects fixed as one
    bundle (the audit's own
    grouping; the one-item-per-PR
    rule is otherwise kept).
    A1: installer-prep no
    longer leaves its boot wait
    at >2% lit; it waits for a
    settled UI with the shared
    `lsm/recovery_screen.hpp`
    judgement (same as
    `boot_into_recovery`),
    handles the Language
    picker inside the wait, and
    `open_recovery_terminal`
    retries to a 600 s deadline
    from boot start instead of
    four fixed attempts; a
    previous verdict painting
    the whole Terminal counts
    as Terminal evidence (the
    resume case where the slate
    test read false forever).
    A2/B-D1: `find_asset` uses
    the shared guest-script
    ancestor walk, and required
    assets (`lsm/fresh_install_assets.hpp`)
    fail setup preflight by
    name before any download.
    B-D2 agent-iso.ps1, B-D3
    guest-agent payload
    (prebuilt/ alternates),
    B-D4 goldengate-install
    (ancestors + packaging/linux),
    B-D5 session-policy all use
    the shared candidate walks.
    A3: guest RAM ~1/3 host
    (clamped 4-12 GiB) and
    vCPUs 6/4/2 via Linux's
    `compute_recommended_guest_resources`,
    existing VMs corrected
    upward on reuse. A4: first
    sign-in 30 min, +10 min per
    restart. A5: guest-agent
    survival verified (and
    finalized once) before
    Ready, app sync before
    Ready is recorded, required
    assets enforced in the
    payload. A6: guest_shell
    does not type when the
    screen never clears, red
    verdicts need two frames,
    startosinstall launch is
    confirmed (verdict/restart).
    A7: language picker handled
    inside the settle loop, not
    after 300 s. A8: preflight
    also gates on
    VK_KHR_external_memory_win32
    + VK_KHR_external_semaphore_win32
    and the probed GPU name is
    the judged Vulkan device's.
    A9: existing-VM reuse
    verifies disk/OpenCore,
    memory/cpus/ssh/network/
    audio/env and corrects
    resources/env/ssh; installer
    reuse needs a parseable
    version, >=13 GB and no
    sibling .part, highest
    version wins. A10: capacity
    is resumable-based (.part
    and allocated disk
    subtracted). A11: reims()
    has a timeout (create 4 h,
    else 600 s) and a child-only
    env block. A12: QMP client
    rebuilt per Terminal
    attempt; a stale in-folder
    qmp.sock is probed before
    suppressing the run-dir
    scan. A13: terminal_visible
    needs centre slate or a
    verdict; menu click points
    cycle. A14: offline-setup
    verdict 900 s with progress.
    B-D6: first-run setup
    installs Python 3.12 +
    Tesseract via winget when
    missing; goldengate-install.ps1
    also searches MSYS2 and
    names what it searched.
    B-D7: hao toolchain staged
    when present (prebuilt or
    WSM_HAO_TOOLCHAIN_TARBALL)
    with manifest + fetch
    script, explicit warning
    when absent. B-D8: one
    Find-InstallExe candidate
    list for shortcut + doctor.
    B-D9: VERSION staged at the
    install root and
    share/lsm. B-D10: legacy
    fixed-account payload
    carries the full asset set.
    Pinned by both-OS
    `lsm_recovery_screen_tests`,
    `lsm_host_probe_tests` and a
    contract test. Real-hardware
    fresh install 🔬.
236. ✅ Windows desktop/open claims
    raised only for a runtime window
    that was verifiably unparked. The
    daemon's
    `show_runtime_windows_once` set
    `raised=true` unconditionally after
    discarding every Win32 result
    (class read, rect read, style
    read/write, `SetWindowPos`,
    `SetForegroundWindow`), so a QEMU
    window that stayed parked off-
    screen -- or came on-screen still
    toolwindow / no-activate / click-
    through because the style write
    failed -- was answered
    `already_open` with `raised:true`,
    claiming a desktop nobody could see
    or click. The unpark now feeds the
    shared
    `lsm/desktop_open_answers.hpp`
    `runtime_window_raise_outcome`
    predicate: a window counts as
    raised only when its class and rect
    were read, its extended style was
    read and rewritten, and
    `SetWindowPos` moved it on-screen;
    a window that closed mid-
    enumeration is neither raised nor
    failed, and one verifiably shown
    window opens the desktop even if
    another failed.
    `SetForegroundWindow` is attempted
    best-effort after the verified move
    and deliberately does not gate the
    answer: the Windows foreground lock
    can refuse it for a background
    daemon even when the window is
    shown, and gating on it would
    answer `needs_restart` over a
    visible desktop. Linux has no
    runtime window to unpark and its
    answers are unchanged. Pinned by
    both-OS
    `lsm_desktop_open_answers_tests`
    and a contract test. No host
    `sh`/WSL2 added. Real-hardware
    desktop/open raised / needs_restart
    answers 🔬.
237. ✅ Fresh-install audit C
    setup/runtime defects fixed
    as one bundle (the audit's
    own grouping). WHPX state is
    distinguished unknown vs
    disabled without elevation
    (feature query, else
    WinHvPlatform.dll /
    HypervisorPresent / `lsm
    doctor` dll_present +
    hypervisor_present;
    enabled-but-not-presenting
    names firmware/reboot), and
    only the Windows-feature
    operation (HypervisorPlatform,
    OpenSSH capability)
    self-elevates, so per-user
    state never lands in a
    different administrator's
    profile; a data root inside
    another user's profile is
    refused and pin-folder/root
    writability is verified
    before pinning, a pin
    failure failing the run. The
    Microsoft Store python stub
    under WindowsApps never
    counts: python/tesseract are
    verified by `--version`.
    `Get-WslDistros` returns its
    array intact (`,$names` /
    `,@()`). An interrupted
    reims-vgpu clone recovers
    (.git present: fetch +
    checkout the pin; no .git:
    the partial tree is moved
    aside and re-cloned) and a
    placed runtime records its
    source reference
    (`wsm-runtime-pin.txt`
    marker, or a commit in
    install.toml), a stale or
    unrecorded pin rebuilding
    once. Capacity is checked
    per drive before cloning
    (30 GB minus bytes already
    placed, +8 GB on the MSYS2
    drive when missing, summed
    on a shared drive), dry-run
    only reports it, and UNC
    roots are refused. The
    RunOnce resume serializes
    every setup parameter. MSYS2
    is discovered (registry,
    scoop/chocolatey/second
    drive) and passed to the
    build as -Msys2Dir; a
    missing winget is an explicit
    preflight. External tools
    run with timeouts,
    GIT_TERMINAL_PROMPT=0, and a
    single-instance mutex in
    both scripts. Relative paths
    are absolutized. WebView2
    (>=120) and VC++ (>=14.40)
    have minimum versions, older
    counting as missing. QEMU
    probes run directly with a
    30 s timeout, no cmd /c.
    -Strict fails on every
    missing/action-required item
    including doctor.
    Refresh-Path merges instead
    of overwriting. Pinned by a
    contract test. Real-hardware
    setup 🔬.
238. ✅ Installer audit C
    (1/3) defects fixed as one
    bundle. Item 236 is the
    desktop/open item and 237
    the parallel audit C (2/3)
    bundle, so this takes 238.
    Silent-install examples no
    longer use a `/TASKS` list
    that deselected
    setupdeps/setupruntime;
    they use the defaults plus
    `/MERGETASKS`. First-run
    setup and the Manager run
    as the original user
    (`ExecAsOriginalUser` /
    `runasoriginaluser`; setup
    steps that need elevation
    self-elevate inside the
    setup script), so per-user
    state never lands in a
    different administrator's
    profile, and uninstall
    removes the root pin and
    the `WSMFirstRunSetup`
    RunOnce resume from every
    user profile (Inno has no
    run-as-original-user in
    uninstall; ProfileList +
    loaded/NTUSER.DAT hive). The
    installer reads setup's
    exit code from [Code]:
    failure/manual-action is
    shown explicitly, reboot
    required becomes
    `NeedsRestart`. `/WSMROOT`
    is validated before copying
    (absolute only, last
    occurrence wins, trailing
    backslash/quote handled,
    install folder and below
    refused). A `;` in the
    install path skips the PATH
    entry with a warning.
    `build-wsm-installer.ps1`
    refuses unsafe recursive
    staging deletion (marker,
    repo/BuildDir/OutputDir
    overlap, reparse point),
    verifies bundled exes
    (x64 PE, no debug CRT
    import, version signals:
    VERSIONINFO when present,
    `lsm --version`, lsmd's
    embedded version string;
    Manager/launcher carry no
    version signal yet),
    requires Inno Setup 6
    (5 excluded, explicit
    `-IsccPath` missing is an
    error), quotes a
    whitespace-bearing
    signtool ShortPath, errors
    when
    `WSM_HAO_TOOLCHAIN_TARBALL`
    is set but absent, and
    excludes `__pycache__` /
    `*.pyc` / `.DS_Store` etc.
    from staged trees with a
    debris backstop scan.
    Pinned by contract tests.
    Real-hardware installer
    behaviour (different-admin
    elevation, reboot prompt,
    silent deployment) 🔬.
239. ✅ Fresh-install audit
    C setup-UI / picker /
    storage / stage-contract
    defects fixed as one bundle
    (the audit's own grouping).
    (1) The Windows Manager
    captures `lsm-dialog://`
    pick/cancel requests (web
    message from the page,
    main-frame navigation as
    fallback), acks
    immediately, opens the
    native `IFileOpenDialog`
    (folder or file, Qt filter
    syntax translated, start
    folder honoured) and
    answers result/cancel/
    error like the Qt shell;
    the dialog is deferred out
    of the navigation callback.
    (2) Free space is judged at
    the selected storage
    (`runtime_storage_path`)
    in plan, import inspect
    and import capacity alike.
    (3) Plan carries
    ok/error/assets_error/
    platform; the review (and
    import) screens block with
    a retry, re-read the plan
    on entry, and low-space
    re-measures instead of
    caching. (4) `api()`
    normalises HTTP/non-JSON
    answers to ok=false,
    begin/import require
    ok===true, and consecutive
    progress-poll failures are
    shown while polling
    continues. (5) Storage
    validate judges the same
    destination by the same
    conditions as apply
    (shared `check_runtime_
    storage`: local, empty,
    writable, mode-specific
    floor -- fresh 59.7 GB,
    import required+64 MiB);
    storage warning/error are
    displayed. (6) One ~
    expansion (`lsm/home_
    path.hpp`) for storage
    validate/apply and import
    inspect/start/disk;
    re-applying the current
    storage is a no-op success.
    (7) The password is cleared
    only after a successful
    begin; UI validation
    matches the daemon
    (reserved names, display-
    name/password UTF-8 byte
    limits, boot_args 512-byte
    cap). (8) Import kind
    follows the inspected
    source both ways and the
    segmented control syncs.
    (9) Naming a csr_profile is
    an explicit choice and
    always applies, temporary
    SIP included. (10) Import
    stages are the explicit
    inspect/convert-or-copy/
    vm-create/opencore/agent-
    iso/first-boot/vm-check/
    guest-sync/done contract
    on both daemons; the UI
    name map wins over the raw
    stage id; import bytes
    count the `.importing.`
    tmp sibling and cap at the
    reported total. (11) Done
    shows mode-specific detail;
    Settings "Repair the
    runtime" POSTs
    `/api/setup/repair` and
    watches progress instead
    of linking to the wizard.
    (12) WHPX wording and
    Windows path placeholders
    follow plan platform;
    shared-folder wording is
    branded. (13) Plan seeds a
    resume from recorded
    non-secret settings
    (never the password).
    (14) Review CPU/memory are
    the actual creation values
    (Linux recommendation,
    existing definitions
    corrected upward). (15)
    Import VM names are
    pre-validated in the UI by
    the daemon rule. Pinned by
    both-OS `lsm_home_path_
    tests`, plan/csr/progress/
    runtime-storage tests and
    a contract test. No host
    `sh`/WSL2 added.
    Real-hardware picker /
    fresh install / import 🔬.
240. ✅ Windows provisioner
    reims-ctl children keep
    the isolated registry.
    The child-only environment
    block (item 235) was built
    from the CRT `_environ`
    copy, which never sees
    `REIMS_CTL_CONFIG_DIR`
    set by lsmd through
    `SetEnvironmentVariableA`,
    so after an lsmd restart
    mid-install every
    reims-ctl call talked to
    the shared registry and
    Stage 7/10 failed with
    "no VM named lsm-default"
    after macOS had installed
    (DESKTOP-AQUBLRL
    2026-12-28). The block is
    now built from the Win32
    environment
    (`GetEnvironmentStringsA`,
    resolved dynamically),
    `_environ` only as a
    fallback. Pinned by a
    contract test. Resume
    past Stage 7 🔬.
241. ✅ OpenCore picker
    detection at the 880x496
    headless setup frame. The
    selection rectangle there
    measures only 82 of 6820
    sampled pixels (gray
    1.20%, lit 2.6%, cx
    0.457, Macintosh HD
    selected; DESKTOP-AQUBLRL
    Tahoe Stage 7,
    2026-12-28), under the
    old gray>=2% floor in
    both provisioners, so
    Recovery selection
    retried forever. The
    floor is now gray>=1% of
    samples (lit<10%
    unchanged): a black
    screen has no gray, the
    Apple-logo screen's white
    logo is above the
    80-180 gray band and its
    progress bar is well
    under 1%, and normal UI
    is lit far past 10%.
    Pinned by 880x496
    synthetic picker / black
    / lit / logo-screen
    cases in the Linux
    tests. Real-hardware
    Stage 7 pass 🔬.
242. ✅ Windows daemon
    `POST /api/compositor/test-window`
    polls for the test window
    instead of guessing with a
    fixed Sleep(120) that the
    pump thread had created it
    (the fixed-sleep guess item
    231 removed from the CLI;
    Linux creates synchronously).
    A slow pump thread no longer
    answers a healthy compositor
    with 409 "could not present
    test frame", and a window
    that never appears is named
    "DirectComposition window did
    not appear" (409) instead of
    that same present failure.
    Create/present texts, success
    bytes and the 409 are
    unchanged; a create landing
    after the wait is destroyed.
    Real-hardware readback 🔬.
243. ✅ Intel integrated-GPU
    comfort preset
    (2026-12-29 user
    request): shared
    `lsm/intel_igpu_preset.hpp`
    detects an Intel iGPU
    (UHD/Iris/HD Graphics,
    Arc discrete excluded)
    and tunes CPU/memory
    (6/4/2 vCPU, RAM ~1/3
    host capped at 8 GiB --
    the iGPU shares system
    RAM), fixed guest
    resolution (1600x900,
    1280x720 under 8 GiB,
    1920x1080 only on a
    roomy host), 90 Hz
    refresh, guest visual
    effects "performance",
    CPU pinning off below
    12 host threads (the
    reserve tail is 1-2
    cores there and starves
    the reims threads) and
    rootless scale 100%.
    `POST /api/vm/settings`
    `preset=intel-igpu`
    expands to those values
    on both daemons
    (explicit keys win);
    VM Settings gains an
    "Intel integrated GPU
    preset" Apply button;
    a fresh install on an
    Intel iGPU host is
    created with the preset
    automatically (both
    provisioners; existing
    VMs are never retuned
    silently, and a global
    cpu-pinning choice is
    only seeded when none
    exists). G83
    (i5-10210U, 8 threads,
    16 GiB, UHD Graphics)
    preset: 4 vCPU, 5 GiB,
    1600x900 @ 90 Hz,
    performance effects,
    pinning off. Real-
    hardware comfort/FPS
    🔬.
244. ✅ Windows daemon
    `POST /api/share` verifies
    the share-off marker it
    persists instead of
    discarding the remove/write
    result (and never creating
    the config folder the Linux
    handler creates) and
    answering
    `{"ok":true,"enabled":...}`
    regardless, so turning the
    Windows drives off could
    silently come back on at
    the next daemon start, and
    turning them on could
    silently revert to off.
    The marker state is read
    back after the write (on =
    verifiably absent, off =
    verifiably present, shared
    `lsm/share_answers.hpp`);
    an unpersisted toggle is a
    500 "Could not change
    sharing settings." like the
    Windows auto-start apply
    failure (item 100), while
    the current session still
    follows the request, so
    "off" stops sharing now.
    Success bytes unchanged.
    Real-hardware readback 🔬.
245. ✅ Runtime-build capacity
    verdict is no longer its own
    log line. `Say` in
    `build-wsm-runtime.ps1` was
    `Write-Output`, and
    `Get-CapacityProblem` reports
    the per-drive capacity with
    `Say` before returning
    `$null`, so the report joined
    the return value and
    `$capacityProblem` was the log
    line: every runtime build
    refused with "capacity: drive
    C:\ free 103.5 GB, additional
    needed 29.6 GB ...; refusing
    to build" even with space to
    spare, and first-run setup's
    qemu-runtime step could never
    succeed (G83 silent install,
    2026-12-29). `Say` is now
    `Write-Host` there and in
    `wsm-first-run-setup.ps1`
    (its `Add-Result` line too),
    matching
    `build-wsm-installer.ps1`;
    the host stream still reaches
    the console, the setup
    transcript and a redirected
    child stdout. Audit of every
    host script found one more of
    the class: agent-iso's
    `Restore-Installer` reported
    with `Write-Output` while its
    `$true`/`$false` verdict is
    captured, so the line was
    swallowed into the return
    value; it is `Write-Host`
    now. `goldengate-install.ps1`'s
    machine-parsed
    `LSM_PROGRESS2` line stays
    `Write-Output` (its function
    returns nothing). A contract
    test pins the rule: no
    value-returning function in
    `scripts/*.ps1` may
    `Write-Output`, and every
    `Say` is `Write-Host`.
    Real-hardware setup re-run 🔬.
246. ✅ Windows daemon
    `POST /api/settings/idle-shutdown`
    verifies the idle-shutdown
    marker it persists (present =
    on, as the GET and the idle
    loop read it) instead of
    discarding the write/remove
    result and answering
    `{"ok":true}` regardless, so
    turning idle shutdown on could
    silently stay off and turning
    it off could silently stay on.
    The marker state is read back
    after the write (on =
    verifiably present, off =
    verifiably absent, shared
    `lsm/daemon_toggle_answers.hpp`);
    an unpersisted toggle is a
    500 "Could not change idle
    shutdown settings." like the
    Windows auto-start apply
    failure (item 100) and the
    share toggle (item 244). The
    idle loop reads the marker
    itself, so there is no
    in-memory state to diverge
    from the persisted one.
    Success bytes unchanged.
    Real-hardware readback 🔬.
247. ✅ A never-installed VM
    whose configured installer
    image was removed from the
    shared installers folder is
    repaired before boot instead
    of failing Stage 4/10
    ("The macOS installer didn't
    start") on every retry: setup
    reused the existing runtime
    definition, reims-ctl refused
    the start because vm.toml
    pointed at a missing image,
    and nothing re-downloaded it
    (G83 lsm-default, created
    2026-12-25, 1.5 MiB disk,
    measured 2026-12-29). Shared
    `lsm/installer_repair.hpp`
    judges a provably
    never-installed disk (under
    256 MiB allocated, no
    lsm-installing checkpoint, not
    ready) with a missing or
    unconfigured installer; both
    provisioners then download
    the image again (a throwaway
    create lands it in the shared
    folder) and `reims-ctl insert`
    it into the existing VM,
    preserving its disk, OpenCore
    identity and settings. An
    installed disk with the
    installer ejected is the
    normal finished state and is
    never repaired. Both-OS
    `lsm_installer_repair_tests`.
    Real-hardware repair and the
    fresh install after it 🔬.
248. ✅ Windows daemon
    display-mode/display-scale
    saves verify what they
    persist instead of
    discarding the write result
    and answering 200
    regardless.
    `POST /api/settings/display-mode`
    applied the mode to the live
    session first, then discarded
    the `runtime\config\display-mode`
    write and the per-VM
    `lsm-settings.conf` save, so
    an unpersisted mode silently
    reverted at the next start
    while session, Dock apply
    (which re-reads the file)
    and persisted state
    disagreed; the per-VM save
    is now checked first, the
    global file is written and
    read back raw (shared
    `lsm/display_mode_answers.hpp`
    `display_mode_persisted`),
    the per-VM save rolls back
    on failure, and the session
    applies only after verified
    persistence.
    `POST /api/settings/display-scale`,
    the sibling ui-scale POST
    and the per-VM settings
    form's `rootless_scale` /
    current-VM `display_mode`
    likewise verify: the scale
    saver reads back both
    `display-scale` verbatim
    (form values like `1.5x`
    stored as written, item 166)
    and the legacy `ui-scale`
    alias (shared
    `lsm/display_scale_answers.hpp`
    `display_scale_persisted`)
    before applying, where
    before apply re-read the old
    file so the session stayed
    on the old scale while the
    answer claimed the new one.
    An unpersisted change is a
    500 "Could not change
    display mode/scale
    settings." like the share
    (item 244) and idle-shutdown
    (item 246) toggles; success
    bytes unchanged, Linux
    behaviour and strings
    unchanged. Desktop-open
    still shows the desktop for
    the session and logs a
    persistence failure.
    Real-hardware readback 🔬.
249. ✅ Linux daemon
    `POST /api/share` verifies
    the persisted share-off
    marker instead of discarding
    the remove/write result and
    answering `{"ok":true,...}`
    regardless, so turning
    sharing off cannot silently
    come back on at the next
    daemon start (and turning it
    on cannot silently revert to
    off). The marker state
    (present = off, as the Linux
    startup read has it) is read
    back after the write through
    the same shared
    `lsm/share_answers.hpp`
    verdict as the Windows
    handler (item 244); an
    unpersisted toggle is a 500
    "Could not change sharing
    settings." while the current
    session still follows the
    request, so off stops
    sharing now even when it
    cannot persist. Success
    bytes unchanged. Both-OS
    `lsm_share_answers_tests`.
    Real-hardware readback 🔬.
250. ✅ Linux daemon settings
    saves verify persistence
    instead of discarding the
    failure. Every Linux setting
    (idle-shutdown, auto-start,
    display mode/backend/scale,
    ui-scale, resources,
    rootless backend/scale, cpu
    pinning, current VM) lives
    in the one
    `runtime/config/linux-settings.txt`
    the next daemon start reads,
    and `save_settings()` was
    void: it discarded the
    tmp-file open, write and
    rename results, so the
    settings handlers (and the
    per-VM settings form) answered
    200 success even when
    nothing was written and the
    change silently reverted at
    the next daemon start. The
    saver now reads the file
    back raw after the rename
    through the shared
    `lsm/linux_settings_answers.hpp`
    verdict (byte-identical,
    preserved unknown lines
    included, like the Windows
    marker/file read-backs of
    items 244/246/248 and the
    Linux share toggle of item
    249); an unpersisted change
    is a 500 "Could not change
    ... settings." naming the
    setting while the current
    session still follows the
    request, and internal saves
    (VM select/delete, storage
    move, import) log the
    failure. Success bytes
    unchanged; Windows behaviour
    and strings unchanged.
    Both-OS
    `lsm_linux_settings_answers_tests`.
    Real-hardware readback 🔬.
251. ✅ The placed-QEMU whpx
    probe accepts QEMU's CRLF
    output: both
    `build-wsm-runtime.ps1`
    (post-build verification)
    and `Test-RuntimePlaced`
    in `wsm-first-run-setup.ps1`
    matched `(?m)^whpx$`
    against captured
    `-accel help` output, but
    QEMU prints CRLF on
    Windows and .NET regex `$`
    anchors before `\n` only,
    so `whpx\r` never matched
    -- a fully built, placed
    runtime threw "placed QEMU
    has no whpx accelerator"
    (G83 setup re-run,
    2026-12-29, main `0bbacc7`)
    and setup judged the
    placed runtime missing on
    every run, rebuilding and
    failing verification in a
    loop. Both anchors are now
    `(?m)^whpx\r?$`. Audit of
    `scripts/*.ps1`: these were
    the only `(?m)` patterns
    and the only `$` anchors
    applied to captured
    multi-line output; the
    remaining `$` anchors run
    on single values (names,
    thumbprint parameter,
    PE import names) or
    `ReadAllLines` lines with
    `\s*$`, which already
    absorbs `\r`. Regression
    test in
    `tests/test_windows_installer.py`.
    Real-hardware re-run 🔬.
252. ✅ Desktop-open display_mode
    saves that do not persist are
    logged naming the VM instead
    of silently reverting. The
    desktop press (Windows
    `POST /api/desktop/open` and
    the current-VM `vm/action`
    desktop, running and stopped;
    Linux `POST /api/desktop/open`)
    stays session-first -- the
    desktop is shown and answered
    exactly as before -- but
    Windows discarded the per-VM
    `lsm-settings.conf`
    `display_mode=desktop` save
    result at all four sites and
    Linux discarded
    `set_display_mode`'s combined
    verdict, so a save that never
    landed reverted to the saved
    window mode at the next
    daemon start with nothing in
    the log. The per-VM save now
    closes and reads the value
    back on both daemons (like
    the item 248 file read-back),
    the four Windows sites go
    through one helper, and a
    failed save logs the shared
    `desktop_open_mode_persist_log`
    line naming the VM and the
    session-only desktop. Success
    bytes unchanged. Both-OS
    `lsm_desktop_open_answers_tests`.
    Real-hardware readback 🔬.
253. ✅ Internal saves that do not
    persist are logged naming the
    VM instead of silently
    reverting. The saves no handler
    answers for discarded their
    results on both daemons, unlike
    the settings handlers (items
    244/246/248/249/250) and the
    desktop press (item 252):
    Windows `finish_import`, the
    GoldenGate/Tahoe install starts
    and the `vm/delete` selection
    fixups discarded
    `save_selected_vm` (which also
    returned the stream state
    before close, so a failed flush
    read as success even where
    `vm/select` checked it, and a
    selection that could not be
    cleared could resurrect a
    deleted VM); Windows
    `finish_import` and the Linux
    disk import discarded the
    per-VM `display_mode` save; the
    Windows display-mode rollback
    save (item 248) was discarded
    at both sites, leaving per-VM
    and global disagreeing behind
    the 500; `mark_imported_install`
    was discarded in Windows
    `finish_import` and both Linux
    import routes; and
    `persist_import_job` returned
    silently on open/rename failure
    on both daemons, losing the
    resume point a restart restores
    from. Answers are unchanged --
    the flows keep their success
    bytes and the already-answered
    500s -- but a failed internal
    save now logs the shared
    `lsm/internal_save_answers.hpp`
    line naming the VM (or the job
    state), and `save_selected_vm`
    closes and reads the selection
    back. Both-OS
    `lsm_internal_save_answers_tests`.
    Real-hardware readback 🔬.
254. ✅ USB selection and storage saves
    verify persistence instead of silently
    reverting. Both USB selection saves
    (Windows `usb_save_selection`, Linux
    `save_usb_selection_locked`) discarded
    open/write/rename failure, so attach
    answered pending/attached and detach
    answered detached for a change the next
    daemon start silently reversed: an
    attach was forgotten (never
    auto-attached on VM start or replug) and
    a detach resurrected, with the tick
    re-attaching a device the user had
    removed. The save now reads
    `usb-passthrough.txt` back raw after the
    rename and checks the shared
    `usb_selection_persisted` verdict
    (`lsm/usb_daemon_answers.hpp`); a change
    that did not persist rolls the session
    selection back to the persisted one --
    unlike the settings toggles, the session
    is only a cache of this file, and an
    absent device erased from it could no
    longer be resolved to retry -- and
    answers a 500 `Could not save the USB
    selection.` on both daemons, success
    bytes unchanged. The Linux storage
    switch likewise discarded
    `save_lsm_root` after already switching
    the session root and answered the
    changed storage, so a root record that
    never landed returned the daemon to the
    previous root at the next start; the
    record is now saved and read back
    (`save_lsm_root` verifies the landed
    bytes) before the session switches, and
    a failure refuses the change with the
    existing 409 `Could not save the new
    storage location.`, leaving session and
    saved root on the previous location as
    the Windows switch already refuses when
    its storage-path record cannot be
    written. The secondary Linux records --
    the env-file rewrite
    (`LSM_ROOT`/`LSM_VM_NAME` for the
    isolated-instance wrapper) and the
    previous root's `storage-location.txt`
    marker -- are verified by read-back and
    log the shared
    `lsm/internal_save_answers.hpp` line on
    failure, answers unchanged. Both-OS
    `lsm_usb_daemon_answers_tests` and
    `lsm_internal_save_answers_tests`
    extended. Real-hardware readback 🔬.
255. ✅ Legacy owner claims, share tokens
    and the offline delete fixup no longer
    fail silently. The legacy owner claims
    -- the hidden-apps and recent-apps
    lists, the setup-cleaned and
    compact-pending markers (Windows), the
    app library's `.legacy-owner` and the
    saved-password owner (shared) -- were
    written unchecked beside their legacy
    copies, so a claim that never landed
    let a VM served later claim the record
    too and inherit another VM's list,
    marker or password, the cross-VM leak
    items 59/60/62/69 closed, with no
    trace. The share tokens (the
    Windows-drives and per-VM
    shared-folder tokens on Windows, the
    WebDAV tokens on Linux) were likewise
    unchecked, so a token that never landed
    regenerated at the next daemon start
    and the guest mount silently pointed at
    a dead token. And the offline CLI
    `vm delete` current-VM fixups (the
    Linux settings/env rewrite, the Windows
    `selected-vm` write/remove) discarded
    their results behind the deleted
    success line, so the saved current VM
    could keep naming the deleted VM at the
    next launch. Every one now closes and
    reads back through the shared
    `internal_save_readback_matches`
    verdict (`lsm/internal_save_answers.hpp`)
    and a failure logs (daemon) or warns on
    stderr (CLI) the shared line naming the
    record and VM -- never a token or
    password value -- with answers and
    success lines unchanged, like items
    253/254. Both-OS
    `lsm_internal_save_answers_tests`
    extended. Real-hardware readback 🔬.
256. ✅ Shortcut/registry saves and the
    runtime-ready marker no longer fail
    silently. The provisioner discarded
    mark_runtime_ready, whose marker and
    selected-vm writes returned the pre-
    close stream state, and the adopted-VM
    setup-cleaned marker was trusted pre-
    close before the ready marker landed.
    The Windows daemon startup discarded the
    shell-association registry writes and
    the auto-start Run value, and the auto-
    start handler trusted the pre-close
    state of its marker file. The Linux
    shortcut writes returned the pre-close
    stream state for a new .desktop file,
    the shell registration never checked its
    lsm-open.desktop close and trusted the
    pre-close mimeapps.list state, the
    start-menu shortcut discarded its
    Desktop copy's result (Windows requires
    both copies), and the Linux
    import/repair flows discarded the
    Manager desktop shortcut. Every write
    now closes and reads back (the registry
    values included), the Linux Desktop copy
    counts, and a failure logs the shared
    lsm/internal_save_answers.hpp line
    naming the record, with answers, success
    lines and exit codes unchanged, like
    items 253-255. Both-OS
    lsm_internal_save_answers_tests
    extended. Real-hardware readback 🔬.
257. ✅ VM-delete cleanup leftovers no
    longer fail silently. Deleting a VM
    discarded every state-cleanup
    removal: the shared Windows cleanup
    (app library and icon cache,
    hidden/recent apps, shared-folder
    config and token, identity state,
    guest SSH config, temporary-CSR
    state, runtime-ready marker,
    post-setup markers, the saved
    password and the legacy records it
    owns) and the Linux daemon/CLI
    delete paths (app library, guest
    SSH config, shared-folder config,
    WebDAV token, legacy app library,
    fresh-install state) all removed
    with the result discarded, so a
    record that stayed was inherited by
    a VM recreated under the same name
    behind the deleted success answer
    with no trace. Every removal now
    verifies the record is gone (the
    guest SSH and temporary-CSR state
    through their loaders) and a
    leftover logs (daemon) or warns on
    stderr (CLI) the shared
    lsm/internal_save_answers.hpp line
    naming the records and VM, with
    answers, success lines and exit
    codes unchanged, like items
    253-256. Both-OS
    lsm_internal_save_answers_tests
    extended. Real-hardware readback 🔬.
258. ✅ One-shot marker lifecycle failures
    no longer fail silently. The setup
    lock write returned nothing and its
    removal was discarded, so setup
    could drive the runtime with no
    marker keeping other actors off it,
    or a marker naming this daemon
    could outlive setup and block every
    start until the daemon restarted.
    The post-setup cleanup wrote its
    setup-cleaned and compact-pending
    markers unchecked, so the cleanup
    could repeat at every start or the
    freed disk space was never given
    back. The idle compact discarded
    clearing compact-pending (after
    success and after giving up) and
    the compact-last note, so a
    leftover request shut macOS down
    and compacted again at the next
    idle stretch -- the give-up path
    never gave up. Apps/remove
    appended the hidden-apps record
    and removed the cached icons
    unchecked, so the app scan could
    bring a removed app back and a
    stale icon could outlive it. The
    lsm-installing checkpoint write
    and removals were discarded, so a
    restart could redo disk
    preparation or keep resuming a
    finished installation. And the
    saved-password cleanup discarded
    its removals: a pending password
    record that stayed blocked every
    later password change, and a stale
    saved password a custom account
    replaced could stay for the
    Manager to show. Writes now close
    and read back, removals verify the
    record is gone, and a failure logs
    (or, for the password reconcile,
    answers) the shared
    `lsm/internal_save_answers.hpp`
    line naming the record and VM --
    never a password value -- with
    success answers unchanged. Both-OS
    `lsm_internal_save_answers_tests`
    and `lsm_setup_lock_tests`
    extended. Real-hardware
    readback 🔬.
259. ✅ WebDAV write mutations no
    longer answer success for state
    that never landed. Linux PUT
    discarded the write/close
    results and wrote a short body
    as a complete file after
    truncating the old content;
    Windows PUT judged the stream
    before close, so a close
    failure still answered 201/204.
    Linux DELETE answered 204 when
    remove_all removed something
    even if children stayed, and
    404 when everything failed but
    the target existed. MOVE/COPY
    on both OSes cleared the
    destination removal error
    unconditionally, so a directory
    COPY merged into leftovers
    behind a 204. Linux MKCOL
    created missing parents where
    Windows and WebDAV answer 409.
    Both servers now decide through
    the shared
    `lsm/webdav_mutation_answers.hpp`
    verdicts (PUT persisted only
    with the whole body and a good
    stream after close, DELETE
    verified gone, overwrite only
    into a removed destination,
    MKCOL 405/409/201/403), with
    success statuses unchanged and
    only a false success becoming
    the existing failure status.
    Both-OS
    `lsm_webdav_mutation_answers_tests`
    added. Real-hardware
    readback 🔬.
260. ✅ Secret files no longer stay
    readable by other local
    accounts behind silence. Linux
    discarded the chmod 0600/0700
    results for the fresh payload
    password/kcpassword, the
    private guest SSH key and its
    folder, the repair key and both
    WebDAV tokens, and never
    re-tightened an existing token;
    Windows relied on inherited
    ACLs for the tokens, the
    payload and the saved/pending
    password (only the SSH key was
    restricted and read back). Both
    OSes now tighten through the
    shared `lsm/secret_file.hpp`
    (protected single-account DACL
    read back on Windows, chmod +
    stat exact-mode on Linux) and
    decide through
    `lsm/secret_file_answers.hpp`:
    payload/key tightening failure
    erases the plaintext payload
    and stops setup with the named
    error, token/password-record
    failure logs the shared line,
    existing tokens/passwords are
    re-tightened, and the secret
    value is never logged. Both-OS
    `lsm_secret_file_answers_tests`
    added. Real-hardware
    readback 🔬.
261. ✅ The app library save no longer
    claims success it did not earn.
    AppRegistry::save() (both OSes)
    created the parent folder with the
    throwing create_directories, then
    truncated the library in place and
    returned true without checking the
    stream after write/close, so a
    failed flush destroyed the previous
    library behind a saved answer; the
    Windows install job discarded the
    result outright and finished
    "is installed" over a record that
    never landed, where Linux fails
    with "could not save app registry".
    The save now writes a sibling temp
    file, verifies the stream after
    close, renames over the library and
    reads it back (shared
    `lsm/app_library_save_answers.hpp`),
    a failure leaves the previous
    library untouched, and the Windows
    job fails with the Linux error
    text. Both-OS
    `lsm_app_library_save_answers_tests`
    added. Real-hardware readback 🔬.
262. ✅ register_app no longer claims a
    staging copy it discarded. The
    fs/Applications staging copy (both
    OSes, shared AppRegistry) shared one
    unread error_code between
    create_directories and copy_file, so
    a blocked staging folder, a full disk
    or a locked destination still
    registered the app with nothing
    staged for native guest-side
    installation, and the no-.app-inside
    error claimed the original was
    "(staged original in fs/Applications
    ...)" even when that copy had
    failed. Staging now counts only when
    the folder is ready and the staged
    file is the source itself or matches
    its size after a reported copy
    (shared `lsm/app_staging_answers.hpp`);
    a partial copy is removed instead of
    left looking staged, a failure stops
    the registration naming the package,
    and the no-app error text is
    unchanged, now only reachable after
    a verified staging. Both-OS
    `lsm_app_staging_answers_tests`
    added. Real-hardware readback 🔬.
263. ✅ The template save copy no longer
    claims a saved template it did not
    land. `POST /api/template/save`
    (gated by item 209) ran Copy-Item
    -Force twice and then printed
    "Reusable runtime template saved
    to ..." unconditionally; a locked
    destination, a full disk or a
    vanished source is a
    non-terminating Copy-Item error,
    so powershell.exe still exited 0
    and the legacy job completed
    successfully at 100% over the
    previous template -- or a
    half-copied pair, new disk beside
    old NVRAM -- while telemetry
    `has_template` kept reading the
    stale disk as current. The copy
    command (shared
    `lsm/template_save_answers.hpp`)
    now stops on the first error,
    copies both files to `.tmp`
    siblings with -LiteralPath,
    verifies each landed at the source
    size, and only then moves the pair
    over the template and prints the
    saved line; a failure removes the
    `.tmp` files, names itself
    ("Reusable runtime template save
    failed: ...") and exits 1, so the
    job reports the exit code instead.
    The saved line and the success
    answer are unchanged. Both-OS
    `lsm_template_save_answers_tests`
    extended. Real-hardware readback
    🔬.
264. ✅ The legacy payload writes no
    longer claim a payload they did not
    land. `Provisioner::make_payload`
    (Windows fixed-account setup/repair)
    streamed authorized_keys, password
    and kcpassword into the offline
    payload -- and a freshly minted
    saved password and a re-derived SSH
    public key beside it -- without
    checking any stream; item 260's
    tighten-and-verify succeeds on an
    empty file, so a full disk or a
    locked destination still answered
    payload success and the guest was
    set up with no SSH key, no
    auto-login password, or a saved
    password that never matched the
    payload one. Each write now counts
    only when the stream is good after
    close and the file reads back
    byte-for-byte (shared
    `lsm/payload_write_answers.hpp`,
    contents never logged); a failure
    removes the partial payload (or the
    unsaved minted password) and stops
    setup naming the file. The
    fresh-install payload writer already
    verified its writes. Both-OS
    `lsm_payload_write_answers_tests`
    added. Real-hardware readback 🔬.
265. ✅ register_app names a nested
    container it could not extract
    instead of claiming no .app was
    inside. The multi-stage unpacking
    (a .pkg inside a .dmg, a Payload
    inside a .pkg) discarded every
    nested stage's extractor result, so
    a corrupt or truncated nested
    container left an empty stage, no
    .app was found, and the import
    answered the no-.app-inside error
    -- the user was sent to check the
    package contents when extraction
    was the real problem. The nested
    stages now use the outer
    container's verdict (shared
    `lsm/app_extract_answers.hpp`): no
    extractor, or an extractor error
    that produced nothing, is an
    extraction failure; an error with
    content extracted (the macOS
    symlink code-2 case) still
    proceeds, a failed nested
    container does not veto the others,
    an .app found anywhere still
    registers exactly as before, and
    only a search that found no .app
    reports the first nested failure
    naming the nested container. The
    outer error texts and the success
    answers are unchanged. Both-OS
    `lsm_app_staging_answers_tests`
    extended (verdict plus the real
    register_app chain over a corrupt
    nested container and a junk-plus-
    good pair). Real-hardware readback
    🔬.
266. ✅ The guest SSH config save no
    longer finishes setup over a route
    it did not land. The per-VM
    guest-ssh-<vm>.conf save returned
    the stream state before close and
    never read the file back, and the
    provisioners discarded even that
    result at every finishing site
    (Windows record_setup_result, repair
    finish and GoldenGate finish; the
    Linux finishing sites likewise), so
    a full disk or a locked destination
    still finished ready and the next
    Refresh apps fell back to the
    environment route or a stale legacy
    guest-ssh.conf another VM had left
    -- or found no route at all -- with
    no trace. The save now counts only
    when the stream is good after close
    and the file parses back to the
    vm/target/key/user just written
    (shared
    `lsm/guest_ssh_save_answers.hpp`); a
    save that did not land returns false
    before the legacy file is retired
    over it, and each finishing site
    logs the shared line naming the VM.
    Answers and success lines are
    unchanged. Both-OS
    `lsm_guest_app_sync_tests` extended
    (verdict, log line, and a real save
    refused by a directory in the
    file's place keeping the legacy
    file). Real-hardware readback 🔬.
267. ✅ The CPU pinning save no longer
    answers saved over a setting it did
    not land. The Windows cpu-pinning
    save returned the stream state
    before close and never read the
    file back -- the last of the
    settings saves items 248/252/253
    verified -- so a full disk or a
    locked destination still answered
    success, applied the session, and
    the parse default (on) silently
    reverted a lost "off" at the next
    start; the Linux settings save
    already reads back byte-for-byte.
    The save now counts only when the
    stream is good after close and the
    file reads back as exactly the
    serialized "on\n"/"off\n" just
    written (shared
    `lsm/cpu_pinning.hpp`
    cpu_pinning_persisted); the
    failure answer ("could not save
    CPU pinning", 500, no apply) and
    the success answer are unchanged.
    Both-OS `lsm_cpu_pinning_tests`
    extended. Real-hardware readback
    🔬.
268. ✅ The unit tests actually run
    their checks in CI again. CI builds
    Release on both OSes, where NDEBUG
    compiled every assert() in the
    test suite out -- 100 of the 138
    test files, some 1,900 asserts --
    including the side-effecting calls
    inside assert(...), which then
    never ran at all (found by item
    265: the register_app chain item
    262 added had never executed in
    CI). tests/CMakeLists.txt now
    undefines NDEBUG (-UNDEBUG /
    /UNDEBUG) for every test target
    only, on both OSes, so the checks
    execute exactly as written;
    product binaries keep their
    Release flags and behaviour
    untouched. A canary,
    lsm_assert_active_tests, fails
    loudly if NDEBUG ever reaches a
    test target again, instead of the
    suite silently passing unchecked.
    Seven stale expectations the dead
    asserts had hidden are corrected
    to the shipped behaviour (item
    235's alternate locations, a
    sorted listing, bench p99, and
    three JSON tail pins,
    and a Windows path spelling); no product
    code changes. Real-hardware
    readback 🔬.
269. ✅ The remaining icon conversions
    name their failure. Item 233
    covered the shortcut routes, but
    CLI import/open on both OSes, the
    Linux daemon install job and both
    daemons' icon route still
    discarded the convert_icns_to_ico
    result, so a source icon that
    exists but does not convert left
    a missing cached icon -- or a
    stale one from an earlier
    conversion -- with nothing naming
    it anywhere. The shared
    `lsm/app_icon_convert.hpp`
    app_icon_cache_warm /
    app_icon_cache_warning decision
    now names it at every remaining
    site: a Warning line on CLI
    import/open, a daemon log line
    from the install job and the icon
    routes, saying whether no cached
    icon is available or the previous
    one is kept (app name only, never
    a full path). Import/install
    still succeed -- registration is
    their product and the shortcut /
    icon routes retry the conversion
    -- so success bytes, stage and
    exit codes are unchanged.
    Both-OS `lsm_app_icon_convert_tests`
    extended. Real-hardware readback
    🔬.
270. ✅ The last discarded icon
    conversion is named and the
    Linux icon cache is kept fresh.
    The Windows app installer's
    png_to_ico result was thrown
    away after the icon PNG was
    copied from the guest, so an
    install finished over a missing
    or stale cached .ico unnamed;
    it now logs the shared item 269
    app_icon_cache_warning line
    (app name only, previous cache
    kept vs none available) while
    the install still succeeds, as
    the Linux install job already
    did. The Linux daemon icon
    route converted an .icns source
    only when no cached PNG
    existed, so a refreshed .icns
    never reached the Manager --
    the first conversion's PNG was
    served forever and an empty
    cache file was served as the
    icon. The item 201 freshness
    decision is generalised from
    the Windows .ico cache to every
    cached icon
    (`app_icon_cache_needs_refresh`
    / `app_icon_cache_refresh_needed`
    / `app_icon_cache_usable`,
    renamed from `app_icon_ico_*`)
    and both OSes ask it: a
    missing, empty or stale cache
    rebuilds from the current
    source, a current cache stays,
    and no source keeps the cache
    fallback. Success bytes, stage
    and exit codes are unchanged.
    Both-OS `lsm_app_icon_convert_tests`
    extended. Real-hardware readback
    🔬.
271. ✅ The Windows installer icon
    fetch is named when it fails.
    Item 270 named a failed
    png_to_ico after the icon PNG
    was copied from the guest, but
    copy_from_guest itself was
    silent: a guest that produced
    no icon PNG, a dropped SSH copy
    or an unwritable cache folder
    registered whatever stale PNG
    already sat in the cache with
    nothing naming it. The fetch
    now lands on a .tmp sibling and
    renames over the cached PNG
    only once it arrived whole, so
    a failed or partial copy cannot
    truncate the previous icon
    either, and a failed fetch logs
    the shared
    `lsm/app_icon_convert.hpp`
    app_icon_fetch_warning line
    through the item 269 warm
    decision (app name only,
    previous cache kept vs none
    available) while the install
    still succeeds -- registration
    is its product and apps-sync /
    the icon routes retry. No guest
    icon path stays silent. Linux
    has no equivalent fetch (its
    install job registers a local
    bundle and converts the local
    icon, item 269), so there is no
    Linux site to align. Success
    bytes and stage are unchanged.
    Both-OS `lsm_app_icon_convert_tests`
    extended. Real-hardware readback
    🔬.
272. ✅ A failed open after install
    is named, and an empty icon
    cache is not an icon. The
    Windows install job discarded
    launch_app()'s result, so an
    app that could not be opened
    finished ok:true under
    "<name> is installed" and the
    Manager toasted "is installed
    and opening" over a window
    that never appeared; the
    failure now rides the job's
    error field, its final stage
    ("... is installed, but it
    couldn't be opened") and the
    daemon log through the shared
    `lsm/app_install_status.hpp`
    app_install_open_warning /
    app_install_final_stage (app
    name only, guest error text not
    echoed), the Manager toasts
    the error, and the install
    still succeeds. The Linux
    install job never opens the
    app itself, so there is no
    Linux launch site to align.
    The same item closes the
    exists()-only icon checks: an
    empty cached PNG was
    registered as icon_path by the
    Windows installer and the
    Linux add-builtin job, kept as
    the previous icon by
    apps-sync, and counted by
    has_icon / icon_count; all
    now ask the shared
    app_icon_cache_usable
    judgement (the Linux icon
    route likewise falls through
    an empty source to the cached
    PNG), so an empty cache
    registers nothing and upsert
    keeps any previous icon.
    apps-sync's archive handling
    was audited in the same pass:
    listing validation, staging
    extraction and per-app
    copy/rename are already
    checked and a failed batch
    keeps the previous icon, so
    no change there. Success
    bytes, stage and exit codes
    are unchanged. Both-OS
    `lsm_app_install_status_tests`
    and `lsm_app_icon_convert_tests`
    extended. Real-hardware
    readback 🔬.
273. ✅ An empty app scan no longer
    un-hides removed apps, and the
    hidden-apps prune save is
    verified. The Windows daemon's
    app scan drops hidden-apps
    entries whose app is no longer
    in macOS, but the scan command
    ends in "; true", so a guest
    hiccup that produced no APP
    lines still answered success,
    the present set came back
    empty, and every non-Apple
    hidden entry was dropped --
    apps the user took off the
    library returned on the next
    successful scan. The shared
    `lsm/hidden_apps.hpp`
    hidden_apps_pruned now prunes
    nothing on an empty present
    set (no evidence about any
    app; the next round that sees
    apps prunes then, Apple's
    entries still stay). The
    pruned list was also rewritten
    unchecked with the in-memory
    list swapped regardless, so a
    failed or truncated write
    silently lost hidden entries;
    it now lands on a .tmp sibling,
    renames over the file, and is
    read back through
    hidden_apps_prune_persisted
    before the in-memory list
    follows, with a save that did
    not land named in the daemon
    log (hidden_apps_prune_log, VM
    name only) and the old list
    kept in force. Linux has no
    equivalent scan prune, so
    there is no Linux site to
    align. Success behaviour is
    unchanged. Both-OS
    `lsm_hidden_apps_tests`
    extended. Real-hardware
    readback 🔬.
274. ✅ A disk-image import no
    longer proceeds on an
    import-state marker that never
    landed. After conversion both
    daemons wrote the per-VM
    lsm-import-state.conf
    unchecked; its existence is
    what lets a retry resume into
    the VM folder the import
    created (once the converted
    disk is renamed to disk.qcow2
    it is the only such marker),
    so a failed or truncated write
    silently lost the resume point
    and a retry was refused as a
    pre-existing VM. The shared
    lsm/import_job_state.hpp
    import_state_content keeps the
    existing source=/converted=
    record byte for byte; both
    daemons now write it to a .tmp
    sibling, rename over the file
    and read it back through
    import_state_persisted before
    creating the VM, failing the
    job with import_state_error
    (VM name only, converted disk
    kept for the retry) instead of
    continuing. Success behaviour
    and bytes are unchanged.
    Both-OS
    lsm_import_job_state_tests
    extended. Real-hardware
    readback 🔬.
275. ✅ An empty icon file is no
    longer chosen for a Linux
    shortcut, and a failed guest
    installer-workspace mkdir is
    named. The Linux daemon
    shortcut route and `lsm
    app-shortcut` picked the
    shortcut icon by exists()
    alone, so a registered
    icon_path that exists but is
    empty was chosen over a usable
    cached PNG, an empty cached
    PNG was chosen when icon_path
    was gone, and the .desktop
    writer's own exists() check
    wrote Icon= naming the empty
    file -- the same empty cache
    item 272 stopped counting as
    an icon. The shared
    `lsm/app_icon_convert.hpp`
    app_shortcut_icon_path now
    selects the registered icon
    when usable (item 272's
    app_icon_cache_usable), else
    the cached PNG when usable,
    else no icon, and the Linux
    .desktop writer names Icon=
    only for a usable file. The
    Windows app installer also
    discarded its guest mkdir
    (inbox + icons) result, so a
    guest where those folders
    could not be created failed
    later under a copy error that
    blamed the file -- or, for a
    builtin app, finished with
    only the item 271 icon-fetch
    warning; it now fails at the
    mkdir with the shared
    `lsm/app_install_status.hpp`
    app_install_guest_workspace_error
    (no guest path or guest error
    text echoed). The Linux
    install job copies nothing
    into the guest, so there is
    no Linux mkdir site to align.
    Success behaviour, stage and
    bytes are unchanged. Both-OS
    `lsm_app_icon_convert_tests`
    and `lsm_app_install_status_tests`
    extended, Linux shortcut
    Icon= pinned in
    `lsm_linux_tests`.
    Real-hardware readback 🔬.
276. ✅ A failed first-connect
    guest workspace mkdir is
    named, and a failed trim
    script copy no longer skips
    trim, prewarm and share mount
    silently. The WindowStreamer
    first-connect thread discarded
    its guest mkdir (icons +
    inbox) result, and when the
    following lsm-trim.sh copy
    failed, trim, app prewarm,
    share mount and post-setup
    cleanup were all skipped with
    nothing in any log -- a guest
    whose cache folders could not
    be created looked exactly like
    a healthy first connect. The
    shared
    `lsm/app_install_status.hpp`
    guest_first_connect_warning
    now names the failed step(s)
    in window-stream.log (empty
    when both landed; no guest
    path or guest error text
    echoed). The flow itself is
    unchanged: a failed mkdir
    still tries the copy, a failed
    copy still skips the gated
    work, only named. Linux has
    no WindowStreamer
    first-connect site to align.
    Success behaviour and bytes
    are unchanged. Both-OS
    `lsm_app_install_status_tests`
    extended (all combinations).
    Real-hardware readback 🔬.
277. ✅ A failed automatic-update
    toggle is no longer answered
    as success on either daemon.
    POST /api/update/auto
    discarded its save result on
    both sides -- Windows wrote or
    removed the auto-update marker
    (present = on at the next
    start) unchecked, Linux wrote
    update-auto.txt without a
    close/readback check -- and
    answered {"ok":true} with the
    in-memory state following the
    request, so the toggle could
    silently reverse at the next
    start: automatic updates
    staying on after being turned
    off, or never turning on. The
    shared
    `lsm/daemon_toggle_answers.hpp`
    update_auto_toggle_persisted
    now judges the persisted state
    read back after the write (the
    value the next start reads);
    Updater::set_automatic returns
    it on both OSes and the
    in-memory state follows the
    persisted state, and only a
    verified toggle earns
    {"ok":true} -- an unpersisted
    one is a 500 naming the
    setting, like idle-shutdown
    (item 246). Success behaviour
    and bytes are unchanged.
    Both-OS
    `lsm_daemon_toggle_answers_tests`
    extended. Real-hardware
    readback 🔬.
278. ✅ Dropped-file and share-mount
    failures are no longer silent.
    WindowStreamer::open_dropped_files
    discarded the guest Downloads
    folder mkdir, each per-file copy
    (a failed file was a silent
    continue) and the final guest
    open, so a drop that opened
    nothing -- or only some files --
    looked like a drop that never
    happened; mount_share discarded
    its mount/unmount result and the
    link/sidebar step silently
    no-opped after a failed mount,
    so reveal_windows_drives could
    open the empty mount folder and
    report success. The shared
    `lsm/app_install_status.hpp`
    dropped_files_warning (counts
    only; no guest/host path echoed)
    and share_mount_warning (no
    guest path or share URL echoed)
    now name the shortfall in
    window-stream.log, mount_share
    verifies the mounted/unmounted
    state in the guest and returns
    the verdict, and a failed mount
    makes the reveal answer
    RevealFailed (item 224) instead
    of opening an empty folder. The
    drop flow itself is unchanged;
    Linux has no WindowStreamer
    drop/share-mount site to align.
    Success behaviour and bytes are
    unchanged. Both-OS
    `lsm_app_install_status_tests`
    extended (all combinations).
    Real-hardware readback 🔬.
279. ✅ A failed guest clipboard push is no longer
    silent, and the recent-apps save is
    verified.
    WindowStreamer::set_guest_clipboard
    discarded its guest pbcopy result and
    recorded the text in the dedup record before
    pushing, so a push that never landed was
    silent and copying the same text again was
    suppressed as already-pushed -- pasting in
    macOS kept using the previous clipboard with
    nothing in any log. The shared
    `lsm/app_install_status.hpp`
    guest_clipboard_push_warning now names the
    failure in window-stream.log (clipboard text
    never echoed), and a failed push clears the
    dedup record while it still holds that text
    (guest_clipboard_push_clears_dedup), so the
    same copy retries.
    WindowStreamer::remember_recent also rewrote
    the per-VM recent-apps list unchecked,
    truncating the old list first, so a failed
    or truncated write silently lost the list
    the next first-connect prewarms from; it now
    closes and reads back through
    recent_apps_save_persisted (text-mode CRLF
    judged as the same lines) and names a save
    that did not land (recent_apps_save_warning,
    no app id or path echoed). Linux pushes no
    host clipboard into the guest this way and
    keeps no such list, so there is no Linux
    site to align. Success behaviour and bytes
    are unchanged. Both-OS
    `lsm_app_install_status_tests` extended (all
    combinations). Real-hardware readback 🔬.
280. ✅ Post-setup cleanup failures are named, and an
    incomplete cleanup writes no done marker.
    WindowStreamer::post_setup_cleanup discarded its
    lsm-shrink.sh copy and guest-run results, returning
    silently to retry at the next start, so the
    installer's ~17 GB guest leftovers could stay
    forever indistinguishable from a cleaned VM; and
    downloaded installer images that failed to remove
    were skipped while the setup-cleaned marker was
    still written, claiming them gone and never
    retrying. The shared `lsm/post_setup_cleanup.hpp`
    post_setup_guest_cleanup_log and
    post_setup_installer_cleanup_log now name the
    failure in the daemon log (VM only; no host/guest
    path or guest error text), a scan/removal failure
    is counted, and post_setup_installer_cleanup_complete
    gates the marker so an incomplete cleanup retries
    at the next start. App prewarm was audited in the
    same pass and left unchanged: it only warms page
    cache in a detached guest job, keeps no state, and
    a miss just means a cold first launch -- intentional
    best-effort. Linux has no post-setup cleanup site
    to align. Success behaviour, marker bytes and the
    download-lock deferral are unchanged. Both-OS
    `lsm_post_setup_cleanup_tests` extended (all
    combinations). Real-hardware readback 🔬.
281. ✅ A failed first-connect runtime trim run is named.
    The WindowStreamer first-connect lsm-trim.sh run
    discarded its exit code except for gating
    post-setup cleanup, and trim_report_ stored its
    output with no reader anywhere, so a trim that
    never applied (guest unreachable mid-run, timeout,
    script not runnable; the script itself always
    exits 0) looked exactly like a healthy first
    connect while cleanup was silently skipped. The
    shared `lsm/app_install_status.hpp`
    guest_trim_warning now names the failure in
    window-stream.log (no guest path or guest error
    text); prewarm, share mount and the cleanup gate
    are unchanged. Linux has no WindowStreamer trim
    site to align. Success behaviour and bytes are
    unchanged. Both-OS `lsm_app_install_status_tests`
    extended (all combinations). Real-hardware
    readback 🔬.
282. ✅ A failed share link/sidebar follow-up step is
    named, and an incomplete sidebar setup writes no
    done marker. After a successful Windows-folders
    share mount, WindowStreamer::mount_share discarded
    the follow-up guest command's result (it even
    ended in `true`): a failed Windows
    Desktop/Documents/Downloads home link, Finder
    sidebar add or save-dialog defaults write always
    looked successful, and the .finder-sidebar marker
    was touched regardless, so a sidebar setup that
    never landed was never retried. The guest command
    now verifies each link it makes, tracks every
    step, writes the marker only when the sidebar
    step completed and exits nonzero otherwise; the
    shared `lsm/app_install_status.hpp`
    share_link_warning names the failure in
    window-stream.log (no guest/host path, share URL
    or guest error text) while the mount verdict
    itself stays successful. Linux mounts no WebDAV
    share into the guest this way, so there is no
    Linux site to align. Success behaviour and bytes
    are unchanged. Both-OS
    `lsm_app_install_status_tests` extended (all
    combinations). Real-hardware readback 🔬.
283. ✅ A failed Setup Assistant dismiss step is
    named per failed half. On an unrecognised Setup
    Assistant screen (20 s), WindowStreamer::
    setup_assistant_loop discarded its guest
    command's result (it even ended in `true`): a
    MiniBuddy relaunch flag that would not clear, or
    a leftover Setup Assistant that would not end,
    looked handled and was never retried. The guest
    command now reads the flag back after deleting
    it (absent is cleared, so the normal no-flag
    case stays silent), tracks a failed process
    lookup or SIGTERM (a kill that fails only
    because the assistant already exited is not a
    failure), and reports the two failures as
    distinct exit-code bits; the shared
    `lsm/app_install_status.hpp`
    setup_assistant_dismiss_warning names the
    failure in window-stream.log (no guest path or
    guest error text). Linux has no WindowStreamer
    setup-assistant site to align. Success
    behaviour and bytes are unchanged. Both-OS
    `lsm_app_install_status_tests` extended (all
    combinations). Real-hardware readback 🔬.
284. ✅ A failed windowless-app quit and a failed
    covered-window raise are named. Closing an app's
    last window quits it with a guest SIGTERM whose
    result WindowStreamer discarded, so an app that
    never got the signal stayed running windowless,
    invisible, and was never retried; a click on a
    completely covered window is consumed and the
    app raised with a guest open whose result was
    likewise discarded, so a raise that never landed
    ate the click silently. The SIGTERM now re-checks
    the pid guest-side (already exited is not a
    failure), and the shared
    `lsm/app_install_status.hpp`
    windowless_app_quit_warning /
    covered_window_raise_warning name either failure
    in window-stream.log by app display name only
    (no guest/host path, bundle id or guest error
    text); clicking again retries the raise. Linux
    has no WindowStreamer window-close/covered-click
    site to align. Success behaviour and bytes are
    unchanged. Both-OS
    `lsm_app_install_status_tests` extended (all
    combinations). Real-hardware readback 🔬.
285. ✅ A failed taskbar identity and a failed host
    window destroy are named and retried. The
    identity/icon thread retried set_window_identity
    20 times and dropped the final failure, and
    set_window_identity itself reported success when
    the property store or the icon load failed, so a
    window could keep a generic taskbar identity
    forever with nothing logged (the thread starts
    only on the first host sync). A window that left
    the guest list, and the menu bar strip being
    hidden, were untracked whether or not
    destroy_window's PostMessage landed, so a failed
    post left a ghost host window that was never
    retried. set_window_identity now reports whether
    the requested identity/icon landed, the final
    identity failure is named in window-stream.log
    when the window is still tracked (closed
    meanwhile is silent), and a failed destroy keeps
    the tracking entry so the next window list / menu
    bar iteration retries it, named once per window
    (shared `lsm/app_install_status.hpp`
    window_identity_warning /
    gone_window_destroy_warning /
    menubar_destroy_warning; app display name only,
    no bundle id, icon path or host error text). The
    menu bar pid-switch destroy stays best-effort:
    the same host window id is recreated immediately
    and a failed sync there already retries. Linux
    destroys synchronously (false means already
    gone) and has no WindowStreamer identity/destroy
    site to align. Success behaviour and bytes are
    unchanged. Both-OS
    `lsm_app_install_status_tests` extended (all
    combinations). Real-hardware readback 🔬.
286. ✅ A failed host destroy of an agent-reported closed
    window is named and retried, and clear_windows
    reports incomplete clears. The Windows guest
    bridge discarded destroy_window's result on
    WindowDestroyed and keeps no tracking of its
    own, so a failed PostMessage left a ghost host
    window the agent never reports again; it now
    keeps the destroy pending, retries it on later
    agent frames (a recreated id supersedes the
    pending destroy, a stopped compositor drops it
    silently because the pump exit cleanup destroys
    every tracked window), and names it once per
    window in window-stream.log (shared
    `lsm/app_install_status.hpp`
    bridge_window_destroy_warning; the frame carries
    only the window id and the title may hold a
    document name, so nothing is echoed).
    clear_windows likewise discarded every destroy
    result behind a clear that claimed success; it
    now retries the failures once and returns
    whether every destroy landed, still-failing
    entries staying tracked for a later clear or
    the stop cleanup. There is no Windows
    clear_windows caller today (DesktopMode hides
    via set_windows_visible, stop destroys via the
    pump cleanup, both intentional); Linux destroys
    synchronously, so its bridge site needs no
    pending set and its clear always returns true.
    Success behaviour and bytes are unchanged.
    Both-OS `lsm_app_install_status_tests` extended
    (all combinations). Real-hardware readback 🔬.
287. ✅ A failed guest-window create and a failed
    guest->host clipboard copy are named, and
    close-test judges its destroy. The guest
    bridge discarded create_or_update_window's
    result (Windows PostMessage, Linux host-window
    creation), so a window could stay missing
    silently; it is now named once per window
    (window-stream.log on Windows, [bridge] stderr
    on Linux; no title echoed) while the agent's
    descriptor heartbeat retries it, cleared when
    a create lands or the window is destroyed. A
    guest copy that never reached the host
    clipboard was likewise discarded (bridge on
    both OSes, and the Windows streamer's
    on_guest_clipboard, which now retries once for
    OpenClipboard contention); each failed copy is
    named and the text is never logged, and the
    Windows clipboard bridge now reports
    EmptyClipboard/SetClipboardData failures
    instead of success. POST
    /api/compositor/close-test discarded the
    destroy result behind the success bytes; the
    Windows daemon retries it once and answers the
    409 failure shape when it never lands while
    the compositor runs (shared
    compositor_close_test_succeeded; success bytes
    unchanged, a stopped compositor stays silent
    success, Linux's synchronous destroy already
    means gone on false). Audited and left
    best-effort on purpose: bridge present (the
    create may still be queued, the next frame
    retries), bridge audio (a full buffer is
    backpressure), benchmark_present's bench-window
    destroy (the id is reused and the CLI stops
    the compositor right after), and the CLI
    compositor-verify destroy (stop() follows
    immediately). Success behaviour and bytes are
    unchanged. Both-OS
    lsm_app_install_status_tests and
    lsm_compositor_test_answers_tests extended
    (all combinations). Real-hardware readback 🔬.
288. ✅ A failed compositor control post is named and
    kept pending, and stop no longer hangs on a
    discarded quit post. set_windows_visible and
    set_ui_scale exchanged the new value in before
    posting to the pump thread, so a failed
    PostMessage (show/hide, rescale; the
    WM_DPICHANGED rescale post likewise) read as
    already applied on the next call with the same
    value and was never retried: rootless windows
    could stay visible in Desktop mode or hidden
    in Window mode, or keep the old scale and
    input mapping, with nothing logged behind the
    display-mode/scale success answers. Both
    setters now report whether the post landed
    (retrying it once, then keeping it pending so
    the next call with the same value re-posts),
    and the daemon names a failure in its log
    (shared `lsm/app_install_status.hpp`
    windows_visibility_warning /
    ui_scale_apply_warning). The compositor and
    clipboard stop() quit posts were likewise
    discarded in front of an unconditional join(),
    so a failed post hung the daemon instead of
    stopping it; stop now retries the post, with
    a thread-message fallback for a dead control
    window, until it lands or the pump exited.
    Linux applies visibility and scale
    synchronously, so its setters always report
    applied. Audited and left best-effort on
    purpose: the tray-quit Manager WM_CLOSE post
    (a wait and a terminate fallback follow it).
    Success behaviour and bytes are unchanged.
    Both-OS `lsm_app_install_status_tests`
    extended (all combinations). Real-hardware
    readback 🔬.
289. ✅ A failed pump-side host-window creation is
    retried once and named once per window. On
    Windows a guest window's host window is
    created asynchronously on the compositor
    pump thread, after create_or_update_window
    has already reported the create queued (item
    287 names a failed queue post, and the
    streamer's host-sync record, item 228, reads
    the queued create as synced). A failed
    CreateWindowExW on the pump was discarded
    (`if (!hwnd) return;`), so the window stayed
    missing with nothing logged while the bridge
    descriptor heartbeat / next streamer sync
    kept retrying it. The pump now retries the
    creation once and names a still-failed
    creation once per window in
    `window-stream.log` (shared
    `lsm/compositor.hpp`
    compositor_window_create_warning; no title,
    which may hold a document name; success,
    destroy and pump exit reset the naming), and
    a failed control-window creation is named
    once as the root cause of the downstream
    post failures. Linux creates synchronously
    and reports failure to the caller, which
    already names it (item 287), so its
    set_create_failure_log_path is a no-op.
    Audited and left unchanged: WindowStreamer
    create results outside host sync (both sync
    paths already record the result, item 228;
    the pump failure above was the hole behind
    them) and lsmd send_frame input results
    (Windows input goes through the streamer
    first, a disconnected bridge is a documented
    no-op, and move/scroll are superseded by the
    next event; the Linux host-to-guest
    clipboard send is a separate candidate).
    Success behaviour and bytes are unchanged.
    Both-OS `lsm_app_install_status_tests`
    extended (all combinations). Real-hardware
    readback 🔬.
290. ✅ A failed host-clipboard send, bridge
    key/button send and swapchain wiring are
    named instead of vanishing silently. The
    Linux host-to-guest clipboard push discarded
    its bridge send_frame result, so a copy made
    while the guest agent was connected but the
    send failed never reached macOS and pasting
    there kept the previous clipboard (shared
    `lsm/app_install_status.hpp`
    host_clipboard_send_warning, named per copy
    in the daemon log, text never logged;
    copying while disconnected stays the
    documented silent no-op, and no retry is
    attempted because a partly-sent frame must
    not be resent -- copying again is the
    retry). A key press or mouse button
    forwarded over the guest bridge likewise
    discarded its send result on both OSes;
    unlike move/scroll it is not superseded by
    the next event, so a connected failure is
    now named once per failure episode
    (bridge_input_send_warning; Windows
    `window-stream.log`, Linux daemon log; a
    later successful send resets the naming,
    disconnected stays silent, no input content
    echoed). On Windows a created host window
    whose swapchain / DirectComposition wiring
    failed (ensure_swapchain) stayed blank with
    nothing logged -- the create-time result was
    discarded and every later present failed the
    same way -- so the failure is now named once
    per window in `window-stream.log` (shared
    `lsm/compositor.hpp`
    compositor_swapchain_warning; no title; the
    next present retries, a DirectComposition
    wiring failure drops the half-wired
    swapchain so the retry rewires fully, and
    success or destroy resets the naming).
    Audited and left best-effort on purpose:
    move/scroll/window-action/input-text sends
    (superseded or streamer-owned paths) and
    bridge present failures after a ready
    swapchain (next frame retries). Success
    behaviour and bytes are unchanged. Both-OS
    `lsm_app_install_status_tests` extended
    (all combinations). Real-hardware readback
    🔬.
291. ✅ A failed present stage, discrete
    window-action send and committed-text send
    are named instead of vanishing silently. On
    Windows a present that failed at GetBuffer /
    Present1 / Present after ensure_swapchain
    succeeded (device lost, driver reset) was
    discarded by every caller -- the bridge as
    best-effort (item 287) and the streamer by
    skipping the frame -- so a window stayed
    blank or stale with nothing logged while the
    next frame retried the same failing present;
    the compositor now names that stage once per
    window in `window-stream.log` (shared
    `lsm/compositor.hpp`
    compositor_present_warning; no title; a
    later successful present or destroy resets
    the naming, and the window-not-found case --
    create still queued -- stays silent). A
    discrete window action (minimize / maximize
    / restore / close) forwarded over the guest
    bridge likewise discarded its send result on
    both OSes and is not superseded by the next
    event, so a connected failure is named once
    per failure episode
    (bridge_window_action_send_warning; Windows
    `window-stream.log`, Linux daemon log).
    Committed IME text on Linux
    (on_input_text; Windows sends text as key
    events) is named the same way
    (bridge_input_text_send_warning, text never
    logged), and the Linux input-test text
    action now answers 409 instead of claiming
    success for a frame that never reached the
    guest. Audited and left best-effort on
    purpose: move/resize/focus window actions
    and move/scroll sends (superseded by the
    next event), disconnected sends (documented
    no-op), Linux present drops (stale-geometry
    and buffer-busy already counted, banded
    present drops already logged), and streamer
    input (on_key/on_mouse_button queue to the
    input thread, which retries the QMP
    input-send-event and logs a still-unacked
    delivery; a completely covered click is
    consumed with its raise already named, item
    284; unmapped keys, extra buttons and
    auto-repeat are intentionally swallowed).
    Success behaviour and bytes are unchanged.
    Both-OS `lsm_app_install_status_tests`
    extended (all combinations). Real-hardware
    readback 🔬.
292. ✅ A failed guest state-sync send is named
    instead of vanishing silently. The
    rootless-visibility send that tells the
    agent to start/stop rootless capture on a
    display-mode change discarded its result
    on both OSes; on Windows nothing re-sends
    it until the next mode apply, so a
    connected failure left the guest capturing
    behind the desktop (menus streamed only to
    be hidden) or not capturing in Window mode
    (stale windows) behind a success answer
    (shared `lsm/app_install_status.hpp`
    rootless_visible_send_warning, named once
    per failure episode per direction;
    Windows `window-stream.log`, Linux daemon
    log). Linux re-sends visibility, the
    guest-performance mode and the capture
    density every idle tick, so those heal on
    a later tick, but a bridge reporting
    connected while every send fails stayed
    silent there too; the performance and
    density sends are named the same way
    (guest_performance_send_warning /
    capture_density_send_warning), and the
    density dedup record -- stored before the
    send, so a failure read as already applied
    -- now advances only when the send landed
    (capture_density_recorded). Audited and
    left best-effort on purpose: move/scroll
    sends (superseded by the next event) and
    disconnected sends (documented no-op; the
    Linux state-sync senders already return
    early while disconnected). Success
    behaviour and bytes are unchanged. Both-OS
    `lsm_app_install_status_tests` extended
    (all combinations). Real-hardware
    readback 🔬.
293. ✅ The remaining silent edges of the
    streamer drop, resize-drag and clipboard
    paths are named instead of vanishing.
    Items 278/279 named their main failures,
    but a host copy over the shared-text
    limit was dropped by set_guest_clipboard
    before the item 279 push, a guest copy
    at/over the watch script's limit was
    never sent to Windows (the watch script
    now reports it with an X line), and the
    input-test text action answered 200 for
    an oversized text that never reached the
    guest, so pasting on the other side
    silently used the previous clipboard
    (shared `lsm/app_install_status.hpp`
    clipboard_text_too_large /
    clipboard_too_large_warning, named per
    oversized copy in `window-stream.log`,
    text never logged; input-test answers
    409). A file drop onto a host window
    whose guest window had already vanished
    returned before the item 278 counts (now
    named with the same counts-only
    dropped_files_warning), and a resize drag
    whose start could not be matched to a
    resizable guest window never pressed the
    guest edge, so the whole drag silently
    changed nothing there
    (resize_drag_start_warning, once per
    drag at phase 0, no window title
    echoed). Audited and left best-effort on
    purpose: empty and disconnected
    clipboard copies (documented no-op),
    non-text guest copies (sharing is
    text-only), the top resize edge (the
    title bar; the compositor offers no
    resize band there), resize phases after
    a start that never matched, and the
    queued resize pointer/button delivery
    itself (the input thread retries the QMP
    input-send-event and logs a still-unacked
    delivery, item 291). Success behaviour
    and bytes are unchanged. Both-OS
    `lsm_app_install_status_tests` extended
    (all combinations). Real-hardware
    readback 🔬.
294. ✅ A daemon auxiliary service that fails
    at startup is named instead of vanishing
    silently. The Windows clipboard monitor
    reported started unconditionally, so a
    failed window creation or
    clipboard-listener registration left host
    copies never reaching the runtime with
    nothing logged (items 279/290/293 name
    per-copy failures, but a monitor that
    never starts produces no copies to name);
    it now reports honestly (an
    already-registered window class still
    counts as started, a failed start joins
    its thread so a retry is possible) and
    both daemons judge the monitor and
    audio-bridge start results (shared
    `lsm/app_install_status.hpp`
    clipboard_monitor_start_warning /
    audio_bridge_start_warning, named once in
    the daemon log; on Windows only the audio
    success was logged before). The Windows
    tray icon likewise discarded its window
    creation and Shell_NotifyIcon add
    (Explorer not ready at logon is the
    classic case; the TaskbarCreated re-add
    may still heal it, tray_icon_warning),
    and the shutdown watcher's hidden-window
    creation was discarded, so a failure left
    Windows shutdown unobserved and macOS to
    be killed mid-flight
    (session_watcher_warning). Audited and
    left best-effort on purpose: the unused
    SharedFolderManager registration (real
    shares load through load_shared_folders),
    the hide-runtime-windows WinEvent hook
    (a 400 ms poll thread covers it),
    non-text clipboard copies (sharing is
    text-only) and the tray icon image
    fallback. Success behaviour and bytes
    are unchanged. Both-OS
    `lsm_app_install_status_tests` extended
    (all combinations). Real-hardware
    readback 🔬.
295. ✅ A covered-window raise names the input
    that asked, a covered window that cannot be
    raised is named instead of eating input
    silently, and the audio bridge drops
    failed-start leftovers. The item 284 raise
    warning called every failure a held-back
    click, but a scroll and a host focus change
    reach the same raise; it now names the
    click/scroll/focus change (shared
    `lsm/app_install_status.hpp`
    CoveredWindowInput, the click wording
    verbatim). A completely covered window
    whose bundle id is unknown could not be
    raised at all, so its click/scroll/focus
    was consumed silently on every attempt
    (covered_window_unraisable_warning, once
    per window per episode in
    `window-stream.log`, app display name
    only), and a host focus change for such a
    window never tried the visible title-bar
    click that needs no bundle id, leaving the
    host window reading as focused while
    keystrokes went to the guest's frontmost
    app; the window list also kept the first
    owner/bundle it saw, so a bundle id
    reported later never replaced an empty
    one. The audio bridge likewise kept
    failed-start leftovers: Windows kept the
    enumerator/device/clients, COM reference
    and device name from a failed initialize
    (status kept naming the device), claimed
    success when GetBufferSize failed (every
    write then found no room), underflowed
    the available-room count when padding
    passed the buffer size, and claimed a
    chunk landed when ReleaseBuffer failed;
    Linux claimed success when the PCM player
    could not even exec and kept claiming it
    after the player died (an exec-error pipe
    now reports the failed start the item 294
    warning names, and a failed write drops
    the initialized/device claim). Audited
    and left best-effort on purpose: a covered
    click/scroll inside the 300 ms raise
    throttle (a raise was just attempted), the
    consumed input itself when the raise lands
    (the window coming to the front is the
    feedback), and per-chunk audio writes
    (item 287). Success behaviour and bytes
    are unchanged. Both-OS
    `lsm_app_install_status_tests` extended
    (all combinations). Real-hardware
    readback 🔬.
296. ✅ The audio bridge retries a later device
    and a key press for a vanished window is held
    back. The bridge was initialized once at daemon
    start, so a device plugged in later (Windows) or
    a PCM player that died / could not start (Linux)
    left macOS sound silent until the daemon
    restarted, even though item 295 drops the failed
    claim honestly; Windows also kept its claim
    after a device error (unplug/invalidation), so
    every write failed behind a ready claim. A write
    that finds the bridge down now retries the
    initialize, throttled to once per 5 s (shared
    `lsm/services.hpp` audio_bridge_retry_due, first
    retry immediate, never after an explicit
    shutdown), a Windows device error drops the
    claim like Linux's dead player, and the chunk
    that triggers a successful retry is written
    normally. The streamer on_key checked only the
    host id base, never that the guest window still
    exists, so a press on a host window whose guest
    window had vanished was queued to the guest's
    frontmost app -- typing into a different app
    than the one focused on the host; the press is
    now held back (consumed, so the bridge fallback
    cannot deliver it either) and named once per
    episode in `window-stream.log`
    (vanished_window_key_warning), while releases
    always pass so a key held while its window
    vanished cannot stick. Audited and left
    best-effort on purpose: mouse move over a
    vanished window (high-frequency, item 291), the
    host focus check itself (Windows delivers keys
    only to the focused host window; the covered
    case is items 284/295), and per-chunk audio
    writes (item 287). Success behaviour and bytes
    are unchanged. Both-OS
    `lsm_app_install_status_tests` extended (retry
    throttle and warning combinations).
    Real-hardware readback 🔬.
297. ✅ A click or scroll on a vanished window is
    held back instead of falling through to the
    guest-agent bridge. The streamer on_mouse_button
    and on_scroll returned false on a failed guest
    window lookup (unlike on_key in item 296 and
    on_window_action), so a press or scroll on a
    host window whose guest window had vanished was
    sent to the bridge and posted at the
    window-local coordinates as absolute guest
    coordinates -- landing near the top-left of the
    guest screen, in whatever app is there. A
    streamer-owned window that no longer resolves
    now consumes the press/scroll and names it once
    per episode in `window-stream.log` (shared
    `lsm/app_install_status.hpp`
    vanished_window_pointer_warning, click/scroll
    named separately, 10 s throttle); a button
    release still goes through the streamer's own
    queue when the button was actually held in the
    guest, so it cannot stick, and non-streamer
    (bridge) windows keep the bridge path. Audited
    and left best-effort on purpose: mouse move
    over a vanished window (high-frequency, items
    291/296), extra buttons (button > 2, already
    swallowed), and the clipboard monitor thread
    dying mid-run (GetMessage error exit is not
    restarted or named; no realistic trigger found
    yet, kept as a later candidate). Success
    behaviour and bytes are unchanged. Both-OS
    `lsm_app_install_status_tests` extended
    (warning combinations). Real-hardware
    readback 🔬.
298. ✅ A clipboard monitor that dies mid-run is
    restarted and named instead of staying dead.
    The Windows monitor treated every GetMessage
    exit alike, so an error exit (-1) ended the
    thread silently and host copies never reached
    the runtime again until the daemon restarted
    (item 294 only named a monitor that never
    started); it also left a joinable thread that
    stop() skipped because running was already
    false, so the destructor terminated the
    process, a later start() overwrote a joinable
    thread, and a guest copy landed while the
    monitor was down left suppress_next set to eat
    the first real host copy after any revival.
    Only an error exit now restarts the monitor
    (shared `lsm/services.hpp`
    clipboard_monitor_should_restart; WM_QUIT and
    an explicit stop never do), throttled to one
    recreate attempt per 5 s and named once per
    episode in the daemon log (shared
    `lsm/app_install_status.hpp`
    clipboard_monitor_died_warning), stop() always
    joins and interrupts a restart wait, start()
    joins a dead thread first, and suppress_next
    is only armed while watching and cleared on
    (re)start. Linux keeps its poll loop (no such
    death path; the failure setter is a no-op) but
    its start() likewise no longer overwrites a
    joinable thread on a second call or after
    stop(). Audited and left best-effort on
    purpose: recreate failures inside an episode
    (already named once, retried throttled),
    non-text copies (item 294), and bridge-window
    click/scroll coordinates (kept as a later
    candidate). Success behaviour and bytes are
    unchanged. Both-OS
    `lsm_app_install_status_tests` extended
    (restart-decision combinations and warning).
    Real-hardware readback 🔬.
299. ✅ Bridge-window pointer input is posted
    at the guest point it was aimed at. The
    Windows compositor reports pointer input in
    window-local points (the streamer adds the
    guest window origin itself), while the guest
    agent posts bridge input at absolute guest
    coordinates, as the Linux compositor already
    reports it -- so a bridge (non-streamer)
    window's click, scroll and move landed near
    the top-left of the guest screen, in another
    app, unless the guest window sat at the
    origin. The bridge fallback now translates by
    the tracked guest origin (shared
    `lsm/app_install_status.hpp`
    bridge_pointer_guest_point, compositor
    window_guest_origin on both OSes); with no
    tracked origin a press/scroll is held back and
    named once per episode in window-stream.log
    (item 297 warning), a release still passes so
    a held button cannot stick, and move stays
    best-effort. Input-test injection likewise
    reports window-local points like physical
    input instead of double-counting the origin
    for streamer windows. Success behaviour and
    bytes are otherwise unchanged. Both-OS
    `lsm_app_install_status_tests` extended
    (translation combinations). Real-hardware
    readback 🔬.
300. ✅ Bridge-held keys and buttons are
    released in the guest when host focus or
    capture is lost. A key/button forwarded
    over the guest-agent bridge stuck in the
    guest when focus/capture went away
    (Alt-Tab, UAC, lock, capture stolen): the
    matching release never reached the host
    window, the Linux on_focus_lost was empty,
    and the Windows one released only the
    streamer's QMP input; the Windows
    compositor also took SetCapture on press
    with no WM_CAPTURECHANGED/WM_CANCELMODE
    handling, so a stolen capture never even
    reported the loss. Both daemons now record
    every bridge press whose send landed
    (shared `lsm/app_install_status.hpp`
    HeldBridgeInput: one entry per mac keycode,
    so auto-repeat does not stack releases;
    buttons at the last guest point seen) and
    send the matching releases (buttons first,
    modifiers 0) through the same named send
    as ordinary input (item 290); only a landed
    release clears the record, so a failed
    release is retried at the next focus loss.
    The Windows compositor reports capture
    stolen/cancelled as focus lost, except
    capture moving to one of our own windows
    (as with WM_KILLFOCUS) and our own
    ReleaseCapture after a normal button-up,
    which must not release a key still held.
    Audited and left best-effort on purpose:
    Linux leave events carry no destination, so
    focus moving between our own windows also
    releases bridge input there (a held
    modifier re-asserts via the next event's
    mask; a held key's repeat stops until
    re-pressed), the streamer resize-drag
    button (not in its held set; its phase-2
    release still runs when the modal loop
    ends), and mouse move/scroll (nothing held
    to stick). Success behaviour and bytes are
    otherwise unchanged. Both-OS
    `lsm_app_install_status_tests` extended
    (press/release, repeat press, unpressed
    release, failed sends, focus-lost
    empty/non-empty, key+button mix, re-press
    after focus lost). Real-hardware
    readback 🔬.
301. ✅ Bridge-window Move/Resize args are the host window
    rectangle, and a sync echo is not sent back to the guest.
    The Windows compositor took the args from WM_MOVE/WM_SIZE,
    which report the client area, while it places host windows
    by their window rectangle (tracked bounds x UI scale) --
    identical for a popup streamer window, but a bridge app
    window carries a Windows frame (guest style 0x7 has no
    popup bit), so every programmatic sync echoed a Move
    offset by the frame and a Resize short by the frame; the
    guest moved and shrank, the descriptor heartbeat synced
    the host window to the new bounds, and the echo repeated,
    creeping the window down-right and shrinking it by the
    frame each round. Args are now the window rectangle in
    runtime points (shared `lsm/compositor.hpp`
    window_geometry_points), and a geometry still matching the
    tracked bounds within the Linux X11 sync's 2-point
    tolerance is not sent (window_geometry_action_due), so a
    sync echo -- including one the guest would clamp, such as
    a window partly off the guest display -- cannot move the
    guest window; fullscreen/minimized sizes are host states
    and are not sent either. A user drag past the tolerance
    still sends, as on Linux (Wayland sends no Move, host
    position being unknowable there). Audited and left best-
    effort on purpose: traffic-light/caption hit-testing
    already works in window-local points on both OSes (Linux
    zoom plus X11 letterbox offset, Windows map_point plus
    detected button centres and title-bar smoothness --
    different detectors for the streamer and bridge captures,
    same coordinate space), and guest mouse-move still does
    not raise its window (hover must not activate like a
    click; key/button/scroll already ensure frontmost).
    Success behaviour and bytes are otherwise unchanged. Both-
    OS `lsm_app_install_status_tests` extended (conversion and
    echo/drag combinations). Real-hardware readback 🔬.
302. ✅ Horizontal scrolling reaches the guest on
    Windows and X11. The Windows compositor handled
    only WM_MOUSEWHEEL, so a tilt wheel, horizontal
    wheel or sideways precision-touchpad scroll was
    discarded, and the streamer dropped delta_x even
    when an event carried it -- although Linux
    Wayland already reports it, the protocol and the
    guest agent already carry it, and the bridge
    already forwards it. WM_MOUSEHWHEEL is now
    handled beside WM_MOUSEWHEEL, its positive-to-
    the-right delta negated into the shared delta_x
    sign (rightward is negative, as on Linux and in
    the guest agent's CGEvent axis 2; shared
    `lsm/compositor.hpp` horizontal_wheel_delta_x),
    fractional deltas included. The streamer queues
    QMP wheel-left/wheel-right with its own
    fractional remainder per axis, and the input
    batcher merges horizontal notches only with
    their own direction (wheel-right used to read as
    "not up", i.e. wheel-down). On X11, buttons 6/7
    now report delta_x (6 left, 7 right) instead of
    falling through as button 6/7 presses, which
    the guest read as a centre-button click, and a
    wheel-button release (4-7) is swallowed instead
    of likewise becoming a spurious button release.
    Audited and left best-effort on purpose:
    Shift+vertical-wheel as horizontal (neither OS
    compositor translates it; macOS apps that want
    it see the Shift modifier on the vertical
    scroll), extra side buttons (button > 2, already
    swallowed by the streamer), and the input-test
    scroll action (still vertical only). Success
    behaviour and bytes are otherwise unchanged.
    Both-OS `lsm_app_install_status_tests` extended
    (delta conversion combinations) and
    `lsm_app_sync_tests` (horizontal batch merging
    and cadence). Real-hardware readback 🔬.
303. ✅ A framed bridge window's client area is
    the tracked bounds x UI scale on Windows.
    The host window was placed by its window
    rectangle at bounds x scale, so the client
    area where the frame is drawn (bounds x
    scale, top-left aligned) was smaller by
    the Windows frame (caption + sizing
    borders) and the right and bottom strips
    of the guest window were clipped away and
    unreachable by the pointer; Linux X11
    sizes the client to the bounds with the
    window manager's frame outside it. The
    window rectangle now expands by the
    measured frame insets (seeded from the
    style via AdjustWindowRectEx, corrected
    from the live window before first show
    and re-measured on sync/rescale, so a DPI
    change keeps the client exact; shared
    `lsm/compositor.hpp` frame_insets_from_rects
    / window_rect_for_client /
    client_rect_for_window), and Move/Resize
    plus resize-drag geometry is read back
    from the client rectangle, so item 301's
    echo suppression still compares like with
    like. Popup (streamer) windows have zero
    insets and are unchanged. Success
    behaviour and bytes are otherwise
    unchanged. Both-OS
    `lsm_app_install_status_tests` extended
    (inset measurement, expansion and
    read-back combinations). Real-hardware
    readback 🔬.
304. ✅ The caption hit-test samples the
    retained frame at the pointer's frame
    pixel, and a maximized host window sends
    no Move/Resize, on Windows. hit_caption
    receives guest points (map_point divided
    by the UI scale) but sampled the frame
    -- bounds x frame density pixels -- as
    if they were frame pixels, and the
    detected yellow/green centres were
    stored in frame pixels and compared
    against guest points, so at any density
    other than 1 the smoothness/title
    sampling read the top-left 1/density of
    the title bar and the traffic lights
    never hit (minimize / host-fullscreen
    clicks fell through to the app); Linux
    divides by its zoom before the same
    test. Centres are now stored in guest
    points, the detection scan region
    (110x56 points) and its pixel-count
    threshold scale with the density, and
    the sampling converts to frame pixels
    and steps by the density so the
    neighbourhood covers the same
    guest-point extent (shared
    `lsm/compositor.hpp` caption_frame_point
    / caption_guest_point /
    caption_scan_extent / caption_sample_step;
    density 1 is byte-identical). A
    maximized framed window also sent its
    work-area size/origin to the guest as
    Resize/Move with no pre-maximize bounds
    remembered (fullscreen/minimized were
    already excluded by item 301); Move/
    Resize are now not sent while maximized
    (window_size_action_due), the frame
    keeps drawing at the tracked bounds,
    and restoring returns the exact guest
    geometry -- host-maximize resizing the
    guest as Linux does remains a feature
    gap. Audited and left best-effort on
    purpose: guest-agent hover
    (inject_mouse_move posts a CGEvent
    mouseMoved at the guest location, so a
    window covered in the guest stacking
    hovers the covering app; activating on
    hover would steal focus on every
    pointer entry, and there is no
    per-window targeted mouseMoved that
    bypasses WindowServer routing, so this
    stays as macOS routes it). Success
    behaviour and bytes are otherwise
    unchanged. Both-OS
    `lsm_app_install_status_tests` extended
    (conversion / scan / step / size-kind
    combinations). Real-hardware readback 🔬.
305. ✅ The caption hit-test converts by the
    crop's density and offset, and the
    WM_NCHITTEST resize band stays below the
    caption band at any UI scale, on Windows.
    Item 304's conversions assumed the
    retained frame covers the whole guest
    window (frame = bounds x density), but
    the streamer's crop is clipped to the
    guest screen: a window hanging off the
    right/bottom edge keeps a narrower/
    shorter frame, so scaling by frame/bounds
    compressed the smoothness/title sampling
    toward the top-left, shrank the sample
    step, and inflated the detected
    yellow/green centres (a half-off-right
    window put the yellow centre at twice
    its guest x, outside the hit radius, so
    minimize / host-fullscreen clicks fell
    through to the app), and a window off
    the left/top edge starts part-way into
    the window, which the title-band and
    traffic-light checks never accounted
    for. The crop now records the guest
    points clipped from the left/top and
    the density it was cut at (shared
    `lsm/compositor.hpp` CaptionCrop /
    caption_crop_offset /
    caption_frame_point_cropped /
    caption_guest_point_cropped /
    caption_sample_step_density); the
    pointer's drawn-frame points convert to
    frame pixels by the density alone,
    detected centres convert back by density
    plus offset (a centre landing outside
    the 110x56 title-bar corner is content,
    not a traffic light), and the
    centre/title checks run on
    window-relative points. An unclipped
    crop is identical to item 304. The
    resize band also excluded the title bar
    with a bare `pt.y > 52` in host client
    pixels while 52 is guest points, so at
    UI scale 2 the side bands started
    halfway down the title bar and stole
    its edges, and at scale 0.5 they were
    missing for the first 52 guest points
    below it; the exclusion now scales like
    the band width already did
    (resize_band_below_caption /
    resize_band_host_px; scale 1 unchanged).
    Audited and left as a feature gap, not
    best-effort: host-maximize resizing the
    guest to the host aspect as Linux does
    (apply_host_fs_state). On Windows that
    needs fitted/centred drawing in the
    maximized client (frame_view never
    stretches outside fullscreen), sync
    placement suppressed while maximized,
    and a Maximize path for streamer
    windows, whose window actions the
    streamer consumes with no guest-agent
    channel; item 304's no-Move/Resize
    while maximized stands until that is
    built and verified on hardware. Success
    behaviour and bytes are otherwise
    unchanged. Both-OS
    `lsm_app_install_status_tests` extended
    (crop offset / clipped conversion /
    step / title-band combinations).
    Real-hardware readback 🔬.
306. ✅ Pointer input on a left/top-clipped
    window lands where it is drawn, and
    fullscreen maps onto the drawn crop, on
    Windows. The compositor reports
    drawn-frame points (0 at the retained
    crop's left/top edge, item 305), but the
    streamer's hover / click / scroll
    handlers added the guest window origin
    verbatim (g.x + ev.x): for a window
    clipped by the guest screen's left/top
    edge the crop starts at guest (0, 0), so
    every pointer event landed the clipped
    amount too far left/up -- off-screen,
    clamped to the screen edge, in another
    app -- and the red close-button area
    check read drawn points as
    window-relative. The absolute guest
    point is now the crop's guest origin
    plus the drawn point and the
    close-button check uses the
    window-relative point (shared
    `lsm/compositor.hpp`
    drawn_frame_guest_point /
    drawn_frame_window_point; unclipped
    windows identical). Fullscreen had the
    same mismatch inside map_point: it
    mapped the fitted view onto the full
    bounds while the drawn surface is the
    screen-clipped crop, stretching
    coordinates over the clipped strip and
    feeding hit_caption bounds points where
    it expects drawn-frame points; the
    mapped source extent is now the drawn
    crop in points (drawn_source_extent:
    surface / density capped at the bounds,
    no surface keeps the bounds), so
    fullscreen reports drawn-frame points
    like every other state. Audited and
    left as a feature gap (item 305):
    host-maximize aspect resize (sync
    placement suppression + fitted drawing
    in the maximized client first); item
    304's no-Move/Resize while maximized
    stands. Success behaviour and bytes are
    otherwise unchanged. Both-OS
    `lsm_app_install_status_tests` extended
    (unclipped / clipped / one-axis points,
    crop extent combinations).
    Real-hardware readback 🔬.
307. ✅ Punctuation, F1-F12, numpad,
    Home/End/PgUp/PgDn, Caps Lock, Insert
    and the right Windows key reach the
    guest, on Windows. Each OS carried its
    own copy of the VK -> mac keycode table
    (vk_to_mac_keycode) and the Windows copy
    had fallen behind the Linux one: it
    mapped only letters, digits,
    Return/Tab/Space/Backspace/Escape, the
    left modifiers, arrows and Delete, so
    every VK_OEM_* punctuation key
    (- = [ ] ; ' ` \ , . /), F1-F12, the
    numpad, Home/End/PgUp/PgDn, Caps Lock,
    Insert and VK_RWIN produced mac_keycode
    0xFF, which the guest agent drops
    silently -- typing a hyphen or a period
    in a macOS app did nothing on Windows,
    while the same keys worked from Linux.
    The table now lives once in the shared
    `lsm/compositor.hpp` (the Linux
    punctuation / numpad / navigation /
    F-key / caps / insert entries verbatim,
    plus VK_RSHIFT / VK_RCONTROL / VK_RMENU
    / VK_RWIN at their right-side mac
    keycodes -- the Linux X11/Wayland paths
    already produced the first two and they
    likewise mapped to 0xFF); both OS
    copies are deleted. Keys that already
    mapped keep their exact mac keycode,
    and an unmapped VK still yields 0xFF.
    Audited and left as-is: Windows
    WM_KEYDOWN reports the generic
    VK_SHIFT / VK_CONTROL / VK_MENU for
    both sides, so right Shift/Ctrl/Alt
    still arrive as the left mac keycodes
    there (as before); JIS-specific Windows
    VKs (hankaku/zenkaku, henkan/muhenkan,
    yen/ro positions) are not mapped yet --
    the Linux private-VK eisu/kana/yen/ro
    entries are kept, and the Windows JIS
    VK values need hardware confirmation
    before mapping them. Success behaviour
    and bytes are otherwise unchanged.
    Both-OS `lsm_app_install_status_tests`
    extended (already-mapped keys pinned,
    punctuation / navigation / numpad /
    F-key / right-modifier / private-VK /
    unmapped combinations).
    Real-hardware readback 🔬.
308. ✅ A maximized host window stays
    maximized across descriptor syncs and
    UI-scale rescales, on Windows. Item 304
    stopped a maximized window sending its
    work-area geometry to the guest, but the
    sync still placed the host window
    itself: every heartbeat compared the
    maximized work-area rectangle with the
    tracked guest bounds, found them
    different, and SetWindowPos'd the
    window back to the guest bounds, so
    maximizing a framed bridge window was
    undone within one sync (~100 ms); a
    rescale did the same. Linux keeps the
    host client size while maximized/
    fullscreen (host_sized: resetting it on
    every descriptor update shrank the
    window back below the monitor). Sync
    and rescale placement are now
    suppressed while maximized, like the
    in-move and fullscreen cases (shared
    `lsm/compositor.hpp`
    window_sync_placement_due); tracked
    bounds and drawing still update, layout
    still redraws at a new scale, and
    restoring returns to the pre-maximize
    rectangle, which the next sync
    reconciles with the tracked bounds.
    Minimized placement is unchanged on
    purpose: placing an iconic window
    updates its restored rectangle, where
    a guest move made while minimized
    should land. Audited and left as the
    feature gap items 304-306 named:
    host-maximize resizing the guest to
    the host aspect as Linux does
    (apply_host_fs_state) still needs
    fitted/centred drawing in the
    maximized client and a Maximize path
    for streamer windows; this item is its
    sync-placement prerequisite. Success
    behaviour and bytes are otherwise
    unchanged. Both-OS
    `lsm_app_install_status_tests` extended
    (placement-due state combinations).
    Real-hardware readback 🔬.
309. ✅ A maximized host window draws
    the frame aspect-fitted and centred
    in the work-area client, on Windows.
    Item 308 held the maximized placement
    across syncs, but the frame still
    drew at the tracked bounds x UI scale
    in the top-left of the larger client
    and the rest stayed empty; pointer
    input outside that rectangle was
    dropped (press/scroll) or clamped to
    its edge (hover), so most of a
    maximized bridge window was dead
    space. Linux host-scales a maximized/
    fullscreen window (host_fit_scale /
    host_offset_*): the guest frame is
    aspect-fitted and centred in the host
    client and input uses the same fit.
    Windows now fits the same way while
    maximized (shared `lsm/compositor.hpp`
    host_maximized_fit_rect /
    maximized_fit_drawing), over the
    black letterbox fullscreen already
    used, and map_point maps onto the
    drawn crop extent (item 306) in that
    state too instead of view / UI scale,
    which would have inflated guest
    points by the fit factor; hover/
    click/scroll and the caption hit-test
    therefore read drawn-frame points at
    the fitted scale, and the resize band
    is not offered while maximized.
    Restoring returns to the tracked-
    bounds drawing exactly. Audited and
    already correct: anchor_right
    (left-edge drag) -- frame_view
    offsets the view by client_w -
    view.width and map_point subtracts
    that offset, so drawn-frame points
    and hit_caption already agree with
    the crop. Still a feature gap: the
    guest itself is not resized to the
    host aspect as Linux does
    (apply_host_fs_state needs a Maximize
    path for streamer windows and
    pre-maximize bounds bookkeeping).
    Success behaviour and bytes are
    otherwise unchanged. Both-OS
    `lsm_app_install_status_tests`
    extended (fit predicate, wide/tall/
    exact/oversized sources, degenerate
    sizes). Real-hardware readback 🔬.
310. ✅ Restoring a maximized host window
    no longer rolls the guest back to the
    pre-maximize geometry, on Windows.
    The restore reports the rectangle
    Windows remembered before maximizing,
    and item 301's echo tolerance only
    dropped it while it still matched the
    tracked bounds; but while maximized
    the tracked bounds keep updating
    (item 308 holds only placement) and a
    UI-scale rescale still advances the
    drawn scale, so a guest move/resize
    or a scale change made while
    maximized made the restore rectangle
    differ from the tracked bounds and
    the restore sent Move/Resize rolling
    the guest back (at a raised scale the
    old-pixel rectangle even read as a
    shrunken/moved guest window). Linux
    never sends the unmaximize configure
    geometry to the guest: leaving
    maximized/fullscreen only sends the
    guest-side restore
    (apply_host_fs_state mode 2) and the
    host window is reconciled with the
    tracked bounds. Windows now suppresses
    the first Move and the first Size
    after leaving maximized (shared
    `lsm/compositor.hpp`
    WindowRestoreEchoGate, which also
    covers the maximized work-area
    Move/Size item 304 suppressed); the
    next descriptor sync places the host
    window at the current tracked bounds
    x current scale, and sync/rescale
    expire a leftover echo when a restore
    reported only one of Move/Size, so a
    later genuine drag is not eaten.
    Still a feature gap: the guest itself
    is not resized to the host aspect as
    Linux does (items 304/308/309).
    Success behaviour and bytes are
    otherwise unchanged. Both-OS
    `lsm_app_install_status_tests`
    extended (restore-echo sequences in
    both orders, leftover expiry,
    sync-observed maximize,
    maximize/minimize/restore, the
    scale-change rollback arithmetic).
    Real-hardware readback 🔬.
311. ✅ A maximized/fullscreen host window
    resizes the guest window to the host
    aspect, on Windows. Item 309 fitted
    the frame into the maximized client,
    but the guest window kept its old
    aspect, so the fit always letterboxed;
    Linux resizes the guest itself to the
    largest rectangle of host aspect
    fitting the guest visible frame
    (apply_host_fs_state: Maximize mode 1
    with the host client size on entering
    maximized/fullscreen or a >0.5% aspect
    change, mode 2 restoring the
    pre-maximize bounds the agent saved on
    the first ensure, on leaving both).
    Windows never sent Maximize at all.
    The decision is now shared
    (`lsm/compositor.hpp`
    host_fs_guest_mode, used by the Linux
    compositor too, behaviour unchanged
    there); the Windows compositor sends
    it from the maximize/restore
    WM_MOVE/WM_SIZE (even though that
    Move/Size stays a suppressed echo,
    items 304/310), from the fullscreen
    toggle (monitor aspect in, maximized
    aspect or guest restore out), and
    re-applies it on descriptor sync like
    Linux re-applies on the configure, so
    a missed message or an aspect change
    with no WM_SIZE still lands; the
    heartbeat dedupes. Minimized keeps
    the applied state, so un-minimizing
    back to maximized does not restore
    the guest first; menu windows never
    send it. Bridge windows forward the
    action to the guest agent, which
    already implements both modes;
    streamer windows still swallowed
    Maximize in the streamer (closed by
    item 312); the Windows JIS VK
    real-device check (item 307) remains. Success
    behaviour and bytes are otherwise
    unchanged. Both-OS
    `lsm_app_install_status_tests`
    extended (ensure/dedupe/aspect-change/
    degenerate-size/restore-once/
    re-maximize sequences).
    Real-hardware readback 🔬.
312. ✅ Streamer windows resize the guest
    to the host aspect on maximize/
    fullscreen, closing item 311's gap.
    The streamer swallowed Maximize, so
    a fullscreen (green button) or
    maximized streamer window letterboxed
    at the guest's old aspect while bridge
    windows resized through the guest
    agent. It now drags the guest window
    over QMP -- bottom-right corner to
    the target corner, then title bar by
    the origin delta, like its edge resize
    drag -- to the same largest
    host-aspect rectangle in the guest
    visible frame the agent computes
    (shared `lsm/compositor.hpp`
    host_aspect_guest_rect /
    guest_rect_drag_plan; the streamer
    knows the screen and menu-bar height
    but not the Dock, so a Dock-clamped
    drag stops at the visible frame as a
    user edge drag would). Mode 1 saves
    the pre-maximize bounds on the first
    ensure only, mode 2 drags back to
    them and forgets them, a window
    already at the target (2 pt, agent
    parity) saves nothing, and gone
    windows drop their saved bounds. A
    completely covered window is raised
    first and the drag skipped if it
    cannot be (it would grab the covering
    window); a held guest button, an edge
    drag in progress, or a target corner
    unreachable by drag skips with a
    named `window-stream.log` line
    instead of hijacking the pointer.
    The streamer's mu_ is now recursive:
    descriptor sync runs under it and
    item 311's sync re-apply calls back
    into on_window_action on that thread,
    which locked mu_ again in lookup -- a
    latent deadlock for streamer windows
    when sync detected the aspect change
    first. Success behaviour and bytes
    are otherwise unchanged. Both-OS
    `lsm_app_install_status_tests`
    extended (aspect rectangle
    wide/tall/menu/degenerate, at-target
    tolerance, corner+title / move-only /
    corner-only / restore plans, blocked
    targets, skip warnings).
    Real-hardware readback 🔬.
313. ✅ Mouse side buttons (back/forward)
    reach the guest as themselves. The
    protocol already defined them (button
    3 = x1, 4 = x2), but no host path
    produced them: the Windows compositor
    handled no WM_XBUTTON* message, so
    they fell to DefWindowProc, and the
    streamer dropped every button above
    2; Linux Wayland mapped an unlisted
    evdev code (BTN_SIDE 0x113 /
    BTN_EXTRA 0x114) to button 0, so
    pressing back acted as a left click
    in the guest; X11 forwarded buttons
    8/9 raw with the click count read as
    middle, which the streamer dropped
    and the guest agent read as a
    centre-button click. The host-code ->
    protocol-button table now lives once
    in the shared `lsm/compositor.hpp`
    (mouse_button_from_evdev_code /
    _x11_button / _windows_xbutton, -1 =
    not a guest button: dropped instead
    of guessed as left/middle; X11 wheel
    buttons 4-7 stay scroll, item 302);
    Windows reports WM_XBUTTONDOWN/UP/
    DBLCLK (capture held across side
    buttons, TRUE returned as the message
    asks), and the streamer queues QMP
    side/extra (qmp_mouse_button_name),
    held-button and blanket release
    included, with a vanished-window side
    press named like a click (items
    297/299). Buttons 0-2 keep their
    exact values on every path. Still a
    feature gap: bridge windows forward
    3/4 to the guest agent, which posts
    every button above 1 as other/centre
    until the next agent release teaches
    it button numbers 3/4; the Windows
    JIS VK real-device check (item 307)
    also remains. Success behaviour and
    bytes are otherwise unchanged.
    Both-OS `lsm_app_install_status_tests`
    extended (already-mapped buttons
    pinned, side buttons per host path,
    unlisted/wheel codes dropped, QMP
    names). Real-hardware readback 🔬.
314. ✅ A Windows WebDAV Range past the
    end of the file answers 416, not a
    wrapped Content-Length. GET/HEAD
    computed the body length as
    to - from + 1 in uint64_t with from
    taken verbatim from the header, so
    a range starting past EOF (or
    ending before it starts) answered
    200 with a near-2^64
    Content-Length: a HEAD client
    waited for a body that could never
    arrive and the keep-alive
    connection desynced, and a GET
    broke the connection after the
    headers. Non-numeric bounds also
    read as 0 through strtoull, so
    "bytes=abc-def" answered a 206 for
    byte 0. Linux ignores Range
    entirely (a plain 200), which HTTP
    allows; Windows advertises
    Accept-Ranges, so the decision now
    lives in shared
    `lsm/webdav_range_answers.hpp`: a
    valid range is served 206 clamped
    to the file (suffix ranges
    included, overflow saturating), a
    valid range with no overlap --
    past EOF, a zero suffix, any range
    of an empty file -- is 416 with
    Content-Range: bytes */size, and
    anything else (unknown unit,
    non-numeric or reversed bounds,
    multi-range) is ignored like on
    Linux. A file_size failure in the
    same branch is now 403 instead of
    its wrapped error value becoming
    the length. Valid ranges keep
    their exact previous status and
    bytes. Both-OS
    `lsm_webdav_mutation_answers_tests`
    extended (ignored / clamped /
    suffix / overflow / unsatisfiable
    combinations). Real-hardware
    readback 🔬.
315. ✅ A guest-minimized bridge window
    keeps its taskbar icon and restores
    from it. Cmd+M / Dock minimize makes
    the agent re-announce the window
    visible=0 (style 0x7) so the host
    keeps the icon, and Linux minimizes
    the host window and sends Restore on
    a host restore (agent un-minimize);
    Windows ShowWindow(SW_HIDE)'d it on
    every descriptor sync -- icon gone,
    no Restore ever sent, the only way
    back un-minimizing inside macOS --
    and the window list reported
    minimized:false always. The decision
    now lives in shared
    `lsm/compositor.hpp`
    (GuestMinimizeState): guest-minimized
    minimizes the host window
    (SW_MINIMIZE shown,
    SW_SHOWMINNOACTIVE hidden -- created
    guest-minimized, or returning from
    Desktop mode), a taskbar restore
    (SIZE_RESTORED / SIZE_MAXIMIZED)
    sends Restore once and the heartbeat
    does not re-minimize while the guest
    re-announces visible, minimizing
    again by hand re-arms the retry, a
    host-only minimize sends nothing, a
    guest that un-minimizes itself
    leaves the host window as left, and
    transient invisible / Desktop mode
    still hide. The summary reports
    minimized (host and/or guest) like
    Linux. Success behaviour, stage,
    bytes and exit codes are otherwise
    unchanged. Both-OS
    `lsm_app_install_status_tests`
    extended (descriptor test, minimize/
    dedupe, restore once, re-arm,
    self-unminimize, created-minimized,
    Desktop round-trip, transient hide).
    Real-hardware readback 🔬.
316. ✅ Returning from Desktop to Window
    mode restores each window in the state
    the user left it. Item 315's Windows
    return path fell back to SW_SHOWNA
    whenever the sync decision was "leave
    it" and the guest window was visible,
    so a host-minimized window (iconic and
    hidden by Desktop mode) was
    un-minimized by the mode switch, while
    a guest-minimized iconic+hidden window
    got no fallback (its descriptor is
    invisible) and stayed hidden with no
    taskbar icon. Linux X11's explicit
    re-map in set_windows_visible likewise
    ignored host_minimized, bypassing the
    heartbeat's do-not-un-iconify rule, a
    guest-minimized X11 window never got
    its icon back, and a Wayland surface
    destroyed in Desktop mode was recreated
    without re-minimizing a host/guest-
    minimized window. The decision now
    lives in shared `lsm/compositor.hpp`
    (window_mode_return_action): a
    host/guest-minimized window shows
    minimized without activation (Windows
    SW_SHOWMINNOACTIVE, Linux X11 map +
    re-iconify, Wayland set_minimized on
    the recreated surface, likewise a
    window created minimized on Linux), a
    normal window shows (SW_SHOWNA / map +
    draw), a restore-pending window (user
    restored it, guest re-announce
    outstanding; Linux now tracks
    restore_pending like Windows) shows
    instead of re-minimizing, and a
    transient invisible window stays
    hidden. The MapNotify/FocusIn/activated
    configure from the programmatic
    map/recreate-to-re-minimize is
    suppressed so it neither clears
    host_minimized nor sends Restore.
    Best-effort on purpose: a Wayland
    transient invisible surface is still
    recreated as before, and a genuine user
    restore inside the short suppression
    window before the unmap/non-activated
    configure lands reads as the
    programmatic one. Success behaviour,
    stage, bytes and exit codes are
    otherwise unchanged. Both-OS
    `lsm_app_install_status_tests`
    extended (return decision: normal /
    host-minimized / guest-minimized /
    restore-pending / transient
    combinations). Real-hardware readback
    🔬.
317. ✅ Bridge-window side buttons post
    as themselves inside macOS, not as a
    centre click. Item 313 made every host
    path produce protocol buttons 3/4 and
    the streamer queue QMP side/extra, but
    bridge windows forward 3/4 to the guest
    agent, whose inject_mouse_button posted
    every button above 1 as
    kCGEventOtherMouseDown/Up with
    kCGMouseButtonCenter -- back/forward in
    a bridge window acted as a centre click
    in the guest. CGMouseButton numbers
    match the protocol for every defined
    button (0 left, 1 right, 2 centre, 3/4
    side), so the agent now posts 2/3/4
    with their own button number and drops
    an undefined button (>4) before the
    raise instead of guessing centre, like
    item 313's host tables; the decision
    lives in shared `lsm/compositor.hpp`
    (guest_cg_mouse_button, the tested copy
    of the agent's table). Buttons 0-2 keep
    their exact values and event types, and
    success behaviour and bytes are
    otherwise unchanged. Agent 0.3.36:
    LSM_AGENT_VERSION, Info.plist,
    install-in-guest-linux.sh, version.hpp
    and CMakeLists bumped together, both
    prebuilts rebuilt from the CI
    guest-agent artifact (agent ISO and
    fresh-install/repair payloads copy the
    prebuilts at job time). Both-OS
    `lsm_app_install_status_tests`
    extended (CGMouseButton values 0-4,
    undefined buttons dropped).
    Real-hardware readback 🔬.
318. ✅ Side buttons pressed over a bridge
    window's caption reach the guest.
    Item 313 taught the Windows compositor
    the client-area WM_XBUTTON* messages
    and item 317 taught the guest agent
    buttons 3/4, but the caption hit-test
    answers HTCAPTION, so back/forward on
    the title bar arrives as
    WM_NCXBUTTONDOWN/UP/DBLCLK, which no
    case handled: it fell to DefWindowProc
    while non-client right/middle were
    forwarded, so the same press reached
    the guest in the client area and
    vanished a few pixels higher. The
    non-client message decision now lives
    in shared `lsm/compositor.hpp`
    (windows_nonclient_mouse_button: right
    1, middle 2, XBUTTON1/2 through item
    313's table as 3/4, pressed/clicks per
    message, an undefined X id dropped),
    and the compositor forwards
    WM_NCXBUTTON* like the other
    non-client buttons, returning TRUE as
    the message asks. Right/middle keep
    their exact previous values, and
    success behaviour and bytes are
    otherwise unchanged. Both-OS
    `lsm_app_install_status_tests`
    extended (non-client right/middle
    pinned, caption side buttons down/up/
    double-click, undefined X id and
    non-button messages dropped).
    Real-hardware readback 🔬.
319. ✅ A non-resizable guest window is
    not moved to the maximize target at
    its old size. Detection audit: the
    streamer cannot know a window is
    non-resizable before dragging it --
    the CGWindowList report carries no
    such flag and its descriptors
    hardcode popup, and the protocol's
    resizable style bit is never
    populated truthfully (the agent
    hardcodes 0x7) -- so item 312's
    corner drag pressed the window's
    bottom-right content, changed no
    size, and the title drag then moved
    the unresized window to the target
    origin anyway, saving restore bounds
    for a resize that never happened so
    leaving maximized dragged it back.
    The corner step is now verified
    against the window list before the
    title step is queued (shared
    `lsm/compositor.hpp`
    guest_resize_drag_outcome /
    guest_title_move_plan): the title
    move is due once the size reaches
    the target (2 pt) or changes at all
    (a Dock/minimum-clamped resize still
    counts, and the move centres the
    actual size in the target
    rectangle), restore bounds are
    saved/forgotten only on a verified
    resize, and an unchanged size after
    the 1200 ms verify wait skips the
    title move with a named
    `window-stream.log` line, leaving
    the window where it was (the fitted
    letterbox stays). A restore whose
    target size already equals the
    current size (bounds saved by an
    older build for a window that only
    moved) is due at once, so it still
    moves back; input held at title-move
    time skips it with item 312's
    warning. Bridge windows can ask the
    guest directly, so agent 0.3.37
    checks whether kAXSize is settable
    before setting geometry
    (guest_ax_size_set_allows is the
    tested copy): a known non-settable
    size that would have to change
    refuses the whole set -- no position
    move to the maximize origin, no
    resize corner-drag fallback pressing
    the content, no Option-zoom fallback
    -- while an unknown answer or an
    equal target size keeps the previous
    behaviour, and restore bounds for a
    non-resizable window are forgotten
    instead of retried. Agent 0.3.37:
    LSM_AGENT_VERSION, Info.plist,
    install-in-guest-linux.sh,
    version.hpp and CMakeLists bumped
    together, both prebuilts rebuilt
    from the CI guest-agent artifact
    (agent ISO and fresh-install/repair
    payloads copy the prebuilts at job
    time). Success behaviour and bytes
    are otherwise unchanged. Both-OS
    `lsm_app_install_status_tests`
    extended (outcome wait/due/skip,
    clamped centring, legacy restore,
    warnings, AX-settable decision).
    Real-hardware readback 🔬.
320. ✅ Japanese IME keys reach the guest
    as themselves, on Windows (item 307
    residual). The guest-IME private VKs
    were 0xF0-0xF3, but those are real
    Windows VKs on a Japanese layout
    (VK_DBE_* / VK_OEM_*): 0xF2 is the
    hiragana/katakana key and 0xF3 is
    hankaku/zenkaku, so those keys typed
    yen / ro in the guest, while henkan
    (VK_CONVERT 0x1C), muhenkan
    (VK_NONCONVERT 0x1D) and ro
    (VK_OEM_102, scancode 0x73) were
    dropped as mac_keycode 0xFF and yen
    (VK_OEM_5, scancode 0x7D) read as
    backslash. The private VKs
    (eisu/kana/yen/ro, shared
    `lsm/compositor.hpp` constants) moved
    above the byte range -- the Linux
    keysym/evdev producers use them, and
    evdev zenkaku/hankaku now joins
    muhenkan on eisu like the X11 keysym
    path -- the real JIS VKs map like
    Linux (henkan / kanji / kana /
    hiragana-katakana -> kana, muhenkan /
    hankaku-zenkaku / eisu position ->
    eisu, VK_IME_ON/OFF likewise), and
    yen / ro are told from the US
    backslash / ISO less keys sharing
    their VK by scancode
    (windows_key_vk), so those keys keep
    their old behaviour. Streamer windows
    send the QEMU qcodes henkan /
    muhenkan / katakanahiragana / yen /
    ro (eisu position as caps_lock; QEMU
    has no hankaku/zenkaku qcode, so that
    key stays dropped on the streamer
    path, bridge windows map it to eisu).
    Audited and left as-is: VK_ACCEPT /
    VK_MODECHANGE and VK_DBE_* beyond the
    physical keys above stay unmapped.
    Success behaviour and bytes are
    otherwise unchanged. Both-OS
    `lsm_app_install_status_tests` and
    Linux tests extended (JIS VK table,
    private-VK range, scancode split,
    shared-key preservation).
    Real-hardware readback 🔬 (G83 was
    reachable for a connectivity check
    only; no key press was read back).
Each item lands as its own PR with CI green before merge; this file
and `docs/WINDOWS.md` are updated in the same PR. Items are not
claimed verified on real hardware until they are.
