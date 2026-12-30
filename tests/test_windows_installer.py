"""Static contract tests for the WSM Windows installer.

These run anywhere (Linux CI included) and pin the pieces the Windows
CI job then exercises for real: silent install/uninstall, payload
layout, and the first-run setup check-only report. They do not prove
the installer works on Windows; the windows-latest CI job does that.
"""

import pathlib
import re
import unittest

ROOT = pathlib.Path(__file__).resolve().parent.parent


def read(rel):
    return (ROOT / rel).read_text(encoding="utf-8-sig")


class WindowsInstallerContract(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.iss = read("packaging/windows/wsm.iss")
        cls.setup = read("scripts/wsm-first-run-setup.ps1")
        cls.build = read("scripts/build-wsm-installer.ps1")
        cls.docs = read("docs/WINDOWS.md")
        cls.parity = read("docs/WINDOWS-PARITY.md")
        cls.agent_iso = read("scripts/agent-iso.ps1")
        cls.provision_guest = read("scripts/provision-guest.ps1")
        cls.cli = read("src/lsm-runtime/src/lsm_cli.cpp")
        cls.daemon = read("src/lsm-runtime/src/lsmd.cpp")
        cls.ci = read(".github/workflows/ci.yml")

    def test_installer_identity_and_silent_support(self):
        self.assertIn("AppName={#AppName}", self.iss)
        self.assertIn('OutputBaseFilename=WSM-Setup-{#AppVersion}-x64', self.iss)
        self.assertIn("PrivilegesRequired=admin", self.iss)
        self.assertIn("DefaultDirName={autopf}\\WSM", self.iss)
        # Documented silent install/uninstall switches.
        self.assertIn("/VERYSILENT", self.iss)
        self.assertIn("unins000.exe /VERYSILENT", self.iss)
        self.assertIn("/WSMROOT=", self.iss)

    def test_tasks_cover_environment_setup(self):
        for task in ("setupdeps", "setupwsl", "setupruntime",
                     "addtopath", "desktopicon"):
            self.assertIn('Name: "%s"' % task, self.iss)
        # Task selection reaches the setup script as skip switches.
        for switch in ("-SkipDependencies", "-SkipWsl", "-SkipRuntime"):
            self.assertIn(switch, self.iss)
            self.assertIn(switch, self.setup)

    def test_shortcuts_use_wsm_name_and_standard_icon(self):
        self.assertIn('Name: "{group}\\WSM"', self.iss)
        self.assertIn('Name: "{autodesktop}\\WSM"', self.iss)
        self.assertIn("assets\\brand\\lsm.ico", self.iss)
        self.assertIn("LsmManager.exe", self.iss)

    def test_desktop_shortcut_created_at_initial_install(self):
        # Parity item 226: the desktopicon task was unchecked by
        # default and first-run setup created no shortcut, so a
        # fresh install left the Manager unfindable. The task now
        # defaults on, unchecking it reaches setup as
        # -SkipDesktopShortcut, and setup itself creates the
        # user-Desktop WSM.lnk (foreign files never overwritten).
        self.assertIn(
            'Name: "desktopicon"; Description: "{cm:DesktopIconTask}"\n',
            self.iss)
        self.assertNotIn(
            'Name: "desktopicon"; Description: "{cm:DesktopIconTask}"; '
            'Flags: unchecked', self.iss)
        self.assertIn("-SkipDesktopShortcut", self.iss)
        self.assertIn("-SkipDesktopShortcut", self.setup)
        for needle in ("desktop-shortcut", "CommonDesktopDirectory",
                       "WScript.Shell", "WSM ($n).lnk",
                       "build\\windows\\bin\\Release\\$name",
                       'Find-InstallExe "LsmManager.exe"'):
            self.assertIn(needle, self.setup)
        self.assertIn("desktop shortcut created by setup OK", self.ci)
        self.assertIn("226. \u2705 Desktop shortcut at", self.parity)
        self.assertIn("parity item 226", self.docs)
        self.assertNotIn("plus an optional Desktop", self.docs)

    def test_payload_keeps_windowmode_guest_assets(self):
        # WindowMode (rootless) is the LSM implementation standard; the
        # installer must not drop the guest agent / UI / scripts.
        for needle in ("ui\\index.html", "agent-iso.sh",
                       "lsm-guest-agent", "lsm-guest-agent-legacy",
                       "wsm-first-run-setup.ps1",
                       "build-wsm-runtime.ps1", "payload-manifest"):
            self.assertIn(needle, self.build)
        for exe in ("lsm.exe", "lsmd.exe", "LsmManager.exe", "lsmlaunch.exe"):
            self.assertIn(exe, self.build)

    def test_payload_ships_guest_helper_scripts(self):
        # Parity item 26 audit: the three scripts/lsm-*.sh helpers run
        # inside the macOS guest only (PlistBuddy/codesign/Homebrew
        # prefix), so they stay sh with no host ps1 equivalent; the
        # installer ships them under share\lsm\guest (with staging
        # anchors) so Windows users have the copy Linux repo users get.
        for name in ("lsm-electron-launch.sh", "lsm-homebrew-arm64.sh",
                     "lsm-vscode-cli-jitless.sh"):
            self.assertIn(name, self.build)
            self.assertIn("share\\lsm\\guest\\" + name, self.build)
            guest_only = read("scripts/" + name)
            self.assertTrue(
                "/usr/libexec/PlistBuddy" in guest_only
                or "/opt/homebrew" in guest_only
                or "/usr/bin/codesign" in guest_only, name)
            # CI syntax-checks all three on the Linux job.
            self.assertIn("sh -n scripts/" + name, self.ci)
        self.assertIn("(audited, item 26)", self.parity)
        self.assertIn("lsm-homebrew-arm64.sh", self.docs)

    def test_setup_covers_environment_construction(self):
        for needle in ("WebView2", "vc_redist.x64.exe", "OpenSSH.Client",
                       "HypervisorPlatform", "wsl.exe --install",
                       "build-wsm-runtime.ps1", "reims-graphics-pci",
                       "steelbrain/reims-vgpu", "RunOnce",
                       "setup-status.json", "-CheckOnly", "root.txt"):
            self.assertIn(needle, self.setup)
        # Existing user state is never silently overwritten.
        self.assertIn("-ForceRoot", self.setup)
        self.assertIn("kept as-is", self.setup)

    def test_setup_scripts_are_powershell51_safe(self):
        # Windows PowerShell 5.1 misreads BOM-less UTF-8; keep ASCII.
        for rel in ("scripts/wsm-first-run-setup.ps1",
                    "scripts/build-wsm-installer.ps1",
                    "scripts/agent-iso.ps1"):
            data = (ROOT / rel).read_bytes()
            self.assertTrue(all(b < 128 for b in data), rel)

    def test_ci_builds_and_silently_verifies_installer(self):
        self.assertIn("build-wsm-installer.ps1", self.ci)
        self.assertIn("/VERYSILENT", self.ci)
        self.assertIn("wsm-first-run-setup.ps1", self.ci)
        self.assertIn("-CheckOnly", self.ci)
        self.assertIn("unins000.exe", self.ci)
        self.assertIn("wsm-windows-installer", self.ci)

    def test_docs_state_windowmode_standard_and_limits(self):
        self.assertIn("WindowMode", self.docs)
        self.assertIn("LSM implementation standard", self.docs)
        self.assertIn("WSM-Setup-", self.docs)
        self.assertIn("not yet verified", self.docs)

    def test_installer_audit_c_silent_examples_keep_setup_tasks(self):
        # Parity item 238 (installer audit C 1/3): the documented
        # silent example used /TASKS="desktopicon,addtopath", which
        # replaces the whole default task selection and silently
        # deselected setupdeps/setupruntime. Examples now use the
        # defaults plus /MERGETASKS adjustments.
        self.assertNotIn('/TASKS="', self.iss)
        self.assertNotIn('/TASKS="', self.docs)
        self.assertIn('/MERGETASKS="!desktopicon"', self.iss)
        self.assertIn('/MERGETASKS="!setupruntime"', self.docs)
        self.assertIn("238. \u2705 Installer audit C", self.parity)
        self.assertIn("parity item 238", self.docs)

    def test_installer_audit_c_original_user_state(self):
        # Elevation with a different administrator account must not
        # put per-user state (root pin, RunOnce resume, runtime) in
        # that administrator's profile: setup runs via
        # ExecAsOriginalUser (self-elevating only the steps that
        # need it, stated in the script), the Manager launches
        # runasoriginaluser, and uninstall removes pin + RunOnce
        # from every user profile (ProfileList; Inno has no
        # run-as-original-user in uninstall) instead of only via
        # {localappdata}/HKCU of the elevating account.
        self.assertIn("ExecAsOriginalUser(", self.iss)
        self.assertIn("runasoriginaluser", self.iss)
        self.assertIn("self-elevates", self.iss)
        self.assertIn("WSMFirstRunSetup", self.iss)
        self.assertIn("RemovePerUserSetupState", self.iss)
        self.assertIn("ProfileList", self.iss)
        self.assertIn("NTUSER.DAT", self.iss)
        self.assertIn("WSMUninstallHive", self.iss)
        self.assertIn("AppData\\Local\\LSM\\root.txt", self.iss)

    def test_installer_audit_c_setup_exit_and_restart(self):
        # Setup is no longer a fire-and-forget [Run] entry: [Code]
        # Exec captures the exit code, failure/manual-action is
        # shown explicitly, and reboot-required (exit 2) becomes
        # the installer's NeedsRestart.
        self.assertNotIn("{code:GetSetupParams}", self.iss)
        self.assertIn("procedure RunFirstRunSetup;", self.iss)
        self.assertIn("ewWaitUntilTerminated", self.iss)
        self.assertIn("First-run setup exit code: ", self.iss)
        self.assertIn("function NeedsRestart(): Boolean;", self.iss)
        self.assertIn("SetupNeedsRestart := True;", self.iss)
        self.assertIn("WSM environment setup failed (setup exit code ",
                      self.iss)
        self.assertNotIn("exit code never fails the install", self.iss)
        self.assertNotIn("never fails the install", self.docs)
        self.assertIn("/RESTARTEXITCODE=3010", self.docs)

    def test_installer_audit_c_wsmroot_validation(self):
        # /WSMROOT: relative/drive-relative/root-relative refused,
        # repeated parameter keeps only the last, trailing
        # backslash/quote handled by normalization + quoting, and
        # the install folder or below refused before copying.
        self.assertIn("function PrepareToInstall(var NeedsRestart: Boolean)",
                      self.iss)
        self.assertIn("function IsAbsoluteWindowsPath", self.iss)
        self.assertIn("function NormalizeWindowsPath", self.iss)
        self.assertIn("function QuoteParamValue", self.iss)
        self.assertIn("only the last occurrence is used", self.iss)
        self.assertIn("is not an absolute", self.iss)
        self.assertIn("inside it", self.iss)
        self.assertIn("WizardDirValue", self.iss)

    def test_installer_audit_c_path_semicolon_skip(self):
        # A ';' in the install path can never be one PATH entry:
        # skip with a warning (and skip removal likewise) instead
        # of corrupting the system PATH.
        self.assertIn("Pos(';', BinDir) > 0", self.iss)
        self.assertIn("Skipping system PATH entry", self.iss)
        self.assertIn("Pos(';', BinDir) = 0", self.iss)

    def test_build_installer_audit_c_stage_guard(self):
        # Recursive staging deletion is guarded: marker manifest,
        # repo/BuildDir/OutputDir overlap refusal, reparse point.
        self.assertIn("function Assert-StageDirSafe", self.build)
        self.assertIn("function Test-PathAtOrUnder", self.build)
        self.assertIn("payload manifest \\(SHA-256\\)", self.build)
        self.assertIn("refusing to recursively delete StageDir",
                      self.build)
        self.assertIn("overlaps OutputDir", self.build)
        self.assertIn("overlaps BuildDir", self.build)
        self.assertIn("ReparsePoint", self.build)
        # Marker placeholder is written before payload copies and
        # the manifest never lists itself.
        self.assertIn("Marker first", self.build)
        self.assertIn("manifest never lists itself", self.build)

    def test_build_installer_audit_c_exe_verification(self):
        # Bundled exes: x64 PE32+, no debug CRT import, version
        # signals checked (VERSIONINFO, lsm --version, lsmd
        # embedded string).
        self.assertIn("function Assert-BundledExecutable", self.build)
        self.assertIn("function Get-PeInfo", self.build)
        self.assertIn("0x8664", self.build)
        self.assertIn("ucrtbased.dll", self.build)
        self.assertIn("debug C runtime", self.build)
        self.assertIn("--version", self.build)
        self.assertIn("does not contain the version string", self.build)
        self.assertIn("no version resource/signal", self.build)

    def test_build_installer_audit_c_iscc_and_staging(self):
        # Inno Setup 5 excluded, explicit -IsccPath missing is an
        # error (no silent fallback), version 6 asserted,
        # whitespace ShortPath quoted, configured-but-absent hao
        # tarball errors, copy debris excluded + backstop scan.
        self.assertNotIn("Inno Setup 5\\ISCC.exe", self.build)
        self.assertNotIn("Inno Setup 5_is1", self.build)
        self.assertIn("function Assert-IsccVersion6", self.build)
        self.assertIn("refusing to fall back to another ISCC.exe",
                      self.build)
        self.assertIn("Inno Setup 6 is required", self.build)
        self.assertIn('if ($signToolForInno -match "\\s")', self.build)
        self.assertIn("WSM_HAO_TOOLCHAIN_TARBALL is set to", self.build)
        self.assertIn("but that file does not exist", self.build)
        for needle in ("__pycache__", ".DS_Store", '".pyc", ".pyo"',
                       "developer-machine debris"):
            self.assertIn(needle, self.build)


    def test_windows_fresh_install_guidance(self):
        # Parity item 40: fresh installs configure auto-login and
        # record the guest SSH route on Windows too (item 13), and
        # first-boot repair exists (item 7), so the Windows guidance
        # strings must not keep claiming fresh-install automation is
        # unported or send fresh-install users to manual env setup.
        session = read("src/lsm-runtime/src/guest_session_policy_linux.cpp")
        sync = read("src/lsm-runtime/src/guest_app_sync_linux.cpp")
        for src in (session, sync):
            self.assertNotIn("not ported to Windows yet", src)
        self.assertIn("Fresh installs configure auto-login automatically",
                      session)
        self.assertIn("guest-agent offline-repair", sync)
        self.assertIn("Fresh installs configure auto-login automatically",
                      self.cli)
        self.assertIn("installs set this up automatically", self.cli)
        self.assertIn("40. \u2705 Windows fresh-install guidance",
                      self.parity)
        self.assertIn("parity item 40", self.docs)
        self.assertNotIn("no fresh-install claim", self.docs)

    def test_windows_webdav_port_resolution(self):
        # Parity item 41: Linux resolves the WebDAV share port from
        # LSM_WEBDAV_PORT (WSM_ alias); the Windows daemon hardcoded
        # 17422, so an isolated instance could not move the share.
        paths = read("src/lsm-core/include/lsm/paths.hpp")
        self.assertIn(
            'resolve_env_port_windows("WSM_WEBDAV_PORT", '
            '"LSM_WEBDAV_PORT", 17422)', paths)
        self.assertIn("WebDavServer share(lsm::core::resolve_webdav_port()",
                      self.daemon)
        self.assertNotIn("WebDavServer share(17422", self.daemon)
        for needle in ('$env:WSM_WEBDAV_PORT = "17522"',
                       "http://127.0.0.1:17522/",
                       "WebDAV WSM_WEBDAV_PORT OK",
                       "Env:WSM_WEBDAV_PORT"):
            self.assertIn(needle, self.ci)
        # Linux's WSM_* port alias was dead (both names LSM_*).
        self.assertIn('std::string("WSM") + (name + 3)', paths)
        self.assertIn("41. \u2705 Windows WebDAV share port", self.parity)
        self.assertIn("parity item 41", self.docs)

    def test_windows_qmp_target_follows_selected_vm(self):
        # Parity item 42: Linux resolves the default QMP target from
        # the VM name and accepts LSM_QMP_SOCKET/WSM_QMP_SOCKET, but
        # the Windows client hardcoded lsm-default and read only the
        # LSM_ spelling, so selecting another VM left the CLI qmp
        # commands, WindowMode input/capture and USB attach driving
        # lsm-default.
        qmp = read("src/lsm-core/src/qmp_unix.cpp")
        self.assertIn('GetEnvironmentVariableA("WSM_QMP_SOCKET"', qmp)
        self.assertIn('GetEnvironmentVariableA("LSM_QMP_SOCKET"', qmp)
        self.assertIn("resolve_vm_dir(resolve_lsm_root())", qmp)
        self.assertNotIn("vms\\\\lsm-default\\\\qmp.sock", qmp)
        streamer = read("src/lsm-runtime/src/window_streamer.cpp")
        self.assertNotIn("vms\\\\lsm-default", streamer)
        # Item 52 pins the served VM in the streamer instead of
        # re-resolving the selection per call.
        self.assertIn("served_vm_or_default(vm)", streamer)
        # USB QMP/pid follow the daemon's current VM; the setup
        # wizard endpoints drive the provisioner's VM explicitly.
        self.assertNotIn("vms\\\\lsm-default\\\\qmp.sock", self.daemon)
        self.assertNotIn("vms\\\\lsm-default\\\\qemu.pid", self.daemon)
        self.assertIn('provisioner.vm_dir() + "\\\\qmp.sock"', self.daemon)
        self.assertIn("42. \u2705 Windows QMP target", self.parity)
        self.assertIn("parity item 42", self.docs)

    def test_windows_diagnostics_follow_served_vm(self):
        # Parity item 43: diagnostics read a hardcoded wsm-default
        # folder (never created, so vm.toml/runtime log were always
        # "(missing)") and lsm-default daemon logs; /api/vm/status
        # read lsm-default's vm.toml for vcpus/ram. Both now follow
        # the served VM via shared diagnostic_vm_paths helpers.
        self.assertNotIn('"wsm-default"', self.daemon)
        self.assertNotIn("lsm-default-qemu.log", self.daemon)
        self.assertNotIn("lsm-default-serial.log", self.daemon)
        self.assertIn("export_diagnostics(lsm_root, current_vm, out)",
                      self.daemon)
        # Item 94: /api/vm/status sizes the named VM
        # (the served VM when unnamed), not always
        # the served VM.
        self.assertIn("runtime_size(name)", self.daemon)
        self.assertIn("WSM diagnostic report", self.daemon)
        header = read("src/lsm-runtime/include/lsm/diagnostic_output.hpp")
        self.assertIn("diagnostic_vm_paths", header)
        self.assertIn("WSM-diagnostics-", header)
        self.assertIn("43. \u2705 Windows diagnostics", self.parity)
        self.assertIn("parity item 43", self.docs)

    def test_windows_legacy_endpoints_follow_served_vm(self):
        # Parity item 44: legacy provision status vm_exists checked
        # only lsm-default/vm.toml (Linux: any VM with a disk),
        # /api/system/storage and /api/setup/telemetry read
        # lsm-default's disk, /api/template/save copied lsm-default,
        # and /api/provision/delete force-killed every QEMU process
        # and deleted hardcoded lsm-default. The first four now
        # follow the served VM / any-VM rule; delete is retired
        # (410, like provision/start) in favour of /api/vm/delete.
        self.assertNotIn(r"vms\\lsm-default\\disk.qcow2", self.daemon)
        self.assertNotIn(r"vms\\lsm-default\\vm.toml", self.daemon)
        self.assertNotIn("delete lsm-default", self.daemon)
        self.assertNotIn("Get-Process -Name qemu-system-x86_64",
                         self.daemon)
        self.assertIn("any_vm_installed", self.daemon)
        self.assertIn("Use /api/vm/delete.", self.daemon)
        header = read("src/lsm-runtime/include/lsm/diagnostic_output.hpp")
        self.assertIn("any_vm_installed", header)
        self.assertIn("44. \u2705 Windows legacy", self.parity)
        self.assertIn("parity item 44", self.docs)

    def test_windows_repair_ssh_target_follows_served_vm(self):
        # Parity item 45: POST /api/setup/repair defaulted its SSH
        # port to hardcoded 2222 although the served VM's vm.toml
        # ssh_port is the Windows source of truth (the forward
        # moves when 2222 is taken); the unused legacy
        # /api/provision/deploy-agent interpolated the raw body
        # into a PowerShell command line, defaulted user "user" at
        # fixed 2222, and pointed at a source-checkout-only payload
        # path; `lsm vm import` wrote the raw atoi of
        # WSM_SSH_PORT/LSM_SSH_PORT into the imported vm.toml.
        # Repair now resolves the named VM's vm.toml port (shared
        # setup_repair_contract.hpp), deploy-agent is retired 410
        # towards `lsm guest-agent install`, and import uses the
        # validated resolve_ssh_port like Linux.
        self.assertIn("parse_setup_repair_body", self.daemon)
        self.assertIn("resolve_setup_repair_port", self.daemon)
        self.assertIn("kDeployAgentRetiredError", self.daemon)
        self.assertNotIn("provision-guest.ps1", self.daemon)
        self.assertNotIn('-GuestUser', self.daemon)
        header = read(
            "src/lsm-runtime/include/lsm/setup_repair_contract.hpp")
        self.assertIn("parse_ssh_port_toml", header)
        self.assertIn("Use 'lsm guest-agent install'.", header)
        ssh_port = read("src/lsm-runtime/include/lsm/ssh_port.hpp")
        self.assertIn("parse_ssh_port_toml(all)", ssh_port)
        self.assertIn("o.ssh_port = lsm::core::resolve_ssh_port();",
                      self.cli)
        self.assertNotIn("resolve_ssh_port is Linux-only", self.cli)
        self.assertIn("45. \u2705 Windows repair/deploy SSH target",
                      self.parity)
        self.assertIn("parity item 45", self.docs)

    def test_windows_guest_ssh_port_follows_served_vm(self):
        # Parity item 46: guest-agent install, guest-session CLI
        # and daemon guest-session status/verify resolved SSH
        # port from env with hardcoded 2222 fallback, ignoring
        # the served VM's vm.toml ssh_port (moved forward).
        header = read(
            "src/lsm-runtime/include/lsm/setup_repair_contract.hpp")
        self.assertIn("resolve_guest_ssh_port", header)
        self.assertIn("guest_ssh_port_for_served_vm", self.cli)
        self.assertEqual(
            self.cli.count(
                "guest_ssh_port_for_served_vm(root, ssh_vm)"), 2)
        self.assertNotIn(
            'guest_session_env_port("WSM_SSH_PORT"', self.cli)
        self.assertEqual(self.daemon.count("resolve_guest_ssh_port("), 2)
        self.assertIn("46. \u2705 Windows guest SSH port",
                      self.parity)
        self.assertIn("parity item 46", self.docs)

    def test_windows_reims_registry_isolation(self):
        # Parity item 47: registry isolation treated only a
        # wsm-default/vm.toml as a legacy installation, so an
        # existing lsm-default (or user-named) VM root was switched
        # to an empty isolated registry; and `lsm runtime ...`
        # never set REIMS_CTL_CONFIG_DIR, so it used the shared
        # registry even for an isolated installation.
        header = read("src/lsm-runtime/include/lsm/reims_registry.hpp")
        self.assertIn("should_isolate_reims_registry", header)
        self.assertIn("isolated_reims_registry_dir", header)
        self.assertNotIn('"wsm-default"', header)
        self.assertIn("should_isolate_reims_registry(root)", self.cli)
        self.assertIn('REIMS_CTL_CONFIG_DIR', self.cli)
        self.assertIn("isolated_reims_registry_dir(lsm_root)",
                      self.daemon)
        self.assertIn("47. \u2705 Windows reims-ctl registry",
                      self.parity)
        self.assertIn("parity item 47", self.docs)


class WindowsNativeParityContract(unittest.TestCase):
    """Native-first policy: host sh replaced by ps1, WSL2 optional,
    guest sh stays, WindowMode endpoint present, inventory queued."""

    @classmethod
    def setUpClass(cls):
        cls.iss = read("packaging/windows/wsm.iss")
        cls.setup = read("scripts/wsm-first-run-setup.ps1")
        cls.build = read("scripts/build-wsm-installer.ps1")
        cls.docs = read("docs/WINDOWS.md")
        cls.parity = read("docs/WINDOWS-PARITY.md")
        cls.agent_iso = read("scripts/agent-iso.ps1")
        cls.cli = read("src/lsm-runtime/src/lsm_cli.cpp")
        cls.daemon = read("src/lsm-runtime/src/lsmd.cpp")
        cls.provisioner = read("src/lsm-runtime/src/provisioner.cpp")
        cls.provision_guest = read("scripts/provision-guest.ps1")
        cls.paths = read("src/lsm-core/include/lsm/paths.hpp")
        cls.ci = read(".github/workflows/ci.yml")

    def test_wsl2_is_optional_in_installer(self):
        self.assertIn('Name: "setupwsl"; Description: "{cm:SetupWslTask}"; Flags: unchecked',
                      self.iss)
        self.assertIn("off by default", self.docs)
        self.assertIn("Optional WSL2", self.setup)

    def test_agent_iso_is_windows_native(self):
        self.assertIn("IMAPI2FS.MsftFileSystemImage", self.agent_iso)
        self.assertIn("LSM_AGENT", self.agent_iso)
        # CLI prefers the native script; WSL2 is fallback only.
        self.assertLess(self.cli.index("agent-iso.ps1"),
                        self.cli.index("agent-iso.sh"))
        self.assertIn("agent-iso.ps1", self.build)
        self.assertIn("agent-iso.ps1", self.ci)
        # Guest-side scripts inside the ISO stay sh.
        self.assertIn("install-in-guest-linux.sh", self.agent_iso)
        self.assertIn("install.command", self.agent_iso)

    def test_display_mode_endpoint_and_cli(self):
        self.assertIn('"/api/settings/display-mode"', self.daemon)
        self.assertIn('"/api/desktop/open"', self.daemon)
        self.assertIn("g_desktop_mode", self.daemon)
        self.assertIn('"display-mode"', self.cli)
        self.assertIn("display-mode", self.ci)

    def test_desktop_mode_not_double_displayed(self):
        # 2026-12-26 G83: Desktop mode showed the Manager plus a
        # rootless Apple menu, with no desktop/Dock. Three causes:
        # REIMS_VGPU_WINDOW=0 meant no QEMU desktop window existed
        # to unpark; the compositor showed rootless windows created
        # after the switch; the guest was never told rootless hid.
        host = read("src/lsm-runtime/src/runtime_host.cpp")
        prov = read("src/lsm-runtime/src/provisioner.cpp")
        comp = read("src/lsm-compositor/src/compositor.cpp")
        self.assertIn("--env REIMS_VGPU_WINDOW=1", host)
        self.assertNotIn("--env REIMS_VGPU_WINDOW=0", host)
        self.assertNotIn("--env REIMS_VGPU_WINDOW=0", prov)
        self.assertIn("entry->visible && windows_visible.load()", comp)
        # Parity item 315: the sync hide is the shared
        # guest-minimize decision (Desktop mode / transient
        # hide, guest-minimized minimizes keeping the icon).
        self.assertIn("apply_guest_minimize(entry)", comp)
        self.assertIn("guest_minimize_sync_action", comp)
        # Parity item 316: Desktop -> Window return uses the
        # shared return decision on both OSes, so a minimized
        # window comes back as a taskbar icon instead of being
        # un-minimized (Windows SW_SHOWNA fallback / Linux X11
        # unconditional re-map) or staying icon-less.
        self.assertIn("window_mode_return_action", comp)
        self.assertIn("SW_SHOWMINNOACTIVE", comp)
        linux_comp = read(
            "src/lsm-compositor/src/compositor_linux.cpp")
        self.assertIn("window_mode_return_action", linux_comp)
        self.assertIn("restore_pending", linux_comp)
        self.assertIn("MsgType::SetRootlessVisible", self.daemon)
        self.assertIn("needs_restart", self.daemon)
        # Fresh Tahoe finish syncs the app library (only six seeded
        # apps showed) and the auto scan covers system apps.
        self.assertIn('log("apps-sync: "', prov)
        self.assertIn("/System/Applications/*.app", self.daemon)
        # Icon fetch is batched: one osascript per app in a single
        # remote command overflowed the Windows command line on a
        # 67-app fresh install and no icons arrived.
        sync = read("src/lsm-runtime/src/guest_app_sync_linux.cpp")
        self.assertIn("begin += 12", sync)
        self.assertIn("LSM_ICON_DIR", sync)

    def test_vm_settings_endpoints(self):
        for endpoint in ('"/api/vms"', '"/api/vm/select"', '"/api/vm/settings"'):
            self.assertIn(endpoint, self.daemon)
        self.assertIn("lsm-settings.conf", self.daemon)
        self.assertIn("selected-vm", self.daemon)
        self.assertIn("restart_required", self.daemon)
        self.assertIn("selected-vm", self.paths)
        self.assertIn("/api/vms", self.ci)
        self.assertIn("/api/vm/settings", self.ci)
        self.assertIn("/api/vm/select", self.ci)
        self.assertIn("selected-vm", self.parity)
        self.assertIn("selected-vm", self.docs)

    def test_apps_shortcut_and_linux_only_actions(self):
        self.assertIn('"/api/apps/shortcut"', self.daemon)
        self.assertIn("create_app_desktop_shortcut", self.daemon)
        self.assertIn('"/api/usb/grant-permission"', self.daemon)
        self.assertIn("permission_needed", self.daemon)
        manager = read("src/lsm-manager/app.js")
        self.assertIn("directcomposition", manager)
        self.assertIn("vm-rootless-backend", manager)
        self.assertIn("/api/apps/shortcut", self.ci)
        self.assertIn("grant-permission", self.ci)

    def test_usb_device_names_from_pnp(self):
        # Parity item 29: Windows reports the PnP friendly name /
        # manufacturer like Linux reports the sysfs strings, read
        # through SetupAPI without opening the device.
        passthrough = read("src/lsm-runtime/include/lsm/usb_passthrough.hpp")
        self.assertIn("SetupDiGetClassDevsW", passthrough)
        self.assertIn("SPDRP_FRIENDLYNAME", passthrough)
        self.assertIn("SPDRP_MFG", passthrough)
        self.assertIn("usb_choose_device_name", passthrough)
        self.assertIn("setupapi", read("src/lsm-runtime/CMakeLists.txt"))
        self.assertIn("row.name = d.name", self.daemon)
        self.assertIn("usb_selection_label", self.daemon)
        self.assertIn("usb_device_name.hpp", self.parity)

    def test_usb_wifi_kind_from_pnp(self):
        # Parity item 33: a vendor-specific Wi-Fi adapter no longer
        # reads as "other" on Windows; the PnP Net class plus the
        # driver-declared NDIS medium (read-only) is the counterpart
        # of Linux's ieee80211 sysfs child.
        passthrough = read("src/lsm-runtime/include/lsm/usb_passthrough.hpp")
        self.assertIn("SPDRP_CLASS", passthrough)
        self.assertIn("SetupDiOpenDevRegKey", passthrough)
        self.assertIn("*PhysicalMediaType", passthrough)
        self.assertIn("usb_kind_with_pnp_wifi", passthrough)
        self.assertIn("usb_pnp_is_wifi", self.parity)

    def test_usb_serial_identity_from_pnp(self):
        # Parity item 34: Windows mints the Linux serial/ECID
        # selection keys from the PnP instance id (read-only), so a
        # remembered device is one physical device, not a
        # vendor:product pair; legacy vp and Linux-written serial
        # selections still match, and an absent serial selection can
        # be forgotten even without libusb enumeration.
        passthrough = read("src/lsm-runtime/include/lsm/usb_passthrough.hpp")
        self.assertIn("SetupDiGetDeviceInstanceIdW", passthrough)
        self.assertIn("usb_choose_device_serial", passthrough)
        self.assertIn("usb_selection_key_for_serial", passthrough)
        self.assertIn("usb_selection_matches_present", self.daemon)
        self.assertIn("usb_pnp_instance_serial", self.parity)
        self.assertIn("usb-passthrough.txt", self.ci)

    def test_guest_agent_install_ssh_route(self):
        # Parity item 30: `guest-agent install` copies + registers
        # over SSH like Linux when WSM_GUEST_SSH_TARGET is set, and
        # stages the ISO otherwise; the daemon no longer claims the
        # SSH route is unported.
        self.assertIn("guest_agent_install.hpp", self.cli)
        self.assertIn("run_guest_agent_install_ssh", self.cli)
        self.assertIn('"WSM_GUEST_SSH_TARGET"', self.cli)
        self.assertIn("Guest agent installed over SSH", self.cli)
        self.assertNotIn("guest-agent install is not ported yet",
                         self.daemon)
        self.assertIn("guest_agent_install.hpp", self.parity)
        self.assertIn("guest-agent install SSH route OK", self.ci)

    def test_setup_import_and_storage_validate(self):
        for needle in ('"/api/setup/storage/validate"',
                       '"/api/setup/import/inspect"',
                       '"/api/setup/import"',
                       "vm_import_copy", "disk_import",
                       "inspect_storage_path", "agent-iso.ps1"):
            self.assertIn(needle, self.daemon)
        self.assertIn("setup_options_windows.cpp",
                      read("src/lsm-runtime/CMakeLists.txt"))
        self.assertIn("/api/setup/import", self.ci)
        self.assertIn("storage/validate", self.ci)

    def test_smbios_endpoints(self):
        for needle in ('"/api/smbios/models"', '"/api/smbios/generate"',
                       '"/api/smbios/show"', '"/api/smbios/apply"',
                       '"/api/smbios/esp-show"', '"/api/smbios/esp-apply"',
                       "smbios_apply_opencore_qcow2", "confirm=apply"):
            self.assertIn(needle, self.daemon)
        self.assertIn("/api/smbios/models", self.ci)
        self.assertIn("/api/smbios/esp-apply", self.ci)

    def test_vm_install_catalog(self):
        for needle in ('"/api/vm/install/catalog"', '"/api/vm/install"',
                       "begin_additional", "check_vm_install"):
            self.assertIn(needle, self.daemon)
        cli = read("src/lsm-runtime/src/lsm_cli.cpp")
        self.assertIn('sub == "install"', cli)
        self.assertIn("/api/vm/install/catalog", self.ci)

    def test_guest_permissions_repair(self):
        for needle in ('"/api/guest/permissions"',
                       '"/api/guest/offline-repair"',
                       "repair_first_boot", "required"):
            self.assertIn(needle, self.daemon)
        cli = read("src/lsm-runtime/src/lsm_cli.cpp")
        self.assertIn('sub == "offline-repair"', cli)
        self.assertIn("/api/guest/permissions", self.ci)

    def test_vm_export_delete_action_disk(self):
        for needle in ('"/api/vm/action"', '"/api/vm/export"',
                       '"/api/vm/export-info"', '"/api/vm/export/progress"',
                       '"/api/vm/delete"', '"/api/vm/delete-info"',
                       '"/api/vm/agent-iso"', '"/api/disk/inspect"',
                       '"/api/disk/import"', '"/api/disk/resize"',
                       "vm_export_copy", "vm_delete"):
            self.assertIn(needle, self.daemon)
        self.assertIn("/api/vm/export", self.ci)
        self.assertIn("/api/vm/delete", self.ci)

    def test_vm_import_export_daemon_contract(self):
        # Parity item 32: the daemon import/export/delete endpoints
        # answer with the Linux contract (shared header-only gate /
        # strings / defaults), and CI round-trips an exported VM
        # back through the /api/vm/import alias.
        for needle in ('"/api/vm/import/inspect"', '"/api/vm/import"',
                       '"/api/setup/import/inspect"',
                       "vm_import_export_contract.hpp", "vm_delete_gate",
                       "vm_import_display_mode", "vm_import_agent_iso",
                       "needs_stop"):
            self.assertIn(needle, self.daemon)
        self.assertNotIn("not yet wired into the Windows daemon",
                         self.docs)
        self.assertIn("vm_import_export_contract.hpp", self.parity)
        self.assertIn("vm import/export/delete daemon contract OK",
                      self.ci)
        self.assertIn("/api/vm/import/inspect", self.ci)

    def test_vm_sip_endpoints(self):
        for needle in ('"/api/vm/sip"', '"/api/vm/sip/restore"',
                       '"/api/setup/csr/restore"', "sip_status_json",
                       "queue_temporary_csr", "restore_recorded_csr"):
            self.assertIn(needle, self.daemon)
        self.assertNotIn("SIP state layer is not ported", self.daemon)
        self.assertIn("/api/vm/sip", self.ci)

    def test_display_scale_semantics(self):
        self.assertIn('"/api/settings/display-scale"', self.daemon)
        self.assertIn("display-scale", self.cli)
        self.assertNotIn("parity queue item 11", self.daemon)
        self.assertIn("/api/settings/display-scale", self.ci)

    def test_windowmode_audit_fixes(self):
        comp = (ROOT / "src/lsm-compositor/src/compositor.cpp").read_text()
        self.assertIn("WM_DPICHANGED", comp)
        self.assertIn("ImmAssociateContext", comp)
        self.assertIn("VK_PROCESSKEY", comp)

    def test_fresh_install_parity(self):
        self.assertIn('"/api/setup/begin"', self.daemon)
        self.assertIn("parse_fresh_install_settings_json", self.daemon)
        self.assertIn('"setup-progress"', self.cli)
        cmake = (ROOT / "src/lsm-runtime/CMakeLists.txt").read_text()
        self.assertGreaterEqual(cmake.count("fresh_install_linux.cpp"), 2)

    def test_cli_daemon_leftovers(self):
        # The runtime endpoint
        # spellings live in the
        # shared header (parity
        # item 114); the daemon
        # classifies through it.
        header = read(
            "src/lsm-runtime/include/lsm/"
            "runtime_command_answers.hpp")
        for needle in ('"/api/runtime/doctor"', '"/api/reims/doctor"'):
            self.assertIn(needle, header)
        self.assertIn(
            "runtime_command_endpoint(",
            self.daemon)
        self.assertIn('"/api/stream/input-test"',
                      self.daemon)
        for needle in ('"manager"', '"daemon"', '"runtime"'):
            self.assertIn(needle, self.cli)
        self.assertIn("/api/runtime/list", self.ci)

    def test_goldengate_powershell_plumbing(self):
        ps1 = (ROOT / "scripts/goldengate-install.ps1").read_text()
        self.assertIn("LSM_PROGRESS2", ps1)
        self.assertIn("exit 3", ps1)
        self.assertIn("goldengate-install.ps1", self.build)
        self.assertIn("goldengate-install.ps1", self.ci)

    def test_goldengate_daemon_install(self):
        # Parity item 35: the Windows daemon accepts Golden Gate
        # like Linux instead of refusing it (item 15 limit closed).
        self.assertNotIn("not ported to Windows yet (parity item 15)",
                         self.daemon)
        self.assertIn("start_goldengate_install", self.daemon)
        self.assertIn("WSM_GOLDENGATE_INSTALL_CMD", self.daemon)
        self.assertIn("LSM_GOLDENGATE_INSTALL_CMD", self.daemon)
        self.assertIn("finish_goldengate_first_boot", self.daemon)
        provisioner = read("src/lsm-runtime/src/provisioner.cpp")
        self.assertIn("Provisioner::finish_goldengate_first_boot",
                      provisioner)
        self.assertIn("vm install --os tahoe|goldengate", self.cli)
        self.assertIn("WSM_GOLDENGATE_INSTALL_CMD", self.ci)
        self.assertIn("goldengate daemon install (stub) OK", self.ci)
        self.assertIn("35. ✅ Golden Gate daemon install", self.parity)

    def test_existing_nondefault_vm_is_runtime_ready(self):
        # A complete VM under a non-default name (e.g. "Tahoe") must
        # open the Manager main UI, not the setup wizard: readiness is
        # recognised from the VM on disk, provisioning records it for
        # any VM name, and lsmd adopts pre-existing roots at startup.
        ready = read("src/lsm-core/include/lsm/runtime_ready.hpp")
        for needle in ("existing_runtime_vms", "lsm-installing",
                       "adopt_existing_runtime", "mark_runtime_ready",
                       "selected-vm", "setup-cleaned"):
            self.assertIn(needle, ready)
        launcher = read("src/lsm-runtime/src/lsm_manager_launcher.cpp")
        self.assertIn("lsm::core::runtime_ready", launcher)
        provisioner = read("src/lsm-runtime/src/provisioner.cpp")
        self.assertIn("mark_runtime_ready(root_, vm_)", provisioner)
        self.assertNotIn('"vm\\":\\"lsm-default', provisioner)
        self.assertIn("adopt_existing_runtime(lsm_root)", self.daemon)
        self.assertIn("runtime_ready_for_vm(lsm_root, current_vm)",
                      self.daemon)

    def test_iscc_discovery_covers_per_user_winget_install(self):
        # winget installs Inno Setup per-user; -InstallInno used to
        # assume Program Files afterwards and throw even though the
        # install had succeeded (G83 verification).
        self.assertIn("function Find-Iscc", self.build)
        self.assertIn(r"$env:LOCALAPPDATA\Programs\Inno Setup 6\ISCC.exe",
                      self.build)
        self.assertIn("CurrentVersion\\Uninstall", self.build)
        # After winget, rediscover rather than hard-coding a location.
        self.assertGreaterEqual(self.build.count("Find-Iscc"), 3)
        self.assertNotIn(
            '$IsccPath = "${env:ProgramFiles(x86)}\\Inno Setup 6\\ISCC.exe"',
            self.build)

    def test_uninstall_removes_root_txt_pin(self):
        # G83 verification: root.txt survived uninstall. The pin the
        # setup step wrote is removed; the data root itself is kept.
        # Parity item 238: removal covers every user profile (the
        # elevating administrator's {localappdata} is the wrong
        # profile when a different admin account elevated), and the
        # pending RunOnce resume is removed with it.
        self.assertIn("RemovePerUserSetupState", self.iss)
        self.assertIn("ProfileList", self.iss)
        self.assertIn("AppData\\Local\\LSM\\root.txt", self.iss)
        self.assertIn("WSMFirstRunSetup", self.iss)
        self.assertIn("root.txt", self.ci)
        self.assertIn("uninstall left root.txt behind", self.ci)

    def test_version_single_source_of_truth(self):
        # Installer 0.2.8 vs lsm --version 0.3.35 (G83 verification):
        # kLsmVersion is the source, every copy must agree, and the
        # installer build refuses to proceed when they drift.
        header = read("src/lsm-runtime/include/lsm/version.hpp")
        version = re.search(r'kLsmVersion = "([0-9.]+)"', header).group(1)
        cmake = read("CMakeLists.txt")
        self.assertEqual(
            re.search(r"project\(LSM VERSION ([0-9.]+)", cmake).group(1),
            version)
        agent = read("src/lsm-guest-agent/lsm_guest_agent.m")
        self.assertEqual(
            re.search(r'LSM_AGENT_VERSION "([0-9.]+)"', agent).group(1),
            version)
        plist = read("src/lsm-guest-agent/Info.plist")
        self.assertIn("<string>%s</string>" % version, plist)
        self.assertIn("kLsmVersion", self.build)
        self.assertIn("version mismatch", self.build)
        self.assertIn("installer version mismatch", self.ci)

    def test_parity_inventory_and_policy(self):
        self.assertIn("WindowMode audit", self.parity)
        self.assertIn("one at a time", self.parity)
        self.assertIn("guest", self.parity.lower())
        self.assertIn("WINDOWS-PARITY.md", self.docs)
        self.assertIn("Replace `sh` with `.ps1`/`.bat`", self.docs)
        self.assertIn("Guest-side scripts stay `sh`", self.docs)

    def test_code_signing_wiring(self):
        # Parity item 37: optional-but-explicit Authenticode signing.
        # Certificate by store thumbprint (primary) or PFX whose
        # password comes only from the environment; payload signed
        # before the manifest hashes it; uninstaller via Inno Setup
        # SignedUninstaller; installer signed last; every signature
        # verified; unsigned builds warn, bad certificates fail.
        for needle in ("SignCertThumbprint", "WSM_SIGN_CERT_THUMBPRINT",
                       "SignPfxPath", "WSM_SIGN_PFX_PATH",
                       "WSM_SIGN_PFX_PASSWORD", "SignTimestampUrl",
                       "WSM_SIGN_TIMESTAMP_URL", "RequireValidSignature",
                       "signtool.exe", "Windows Kits\\10\\bin",
                       "Import-PfxCertificate", "HasPrivateKey",
                       "Get-AuthenticodeSignature", "UNSIGNED BUILD",
                       "refusing to build unsigned",
                       '"*.exe", "*.dll"'):
            self.assertIn(needle, self.build)
        # The PFX password must never reach a signtool command line.
        self.assertNotIn('"/p"', self.build)
        self.assertNotIn("WSM_SIGN_PFX_PASSWORD)", self.build.replace(
            "if (-not $env:WSM_SIGN_PFX_PASSWORD)", ""))
        # Payload signing happens before manifest generation.
        self.assertLess(self.build.index('Invoke-CodeSigning $payloadBinaries'),
                        self.build.index("$manifestLines"))
        # Inno Setup signs the embedded uninstaller only when the
        # build script defines SignUninstaller.
        self.assertIn("#ifdef SignUninstaller", self.iss)
        self.assertIn("SignTool=wsm-sign", self.iss)
        self.assertIn("SignedUninstaller=yes", self.iss)
        self.assertIn("/DSignUninstaller=1", self.build)
        self.assertIn("/Swsm-sign=", self.build)
        # CI: self-signed certificate (not a release certificate),
        # signer asserted on installer/payload/uninstaller, unsigned
        # warning and bogus-thumbprint failure are mandatory checks.
        for needle in ("New-SelfSignedCertificate", "CodeSigningCert",
                       "not a release certificate",
                       "WSM_CI_SIGN_THUMBPRINT",
                       "Get-AuthenticodeSignature",
                       "UNSIGNED BUILD",
                       "bogus signing certificate",
                       "unins000.exe"):
            self.assertIn(needle, self.ci)
        self.assertIn("-SignCertThumbprint $env:WSM_CI_SIGN_THUMBPRINT",
                      self.ci)
        # Docs state the wiring and the remaining real-certificate /
        # SmartScreen gap honestly.
        self.assertIn("Code signing", self.docs)
        self.assertIn("self-signed", self.docs)
        self.assertIn("SmartScreen", self.docs)
        self.assertIn("37. ✅ Authenticode code-signing wiring",
                      self.parity)
        self.assertNotIn("| Code signing | ❌ |", self.parity)

    def test_pfx_signing_route_ci(self):
        # Parity item 38: the PFX route (-SignPfxPath /
        # WSM_SIGN_PFX_PATH, password only from
        # WSM_SIGN_PFX_PASSWORD) is exercised in Windows CI at the
        # same level as the thumbprint route: a self-signed PFX whose
        # certificate was deleted from the store first, signer
        # asserted on installer/payload/uninstaller, imported
        # certificate removed afterwards, wrong/missing password
        # failing loudly, password never in output.
        for needle in ("PFX signing route",
                       "Export-PfxCertificate",
                       "WSM CI PFX code signing",
                       "not a release certificate",
                       "WSM_SIGN_PFX_PATH",
                       "-SignPfxPath $pfxPath",
                       "imported signing certificate from PFX",
                       "imported PFX certificate removed from store",
                       "PFX installer signed by PFX certificate",
                       "PFX staged $exe signed",
                       "OK PFX signed $rel",
                       "wrong PFX password silently succeeded",
                       "failed to import signing PFX",
                       "missing WSM_SIGN_PFX_PASSWORD silently succeeded",
                       "WSM_SIGN_PFX_PASSWORD is not set",
                       "password leaked"):
            self.assertIn(needle, self.ci)
        # The CI password is generated in-step and never persisted to
        # GITHUB_ENV (only the thumbprint route's thumbprint is).
        self.assertNotIn("WSM_SIGN_PFX_PASSWORD=", self.ci.replace(
            "$env:WSM_SIGN_PFX_PASSWORD = $pfxPassword", "").replace(
            "$env:WSM_SIGN_PFX_PASSWORD = $wrongPassword", ""))
        self.assertNotIn("PFX_PASSWORD=$", self.ci)
        # Build script: non-exportable import (no -Exportable flag),
        # cleanup removes only certificates the import added (a
        # pre-existing store copy survives), failed imports clean up
        # chain certificates and fail with a named message.
        self.assertNotIn("-Exportable", self.build.replace(
            "No -Exportable flag is", ""))
        for needle in ("storeBefore",
                       "failed to import signing PFX",
                       "refusing to build unsigned",
                       "Remove-ImportedSigningCert"):
            self.assertIn(needle, self.build)
        self.assertIn("38. \u2705 PFX code-signing route", self.parity)
        self.assertIn("items 37-39", self.parity)
        self.assertIn("parity item 38", self.docs)

    def test_signing_residuals_ci(self):
        # Parity item 39: (a) a PFX whose certificate already lives in
        # CurrentUser\\My keeps that pre-existing copy (with private
        # key) after the build -- item 38's cleanup fix, now
        # CI-exercised; (b) -SignTimestampUrl is validated before any
        # staging/PFX import (plain absolute http(s) URL only, since
        # it is interpolated into Inno Setup's SignTool command) and
        # setting it without a certificate fails loudly.
        for needle in ("invalid -SignTimestampUrl",
                       "SignTimestampUrl needs",
                       "refusing to ignore it on an unsigned build",
                       "IsAbsoluteUri", "UserInfo"):
            self.assertIn(needle, self.build)
        # Validation runs before the PFX import it protects.
        self.assertLess(self.build.index("invalid -SignTimestampUrl"),
                        self.build.index("Import-PfxCertificate"))
        # The cleanup trap fires for the early validation throws too,
        # so its function must be defined before them (CI caught the
        # trap masking the real message with CommandNotFound).
        self.assertLess(
            self.build.index("function Remove-ImportedSigningCert"),
            self.build.index("invalid -SignTimestampUrl"))
        for needle in ("pre-existing store certificate copy kept",
                       "PFX cleanup deleted the pre-existing",
                       "timestamp URL without a certificate",
                       "invalid timestamp URL silently succeeded",
                       "invalid -SignTimestampUrl",
                       "invalid timestamp URL attempt imported",
                       "stage-pfx-keep"):
            self.assertIn(needle, self.ci)
        self.assertIn("39. \u2705 Signing residuals", self.parity)
        self.assertIn("parity item 39", self.docs)

    def test_provisioner_follows_served_vm(self):
        # Parity item 48: the Windows provisioner was constructed
        # for a hardcoded lsm-default, set_vm_name was declared but
        # never defined/called, and repair/additional threads reset
        # it to lsm-default/2222 -- so main setup created/resumed
        # lsm-default whatever VM was selected.
        self.assertIn("provisioner.set_vm_name(current_vm)", self.daemon)
        self.assertIn("void Provisioner::set_vm_name", self.provisioner)
        self.assertIn("restore_served_target()", self.provisioner)
        self.assertNotIn('vm_ = "lsm-default"', self.provisioner)
        self.assertIn("48. \u2705 Windows provisioner follows the served VM",
                      self.parity)
        self.assertIn("parity item 48", self.docs)

    def test_goldengate_windows_env_spelling(self):
        # Parity item 49: Golden Gate inputs were read under LSM_GG_*
        # (and LSM_ROOT) only on Windows, so the Windows spelling
        # WSM_ROOT / WSM_GG_* was silently ignored by both the
        # daemon capacity check and goldengate-install.ps1, unlike
        # WSM_GOLDENGATE_INSTALL_CMD. WSM_* is primary now, LSM_*
        # stays as the alias; Linux keeps LSM_GG_* only.
        ps1 = read("scripts/goldengate-install.ps1")
        for name in ("WSM_ROOT", "WSM_GG_WORK_DIR",
                     "WSM_GG_INSTALLER_IMG", "WSM_GG_BOOT_CMD",
                     "WSM_GG_ALLOW_STALE_KIT", "WSM_GG_REPO",
                     "WSM_GG_CPUS", "WSM_GG_MEMORY_MIB",
                     "WSM_GG_KEEP_WORK"):
            self.assertIn('Env-First "%s"' % name, ps1)
        self.assertNotIn("$env:LSM_GG_", ps1.replace(
            "$env:LSM_GG_ACCOUNT_PAYLOAD", ""))
        self.assertNotIn("$env:LSM_ROOT", ps1)
        self.assertIn('std::getenv("WSM_GG_INSTALLER_IMG")', self.daemon)
        self.assertIn('std::getenv("WSM_GG_WORK_DIR")', self.daemon)
        self.assertIn("goldengate WSM_ env spelling OK", self.ci)
        self.assertIn("49. \u2705 Windows Golden Gate env spelling",
                      self.parity)
        self.assertIn("parity item 49", self.docs)

    def test_agent_iso_follows_served_vm_and_wsm_env(self):
        # Parity item 50: agent-iso.ps1 ignored the persisted
        # selected-vm (mount/unmount/status/register drove
        # lsm-default after selecting another VM, unless the
        # daemon/CLI passed the name) and read its share/reims-ctl
        # overrides under LSM_* only. It now resolves the VM like
        # resolve_vm_name and takes WSM_* primary, LSM_* alias.
        ps1 = self.agent_iso
        self.assertIn('Env-First "WSM_VM_NAME" "LSM_VM_NAME"', ps1)
        self.assertIn('Env-First "WSM_AGENT_SHARE" "LSM_AGENT_SHARE"',
                      ps1)
        self.assertIn('"WSM_RUNTIME_CTL", "LSM_RUNTIME_CTL"', ps1)
        self.assertIn('"WSM_REIMS_CTL", "LSM_REIMS_CTL"', ps1)
        self.assertIn("runtime\\config\\selected-vm", ps1)
        self.assertIn("function Test-VmName", ps1)
        self.assertNotIn("$env:LSM_AGENT_SHARE", ps1)
        self.assertNotIn("$env:LSM_RUNTIME_CTL", ps1)
        self.assertNotIn("$env:LSM_REIMS_CTL", ps1)
        self.assertIn("agent-iso served-VM/env spelling OK", self.ci)
        self.assertIn("50. \u2705 Windows agent-iso follows the served VM",
                      self.parity)
        self.assertIn("parity item 50", self.docs)

    def test_provision_guest_follows_served_vm(self):
        # Parity item 51: provision-guest.ps1 hardcoded the VM
        # (lsm-default), the guest account ("user", which no
        # install creates), and the SSH port (2222); -DeployAgent
        # looked for agent sources in a source-checkout layout the
        # installed payload does not have, ignored scp/ssh exit
        # codes, and create set no registry isolation. It now
        # resolves like the daemon/CLI and checks every exit code.
        ps1 = self.provision_guest
        self.assertIn('Env-First "WSM_VM_NAME" "LSM_VM_NAME"', ps1)
        self.assertIn('Env-First "WSM_SSH_PORT" "LSM_SSH_PORT"', ps1)
        self.assertIn("runtime\\config\\selected-vm", ps1)
        self.assertIn("guest-ssh-$VmName.conf", ps1)
        self.assertIn("fresh-install-$safeVm.state", ps1)
        self.assertIn("share\\lsm\\guest-agent", ps1)
        self.assertIn('"WSM_RUNTIME_CTL", "LSM_RUNTIME_CTL"', ps1)
        self.assertIn("REIMS_CTL_CONFIG_DIR", ps1)
        self.assertNotIn('[string]$VmName = "lsm-default"', ps1)
        self.assertNotIn('[string]$GuestUser = "user"', ps1)
        self.assertNotIn("[int]$SshPort = 2222", ps1)
        self.assertIn("provision-guest served-VM resolution OK",
                      self.ci)
        self.assertIn(
            "51. \u2705 Windows provision-guest follows the served VM",
            self.parity)
        self.assertIn("parity item 51", self.docs)
    def test_served_vm_pinned_in_running_daemon(self):
        # Parity item 52: selecting another VM records selected-vm
        # for the next start (409 restart_required), but the
        # streamer re-resolved it per SSH/scp call and the
        # provisioner re-resolved it after a repair/additional job,
        # so both silently drove the newly selected VM while the
        # daemon still served the old one. The served VM is pinned.
        streamer = read("src/lsm-runtime/src/window_streamer.cpp")
        self.assertNotIn("resolve_vm_name", streamer)
        self.assertIn("served_vm_or_default(vm)", streamer)
        self.assertIn(
            "WindowStreamer streamer(compositor, lsm_root, current_vm)",
            self.daemon)
        self.assertIn("const std::string shared_vm = current_vm",
                      self.daemon)
        self.assertNotIn("resolve_vm_name", self.provisioner)
        self.assertIn("served_vm_restore(served_vm_, vm_)",
                      self.provisioner)
        self.assertIn(
            "52. \u2705 Windows served VM pinned in the running daemon",
            self.parity)
        self.assertIn("parity item 52", self.docs)

    def test_scripts_follow_recorded_data_root(self):
        # Parity item 53: installed ps1 entry points resolved the
        # data root as env-or-%LOCALAPPDATA%\LSM, ignoring the
        # root.txt pin and the install-tree ancestor the daemon/CLI
        # honour, so a direct run operated on the empty default
        # root when the data root was pinned elsewhere.
        for rel in ("scripts/agent-iso.ps1",
                    "scripts/provision-guest.ps1",
                    "scripts/goldengate-install.ps1",
                    "scripts/build-wsm-runtime.ps1"):
            ps1 = read(rel)
            self.assertIn("function Resolve-WsmRoot", ps1, rel)
            self.assertIn('"LSM\\root.txt"', ps1, rel)
            self.assertIn('"ui\\index.html"', ps1, rel)
            self.assertIn(
                '"src\\lsm-manager\\index.html"', ps1, rel)
            self.assertIn('Env-First "WSM_ROOT" "LSM_ROOT"', ps1, rel)
        paths = read("src/lsm-core/include/lsm/paths.hpp")
        self.assertIn("lsm/root_resolution.hpp", paths)
        self.assertIn("resolve_root_from", paths)
        self.assertIn("parse_recorded_root", paths)
        self.assertIn("script root resolution OK", self.ci)
        self.assertIn(
            "53. \u2705 Windows installed scripts follow the "
            "recorded data root", self.parity)
        self.assertIn("parity item 53", self.docs)

    def test_first_run_setup_keeps_root_pin(self):
        # Parity item 54: first-run setup kept an existing root.txt
        # pin against a differing -WsmRoot but let a differing
        # WSM_ROOT/LSM_ROOT in its own environment win for that run
        # only, building the runtime into a root the pin does not
        # name. Env is now treated like the explicit parameter.
        setup = self.setup
        self.assertIn("function Test-SameRoot", setup)
        self.assertIn("$candidateRoot", setup)
        self.assertIn("root.txt (existing, kept)", setup)
        # Whole-file trim folded extra root.txt lines into the
        # path; the daemon parse is first-line only.
        self.assertNotIn("ReadAllText($rootTxt)).Trim()", setup)
        header = read("src/lsm-core/include/lsm/root_resolution.hpp")
        self.assertIn("resolve_first_run_root", header)
        self.assertIn("kept_recorded", header)
        self.assertIn("first-run root pin OK", self.ci)
        self.assertIn(
            "54. \u2705 Windows first-run setup keeps the recorded "
            "data-root pin", self.parity)
        self.assertIn("parity item 54", self.docs)

    def test_guest_agent_scripts_resolve_from_installed_payload(self):
        # Parity item 55: the app installer, WindowMode streamer
        # and daemon idle-compact path read the guest agent scripts
        # only from <root>\src\lsm-guest\agent (source-checkout
        # layout), which an installed payload does not have, so app
        # installs could not copy lsm-install.sh into the guest and
        # trim/shrink cleanup silently never ran. They resolve via
        # the shared installed share\lsm\guest lookup now.
        for rel in ("src/lsm-runtime/src/app_installer.cpp",
                    "src/lsm-runtime/src/window_streamer.cpp",
                    "src/lsm-runtime/src/lsmd.cpp",
                    "src/lsm-runtime/src/provisioner.cpp"):
            src = read(rel)
            self.assertNotIn('"\\\\src\\\\lsm-guest', src, rel)
            self.assertIn("lsm/guest_script_windows.hpp", src, rel)
        installer = read("src/lsm-runtime/src/app_installer.cpp")
        self.assertIn(
            'find_guest_agent_script_windows(root_, "lsm-install.sh")',
            installer)
        streamer = read("src/lsm-runtime/src/window_streamer.cpp")
        self.assertIn(
            'find_guest_agent_script_windows(root_, "lsm-trim.sh")',
            streamer)
        self.assertIn(
            'find_guest_agent_script_windows(root_, "lsm-shrink.sh")',
            streamer)
        self.assertIn(
            'find_guest_agent_script_windows(lsm_root, "lsm-shrink.sh")',
            self.daemon)
        lookup = read(
            "src/lsm-runtime/include/lsm/guest_script_lookup.hpp")
        self.assertIn("guest_agent_script_candidates", lookup)
        self.assertIn("find_guest_agent_script", lookup)
        # The payload really ships the three scripts, staging
        # anchors require them, and Windows CI asserts them in the
        # installed payload.
        for name in ("lsm-install.sh", "lsm-trim.sh", "lsm-shrink.sh"):
            self.assertIn("share\\lsm\\guest\\" + name, self.build)
            self.assertIn("share\\lsm\\guest\\" + name, self.ci)
        self.assertIn("guest agent scripts OK", self.ci)
        self.assertIn(
            "55. \u2705 Windows guest agent scripts resolve from the "
            "installed", self.parity)
        self.assertIn("parity item 55", self.docs)
    def test_runtime_password_targets_served_vm(self):
        # Parity item 56: the Manager runtime-password session
        # wakes the daemon's served VM but resolved the guest
        # account/ssh_port from a fresh selected-vm resolution, so
        # a selection recorded for the next start retargeted the
        # password SSH mid-run. The served VM is read from the
        # daemon's /api/vms and passed in explicitly.
        password = read("src/lsm-runtime/src/runtime_password.cpp")
        self.assertNotIn("resolve_vm_name", password)
        self.assertIn("runtime_ssh_port(root, vm)", password)
        self.assertIn("resolve_guest_user(root, vm)", password)
        launcher = read("src/lsm-runtime/src/lsm_manager_launcher.cpp")
        self.assertIn("GET /api/vms", launcher)
        self.assertIn("password_target_vm(", launcher)
        self.assertIn("daemon_served_vm()", launcher)
        header = read("src/lsm-runtime/include/lsm/served_vm.hpp")
        self.assertIn("served_vm_from_vms_json", header)
        self.assertIn("password_target_vm", header)
        self.assertIn(
            "56. ✅ Windows runtime-password SSH targets the "
            "served VM", self.parity)
        self.assertIn("parity item 56", self.docs)

    def test_register_shell_targets_installed_launcher(self):
        # Parity item 57: the CLI register-shell registered
        # <data root>\\build\\native\\bin\\lsm.exe --install,
        # which an installed PC does not have and which does not
        # handle --install, overwriting the daemon's working
        # lsmlaunch.exe associations. All Windows callers derive
        # the lsmlaunch.exe sibling via the shared header now.
        cli = read("src/lsm-runtime/src/lsm_cli.cpp")
        self.assertNotIn("build\\\\native\\\\bin\\\\lsm.exe", cli)
        self.assertIn("lsm/shell_association_target.hpp", cli)
        self.assertIn("shell_association_launcher_path(self)", cli)
        self.assertIn("lsmlaunch.exe ", cli)
        for rel in ("src/lsm-runtime/src/lsmd.cpp",
                    "src/lsm-runtime/src/shell_integration.cpp"):
            src = read(rel)
            self.assertIn("lsm/shell_association_target.hpp", src, rel)
            self.assertIn("shell_association_launcher_path(", src, rel)
        header = read(
            "src/lsm-runtime/include/lsm/shell_association_target.hpp")
        self.assertIn("shell_association_launcher_path", header)
        self.assertIn("lsmlaunch.exe", header)
        launcher = read("src/lsm-runtime/src/lsm_app_launcher.cpp")
        self.assertIn('"--install"', launcher)
        self.assertIn(
            "57. \u2705 Windows `register-shell` targets the installed "
            "launcher", self.parity)
        self.assertIn("parity item 57", self.docs)

    def test_shared_app_icon_cache_is_reference_guarded(self):
        # Parity item 58: icons are cached once per bundle id under
        # runtime\\apps\\icons and shared by every VM listing the
        # app, but app removal deleted the shared .ico/.png
        # unconditionally (another VM's shortcut lost its icon) and
        # VM deletion orphaned them. Removal now goes through the
        # shared header's reference guard / orphan computation, and
        # every Windows caller derives the cache path from it.
        for rel in ("src/lsm-runtime/src/lsmd.cpp",
                    "src/lsm-runtime/src/lsm_cli.cpp",
                    "src/lsm-runtime/src/app_installer.cpp",
                    "src/lsm-runtime/src/window_streamer.cpp"):
            src = read(rel)
            self.assertIn("lsm/app_icon_cache.hpp", src, rel)
            self.assertIn("app_icon_cache_path(", src, rel)
            self.assertNotIn("runtime\\\\apps\\\\icons", src, rel)
        daemon = read("src/lsm-runtime/src/lsmd.cpp")
        self.assertIn("app_icon_cache_removable(", daemon)
        cleanup = read(
            "src/lsm-runtime/include/lsm/"
            "vm_delete_state_cleanup.hpp")
        # VM-delete orphan removal is the shared cleanup both
        # delete paths run since parity item 78.
        self.assertIn("app_icon_cache_orphan_ids(", cleanup)
        self.assertIn("listed_in_other_vm", daemon)
        header = read("src/lsm-runtime/include/lsm/app_icon_cache.hpp")
        self.assertIn("app_icon_cache_removable", header)
        self.assertIn("app_icon_cache_orphan_ids", header)
        self.assertIn(
            "58. \u2705 Windows shared app icon cache is "
            "reference-guarded", self.parity)
        self.assertIn("parity item 58", self.docs)

    def test_recent_apps_are_per_vm(self):
        # Parity item 59: the WindowMode streamer's recent-apps
        # list was one file shared by every VM
        # (runtime\config\recent-apps.txt), so serving another VM
        # prewarmed the previous VM's recent apps in its guest.
        # The list is recent-apps-<vm>.txt for the pinned served
        # VM, derived through the shared header; the legacy shared
        # file is copied once at daemon start to the VM served at
        # first start, claimed in .recent-apps-legacy-owner so a
        # later-served VM never inherits it, and removed with its
        # owner on VM deletion.
        streamer = read("src/lsm-runtime/src/window_streamer.cpp")
        self.assertIn("lsm/recent_apps.hpp", streamer)
        self.assertIn("recent_apps_path(root_, vm_)", streamer)
        self.assertNotIn("recent-apps.txt", streamer)
        self.assertNotIn("config\\\\recent-apps", streamer)
        daemon = read("src/lsm-runtime/src/lsmd.cpp")
        self.assertIn("lsm/recent_apps.hpp", daemon)
        self.assertIn("recent_apps_path(lsm_root, current_vm)", daemon)
        self.assertIn("legacy_recent_apps_path(", daemon)
        self.assertIn("legacy_recent_apps_owner_path(", daemon)
        self.assertIn("recent_apps_legacy_claimable(", daemon)
        self.assertIn("recent_apps_should_migrate(", daemon)
        cleanup = read(
            "src/lsm-runtime/include/lsm/"
            "vm_delete_state_cleanup.hpp")
        self.assertIn("recent_apps_legacy_removable(", cleanup)
        self.assertIn("recent_apps_path(root, name)", cleanup)
        # No open-coded recent-apps path in the daemon either: the
        # header owns the derivation.
        self.assertNotIn("config\\\\recent-apps", daemon)
        header = read("src/lsm-runtime/include/lsm/recent_apps.hpp")
        self.assertIn("recent-apps-", header)
        self.assertIn("recent_apps_should_migrate", header)
        self.assertIn("recent_apps_legacy_removable", header)
        self.assertIn(
            "59. \u2705 Windows WindowMode recent apps are per-VM",
            self.parity)
        self.assertIn("parity item 59", self.docs)

    def test_post_setup_cleanup_and_compact_are_per_vm(self):
        # Parity item 60: the post-setup cleanup one-shot and the
        # Settings compact request were single markers shared by
        # every VM (runtime\config\setup-cleaned /
        # compact-pending), so a VM provisioned after another
        # VM's cleanup never got its own, and a compact asked
        # for one VM shut down whichever VM was served at the
        # idle tick. Both markers are per-VM for the pinned
        # served VM, derived through the shared header; each
        # legacy shared marker is copied once at daemon start to
        # the VM served at first start, claimed in its
        # .<marker>-legacy-owner file so a later-served VM never
        # inherits it, and removed with its owner on VM deletion.
        streamer = read("src/lsm-runtime/src/window_streamer.cpp")
        self.assertIn("lsm/post_setup_cleanup.hpp", streamer)
        self.assertIn("setup_cleaned_path(root_, vm_)", streamer)
        self.assertIn("compact_pending_path(root_, vm_)", streamer)
        self.assertNotIn('cfg + "setup-cleaned"', streamer)
        self.assertNotIn('cfg + "compact-pending"', streamer)
        daemon = read("src/lsm-runtime/src/lsmd.cpp")
        self.assertIn("lsm/post_setup_cleanup.hpp", daemon)
        self.assertIn("setup_cleaned_path(lsm_root, current_vm)",
                      daemon)
        self.assertIn("compact_pending_path(lsm_root, current_vm)",
                      daemon)
        self.assertIn("legacy_setup_cleaned_path(", daemon)
        self.assertIn("legacy_setup_cleaned_owner_path(", daemon)
        self.assertIn("legacy_compact_pending_path(", daemon)
        self.assertIn("legacy_compact_pending_owner_path(", daemon)
        self.assertIn("post_setup_legacy_claimable(", daemon)
        self.assertIn("post_setup_should_migrate(", daemon)
        cleanup = read(
            "src/lsm-runtime/include/lsm/"
            "vm_delete_state_cleanup.hpp")
        self.assertIn("post_setup_legacy_removable(", cleanup)
        self.assertIn("setup_cleaned_path(root, name)", cleanup)
        self.assertIn("compact_pending_path(root, name)", cleanup)
        # No open-coded shared marker path in the daemon either:
        # the header owns the derivation.
        self.assertNotIn("config\\\\setup-cleaned\"", daemon)
        self.assertNotIn("config\\\\compact-pending\"", daemon)
        # Adopting an existing VM arms only that VM's marker.
        ready = read("src/lsm-core/include/lsm/runtime_ready.hpp")
        self.assertIn('"setup-cleaned-" + chosen', ready)
        header = read(
            "src/lsm-runtime/include/lsm/post_setup_cleanup.hpp")
        self.assertIn("setup-cleaned-", header)
        self.assertIn("compact-pending-", header)
        self.assertIn("post_setup_should_migrate", header)
        self.assertIn("post_setup_legacy_removable", header)
        self.assertIn(
            "60. \u2705 Windows post-setup cleanup and compact "
            "request are",
            self.parity)
        self.assertIn("parity item 60", self.docs)

    def test_runtime_ready_marker_is_per_vm_proof(self):
        # Parity item 61: runtime-ready.json is shared, but it is
        # proof of finished setup for the VM it names only. The
        # provisioner used its mere existence for lsm-default
        # (and, in first-boot repair, for any VM), so a VM still
        # installing after another VM finished first skipped the
        # install I/O profile, the free-space preflight, the
        # legacy-resume marker and the welcome restart, and
        # repair never ran its finish step. Every such decision
        # now goes through runtime_ready_for_vm in the shared
        # header, and finishing a later VM records that VM in
        # the marker instead of keeping the first name forever.
        provisioner = read("src/lsm-runtime/src/provisioner.cpp")
        self.assertIn("runtime_ready_for_vm(root_, vm_)", provisioner)
        self.assertNotIn("runtime-ready.json", provisioner)
        streamer = read("src/lsm-runtime/src/window_streamer.cpp")
        self.assertIn("runtime_ready_for_vm(root_, vm_)", streamer)
        self.assertNotIn("runtime-ready.json", streamer)
        ready = read("src/lsm-core/include/lsm/runtime_ready.hpp")
        self.assertIn("runtime_ready_for_vm", ready)
        self.assertIn("runtime_ready_marker_vm", ready)
        self.assertIn("lsm-installing", ready)
        self.assertIn(
            "61. \u2705 Windows runtime-ready marker is per-VM proof",
            self.parity)
        self.assertIn("parity item 61", self.docs)

    def test_runtime_ready_gates_are_per_served_vm(self):
        # Parity item 64: item 61 made the marker per-VM proof for
        # the provisioner/streamer cleanup, but the remaining
        # served-VM gates still used the global runtime_ready():
        # warm boot, idle pause and the app scan in the daemon,
        # the streamer's watch loop, RuntimeHost's disk profile
        # (REIMS_VGPU_WINDOW / virtio trial) and the provisioner
        # snapshot. Another VM having finished therefore let a
        # still-installing served VM be warm-booted, idle-paused,
        # app-scanned, SSHed into by the streamer, switched to
        # virtio before its installer was ejected, and reported
        # "macOS is ready" at 100%. Every such gate now asks
        # runtime_ready_for_vm for its own VM; the global answer
        # remains only for the Manager wizard-vs-main choice.
        for path, needle in (
            ("src/lsm-runtime/src/lsmd.cpp",
             "runtime_ready_for_vm(lsm_root, current_vm)"),
            ("src/lsm-runtime/src/provisioner.cpp",
             "runtime_ready_for_vm(root_, vm_)"),
            ("src/lsm-runtime/src/runtime_host.cpp",
             "runtime_ready_for_vm(root_, vm_)"),
            ("src/lsm-runtime/src/window_streamer.cpp",
             "runtime_ready_for_vm(root_, vm_)"),
        ):
            src = read(path)
            self.assertIn(needle, src, path)
            self.assertNotIn("runtime_ready(root_)", src, path)
            self.assertNotIn("runtime_ready(lsm_root)", src, path)
        launcher = read("src/lsm-runtime/src/lsm_manager_launcher.cpp")
        self.assertIn("lsm::core::runtime_ready(", launcher)
        ready = read("src/lsm-core/include/lsm/runtime_ready.hpp")
        self.assertIn("parity item 64", ready)
        self.assertIn(
            "64. \u2705 Windows runtime-ready gates are per served VM",
            self.parity)
        self.assertIn("parity item 64", self.docs)

    def test_vm_delete_removes_shared_folder_state(self):
        # Parity item 65: deleting a VM on Windows left its
        # shared-folder config (shared-folders-<vm>.conf) and
        # WebDAV token (webdav-token-<vm>.txt) behind in both the
        # daemon delete and `lsm vm delete`, unlike the Linux
        # daemon. A VM recreated under the same name inherited
        # the deleted VM's host folders and token, and deleting
        # the served VM kept its folders (plus home) served under
        # the old token until restart. Both delete paths now
        # remove the shared-header cleanup set, and deleting the
        # served VM clears its shares and stops the tick
        # re-serving them.
        header = read(
            "src/lsm-runtime/include/lsm/shared_folder_cleanup.hpp")
        self.assertIn("Parity item 65", header)
        self.assertIn("shared_folder_cleanup_paths", header)
        self.assertIn("shared_folder_serving_stops", header)
        cleanup = read(
            "src/lsm-runtime/include/lsm/"
            "vm_delete_state_cleanup.hpp")
        self.assertIn("shared_folder_cleanup_paths(", cleanup)
        self.assertIn("shared_folder_serving_stops(", self.daemon)
        self.assertIn("share.clear_shares(shared_token)", self.daemon)
        self.assertIn("shared_vm_deleted", self.daemon)
        self.assertIn("webdav_token_path(lsm_root, shared_vm)",
                      self.daemon)
        self.assertNotIn(
            '"\\\\runtime\\\\config\\\\webdav-token-" + shared_vm',
            self.daemon)
        self.assertIn("vm_delete_state_cleanup(", self.cli)
        self.assertIn("vm_delete_state_cleanup(", self.daemon)
        tests = read("tests/lsm_shared_folders_tests.cpp")
        self.assertIn("parity item 65", tests)
        self.assertIn(
            "65. \u2705 Windows VM delete removes shared-folder state",
            self.parity)
        self.assertIn("parity item 65", self.docs)

    def test_vm_delete_removes_identity_state(self):
        # Parity item 66: deleting a VM on Windows left its
        # guest-ssh-<vm>.conf (recorded account/SSH target),
        # fresh-install-<vm>.state and sip/<vm>.conf
        # (temporary-CSR state, incl. a queued pending apply)
        # behind in both the daemon delete and `lsm vm delete`,
        # and the runtime-ready marker kept naming the deleted
        # VM. A same-name recreate inherited the account, a
        # stale not-ready phase, or a queued CSR relaxation,
        # and a root with no VM left still counted as
        # configured. Both delete paths now remove the
        # shared-header cleanup set plus the legacy-aware
        # helpers, and the marker only when it names the
        # deleted VM (or is a legacy lsm-default marker).
        header = read(
            "src/lsm-runtime/include/lsm/vm_delete_cleanup.hpp")
        self.assertIn("Parity item 66", header)
        self.assertIn("vm_delete_identity_cleanup_paths", header)
        self.assertIn(
            "runtime_ready_marker_removable_on_delete", header)
        cleanup = read(
            "src/lsm-runtime/include/lsm/"
            "vm_delete_state_cleanup.hpp")
        # Both delete paths run the shared cleanup (item 78).
        for src in (self.daemon, self.cli):
            self.assertIn("vm_delete_state_cleanup(", src)
        self.assertIn("vm_delete_identity_cleanup_paths(", cleanup)
        self.assertIn("remove_guest_ssh_config(", cleanup)
        self.assertIn("clear_temporary_csr_state(", cleanup)
        self.assertIn(
            "runtime_ready_marker_removable_on_delete(", cleanup)
        self.assertIn("runtime_ready_marker_vm(", cleanup)
        tests = read("tests/lsm_shared_folders_tests.cpp")
        self.assertIn("parity item 66", tests)
        self.assertIn(
            "66. \u2705 Windows VM delete removes identity state",
            self.parity)
        self.assertIn("parity item 66", self.docs)

    def test_normal_start_restores_temporary_picker(self):
        # Parity item 67: the normal-start OpenCore picker
        # auto-boot guard ran only on Linux. A VM left at the
        # offline-repair temporary value (ShowPicker=true,
        # Timeout=0) -- repair interrupted, or imported from
        # a Linux root -- sat at the picker forever on every
        # Windows start, with nothing logged. Both Windows
        # start paths (RuntimeHost for the served VM,
        # Provisioner::reims for other-VM start/restart) now
        # run the shared guard before a plain start, never
        # while setup/repair is running.
        header = read(
            "src/lsm-runtime/include/lsm/picker_autoboot.hpp")
        self.assertIn("Parity item 67", header)
        self.assertIn("picker_autoboot_start_target", header)
        self.assertIn("picker_autoboot_should_run", header)
        provisioner = read("src/lsm-runtime/src/provisioner.cpp")
        self.assertIn("lsm/picker_autoboot.hpp", provisioner)
        self.assertIn(
            "picker_autoboot_should_run(args, running_.load())",
            provisioner)
        self.assertIn("opencore_ensure_autoboot(root_, target",
                      provisioner)
        host = read("src/lsm-runtime/src/runtime_host.cpp")
        self.assertIn("lsm/picker_autoboot.hpp", host)
        self.assertIn("picker_autoboot_should_run(args, false)",
                      host)
        self.assertIn("opencore_ensure_autoboot(root_, target",
                      host)
        for src in (provisioner, host):
            self.assertIn(
                "OpenCore picker auto-boot check failed for ",
                src)
            self.assertIn("starting anyway; the picker may need a",
                          src)
        tests = read("tests/lsm_shared_folders_tests.cpp")
        self.assertIn("parity item 67", tests)
        self.assertIn(
            "67. \u2705 Windows normal start restores a "
            "repair-temporary",
            self.parity)
        self.assertIn("parity item 67", self.docs)

    def test_runtime_password_is_per_vm(self):
        # Parity item 62: the saved guest-account password was one
        # file shared by every VM (runtime\config\guest\password),
        # so changing the served VM's password overwrote every
        # other VM's saved password, an interrupted change's
        # pending file was reconciled against whichever VM was
        # served next, and a custom-account fresh install deleted
        # another VM's saved password. It is password-<vm> now,
        # derived through the shared header; the legacy shared
        # files are claimed once by the first VM (daemon start /
        # provisioner payload / Manager read) and removed with
        # their owner on VM deletion.
        password = read("src/lsm-runtime/src/runtime_password.cpp")
        self.assertIn("lsm/runtime_password_paths.hpp", password)
        self.assertIn("runtime_password_path(root, vm)", password)
        self.assertIn("runtime_password_pending_path(root, vm)",
                      password)
        self.assertIn("migrate_legacy_runtime_password(root, vm)",
                      password)
        self.assertNotIn("config\\\\guest\\\\", password)
        launcher = read("src/lsm-runtime/src/lsm_manager_launcher.cpp")
        self.assertIn("runtime_password_pending(root, vm)", launcher)
        self.assertIn("read_runtime_password(root, vm, password, error)",
                      launcher)
        provisioner = read("src/lsm-runtime/src/provisioner.cpp")
        self.assertIn("lsm/runtime_password_paths.hpp", provisioner)
        self.assertIn("runtime_password_path(root_, vm_)", provisioner)
        self.assertIn("migrate_legacy_runtime_password(root_, vm_)",
                      provisioner)
        self.assertNotIn("guest\\\\password", provisioner)
        daemon = read("src/lsm-runtime/src/lsmd.cpp")
        self.assertIn("lsm/runtime_password_paths.hpp", daemon)
        self.assertIn("migrate_legacy_runtime_password(lsm_root,",
                      daemon)
        cleanup = read(
            "src/lsm-runtime/include/lsm/"
            "vm_delete_state_cleanup.hpp")
        self.assertIn("runtime_password_legacy_removable(", cleanup)
        header = read(
            "src/lsm-runtime/include/lsm/runtime_password_paths.hpp")
        self.assertIn("password-", header)
        self.assertIn("runtime_password_should_migrate", header)
        self.assertIn("runtime_password_legacy_removable", header)
        self.assertIn(
            "62. \u2705 Windows saved guest password is per-VM",
            self.parity)
        self.assertIn("parity item 62", self.docs)

    def test_setup_lock_stale_marker_cleared(self):
        # Parity item 63: runtime\config\setup-running gated
        # runtime start, the streamer, warm boot, idle and the
        # updater, but contained only the word "setup" -- a
        # daemon killed mid-setup left it behind and every later
        # start failed forever. The marker now records its owner
        # (pid + process creation time + VM) through the shared
        # header, readers treat a dead owner's marker as absent,
        # and a legacy ownerless marker is cleared at daemon
        # start only when no other daemon is live.
        for name in ("provisioner", "runtime_host", "window_streamer",
                     "lsmd"):
            src = read(f"src/lsm-runtime/src/{name}.cpp")
            self.assertIn("lsm/setup_lock.hpp", src, name)
            self.assertNotIn("config\\\\setup-running", src, name)
        provisioner = read("src/lsm-runtime/src/provisioner.cpp")
        self.assertIn("write_setup_lock(root_, vm)", provisioner)
        self.assertIn("remove_own_setup_lock(root_)", provisioner)
        for name in ("runtime_host", "window_streamer"):
            src = read(f"src/lsm-runtime/src/{name}.cpp")
            self.assertIn("setup_lock_active(root_)", src, name)
        daemon = read("src/lsm-runtime/src/lsmd.cpp")
        self.assertIn("lsm::runtime::setup_lock_active(lsm_root)", daemon)
        self.assertIn("lsm::runtime::clear_stale_setup_lock(lsm_root,",
                      daemon)
        header = read("src/lsm-runtime/include/lsm/setup_lock.hpp")
        self.assertIn("setup_lock_stale", header)
        self.assertIn("setup_lock_legacy_clearable", header)
        self.assertIn("SetupLockOwner::Recycled", header)
        self.assertIn(
            "63. \u2705 Windows stale setup-running marker",
            self.parity)
        self.assertIn("parity item 63", self.docs)

    def test_apps_sync_ssh_backfill(self):
        # Parity item 68: the fresh-install SSH backfill ran only
        # on Linux. A VM whose finish never wrote
        # guest-ssh-<vm>.conf (older GoldenGate finish, or a root
        # imported from Linux) still records its account in
        # fresh-install-<vm>.state; the Windows daemon endpoint
        # and `lsm apps-sync` reported it not connected (or fell
        # through to the environment route) while Linux synced
        # it. The shared route resolution now backfills, strictly
        # per-VM.
        sync = read("src/lsm-runtime/src/guest_app_sync_linux.cpp")
        self.assertIn("Parity item 68", sync)
        self.assertIn("lsm/fresh_install.hpp", sync)
        self.assertIn(
            "load_or_backfill_guest_ssh_config(root, vm_name, cfg)",
            sync)
        self.assertNotIn(
            "load_guest_ssh_config(root, vm_name, cfg)", sync)
        header = read(
            "src/lsm-runtime/include/lsm/guest_app_sync.hpp")
        self.assertIn("parity item 68", header)
        self.assertNotIn("without the Linux fresh-install "
                         "backfill", header)
        daemon = read("src/lsm-runtime/src/lsmd.cpp")
        self.assertNotIn("the fresh-install backfill is not",
                         daemon)
        tests = read("tests/lsm_guest_app_sync_tests.cpp")
        self.assertIn("Parity item 68", tests)
        self.assertIn(
            "68. \u2705 Windows app sync runs the "
            "fresh-install SSH backfill",
            self.parity)
        self.assertIn("parity item 68", self.docs)

    def test_setup_progress_stage_contract(self):
        # User report 2026-12-26: the Manager sat at "Stage 1/10
        # Checking this computer" for the whole fresh install
        # while the guest was already copying the installer. The
        # Windows provisioner never advanced snap_.stage/stage_index
        # and to_json() omitted the stage fields the setup UI
        # renders (it defaults to stage 1 when they are absent),
        # unlike Linux. Pin the mapping and the full contract.
        prov = read("src/lsm-runtime/src/provisioner.cpp")
        self.assertIn("void stage_for(ProvState s", prov)
        for token in ('stage = "installer-prep"; index = 4',
                      'stage = "macos-install"; index = 5',
                      'stage = "done"; index = 10'):
            self.assertIn(token, prov)
        self.assertIn("stage_for(s, title, stage, index)", prov)
        # The JSON itself is the shared header since
        # parity item 96; pin the fields there and
        # the provisioner's use of it.
        self.assertIn("setup_progress_json(a)", prov)
        header = read(
            "src/lsm-runtime/include/lsm/"
            "setup_progress_answers.hpp")
        for field in ('\\"stage_index\\":', '\\"stage_total\\":',
                      '\\"stage_name\\":', '\\"current_activity\\":',
                      '\\"bytes_done\\":', '\\"input_locked\\":',
                      '\\"qemu_visible\\":', '\\"started_at\\":',
                      '\\"stage_started_at\\":', '\\"vm_name\\":'):
            self.assertIn(field, header)

    def test_hidden_apps_legacy_claim(self):
        # Parity item 69: the per-VM hidden-apps list (item 19)
        # was migrated from the legacy shared hidden-apps.txt by
        # copying it into whichever VM was served, with no owner
        # recorded and the legacy file left in place, so every VM
        # served later copied it too and one VM's removed apps
        # stayed hidden in all of them. The legacy list is now
        # claimed once (recorded owner, or the legacy app-library
        # owner), like recent-apps (item 59).
        daemon = read("src/lsm-runtime/src/lsmd.cpp")
        self.assertIn("lsm/hidden_apps.hpp", daemon)
        self.assertIn("hidden_apps_legacy_claimable(", daemon)
        self.assertIn("hidden_apps_should_migrate(", daemon)
        cleanup = read(
            "src/lsm-runtime/include/lsm/"
            "vm_delete_state_cleanup.hpp")
        self.assertIn("hidden_apps_legacy_removable(", cleanup)
        self.assertNotIn("config\\\\hidden-apps", daemon)
        header = read(
            "src/lsm-runtime/include/lsm/hidden_apps.hpp")
        self.assertIn("Parity item 69", header)
        self.assertIn(".hidden-apps-legacy-owner", header)
        tests = read("tests/lsm_hidden_apps_tests.cpp")
        self.assertIn("Parity item 69", tests)
        cmake = read("tests/CMakeLists.txt")
        self.assertEqual(cmake.count("lsm_hidden_apps_tests"), 10)
        self.assertIn(
            "69. \u2705 Windows legacy hidden-apps list is "
            "claimed once",
            self.parity)
        self.assertIn("parity item 69", self.docs)

    def test_manager_window_size_env(self):
        # Parity item 70: the Linux Manager honours
        # LSM_MANAGER_WIDTH / LSM_MANAGER_HEIGHT for its initial
        # window size, but the Windows WebView2 Manager always
        # opened at a fixed 1280x820. It now reads
        # WSM_MANAGER_WIDTH / WSM_MANAGER_HEIGHT first with the
        # LSM_* spellings as aliases, through the shared
        # decision header.
        launcher = read(
            "src/lsm-runtime/src/lsm_manager_launcher.cpp")
        self.assertIn("lsm/manager_window_size.hpp", launcher)
        self.assertIn("manager_window_size(", launcher)
        for name in ("WSM_MANAGER_WIDTH", "LSM_MANAGER_WIDTH",
                     "WSM_MANAGER_HEIGHT", "LSM_MANAGER_HEIGHT"):
            self.assertIn(name, launcher)
        self.assertNotIn("int w = 1280, h = 820;", launcher)
        header = read(
            "src/lsm-runtime/include/lsm/"
            "manager_window_size.hpp")
        self.assertIn("Parity item 70", header)
        linux = read("src/lsm-manager-app/main.cpp")
        self.assertIn(
            'qEnvironmentVariableIntValue("LSM_MANAGER_WIDTH")',
            linux)
        self.assertIn(
            'qEnvironmentVariableIntValue("LSM_MANAGER_HEIGHT")',
            linux)
        tests = read("tests/lsm_manager_window_size_tests.cpp")
        self.assertIn("Parity item 70", tests)
        cmake = read("tests/CMakeLists.txt")
        self.assertEqual(
            cmake.count("lsm_manager_window_size_tests"), 10)
        self.assertIn(
            "70. \u2705 Windows Manager window size follows "
            "the environment",
            self.parity)
        self.assertIn("parity item 70", self.docs)

    def test_goldengate_kit_update_and_driver_env(self):
        # Parity item 71: goldengate-install.sh rebuilds a stale
        # installer kit automatically when LSM_GG_KIT_UPDATE_CMD
        # is set (never in check mode) and rechecks it; the
        # Windows ps1 stopped at the stale error even with the
        # command set. The shared Python boot driver / kit
        # checker also read LSM_GG_* only, so WSM_GG_DISPLAY /
        # WSM_GG_CPUS / ... set for a direct ps1 run never
        # reached them. The ps1 now runs WSM_GG_KIT_UPDATE_CMD
        # (LSM_ alias) like Linux and mirrors every non-empty
        # WSM_GG_* onto LSM_GG_* for its children.
        ps1 = read("scripts/goldengate-install.ps1")
        self.assertIn('Env-First "WSM_GG_KIT_UPDATE_CMD"', ps1)
        self.assertIn('"LSM_GG_KIT_UPDATE_CMD"', ps1)
        self.assertIn("did not produce a current image", ps1)
        self.assertIn("Golden Gate installer kit updated.", ps1)
        self.assertIn('Get-ChildItem Env:', ps1)
        self.assertIn('$entry.Name -like "WSM_GG_*"', ps1)
        self.assertIn('"LSM_" + $entry.Name.Substring(4)', ps1)
        self.assertIn("$env:WSM_GG_ACCOUNT_PAYLOAD", ps1)
        # Linux keeps its own spelling and behaviour.
        sh = read("packaging/linux/goldengate-install.sh")
        self.assertIn("LSM_GG_KIT_UPDATE_CMD", sh)
        self.assertNotIn("WSM_GG_KIT_UPDATE_CMD", sh)
        driver = read("packaging/linux/goldengate-boot-install.py")
        self.assertIn('os.environ.get("LSM_GG_DISPLAY")', driver)
        self.assertIn(
            "goldengate kit update env mirror OK", self.ci)
        self.assertIn(
            "71. \u2705 Windows Golden Gate kit update command "
            "and driver env",
            self.parity)
        self.assertIn("parity item 71", self.docs)

    def test_share_cli_note_follows_served_vm(self):
        # Parity item 72: the daemon serves/mounts its pinned VM
        # (item 52), but `lsm share add|remove` named the daemon's
        # VM from a fresh selected-vm resolution, so after
        # selecting another VM its mount note was backwards. It
        # now reads the served VM from GET /api/vms (quietly; no
        # daemon falls back to the resolution the next start
        # serves), like the Manager password target (item 56).
        self.assertIn('#include "lsm/served_vm.hpp"', self.cli)
        self.assertIn(
            'daemon_http("GET", "/api/vms", "", vms_body, true)',
            self.cli)
        self.assertIn("shared_folder_daemon_vm(", self.cli)
        self.assertIn("shared_folder_cli_note(vm, daemon_vm)",
                      self.cli)
        self.assertNotIn(
            "const std::string daemon_vm = "
            "lsm::core::resolve_vm_name();", self.cli)
        header = read("src/lsm-runtime/include/lsm/served_vm.hpp")
        self.assertIn("Parity item 72", header)
        self.assertIn("shared_folder_daemon_vm", header)
        tests = read("tests/lsm_served_vm_tests.cpp")
        self.assertIn("Parity item 72", tests)
        self.assertIn(
            "72. \u2705 Windows share CLI note follows the "
            "served VM", self.parity)
        self.assertIn("parity item 72", self.docs)

    def test_guest_ssh_cli_target_follows_served_vm(self):
        # Parity item 73: `lsm guest-session` and the SSH route
        # of `lsm guest-agent install` took their SSH port (and
        # best-effort QMP hostfwd target) from a fresh
        # selected-vm resolution, so after selecting another VM
        # they SSHed to the selected-but-not-served VM's port
        # while the daemon's guest-session status/verify used
        # the pinned served VM's. The target now comes from
        # GET /api/vms (quietly), an explicit WSM_VM_NAME /
        # LSM_VM_NAME still wins, and no daemon answer falls
        # back to the resolution.
        self.assertIn("guest_ssh_target_vm()", self.cli)
        self.assertEqual(
            self.cli.count("guest_qmp_client(root, ssh_vm)"), 2)
        self.assertIn(
            'daemon_http("GET", "/api/vms", "", vms_body, true)',
            self.cli)
        self.assertIn("lsm::runtime::guest_ssh_target_vm(", self.cli)
        self.assertNotIn(
            '"vms" / lsm::core::resolve_vm_name() / "vm.toml"',
            self.cli)
        header = read("src/lsm-runtime/include/lsm/served_vm.hpp")
        self.assertIn("Parity item 73", header)
        self.assertIn("guest_ssh_target_vm", header)
        tests = read("tests/lsm_served_vm_tests.cpp")
        self.assertIn("Parity item 73", tests)
        self.assertIn(
            "73. \u2705 Windows guest SSH CLI target follows the "
            "served VM", self.parity)
        self.assertIn("parity item 73", self.docs)

    def test_apps_sync_cli_target_follows_served_vm(self):
        # Parity item 74: `lsm apps-sync` took its SSH route
        # and per-VM library from a fresh selected-vm
        # resolution, so after selecting another VM it could
        # file the still-served guest's apps under the selected
        # VM. The target now comes from GET /api/vms (quietly),
        # an explicit WSM_VM_NAME / LSM_VM_NAME still wins, and
        # no daemon answer falls back to the resolution.
        self.assertIn("lsm::runtime::apps_sync_target_vm(", self.cli)
        self.assertIn("cli_apps_registry_for(vm)", self.cli)
        header = read("src/lsm-runtime/include/lsm/served_vm.hpp")
        self.assertIn("Parity item 74", header)
        self.assertIn("apps_sync_target_vm", header)
        tests = read("tests/lsm_served_vm_tests.cpp")
        self.assertIn("Parity item 74", tests)
        self.assertIn(
            "74. \u2705 Windows apps-sync CLI target follows the "
            "served VM", self.parity)
        self.assertIn("parity item 74", self.docs)

    def test_app_library_cli_target_follows_served_vm(self):
        # Parity item 75: `lsm apps`, `app-shortcut`, `import`,
        # `open` and `relink-shortcuts` opened the per-VM
        # library of a fresh selected-vm resolution, while
        # apps-sync (item 74) and the daemon use the pinned
        # served VM's library, so after selecting another VM
        # `lsm apps` listed the wrong library and
        # `app-shortcut` demanded an apps-sync that had just
        # filed the app under the served VM. The target now
        # comes from GET /api/vms (quietly), an explicit
        # WSM_VM_NAME / LSM_VM_NAME still wins, no daemon
        # answer falls back to the resolution, and shortcuts
        # embed that same VM.
        self.assertIn("lsm::runtime::app_library_target_vm(",
                      self.cli)
        # Five call sites since parity
        # item 155 merged the import
        # and open handlers into one.
        self.assertEqual(
            self.cli.count("cli_app_library_vm()"), 5)
        self.assertNotIn("cli_apps_registry()", self.cli)
        self.assertNotIn(
            "create_app_desktop_shortcut(\n"
            "                info.name, info.id, ico, out,\n"
            "                lsm::core::resolve_vm_name())",
            self.cli)
        header = read("src/lsm-runtime/include/lsm/served_vm.hpp")
        self.assertIn("Parity item 75", header)
        self.assertIn("app_library_target_vm", header)
        tests = read("tests/lsm_served_vm_tests.cpp")
        self.assertIn("Parity item 75", tests)
        self.assertIn(
            "75. \u2705 Windows app-library CLI target follows "
            "the served VM", self.parity)
        self.assertIn("parity item 75", self.docs)

    def test_agent_iso_cli_target_follows_served_vm(self):
        # Parity item 76: `lsm agent-iso` handed agent-iso.ps1
        # a fresh selected-vm resolution while the daemon's
        # /api/vm/agent-iso defaults to the pinned served VM,
        # so after selecting another VM the CLI (and
        # guest-agent install's ISO staging) built/mounted the
        # selected-but-not-served VM's ISO. The target now
        # comes from GET /api/vms (quietly), an explicit
        # WSM_VM_NAME / LSM_VM_NAME still wins, and no daemon
        # answer falls back to the resolution.
        self.assertIn("lsm::runtime::agent_iso_target_vm(",
                      self.cli)
        self.assertIn(
            'SetEnvironmentVariableA("WSM_VM_NAME", '
            'target_vm.c_str())', self.cli)
        self.assertIn(
            'SetEnvironmentVariableA("LSM_VM_NAME", '
            'target_vm.c_str())', self.cli)
        self.assertNotIn(
            'SetEnvironmentVariableA("WSM_VM_NAME", '
            'lsm::core::resolve_vm_name().c_str())', self.cli)
        self.assertNotIn(
            'SetEnvironmentVariableA("LSM_VM_NAME", '
            'lsm::core::resolve_vm_name().c_str())', self.cli)
        header = read("src/lsm-runtime/include/lsm/served_vm.hpp")
        self.assertIn("Parity item 76", header)
        self.assertIn("agent_iso_target_vm", header)
        tests = read("tests/lsm_served_vm_tests.cpp")
        self.assertIn("Parity item 76", tests)
        self.assertIn(
            "76. \u2705 Windows agent-iso CLI target follows "
            "the served VM", self.parity)
        self.assertIn("parity item 76", self.docs)

    def test_display_backend_cli_and_endpoint(self):
        # Parity item 77: Linux `lsm display-backend` +
        # GET/POST /api/settings/display-backend had no Windows
        # counterpart (unknown command / 404); only the per-VM
        # settings form knew rootless_backend. Both now answer
        # with the Linux shape, auto = DirectComposition,
        # x11/wayland the settings form's 409, else the Linux
        # 400, through the shared header.
        self.assertIn('cmd == "display-backend"', self.cli)
        self.assertIn('"/api/settings/display-backend"', self.cli)
        self.assertIn(
            "Error: display backend must be auto, x11 ", self.cli)
        self.assertIn(
            'path == "/api/settings/display-backend"', self.daemon)
        self.assertIn("display_backend_windows_decision(",
                      self.daemon)
        self.assertNotIn("display-backend` is Linux-only",
                         self.docs)
        header = read(
            "src/lsm-runtime/include/lsm/display_backend.hpp")
        self.assertIn("Parity item 77", header)
        self.assertIn("display_backend_windows_decision", header)
        tests = read("tests/lsm_display_backend_tests.cpp")
        self.assertIn("Parity item 77", tests)
        self.assertIn(
            "77. \u2705 Windows display-backend CLI and endpoint",
            self.parity)
        self.assertIn("parity item 77", self.docs)


    def test_vm_delete_cli_follows_linux_contract(self):
        # Parity item 78: Windows `lsm vm delete` silently
        # ignored --stop (and every unknown argument), never
        # delegated to the running daemon, removed only part
        # of the per-VM state offline, and refused a missing
        # --confirm instead of Linux's terminal prompt.
        self.assertIn("vm_delete_cli_parse_args(", self.cli)
        self.assertIn("vm_delete_cli_confirm_decision(", self.cli)
        self.assertIn('"/api/vm/delete?name="', self.cli)
        self.assertIn("vm_delete_cli_daemon_body(", self.cli)
        self.assertIn("vm_delete_cli_offline_decision(", self.cli)
        self.assertIn("vm_delete_state_cleanup(", self.cli)
        self.assertIn("vm_delete_state_cleanup(", self.daemon)
        self.assertIn("vm_delete_selected_fixup(", self.cli)
        self.assertIn("vm_delete_selected_fixup(", self.daemon)
        self.assertIn("lsm vm delete <name> --confirm <name> [--stop]",
                      self.cli)
        header = read(
            "src/lsm-runtime/include/lsm/vm_delete_cleanup.hpp")
        self.assertIn("Parity item 78", header)
        self.assertIn("unknown vm delete argument", header)
        cleanup = read(
            "src/lsm-runtime/include/lsm/"
            "vm_delete_state_cleanup.hpp")
        self.assertIn("Parity item 78", cleanup)
        tests = read("tests/lsm_shared_folders_tests.cpp")
        self.assertIn("parity item 78", tests)
        self.assertIn(
            "78. \u2705 Windows `vm delete` CLI follows the Linux "
            "contract", self.parity)
        self.assertIn("parity item 78", self.docs)

    def test_vm_origin_recorded_and_reported(self):
        # Parity item 79: no Windows import route recorded the
        # VM origin and the settings JSON hardcoded
        # import.origin "unknown", so the Manager always showed
        # "Origin unknown" instead of the Linux fresh/imported
        # session note; /api/disk/import also lacked Linux's
        # imported_state_recorded.
        self.assertIn("load_vm_origin(", self.daemon)
        self.assertIn(
            "mark_imported_install(\n"
            "                      lsm_root, name",
            self.daemon)
        self.assertIn("mark_imported_install(\n                    lsm_root, current_vm",
                      self.daemon)
        # The field itself moved to the shared
        # disk_answers.hpp (parity item 121).
        self.assertIn("disk_import_answer_json(",
                      self.daemon)
        self.assertIn(
            "imported_state_recorded",
            read("src/lsm-runtime/include/lsm/"
                 "disk_answers.hpp"))
        self.assertNotIn('"origin\\":\\"unknown\\"', self.daemon)
        self.assertIn("mark_imported_install(root, o.dest_name", self.cli)
        self.assertIn("mark_imported_install(root, lsm::core::resolve_vm_name()",
                      self.cli)
        self.assertIn("imported-disk state not recorded", self.cli)
        header = read("src/lsm-runtime/include/lsm/vm_origin.hpp")
        self.assertIn("Parity item 79", header)
        self.assertIn("vm_origin_report", header)
        self.assertIn("mark_imported_allowed", header)
        tests = read("tests/lsm_fresh_install_tests.cpp")
        self.assertIn("parity item 79", tests)
        self.assertIn(
            "79. \u2705 Windows records and reports the VM origin",
            self.parity)
        self.assertIn("parity item 79", self.docs)

    def test_setup_progress_cli_matches_linux(self):
        # Parity item 80: Windows setup-progress dumped the raw
        # progress JSON and decided failure by "failed":true,
        # which the provisioner progress JSON never emits
        # (state:"failed"), so a failed fresh install exited 0.
        self.assertIn("setup_progress_cli_format(body)", self.cli)
        self.assertIn("setup_progress_cli_exit_code(body, watch)",
                      self.cli)
        self.assertIn("lsmd is not running; start it with: ",
                      self.cli)
        self.assertNotIn('body.find("\\"failed\\":true")', self.cli)
        linux_cli = read("src/lsm-runtime/src/lsm_cli_linux.cpp")
        self.assertIn("setup_progress_cli_format(j)", linux_cli)
        self.assertIn("setup_progress_cli_exit_code(j,watch)",
                      linux_cli)
        header = read(
            "src/lsm-runtime/include/lsm/setup_progress_cli.hpp")
        self.assertIn("Parity item 80", header)
        self.assertIn("setup_progress_cli_format", header)
        tests = read("tests/lsm_setup_progress_cli_tests.cpp")
        self.assertIn("parity item 80", tests)
        self.assertIn(
            "80. \u2705 Windows `setup-progress` CLI follows the "
            "Linux report", self.parity)
        self.assertIn("parity item 80", self.docs)

    def test_import_clis_mount_agent_iso_like_linux(self):
        # Parity item 81: Windows disk/vm import only printed
        # the mount command (a pre-agent-iso.ps1 leftover);
        # Linux mounts automatically, daemon routes already did.
        self.assertIn("disk_import_agent_iso_should_mount",
                      self.cli)
        self.assertIn("vm_import_agent_iso_should_mount", self.cli)
        self.assertIn('run_agent_iso_for_vm(\n            "mount", '
                      'lsm::core::resolve_vm_name())', self.cli)
        self.assertIn('run_agent_iso_for_vm("mount", o.dest_name)',
                      self.cli)
        self.assertNotIn("Guest-agent ISO: run 'lsm agent-iso "
                         "mount'", self.cli)
        linux_cli = read("src/lsm-runtime/src/lsm_cli_linux.cpp")
        self.assertIn("disk_import_agent_iso_should_mount",
                      linux_cli)
        self.assertIn("vm_import_agent_iso_should_mount",
                      linux_cli)
        header = read("src/lsm-runtime/include/lsm/"
                      "import_agent_iso_cli.hpp")
        self.assertIn("Parity item 81", header)
        self.assertIn("disk_import_agent_iso_next_message", header)
        tests = read("tests/lsm_import_agent_iso_cli_tests.cpp")
        self.assertIn("parity item 81", tests)
        self.assertIn(
            "81. \u2705 Windows import CLIs mount the guest-agent "
            "ISO", self.parity)
        self.assertIn("parity item 81", self.docs)

    def test_usb_attach_error_recorded_and_shown(self):
        # Parity item 82: the Windows daemon retried a failed USB
        # attach silently (no usb_errors, no "error" field), so
        # the Manager row / `lsm usb list` never said why a
        # selected device was not connected; the CLI also ignored
        # vm_running and claimed only Apple/Bluetooth are listed.
        self.assertIn("usb_errors", self.daemon)
        self.assertIn("usb_cli_windows_attach_error", self.daemon)
        self.assertIn('usb_errors.erase(key)', self.daemon)
        self.assertNotIn("LSM will keep retrying", self.daemon)
        self.assertIn("usb_cli_list_footer(json)", self.cli)
        self.assertIn("No USB devices found (hubs are not listed)",
                      self.cli)
        self.assertNotIn("No Apple or Bluetooth", self.cli)
        self.assertIn("attach <key|vvvv:pppp|bus:address>", self.cli)
        header = read("src/lsm-runtime/include/lsm/usb_cli.hpp")
        self.assertIn("Parity item 82", header)
        tests = read("tests/lsm_usb_cli_tests.cpp")
        self.assertIn("Parity item 82", tests)
        self.assertIn(
            "82. \u2705 Windows USB attach failures are recorded "
            "and shown", self.parity)
        self.assertIn("parity item 82", self.docs)

    def test_launch_cli_target_follows_named_or_served_vm(self):
        # Parity item 83: `lsm launch` posted /api/apps/launch
        # with no VM, silently ignoring an explicit
        # WSM_VM_NAME / LSM_VM_NAME and launching the served
        # VM's copy of the app, while `lsm apps` (item 75)
        # listed the named VM's library and its shortcut got
        # the daemon's 409. The target now follows the item
        # 73-76 rule and always rides in the path like Linux.
        self.assertIn("lsm::runtime::launch_target_vm(", self.cli)
        self.assertIn("lsm::runtime::launch_cli_path(cli_launch_vm())",
                      self.cli)
        self.assertNotIn('daemon_http("POST", "/api/apps/launch",',
                         self.cli)
        header = read("src/lsm-runtime/include/lsm/served_vm.hpp")
        self.assertIn("Parity item 83", header)
        self.assertIn("launch_target_vm", header)
        self.assertIn("launch_cli_path", header)
        tests = read("tests/lsm_served_vm_tests.cpp")
        self.assertIn("Parity item 83", tests)
        self.assertIn(
            "83. \u2705 Windows `launch` CLI target follows the "
            "named/served VM", self.parity)
        self.assertIn("parity item 83", self.docs)

    def test_runtime_start_cli_runs_picker_autoboot_guard(self):
        # Parity item 84: item 67 guarded the daemon start
        # paths, but a plain `lsm runtime start <vm>`
        # passthrough ran no OpenCore picker auto-boot guard
        # on Windows, while the Linux CLI runs it before
        # handing `start` to reims-ctl -- a VM left at the
        # offline-repair temporary picker value sat at the
        # picker forever.
        self.assertIn(
            "lsm::runtime::picker_autoboot_cli_start_target(args)",
            self.cli)
        self.assertIn("lsm::runtime::opencore_ensure_autoboot(",
                      self.cli)
        self.assertIn("picker_autoboot_cli_failure_message",
                      self.cli)
        header = read(
            "src/lsm-runtime/include/lsm/picker_autoboot.hpp")
        self.assertIn("Parity item 84", header)
        self.assertIn("picker_autoboot_cli_start_target", header)
        tests = read("tests/lsm_shared_folders_tests.cpp")
        self.assertIn("item 84", tests)
        self.assertIn(
            "84. \u2705 Windows `runtime start` CLI runs the "
            "picker auto-boot guard", self.parity)
        self.assertIn("parity item 84", self.docs)

    def test_qmp_type_cli_matches_linux(self):
        # Parity item 85: Linux `lsm qmp-type` joins every
        # argument with single spaces and types it exactly as
        # given, exit code = typing result. Windows sent Ctrl+C
        # first, typed only argv[2] plus a newline, dropped
        # later words, and claimed success (exit 0) even when
        # QMP was unreachable; usage omitted the qmp commands.
        self.assertIn("lsm::runtime::qmp_type_cli_text(args)",
                      self.cli)
        # Item 190 inverted the usage pin: no dedicated
        # qmp-type usage line (Linux falls through to the
        # generic usage print, exit 2).
        self.assertNotIn("qmp_type_cli_usage", self.cli)
        self.assertIn("qmp_type_cli_failure_message", self.cli)
        self.assertNotIn("Cleared prompt and typed command",
                         self.cli)
        self.assertIn("lsm qmp-type <text>", self.cli)
        header = read(
            "src/lsm-runtime/include/lsm/qmp_type_cli.hpp")
        self.assertIn("Parity item 85", header)
        self.assertIn("qmp_type_cli_text", header)
        tests = read("tests/lsm_qmp_type_cli_tests.cpp")
        self.assertIn("item 85", tests)
        self.assertIn(
            "85. \u2705 Windows `qmp-type` CLI follows the "
            "Linux contract", self.parity)
        self.assertIn("parity item 85", self.docs)

    def test_app_install_status_names_vm(self):
        # Parity item 86: Linux install/add-builtin answers
        # carry vm_name (400 path is required on empty body)
        # and install/status reports vm_name, which the
        # Manager uses to keep another VM's job out of the
        # selected library. Windows omitted vm_name from
        # both, so that guard never fired there.
        self.assertIn("app_install_start_json(job, current_vm)",
                      self.daemon)
        self.assertIn("app_install_path_required_json",
                      self.daemon)
        installer = read(
            "src/lsm-runtime/src/app_installer.cpp")
        self.assertIn("app_install_status_json(f)", installer)
        self.assertIn("f.vm_name = vm_name_", installer)
        header = read(
            "src/lsm-runtime/include/lsm/"
            "app_install_status.hpp")
        self.assertIn("Parity item 86", header)
        self.assertIn("app_install_status_json", header)
        tests = read("tests/lsm_app_install_status_tests.cpp")
        self.assertIn("item 86", tests)
        self.assertIn(
            "86. \u2705 Windows app-install job answers name "
            "their VM", self.parity)
        self.assertIn("parity item 86", self.docs)

    def test_app_launch_answer_names_vm(self):
        # Parity item 87: the Linux launch answer carries
        # vm_name plus the queued-launch starting hint the
        # Manager toasts, and an unregistered app is a 409
        # naming the VM. Windows omitted vm_name, never
        # sent the starting hint, and answered 404
        # "App not found".
        self.assertIn("app_launch_success_json(", self.daemon)
        self.assertIn("app_launch_hint(", self.daemon)
        self.assertIn("app_launch_not_registered_error(",
                      self.daemon)
        self.assertNotIn('"App not found"', self.daemon)
        linux = read("src/lsm-runtime/src/lsmd_linux.cpp")
        self.assertIn("app_launch_success_json(name,hint)",
                      linux)
        self.assertIn("app_launch_starting_hint(info.name)",
                      linux)
        header = read(
            "src/lsm-runtime/include/lsm/"
            "app_launch_status.hpp")
        self.assertIn("Parity item 87", header)
        self.assertIn("app_launch_success_json", header)
        tests = read("tests/lsm_app_launch_status_tests.cpp")
        self.assertIn("item 87", tests)
        self.assertIn(
            "87. \u2705 Windows app-launch answer names its "
            "VM", self.parity)
        self.assertIn("parity item 87", self.docs)

    def test_daemon_diagnostic_answers_follow_linux(self):
        # Parity item 88: Linux /api/health carries the
        # real version and platform, and /api/vm/log and
        # /api/vm/cmdline are plain text (200-line tail /
        # raw command). Windows hardcoded version 0.1.0
        # with no platform and wrapped both in JSON.
        self.assertIn("daemon_health_json(", self.daemon)
        self.assertIn("kDaemonVmLogTailLines", self.daemon)
        self.assertIn("kDaemonPlainTextContentType",
                      self.daemon)
        self.assertNotIn('\\"version\\":\\"0.1.0\\"',
                         self.daemon)
        linux = read("src/lsm-runtime/src/lsmd_linux.cpp")
        self.assertIn(
            'daemon_health_json(lsm::kLsmVersion,"linux")',
            linux)
        header = read(
            "src/lsm-runtime/include/lsm/"
            "daemon_diagnostic_answers.hpp")
        self.assertIn("Parity item 88", header)
        self.assertIn("daemon_health_json", header)
        tests = read(
            "tests/lsm_daemon_diagnostic_answers_tests.cpp")
        self.assertIn("item 88", tests)
        self.assertIn(
            "88. \u2705 Windows daemon diagnostic answers "
            "follow the", self.parity)
        self.assertIn("parity item 88", self.docs)

    def test_vm_power_answers_follow_linux(self):
        # Parity item 89: Linux POST /api/vm/start,
        # /api/vm/sleep and /api/vm/stop answer
        # {"ok":true} on success and 409
        # {"ok":false,"error":...} on failure.
        # Windows answered start/stop failures with
        # 500 and a failed sleep with 200
        # {"ok":false} and no error (the pause error
        # was discarded).
        self.assertIn("vm_power_success_json(",
                      self.daemon)
        self.assertIn("vm_power_error_json(",
                      self.daemon)
        self.assertIn("kVmPowerFailureHttpCode",
                      self.daemon)
        self.assertIn("kVmStopFailureError",
                      self.daemon)
        self.assertNotIn(
            '{\\"ok\\":true,\\"state\\":'
            '\\"stopped\\"}', self.daemon)
        linux = read("src/lsm-runtime/src/lsmd_linux.cpp")
        self.assertIn("vm_power_success_json(", linux)
        self.assertIn("kVmSleepFailureError", linux)
        self.assertIn("kVmStopFailureError", linux)
        header = read(
            "src/lsm-runtime/include/lsm/"
            "vm_power_answers.hpp")
        self.assertIn("Parity item 89", header)
        self.assertIn("vm_power_error_json", header)
        tests = read(
            "tests/lsm_vm_power_answers_tests.cpp")
        self.assertIn("item 89", tests)
        self.assertIn(
            "89. \u2705 Windows VM power answers follow "
            "the", self.parity)
        self.assertIn("parity item 89", self.docs)

    def test_usb_attach_answers_follow_linux(self):
        # Parity item 90: Linux POST /api/usb/attach
        # and /api/usb/detach answer the pending/
        # attached/detached success JSON, 404 with
        # the not-found or ambiguous text, and 409
        # not-plugged-in for an absent remembered
        # selection. Windows answered every
        # resolution failure with one 400 "Device
        # unavailable. Refresh the list and start
        # macOS." and never accepted "bus:address".
        self.assertIn("usb_attach_pending_json(",
                      self.daemon)
        self.assertIn("usb_not_found_error(",
                      self.daemon)
        self.assertIn("usb_ambiguous_error(",
                      self.daemon)
        self.assertIn("kUsbNotPluggedInError",
                      self.daemon)
        self.assertNotIn("Device unavailable",
                         self.daemon)
        linux = read("src/lsm-runtime/src/lsmd_linux.cpp")
        self.assertIn("usb_attach_pending_json(",
                      linux)
        self.assertIn("usb_not_found_error(", linux)
        self.assertIn("kUsbResolveFailureHttpCode",
                      linux)
        header = read(
            "src/lsm-runtime/include/lsm/"
            "usb_daemon_answers.hpp")
        self.assertIn("Parity item 90", header)
        self.assertIn("usb_error_json", header)
        tests = read(
            "tests/lsm_usb_daemon_answers_tests.cpp")
        self.assertIn("item 90", tests)
        self.assertIn(
            "90. \u2705 Windows USB attach/detach "
            "answers follow the", self.parity)
        self.assertIn("parity item 90", self.docs)

    def test_app_import_is_the_install_job(self):
        # Parity item 91: Linux POST /api/apps/import
        # is the same install job as /api/apps/install
        # (job + vm_name start answer, progress on
        # /api/apps/install/status, 400 invalid VM
        # name before 400 path is required). Windows
        # ran import synchronously: host-side register
        # only, a Start-menu shortcut, and an
        # {"ok":true,"id":...,"name":...} answer with
        # no job to poll and nothing installed into
        # macOS.
        self.assertIn("app_install_endpoint(path)",
                      self.daemon)
        self.assertIn("app_install_invalid_vm_json()",
                      self.daemon)
        self.assertNotIn("register_app(app_path",
                         self.daemon)
        self.assertNotIn('path == "/api/apps/import"',
                         self.daemon)
        linux = read("src/lsm-runtime/src/lsmd_linux.cpp")
        self.assertIn("app_install_endpoint(path)", linux)
        self.assertIn("app_install_endpoint_builtin(path)",
                      linux)
        header = read(
            "src/lsm-runtime/include/lsm/"
            "app_install_status.hpp")
        self.assertIn("Parity item 91", header)
        self.assertIn('"/api/apps/import"', header)
        tests = read(
            "tests/lsm_app_install_status_tests.cpp")
        self.assertIn("item 91", tests)
        self.assertIn(
            "91. \u2705 Windows app import is the "
            "install job", self.parity)
        self.assertIn("parity item 91", self.docs)

    def test_window_list_answers_follow_linux(self):
        # Parity item 92: Linux GET /api/windows and
        # its /api/stream/windows alias answer the
        # same window-summary array (window_id,
        # title, geometry, focus, frames_presented,
        # scale fields, titles escaped), empty
        # outside window mode, while the rootless
        # windows are hidden, or while the guest
        # bridge is not connected for the named VM.
        # Windows answered a smaller id/frames shape
        # with the title interpolated unescaped,
        # ignored the named VM and display mode, and
        # answered the alias with streamer debug
        # JSON.
        self.assertIn("window_list_endpoint(path)",
                      self.daemon)
        self.assertIn("window_list_shown(",
                      self.daemon)
        self.assertIn("window_list_json(entries)",
                      self.daemon)
        self.assertNotIn("streamer.debug_json()",
                         self.daemon)
        self.assertNotIn('path == "/api/windows"',
                         self.daemon)
        linux = read("src/lsm-runtime/src/lsmd_linux.cpp")
        self.assertIn("window_list_endpoint(path)", linux)
        self.assertIn("window_list_shown(", linux)
        self.assertIn("window_list_json(entries)", linux)
        header = read(
            "src/lsm-runtime/include/lsm/"
            "window_list_answers.hpp")
        self.assertIn("Parity item 92", header)
        self.assertIn('"/api/stream/windows"', header)
        tests = read(
            "tests/lsm_window_list_answers_tests.cpp")
        self.assertIn("item 92", tests)
        self.assertIn(
            "92. \u2705 Windows window list answers "
            "follow the Linux", self.parity)
        self.assertIn("parity item 92", self.docs)

    def test_stream_status_answers_follow_linux(self):
        # Parity item 93: Linux GET /api/stream/status
        # answers guest_connected, compositor_running,
        # display_mode, rootless_visible, the rootless
        # backend/scale fields, agent_version,
        # presented totals/fps, the guest-bridge and
        # guest-agent counters, physical_input and
        # monitors. Windows answered only its streamer
        # shape (watching/launching/windows/frames/
        # transport), so the Linux diagnostic fields
        # were absent even though the Windows guest
        # bridge/compositor track the same counters.
        self.assertIn("stream_status_json(st)",
                      self.daemon)
        self.assertIn("stream_presented_fps(",
                      self.daemon)
        self.assertIn("guest_bridge.agent_version()",
                      self.daemon)
        linux = read("src/lsm-runtime/src/lsmd_linux.cpp")
        self.assertIn("stream_status_json(st)", linux)
        self.assertIn("stream_presented_fps(", linux)
        header = read(
            "src/lsm-runtime/include/lsm/"
            "stream_status_answers.hpp")
        self.assertIn("Parity item 93", header)
        self.assertIn("/api/stream/status", header)
        tests = read(
            "tests/lsm_stream_status_answers_tests.cpp")
        self.assertIn("item 93", tests)
        self.assertIn(
            "93. \u2705 Windows stream status answers "
            "follow the Linux", self.parity)
        self.assertIn("parity item 93", self.docs)

    def test_vm_status_answers_follow_linux(self):
        # Parity item 94: Linux GET
        # /api/vm/status?name=<vm> answers that VM's
        # own state/vm_name/current/installed/pid/
        # exit_code/uptime_ms/qmp_reachable/
        # guest_connected/open_windows/last_error/
        # qemu_log_tail/vcpus/ram_mb/working_set_mb/
        # platform (invalid name a 400), and the
        # Manager asks for the selected VM by name.
        # Windows ignored the name and always answered
        # the served VM's status without vm_name/
        # current/installed/platform, so selecting
        # another VM showed the served VM's state and
        # memory as the selected VM's.
        self.assertIn("vm_status_json(vs, extra)",
                      self.daemon)
        self.assertIn('query_get(query, "name")',
                      self.daemon)
        self.assertIn("vm_status_state(",
                      self.daemon)
        linux = read("src/lsm-runtime/src/lsmd_linux.cpp")
        self.assertIn("vm_status_json(vs)", linux)
        self.assertIn("vm_status_state(", linux)
        header = read(
            "src/lsm-runtime/include/lsm/"
            "vm_status_answers.hpp")
        self.assertIn("Parity item 94", header)
        self.assertIn("/api/vm/status", header)
        tests = read(
            "tests/lsm_vm_status_answers_tests.cpp")
        self.assertIn("item 94", tests)
        self.assertIn(
            "94. \u2705 Windows VM status answers "
            "follow the Linux", self.parity)
        self.assertIn("parity item 94", self.docs)

    def test_vm_list_state_follows_linux(self):
        # Parity item 95: Linux GET /api/vms and
        # GET /api/vm/settings report a running VM
        # without its desktop window as
        # running_headless (settings also carries
        # headless:true), which the Manager renders
        # as "Running headless (rootless apps)".
        # Windows always answered "running" and
        # hardcoded headless:false, so a WindowMode
        # VM was shown as "Running with desktop
        # window".
        self.assertIn(
            "lsm::runtime::vm_list_json(current_vm,",
            self.daemon)
        self.assertIn("vm_run_state(running, headless)",
                      self.daemon)
        self.assertNotIn('"headless":false',
                         self.daemon)
        self.assertNotIn('\\"headless\\":false',
                         self.daemon)
        linux = read("src/lsm-runtime/src/lsmd_linux.cpp")
        self.assertIn(
            "lsm::runtime::vm_list_json(cfg.name,entries)",
            linux)
        self.assertIn("vm_run_state(running,headless)",
                      linux)
        header = read(
            "src/lsm-runtime/include/lsm/"
            "vm_list_answers.hpp")
        self.assertIn("Parity item 95", header)
        self.assertIn("/api/vms", header)
        self.assertIn("running_headless", header)
        tests = read(
            "tests/lsm_vm_list_answers_tests.cpp")
        self.assertIn("item 95", tests)
        self.assertIn(
            "95. \u2705 Windows VM list/settings state "
            "follows the Linux", self.parity)
        self.assertIn("parity item 95", self.docs)

    def test_setup_progress_follows_linux(self):
        # Parity item 96: Linux GET
        # /api/setup/progress reports fresh and
        # import jobs with stage_percent /
        # indeterminate, vm_exists (any VM with a
        # disk) beside job_vm_exists, and
        # csr_pending_restore, which the Manager
        # reads for the "Temporary SIP relaxation
        # is active" notice. Windows omitted
        # csr_pending_restore (both), origin/phase
        # (fresh) and stage_percent/indeterminate/
        # job_vm_exists/runtime_vm_name (import),
        # and reported vm_exists as the job VM
        # only, so the notice never showed.
        self.assertIn(
            "lsm::runtime::setup_progress_json(a)",
            self.daemon)
        self.assertIn("a.csr_pending_restore = pending",
                      self.daemon)
        self.assertIn("a.runtime_vm_name = current_vm",
                      self.daemon)
        provisioner = read(
            "src/lsm-runtime/src/provisioner.cpp")
        self.assertIn("setup_progress_json(a)",
                      provisioner)
        self.assertIn("a.csr_pending_restore =",
                      provisioner)
        self.assertIn("any_vm_installed(fs::path(root_))",
                      provisioner)
        linux = read("src/lsm-runtime/src/lsmd_linux.cpp")
        self.assertIn(
            "lsm::runtime::setup_progress_json(a)",
            linux)
        linux_prov = read(
            "src/lsm-runtime/src/provisioner_linux.cpp")
        self.assertIn("setup_progress_json(a)",
                      linux_prov)
        header = read(
            "src/lsm-runtime/include/lsm/"
            "setup_progress_answers.hpp")
        self.assertIn("Parity item 96", header)
        self.assertIn("/api/setup/progress", header)
        self.assertIn("csr_pending_restore", header)
        tests = read(
            "tests/lsm_setup_progress_answers_tests.cpp")
        self.assertIn("item 96", tests)
        self.assertIn(
            "96. \u2705 Windows setup progress answers "
            "follow the Linux", self.parity)
        self.assertIn("parity item 96", self.docs)

    def test_setup_progress_import_bytes_done_follows_linux(self):
        # Parity item 182: Linux GET
        # /api/setup/progress measures an import
        # job's bytes_done from the allocated
        # size under its dest_dir when no
        # progress line recorded bytes (the
        # VM-folder and disk-image imports
        # record none), with dest_dir the VM
        # folder or its imported/ subfolder on
        # the disk route. Windows persisted
        # dest_dir but never read it for
        # progress (and set it to the VM folder
        # on both routes), so bytes_done stayed
        # 0 for the whole import.
        self.assertIn(
            "setup_progress_import_bytes_done(", self.daemon)
        self.assertIn("a.bytes_done = bytes_done;",
                      self.daemon)
        self.assertIn(
            "setup_progress_import_dest_dir(", self.daemon)
        linux = read("src/lsm-runtime/src/lsmd_linux.cpp")
        self.assertIn(
            "setup_progress_import_bytes_done(", linux)
        self.assertIn(
            'setup_progress_import_dest_dir("disk"', linux)
        self.assertIn(
            'setup_progress_import_dest_dir("vm"', linux)
        header = read(
            "src/lsm-runtime/include/lsm/"
            "setup_progress_answers.hpp")
        self.assertIn("Parity item 182", header)
        self.assertIn("setup_progress_import_bytes_done",
                      header)
        self.assertIn("setup_progress_import_dest_dir",
                      header)
        self.assertIn("st_blocks", header)
        self.assertIn("GetCompressedFileSizeW", header)
        tests = read(
            "tests/lsm_setup_progress_answers_tests.cpp")
        self.assertIn("item 182", tests)
        self.assertIn(
            "182. \u2705 Windows setup progress import\n"
            "    bytes_done follows the Linux", self.parity)
        self.assertIn("parity item 182", self.docs)

    def test_agent_iso_daemon_repairs_runtime_assets(self):
        # Parity item 183: Linux POST
        # /api/vm/agent-iso repairs the reims
        # runtime assets after name/action
        # validation and before the script
        # lookup for every valid action, status
        # included; a repair failure is 409
        # with the error verbatim. The Windows
        # daemon ran agent-iso.ps1 directly, so
        # a root missing components failed
        # inside the script instead of
        # self-repairing (daemon side of item
        # 179; import-route internal mount
        # untouched).
        self.assertIn(
            "agent_iso_daemon_repairs_runtime_assets(",
            self.daemon)
        self.assertIn("ensure_reims_runtime_assets(",
                      self.daemon)
        self.assertIn(
            "kAgentIsoDaemonRepairFailureHttpCode",
            self.daemon)
        linux = read("src/lsm-runtime/src/lsmd_linux.cpp")
        self.assertIn(
            "agent_iso_daemon_repairs_runtime_assets(",
            linux)
        self.assertIn(
            "kAgentIsoDaemonRepairFailureHttpCode", linux)
        header = read(
            "src/lsm-runtime/include/lsm/"
            "import_agent_iso_cli.hpp")
        self.assertIn("Parity item 183", header)
        self.assertIn(
            "agent_iso_daemon_repairs_runtime_assets",
            header)
        tests = read(
            "tests/lsm_import_agent_iso_cli_tests.cpp")
        self.assertIn("item 183", tests)
        self.assertIn(
            "183. \u2705 Windows agent-iso daemon route\n"
            "    repairs runtime assets like Linux",
            self.parity)
        self.assertIn("parity item 183", self.docs)
        # The Windows CI daemon fixture root is
        # bare, so it is seeded with the four
        # runtime components before the
        # agent-iso status call (item 179
        # fixture rule).
        self.assertIn("Parity item 183: the daemon repairs",
                      self.ci)

    def test_guest_agent_usage_line_follows_linux(self):
        # Parity item 184: Linux answers an
        # unknown or missing guest-agent
        # subcommand with the terse usage
        # line (exit 2); the per-subcommand
        # lines spelling out [--user USER]
        # and [path] already matched. The
        # Windows CLI expanded the top line
        # with those details, so the same
        # typo answered a different line.
        self.assertIn("guest_agent_usage_line()", self.cli)
        self.assertNotIn(
            "usage: lsm guest-agent install|"
            "offline-repair [--user USER]|"
            "btm-profile [path]", self.cli)
        linux = read(
            "src/lsm-runtime/src/lsm_cli_linux.cpp")
        self.assertIn("guest_agent_usage_line()", linux)
        header = read(
            "src/lsm-runtime/include/lsm/"
            "cli_usage_answers.hpp")
        self.assertIn("Parity item 184", header)
        self.assertIn("guest_agent_usage_line", header)
        self.assertIn(
            '"install|offline-repair|btm-profile\\n"',
            header)
        tests = read(
            "tests/lsm_cli_usage_answers_tests.cpp")
        self.assertIn("item 184", tests)
        self.assertIn(
            "184. \u2705 Windows guest-agent usage line\n"
            "    follows the Linux contract",
            self.parity)
        self.assertIn("parity item 184", self.docs)

    def test_vm_usage_line_follows_linux(self):
        # Parity item 185: Linux answers an
        # unknown or missing vm subcommand
        # with the terse usage line (exit
        # 2); the per-subcommand argument
        # details live in the top-level
        # help (Windows now carries the
        # Linux inspect/import/export/
        # delete lines there). The Windows
        # CLI expanded the line into six
        # per-subcommand lines, so the same
        # typo answered different usage.
        self.assertIn("vm_usage_line()", self.cli)
        self.assertNotIn(
            "usage: lsm vm inspect|import <path>",
            self.cli)
        linux = read(
            "src/lsm-runtime/src/lsm_cli_linux.cpp")
        self.assertIn("vm_usage_line()", linux)
        header = read(
            "src/lsm-runtime/include/lsm/"
            "cli_usage_answers.hpp")
        self.assertIn("Parity item 185", header)
        self.assertIn("vm_usage_line", header)
        self.assertIn(
            '"export|delete|sip ...\\n"',
            header)
        tests = read(
            "tests/lsm_cli_usage_answers_tests.cpp")
        self.assertIn("item 185", tests)
        self.assertIn(
            "185. \u2705 Windows vm usage line\n"
            "    follows the Linux contract",
            self.parity)
        self.assertIn("parity item 185", self.docs)

    def test_setup_begin_disk_gate_follows_linux(self):
        # Parity item 186: Linux setup/begin
        # with account settings refuses an
        # existing disk that is not a fresh
        # install (an imported disk)
        # unmodified, and answers a fresh
        # install already ready without a
        # job, after the license and account
        # validation and before the busy
        # refusal. The Windows provisioner
        # had no gate and rewrote the state
        # to origin "fresh" while starting
        # a setup job on the imported disk.
        self.assertIn("setup_begin_disk_gate(",
                      self.provisioner)
        # The gate runs before the busy
        # claim and before the state is
        # rewritten to "fresh" in
        # start_setup.
        start = self.provisioner.index(
            "bool Provisioner::start_setup")
        gate = self.provisioner.index(
            "setup_begin_disk_gate(", start)
        busy = self.provisioner.index(
            "running_.exchange(true)", start)
        rewrite = self.provisioner.index(
            'state.origin = "fresh";', start)
        self.assertLess(gate, busy)
        self.assertLess(gate, rewrite)
        linux = read(
            "src/lsm-runtime/src/"
            "provisioner_linux.cpp")
        self.assertIn("setup_begin_disk_gate(",
                      linux)
        header = read(
            "src/lsm-runtime/include/lsm/"
            "vm_install_answers.hpp")
        self.assertIn("Parity item 186", header)
        self.assertIn("setup_begin_disk_gate",
                      header)
        self.assertIn(
            '"exists and is not a LSM "',
            header)
        tests = read(
            "tests/"
            "lsm_vm_install_answers_tests.cpp")
        self.assertIn("item 186", tests)
        self.assertIn(
            "186. \u2705 Windows setup/begin "
            "existing-disk gate\n"
            "    follows the Linux contract",
            self.parity)
        self.assertIn("parity item 186", self.docs)

    def test_usb_cli_raw_selector_follows_linux(self):
        # Parity item 187: Linux usb
        # attach/detach post the
        # selector raw and answer
        # the daemon JSON alone;
        # only list fetches the
        # device list, whose entry
        # has no selector line.
        # The Windows CLI fetched
        # and resolved locally, so
        # errors were local stderr
        # lines, success gained a
        # human line, and a detach
        # servable without
        # enumeration never reached
        # the daemon.
        self.assertIn(
            "usb_cli_fetches_device_list(sub)",
            self.cli)
        self.assertIn(
            'daemon_http("POST", "/api/usb/"'
            ' + sub, argv[3], resp)',
            self.cli)
        self.assertIn(
            "usb_cli_response_exit_code(resp)",
            self.cli)
        self.assertNotIn(
            "usb_cli_resolve", self.cli)
        self.assertNotIn(
            "Returned to Windows and forgotten.",
            self.cli)
        linux_cli = read(
            "src/lsm-runtime/src/"
            "lsm_cli_linux.cpp")
        self.assertIn(
            "usb_cli_response_exit_code(resp)",
            linux_cli)
        header = read(
            "src/lsm-runtime/include/lsm/"
            "usb_cli.hpp")
        self.assertIn("Parity item 187", header)
        self.assertIn(
            "usb_cli_fetches_device_list", header)
        self.assertNotIn('"selector: "', header)
        tests = read(
            "tests/lsm_usb_cli_tests.cpp")
        self.assertIn("item 187", tests)
        self.assertIn(
            "187. \u2705 Windows usb CLI\n"
            "    raw selector follows the Linux contract",
            self.parity)
        self.assertIn("parity item 187", self.docs)

    def test_setup_progress_values_follow_linux(self):
        # Parity item 188: the fresh-install
        # progress values are the Linux
        # contract -- state spellings
        # (preparing-disk / first-boot), no
        # fabricated percent (only Ready's
        # 100, failure -1/-1, the answer
        # percent is the measured stage
        # percent), bytes measured at read
        # time (largest .part, else the
        # allocated disk from stage 4) and
        # the stage-2 installer total.
        # Windows answered disk / first_boot,
        # stored guessed percents with
        # ramps, scanned no .part and
        # reported the disk's logical size.
        self.assertIn(
            "setup_progress_state_name(",
            self.provisioner)
        self.assertIn(
            "setup_progress_state_percent(",
            self.provisioner)
        self.assertIn(
            "setup_progress_measured_bytes(",
            self.provisioner)
        self.assertIn(
            "setup_progress_bytes_total(",
            self.provisioner)
        self.assertIn(
            "setup_progress_answer_percent(",
            self.provisioner)
        self.assertNotIn(
            "snap_.percent = pct",
            self.provisioner)
        self.assertNotIn(
            "snap_.percent = 50 +",
            self.provisioner)
        self.assertNotIn(
            "58 + grown * 34",
            self.provisioner)
        linux_prov = read(
            "src/lsm-runtime/src/"
            "provisioner_linux.cpp")
        self.assertIn(
            "setup_progress_measured_bytes(",
            linux_prov)
        self.assertIn(
            "setup_progress_state_name(",
            linux_prov)
        header = read(
            "src/lsm-runtime/include/lsm/"
            "setup_progress_answers.hpp")
        self.assertIn("Parity item 188", header)
        self.assertIn(
            '"preparing-disk"', header)
        self.assertIn("19700000000ull", header)
        tests = read(
            "tests/"
            "lsm_setup_progress_answers_tests.cpp")
        self.assertIn("item 188", tests)
        self.assertIn(
            "188. \u2705 Windows setup progress\n"
            "    values follow the Linux contract",
            self.parity)
        self.assertIn("parity item 188", self.docs)

    def test_vm_catalog_output_follows_linux(self):
        # Parity item 189: `lsm vm catalog`
        # prints the catalog text alone on
        # Linux. Windows appended a
        # "Note: on Windows Tahoe and
        # Golden Gate are installable ..."
        # line, so the same command's
        # output differed by one line.
        self.assertIn(
            "vm_catalog_cli_output()", self.cli)
        self.assertNotIn(
            "Note: on Windows", self.cli)
        linux_cli = read(
            "src/lsm-runtime/src/"
            "lsm_cli_linux.cpp")
        self.assertIn(
            "vm_catalog_cli_output()", linux_cli)
        header = read(
            "src/lsm-runtime/include/lsm/"
            "vm_catalog_cli.hpp")
        self.assertIn("Parity item 189", header)
        self.assertIn(
            "vm_catalog_cli_output", header)
        tests = read(
            "tests/"
            "lsm_vm_catalog_cli_tests.cpp")
        self.assertIn("item 189", tests)
        self.assertIn(
            "189. \u2705 Windows `vm catalog`\n"
            "    output follows the Linux contract",
            self.parity)
        self.assertIn("parity item 189", self.docs)

    def test_qmp_type_no_text_falls_through_like_linux(self):
        # Parity item 190: `lsm qmp-type` with no text falls
        # through the Linux dispatch guard (argc>=3) to the
        # generic usage print on stdout, exit 2 -- there is
        # no dedicated qmp-type usage line. Windows printed
        # `usage: lsm qmp-type <text>` to stderr (also exit
        # 2), so the same missing-argument command answered
        # different output on a different stream.
        self.assertIn(
            "qmp_type_cli_has_text(argc)", self.cli)
        self.assertNotIn("qmp_type_cli_usage", self.cli)
        linux_cli = read(
            "src/lsm-runtime/src/"
            "lsm_cli_linux.cpp")
        self.assertIn(
            "qmp_type_cli_has_text(argc)", linux_cli)
        header = read(
            "src/lsm-runtime/include/lsm/"
            "qmp_type_cli.hpp")
        self.assertIn("Parity item 190", header)
        self.assertIn(
            "qmp_type_cli_has_text", header)
        self.assertNotIn(
            "qmp_type_cli_usage", header)
        tests = read(
            "tests/"
            "lsm_qmp_type_cli_tests.cpp")
        self.assertIn("item 190", tests)
        self.assertIn(
            "190. \u2705 Windows `qmp-type` no-text\n"
            "    usage follows the Linux contract",
            self.parity)
        self.assertIn("parity item 190", self.docs)

    def test_setup_progress_failure_restore_like_linux(self):
        # Parity item 191: a failed setup answers the
        # Linux failure snapshot (title "macOS setup
        # failed", error as detail, resume_hint for
        # the stage that failed, persisted with the
        # job), and a daemon restart or VM re-point
        # recomputes the initial snapshot from disk
        # so a fresh install not at phase "ready"
        # restores failed/resumable with its recorded
        # error, stage, hint and start epochs.
        # Windows set no failure title/detail/hint,
        # persisted no hint, and restored only
        # ready/idle, so a failed fresh install came
        # back idle after a restart.
        self.assertIn(
            "void Provisioner::refresh_initial_snapshot()",
            self.provisioner)
        self.assertIn(
            "setup_initial_snapshot(", self.provisioner)
        self.assertIn(
            "setup_progress_failure(", self.provisioner)
        self.assertIn(
            "state.resume_hint = ready ? \"\" : "
            "snap.resume_hint;",
            self.provisioner)
        self.assertIn("lsm-installing", self.provisioner)
        linux = read(
            "src/lsm-runtime/src/"
            "provisioner_linux.cpp")
        self.assertIn("setup_initial_snapshot(", linux)
        self.assertIn("setup_progress_failure(", linux)
        header = read(
            "src/lsm-runtime/include/lsm/"
            "setup_progress_answers.hpp")
        self.assertIn("Parity item 191", header)
        self.assertIn("setup_initial_snapshot", header)
        self.assertIn("setup_progress_failure", header)
        self.assertIn(
            "macOS setup needs your settings again",
            header)
        tests = read(
            "tests/"
            "lsm_setup_progress_answers_tests.cpp")
        self.assertIn("item 191", tests)
        self.assertIn(
            "191. \u2705 Windows setup progress\n"
            "    failure snapshot, resume_hint",
            self.parity)
        self.assertIn("parity item 191", self.docs)

    def test_permanent_sip_csr_choice_like_linux(self):
        # Parity item 192: Linux applies the chosen csr
        # options unconditionally during setup,
        # additional-VM install and import, so a
        # permanent "sip" choice (csr_temporary=false)
        # writes csr 0 for good and a relaxed imported
        # OpenCore ends up SIP-enabled. The Windows
        # gate csr_options_non_default never looked at
        # temporary, so that explicit choice was
        # silently dropped and the relaxed value
        # stayed. The shared predicate now also holds
        # for a permanent choice; the temporary
        # default still does not touch the ESP.
        header = read(
            "src/lsm-runtime/include/lsm/"
            "setup_options.hpp")
        self.assertIn("parity item 192", header)
        self.assertIn("!options.temporary", header)
        self.assertIn(
            "csr_options_non_default(csr)", self.daemon)
        self.assertIn(
            "csr_options_non_default(csr_options_)",
            self.provisioner)
        linux = read(
            "src/lsm-runtime/src/lsmd_linux.cpp")
        self.assertIn("apply_temporary_csr(", linux)
        tests = read("tests/lsm_csr_setup_tests.cpp")
        self.assertIn("item 192", tests)
        self.assertIn(
            "192. \u2705 Windows permanent \"sip\" csr\n"
            "    choice during setup, additional-VM",
            self.parity)
        self.assertIn("parity item 192", self.docs)

    def test_disk_resize_size_reading_like_linux(self):
        # Parity item 193: Linux reads the
        # `lsm disk resize <image> <gib>` size with a
        # plain strtoull and hands it to the shared
        # disk_resize, so a leading number is the size
        # ("64abc" resizes to 64 GiB) and a size with
        # no leading number reads 0 and is refused by
        # disk_resize after the image inspect
        # ("Error: new size must be > 0", exit 1). The
        # Windows CLI pre-validated the whole argument
        # and refused anything but a bare positive
        # number ("Error: size must be a positive
        # number of GiB", exit 2) before touching the
        # image. Both CLIs now read the size through
        # the shared header; the disk_resize guards
        # are unchanged.
        header = read(
            "src/lsm-runtime/include/lsm/"
            "disk_resize_cli.hpp")
        self.assertIn("Parity item 193", header)
        self.assertIn("std::strtoull(text, nullptr, 10)",
                      header)
        self.assertIn("disk_resize_cli_gib(argv[4])",
                      self.cli)
        self.assertNotIn(
            "size must be a positive number of GiB",
            self.cli)
        linux = read(
            "src/lsm-runtime/src/lsm_cli_linux.cpp")
        self.assertIn("disk_resize_cli_gib(argv[4])",
                      linux)
        tests = read("tests/lsm_disk_resize_cli_tests.cpp")
        self.assertIn("item 193", tests)
        cmake = read("tests/CMakeLists.txt")
        self.assertEqual(
            cmake.count("lsm_disk_resize_cli_tests"), 10)
        self.assertIn(
            "193. \u2705 Windows `disk resize` size\n"
            "    reading follows the Linux contract",
            self.parity)
        self.assertIn("parity item 193", self.docs)

    def test_update_install_refusal_before_shutdown_like_linux(self):
        # Parity item 194: Linux answers
        # POST /api/update/install with its
        # refusal at once and never touches
        # the running macOS. The Windows
        # daemon shut macOS down first and
        # only then asked the updater, so
        # no update available / already
        # installing still stopped macOS
        # before the same 409. Both daemons
        # and both updaters now decide the
        # shared gate first.
        header = read(
            "src/lsm-runtime/include/lsm/"
            "update_install_answers.hpp")
        self.assertIn("Parity item 194", header)
        self.assertIn("update_install_gate", header)
        self.assertIn('"WSM is up to date."', header)
        # Windows daemon: the gate is
        # decided before the shutdown.
        endpoint_at = self.daemon.index(
            'path == "/api/update/install"')
        gate_at = self.daemon.index(
            "update_install_gate(\n"
            "                    true, upd_state.available",
            endpoint_at)
        shutdown_at = self.daemon.index(
            'streamer.quick("sudo shutdown -h now"',
            endpoint_at)
        self.assertLess(gate_at, shutdown_at)
        # Linux daemon and both updaters
        # use the same gate.
        linux = read(
            "src/lsm-runtime/src/lsmd_linux.cpp")
        self.assertIn(
            "update_install_gate(false,upd_state.available",
            linux)
        win_updater = read(
            "src/lsm-runtime/src/updater.cpp")
        self.assertIn(
            "update_install_gate(true, s.available, s.installing)",
            win_updater)
        self.assertNotIn(
            'error = "WSM is up to date."', win_updater)
        linux_updater = read(
            "src/lsm-runtime/src/updater_linux.cpp")
        self.assertIn(
            "update_install_gate(false,s.available,s.installing)",
            linux_updater)
        tests = read(
            "tests/lsm_update_install_answers_tests.cpp")
        self.assertIn("item 194", tests)
        cmake = read("tests/CMakeLists.txt")
        self.assertEqual(
            cmake.count(
                "lsm_update_install_answers_tests"), 10)
        self.assertIn(
            "194. \u2705 Windows `POST /api/update/install`\n"
            "    refusal is decided before macOS is",
            self.parity)
        self.assertIn("parity item 194", self.docs)

    def test_app_launch_start_failure_like_linux(self):
        # Parity item 195: Linux answers
        # POST /api/apps/launch with a 409
        # naming the app when macOS cannot
        # start (not installed yet / start
        # failure), never the starting hint.
        # The Windows daemon discarded
        # ensure_running()'s result, queued
        # the retry and answered 200 with
        # the starting hint anyway. Both
        # daemons now answer through the
        # shared refusal.
        header = read(
            "src/lsm-runtime/include/lsm/"
            "app_launch_status.hpp")
        self.assertIn("Parity item 195", header)
        for fn in ("app_launch_not_installed_error",
                   "app_launch_start_error",
                   "kAppLaunchStartFailureHttpCode"):
            self.assertIn(fn, header)
        self.assertIn(
            '"macOS is not installed yet. Finish "',
            header)
        self.assertIn(
            '"Could not start macOS to open "',
            header)
        # Windows daemon: not-installed and
        # the checked start are decided
        # before the streamer launch / 200.
        launch_at = self.daemon.index(
            'path == "/api/apps/launch"')
        remove_at = self.daemon.index(
            'path == "/api/apps/remove"',
            launch_at)
        launch = self.daemon[launch_at:remove_at]
        self.assertIn(
            "RtState::NotInstalled", launch)
        self.assertIn(
            "if (!runtime.ensure_running(start_err))",
            launch)
        self.assertNotIn(
            "\n                runtime.ensure_running(start_err);",
            launch)
        self.assertLess(
            launch.index(
                "app_launch_not_installed_error("),
            launch.index("streamer.launch_app("))
        self.assertLess(
            launch.index(
                "app_launch_start_error("),
            launch.index("streamer.launch_app("))
        self.assertLess(
            launch.index(
                "if (!runtime.ensure_running(start_err))"),
            launch.index("streamer.kick()"))
        # Linux daemon answers through the
        # same refusal, bytes unchanged.
        linux = read(
            "src/lsm-runtime/src/lsmd_linux.cpp")
        self.assertIn(
            "app_launch_not_installed_error(info.name)",
            linux)
        self.assertIn(
            "app_launch_start_error(info.name,",
            linux)
        self.assertIn(
            "kAppLaunchStartFailureHttpCode",
            linux)
        self.assertNotIn(
            '"macOS is not installed yet. Finish '
            'setup before opening "',
            linux)
        self.assertNotIn(
            '"Could not start macOS to open "',
            linux)
        tests = read(
            "tests/lsm_app_launch_status_tests.cpp")
        self.assertIn("item 195", tests)
        self.assertIn(
            "195. \u2705 Windows `POST /api/apps/launch`\n"
            "    refuses a macOS that cannot start,",
            self.parity)
        self.assertIn("parity item 195", self.docs)

    def test_other_vm_restart_waits_for_stop_like_linux(self):
        # Parity item 196: Linux restart
        # stops a running VM, waits up to
        # 100 s for it to actually stop,
        # and only then starts it; still
        # running after the wait is a 409
        # and no start is issued. The
        # Windows other-VM branch waited
        # 30 s and started unconditionally,
        # so it could answer 200 for a
        # restart that never happened. Both
        # daemons now decide through the
        # shared rule.
        header = read(
            "src/lsm-runtime/include/lsm/"
            "vm_power_answers.hpp")
        self.assertIn("Parity item 196", header)
        for fn in (
                "kVmActionRestartStopWaitSeconds",
                "vm_action_restart_stop_timeout",
                "kVmActionRestartStopTimeoutError"):
            self.assertIn(fn, header)
        self.assertIn(
            '"VM did not stop in time; restart was "',
            header)
        # Windows daemon: the other-VM
        # restart waits the shared 100 s,
        # decides the timeout, and only
        # starts when there is none.
        action_at = self.daemon.index(
            'path == "/api/vm/action"')
        export_at = self.daemon.index(
            'path == "/api/vm/export-info"',
            action_at)
        action = self.daemon[action_at:export_at]
        self.assertIn(
            "kVmActionRestartStopWaitSeconds",
            action)
        self.assertIn(
            "vm_action_restart_stop_timeout(",
            action)
        self.assertIn(
            "kVmActionRestartStopTimeoutError",
            action)
        self.assertNotIn(
            "for (int i = 0; i < 30 && "
            "vm_running(name); ++i) Sleep(1000);\n"
            "                        rc = "
            'provisioner.reims("start "',
            action)
        self.assertLess(
            action.index(
                "vm_action_restart_stop_timeout("),
            action.index(
                "if (!restart_stop_timeout)"))
        # Linux daemon decides through the
        # same rule, bytes unchanged.
        linux = read(
            "src/lsm-runtime/src/lsmd_linux.cpp")
        self.assertIn(
            "vm_action_restart_stop_timeout(",
            linux)
        self.assertIn(
            "kVmActionRestartStopWaitSeconds",
            linux)
        self.assertIn(
            "kVmActionRestartStopTimeoutError",
            linux)
        self.assertNotIn(
            '"VM did not stop in time; restart '
            'was not completed."',
            linux)
        tests = read(
            "tests/lsm_vm_power_answers_tests.cpp")
        self.assertIn("item 196", tests)
        self.assertIn(
            "196. \u2705 Windows other-VM restart "
            "never starts\n"
            "    a VM that has not stopped, "
            "like Linux",
            self.parity)
        self.assertIn("parity item 196", self.docs)

    def test_goldengate_assembly_subtracts_other_vms(self):
        # Parity item 197: Linux sizes the
        # Golden Gate assembly QEMU from
        # host resources minus the other
        # running VMs (a Tahoe beside the
        # assembly keeps its cpus/memory);
        # the target itself and stopped VMs
        # never count and an unparseable
        # vm.toml value contributes nothing.
        # Windows passed a fixed 0/0, so
        # the assembly was sized as if the
        # host were empty and could starve
        # the running VM. Both daemons now
        # sum through the shared rule.
        header = read(
            "src/lsm-runtime/include/lsm/"
            "install_progress.hpp")
        self.assertIn("Parity item 197", header)
        for fn in (
                "OtherVmInstallResourcesInput",
                "OtherVmInstallResources",
                "other_vm_install_resources"):
            self.assertIn(fn, header)
        # Windows daemon: gathers every VM
        # folder's running state and vm.toml
        # values and subtracts the shared
        # totals, never a fixed 0/0.
        gg_at = self.daemon.index(
            "goldengate assembly resources: ")
        gg = self.daemon[max(0, gg_at - 3000):gg_at]
        self.assertIn(
            "other_vm_install_resources(name,",
            gg)
        self.assertIn("vm_running(other)", gg)
        self.assertIn(
            'toml_value(other, "cpus")', gg)
        self.assertIn(
            'toml_value(other, "memory_mib")', gg)
        self.assertIn(
            "other_res.cpus, other_res.memory_mib",
            gg)
        self.assertNotIn("host_mib, 0, 0", gg)
        self.assertIn(
            '" MiB (other VMs "',
            self.daemon[gg_at:gg_at + 400])
        # Linux daemon sums through the
        # same rule, log line unchanged.
        linux = read(
            "src/lsm-runtime/src/lsmd_linux.cpp")
        self.assertIn(
            "other_vm_install_resources(",
            linux)
        self.assertIn(
            '"goldengate assembly resources: "',
            linux)
        self.assertIn('" vCPU/"', linux)
        tests = read(
            "tests/lsm_install_resources_tests.cpp")
        self.assertIn("item 197", tests)
        self.assertIn(
            "197. \u2705 Windows Golden Gate assembly "
            "sizing\n"
            "    subtracts the other running VMs, "
            "like Linux",
            self.parity)
        self.assertIn("parity item 197", self.docs)

    def test_other_vm_delete_stop_follows_linux(self):
        # Parity item 198: Linux deletes a
        # running other VM only after a
        # graceful stop (up to 100 s wait
        # when the stop command succeeded),
        # then a force stop and up to 30 s
        # more; still running is a 409
        # naming the failed stop, or the
        # timeout. The Windows daemon
        # waited 30 s, never force-stopped
        # and discarded the stop result.
        # Both daemons now decide through
        # the shared rule.
        header = read(
            "src/lsm-runtime/include/lsm/"
            "vm_import_export_contract.hpp")
        self.assertIn("Parity item 198", header)
        for fn in (
                "kVmDeleteStopWaitSeconds",
                "kVmDeleteForceStopWaitSeconds",
                "vm_delete_waits_for_graceful_stop",
                "vm_delete_force_stop_needed",
                "vm_delete_stop_failure_error"):
            self.assertIn(fn, header)
        self.assertIn(
            "\"Could not stop VM '\" + name +",
            header)
        self.assertIn(
            "\"' did not stop in time; it was not deleted.\"",
            header)
        # Windows daemon: the other-VM
        # delete waits the shared 100 s,
        # force-stops, waits the shared
        # 30 s, and answers through the
        # shared refusal.
        delete_at = self.daemon.index(
            'path == "/api/vm/delete"')
        delete = self.daemon[delete_at:delete_at + 9000]
        self.assertIn("kVmDeleteStopWaitSeconds", delete)
        self.assertIn(
            "kVmDeleteForceStopWaitSeconds", delete)
        self.assertIn(
            "vm_delete_waits_for_graceful_stop(", delete)
        self.assertIn(
            "vm_delete_force_stop_needed(", delete)
        self.assertIn(
            'provisioner.reims(\n'
            '                                "stop " + name + " --force"',
            delete)
        self.assertIn(
            "vm_delete_stop_failure_error(", delete)
        self.assertNotIn(
            "for (int i = 0; i < 30 && vm_running(name); "
            "++i) Sleep(1000);",
            delete)
        self.assertLess(
            delete.index("kVmDeleteStopWaitSeconds"),
            delete.index("vm_delete_force_stop_needed("))
        self.assertLess(
            delete.index("vm_delete_force_stop_needed("),
            delete.index(
                "kVmDeleteForceStopWaitSeconds"))
        # Linux daemon decides through the
        # same rule, bytes unchanged.
        linux = read(
            "src/lsm-runtime/src/lsmd_linux.cpp")
        self.assertIn(
            "vm_delete_waits_for_graceful_stop(", linux)
        self.assertIn("kVmDeleteStopWaitSeconds", linux)
        self.assertIn(
            "kVmDeleteForceStopWaitSeconds", linux)
        self.assertIn(
            "vm_delete_stop_failure_error(", linux)
        self.assertNotIn(
            "\"Could not stop VM '\"+name+\"' before "
            'deletion: "',
            linux)
        self.assertNotIn(
            "\"VM '\"+name+\"' did not stop in time; it "
            'was not deleted."',
            linux)
        tests = read(
            "tests/lsm_vm_import_export_contract_tests.cpp")
        self.assertIn("item 198", tests)
        self.assertIn(
            "198. \u2705 Windows other-VM delete stops\n"
            "    the VM the Linux way before deleting",
            self.parity)
        self.assertIn("parity item 198", self.docs)

    def test_share_cli_vm_gate_follows_linux(self):
        # Parity item 199: the Linux
        # shared-folder contract is the
        # daemon endpoint -- the named VM
        # passes the standard VM-name rule
        # (400 "invalid VM name") and its
        # folder exists (404 "VM not
        # found: <name>"), in that order,
        # before any config read/write.
        # The Windows CLI wrote
        # shared-folders-<vm>.conf for
        # whatever --vm said, so a
        # traversal name escaped
        # runtime\config and a nonexistent
        # VM collected an orphan config.
        # Both now decide through the
        # shared gate; the CLI applies it
        # to an explicit --vm only.
        header = read(
            "src/lsm-runtime/include/lsm/"
            "share_cli.hpp")
        self.assertIn("Parity item 199", header)
        for fn in (
                "SharedFolderVmGate",
                "shared_folder_vm_gate",
                "shared_folder_vm_gate_http_code",
                "shared_folder_vm_gate_error",
                "share_cli_vm_exit_code",
                "share_cli_vm_error"):
            self.assertIn(fn, header)
        self.assertIn(
            '"Error: invalid VM name: " + name', header)
        self.assertIn(
            '"Error: VM not found: " + name', header)
        # Windows CLI: the gate runs on an
        # explicit --vm before the config
        # load, existence is the VM folder
        # under runtime\reims-ctl\vms.
        share_at = self.cli.index(
            "static int run_share_cli")
        share = self.cli[share_at:share_at + 3000]
        self.assertIn("explicit_vm", share)
        self.assertIn("shared_folder_vm_gate(", share)
        self.assertIn("share_cli_vm_error(gate, vm)", share)
        self.assertIn(
            "share_cli_vm_exit_code(gate)", share)
        self.assertLess(
            share.index("shared_folder_vm_gate("),
            share.index("load_shared_folders(root, vm)"))
        # The daemon helper (Linux bytes
        # unchanged) decides through the
        # same gate, its old inline name
        # rule gone.
        helper = read(
            "src/lsm-runtime/src/"
            "shared_folders_linux.cpp")
        self.assertIn("shared_folder_vm_gate(", helper)
        self.assertIn(
            "shared_folder_vm_gate_http_code(gate)",
            helper)
        self.assertIn(
            "shared_folder_vm_gate_error(gate, name)",
            helper)
        self.assertNotIn("bool valid_vm_name(", helper)
        tests = read(
            "tests/lsm_shared_folders_tests.cpp")
        self.assertIn("item 199", tests)
        self.assertIn(
            "199. \u2705 Windows `lsm share --vm` passes the\n"
            "    Linux name/existence gate",
            self.parity)
        self.assertIn("parity item 199", self.docs)

    def test_qmp_reset_hold_validates_before_reset(self):
        # Parity item 200: the Windows-only
        # qmp-reset-hold dev aid interpolated
        # the combo into send-key JSON, read
        # the seconds with atof, reset before
        # checking anything, discarded every
        # QMP result and exited 0 even with
        # QMP unreachable. It now validates
        # first (usage exit 2, nothing reset)
        # and its exit code is the work's
        # result, through the shared header.
        header = read(
            "src/lsm-runtime/include/lsm/"
            "qmp_reset_hold_cli.hpp")
        self.assertIn("Parity item 200", header)
        for fn in (
                "qmp_reset_hold_parse_combo",
                "qmp_reset_hold_parse_seconds",
                "qmp_reset_hold_send_key_command",
                "qmp_reset_hold_usage",
                "qmp_reset_hold_reset_failure_message",
                "qmp_reset_hold_exit_code"):
            self.assertIn(fn, header)
        self.assertIn(
            '"usage: lsm qmp-reset-hold <combo> <seconds>\\n"',
            header)
        # Windows CLI: validation precedes
        # the reset, the reset result is
        # checked before any press, and the
        # old atof/DWORD deadline is gone.
        at = self.cli.index('cmd == "qmp-reset-hold"')
        block = self.cli[at:at + 3000]
        self.assertIn("qmp_reset_hold_parse_combo(", block)
        self.assertIn("qmp_reset_hold_parse_seconds(", block)
        self.assertLess(
            block.index("qmp_reset_hold_parse_combo("),
            block.index("system_reset"))
        self.assertIn(
            "qmp_reset_hold_reset_failure_message(resp)",
            block)
        self.assertIn(
            "qmp_reset_hold_exit_code(true, sent, failed)",
            block)
        self.assertNotIn("atof(argv[3])", block)
        tests = read(
            "tests/lsm_qmp_reset_hold_cli_tests.cpp")
        self.assertIn("item 200", tests)
        self.assertIn(
            "200. \u2705 Windows `lsm qmp-reset-hold`\n"
            "    validates before it resets and",
            self.parity)
        self.assertIn("parity item 200", self.docs)

    def test_app_icon_convert_accepts_png_and_refreshes_stale(self):
        # Parity item 201: a registered app's
        # icon_path is usually the host-cached
        # PNG apps-sync installed, but the
        # Windows convert_icns_to_ico demanded
        # the "icns" magic, so PNG icons never
        # converted and app-shortcut /
        # relink-shortcuts / the daemon
        # shortcut and icon routes came out
        # iconless; those routes also
        # converted only when no cached .ico
        # existed, so a refreshed icon never
        # reached the shortcut. The shared
        # header carries the Linux conversion
        # verbatim and the refresh decision.
        header = read(
            "src/lsm-runtime/include/lsm/"
            "app_icon_convert.hpp")
        self.assertIn("Parity item 201", header)
        for fn in (
                "app_icon_convert_bytes",
                "app_icon_convert_file",
                "app_icon_cache_needs_refresh",
                "app_icon_cache_refresh_needed"):
            self.assertIn(fn, header)
        # Both OSes' convert_icns_to_ico run
        # the shared file conversion; the
        # Windows icns-only body is gone.
        for rel in (
                "src/lsm-runtime/src/"
                "shell_integration.cpp",
                "src/lsm-runtime/src/"
                "shell_integration_linux.cpp"):
            src = read(rel)
            self.assertIn(
                '#include "lsm/app_icon_convert.hpp"',
                src)
            self.assertIn(
                "return app_icon_convert_file(",
                src)
        win = read(
            "src/lsm-runtime/src/shell_integration.cpp")
        self.assertNotIn(
            'std::memcmp(data.data(), "icns", 4)',
            win)
        # CLI relink/app-shortcut and the
        # daemon icon/shortcut routes ask the
        # refresh decision instead of the
        # exists-only gate.
        self.assertEqual(
            self.cli.count(
                "app_icon_cache_refresh_needed(ico,"),
            2)
        self.assertEqual(
            self.daemon.count(
                "app_icon_cache_refresh_needed(ico,"),
            2)
        self.assertNotIn(
            "if (!std::filesystem::exists(ico) && "
            "!info.icon_path.empty())",
            self.cli)
        self.assertNotIn(
            "if (!std::filesystem::exists(ico) && "
            "!info.icon_path.empty())",
            self.daemon)
        tests = read(
            "tests/lsm_app_icon_convert_tests.cpp")
        self.assertIn("item 201", tests)
        self.assertIn(
            "201. \u2705 Windows app icon conversion\n"
            "    accepts the apps-sync PNG and a",
            self.parity)
        self.assertIn("parity item 201", self.docs)

    def test_provision_status_alias_follows_linux(self):
        # Parity item 97: on Linux
        # GET /api/provision/status is the alias of
        # GET /api/setup/progress, and the Manager
        # status pill reads running / stage_index /
        # stage_total / stage_name / title from it
        # to show the installing stage. Windows
        # answered the alias from its legacy
        # provision state (only the template-save
        # job drives it), so the pill never showed
        # the stage during a fresh install/import
        # and the alias disagreed with
        # /api/setup/progress.
        self.assertIn(
            "lsm::runtime::setup_progress_endpoint(path)",
            self.daemon)
        self.assertIn(
            "provision_status_with_legacy",
            self.daemon)
        self.assertIn("provision.legacy_status()",
                      self.daemon)
        self.assertNotIn("provision.to_json()",
                         self.daemon)
        self.assertNotIn("Use /api/setup/begin.",
                         self.daemon)
        linux = read("src/lsm-runtime/src/lsmd_linux.cpp")
        self.assertIn(
            "lsm::runtime::setup_progress_endpoint(path)",
            linux)
        header = read(
            "src/lsm-runtime/include/lsm/"
            "provision_status_answers.hpp")
        self.assertIn("Parity item 97", header)
        self.assertIn("/api/provision/status", header)
        self.assertIn("legacy_running", header)
        tests = read(
            "tests/lsm_provision_status_answers_tests.cpp")
        self.assertIn("item 97", tests)
        self.assertIn(
            "97. \u2705 Windows provision status alias "
            "follows the Linux", self.parity)
        self.assertIn("parity item 97", self.docs)

    def test_desktop_open_answers_follow_linux(self):
        # Parity item 98: on Linux
        # POST /api/desktop/open answers
        # {"ok":true,"display_mode":"desktop",
        # "action":...} and the current-VM
        # desktop action routes through that
        # handler. The Windows vm/action desktop
        # answer omitted display_mode (its own
        # desktop/open answer carried it), and
        # both Windows start-failure errors
        # omitted the VM name.
        # A running VM with no desktop window to raise
        # (REIMS_VGPU_WINDOW=0 start) is needs_restart,
        # not ok/raised:false with nothing on screen.
        self.assertIn(
            "desktop_open_already_open_json(true)",
            self.daemon)
        self.assertIn(
            "desktop_open_needs_restart_json()",
            self.daemon)
        self.assertIn(
            'desktop_open_success_json("started")',
            self.daemon)
        self.assertIn(
            "desktop_open_start_error(name, err)",
            self.daemon)
        self.assertIn(
            "desktop_open_start_error(current_vm, "
            "start_err)",
            self.daemon)
        self.assertNotIn(
            "Could not start the macOS desktop: ",
            self.daemon)
        linux = read("src/lsm-runtime/src/lsmd_linux.cpp")
        self.assertIn(
            "desktop_open_success_json(action)",
            linux)
        self.assertIn(
            "desktop_open_needs_restart_json()",
            linux)
        header = read(
            "src/lsm-runtime/include/lsm/"
            "desktop_open_answers.hpp")
        self.assertIn("Parity item 98", header)
        self.assertIn("display_mode", header)
        tests = read(
            "tests/lsm_desktop_open_answers_tests.cpp")
        self.assertIn("item 98", tests)
        self.assertIn(
            "98. \u2705 Windows desktop-open answers "
            "follow the", self.parity)
        self.assertIn("parity item 98", self.docs)

    def test_daemon_unknown_route_answers_follow_linux(self):
        # Parity item 99: on Linux an unmatched
        # daemon route (unknown path, or a known
        # path with the wrong method) is a 404
        # {"ok":false,"error":"unknown route:
        # <method> <path>"}. The Windows daemon
        # answered a bare {"error":"not_found"}
        # with no ok field and no method/path.
        self.assertIn(
            "daemon_unknown_route_json(\n"
            "                    method, path)",
            self.daemon)
        self.assertIn(
            "kDaemonUnknownRouteHttpCode",
            self.daemon)
        self.assertNotIn(
            '\\"error\\":\\"not_found\\"', self.daemon)
        linux = read("src/lsm-runtime/src/lsmd_linux.cpp")
        self.assertIn(
            "daemon_unknown_route_json(method,path)",
            linux)
        self.assertIn(
            "kDaemonUnknownRouteHttpCode", linux)
        header = read(
            "src/lsm-runtime/include/lsm/"
            "daemon_unknown_route_answers.hpp")
        self.assertIn("Parity item 99", header)
        self.assertIn("unknown route: ", header)
        tests = read(
            "tests/"
            "lsm_daemon_unknown_route_answers_tests.cpp")
        self.assertIn("item 99", tests)
        self.assertIn(
            "99. \u2705 Windows daemon unknown-route "
            "answers follow", self.parity)
        self.assertIn("parity item 99", self.docs)

    def test_daemon_toggle_answers_follow_linux(self):
        # Parity item 100: the on/off toggles
        # (settings/auto-start,
        # settings/idle-shutdown, update/auto)
        # read the body the Linux way -- a body
        # containing "on" is on, anything else
        # off, answered {"ok":true}. Windows
        # demanded exactly "on"/"off" and
        # answered a bare 400 {"ok":false}
        # (auto-start apply failure a bare
        # 500), so a script posting "on\n"
        # failed there and worked on Linux.
        self.assertEqual(
            self.daemon.count("daemon_toggle_on("), 3)
        # Parity item 246: idle-shutdown
        # answers through the verified-
        # persistence wrapper, which keeps
        # the toggle success bytes verbatim;
        # parity item 277 does the same for
        # update/auto, leaving auto-start
        # answering directly.
        self.assertEqual(
            self.daemon.count(
                "daemon_toggle_success_json()"), 1)
        self.assertIn(
            "update_auto_toggle_answer_json(",
            self.daemon)
        self.assertIn(
            "idle_shutdown_toggle_answer_json(",
            self.daemon)
        self.assertEqual(
            self.daemon.count(
                "daemon_toggle_enabled_json("), 2)
        self.assertIn(
            "daemon_toggle_error_json(", self.daemon)
        self.assertIn(
            "Could not change startup settings.",
            self.daemon)
        self.assertNotIn(
            'value != "on" && value != "off"',
            self.daemon)
        linux = read("src/lsm-runtime/src/lsmd_linux.cpp")
        self.assertEqual(
            linux.count("daemon_toggle_on(body)"), 3)
        # Parity item 277: update/auto
        # answers through the verified-
        # persistence wrapper on Linux
        # too.
        self.assertEqual(
            linux.count(
                "daemon_toggle_success_json()"), 2)
        self.assertIn(
            "update_auto_toggle_answer_json(",
            linux)
        self.assertEqual(
            linux.count(
                "daemon_toggle_enabled_json("), 2)
        header = read(
            "src/lsm-runtime/include/lsm/"
            "daemon_toggle_answers.hpp")
        self.assertIn("Parity item 100", header)
        self.assertIn('body.find("on")', header)
        tests = read(
            "tests/lsm_daemon_toggle_answers_tests.cpp")
        self.assertIn("item 100", tests)
        self.assertIn(
            "100. \u2705 Windows daemon on/off toggle\n"
            "    answers follow", self.parity)
        self.assertIn("parity item 100", self.docs)

    def test_ui_scale_answers_follow_linux(self):
        # Parity item 101: the Mac app size
        # setting (settings/ui-scale) answers
        # the Linux way -- GET
        # {"setting":...,"scale":N} escaped,
        # an empty POST body read as "auto",
        # success {"ok":true}. Windows
        # demanded the exact body, so a
        # script's "auto\n" or an empty body
        # was a bare 400 {"ok":false} (the
        # last one in the Windows daemon)
        # while "125\n" slipped through atoi.
        self.assertIn(
            "ui_scale_setting_json(", self.daemon)
        self.assertIn(
            "parse_ui_scale_post(", self.daemon)
        self.assertIn(
            "ui_scale_success_json()", self.daemon)
        self.assertIn(
            "ui_scale_error_json(", self.daemon)
        self.assertIn(
            "kUiScaleInvalidError", self.daemon)
        self.assertNotIn(
            '"{\\"ok\\":false}"', self.daemon)
        linux = read("src/lsm-runtime/src/lsmd_linux.cpp")
        self.assertIn(
            "ui_scale_setting_json(settings.ui_scale,100)",
            linux)
        self.assertIn(
            "ui_scale_success_json()", linux)
        header = read(
            "src/lsm-runtime/include/lsm/"
            "ui_scale_answers.hpp")
        self.assertIn("Parity item 101", header)
        self.assertIn(
            "ui scale must be auto or 50-300",
            header)
        tests = read(
            "tests/lsm_ui_scale_answers_tests.cpp")
        self.assertIn("item 101", tests)
        self.assertIn(
            "101. \u2705 Windows ui-scale answers\n"
            "    follow", self.parity)
        self.assertIn("parity item 101", self.docs)

    def test_daemon_error_answers_follow_linux(self):
        # Parity item 102: answers that
        # discarded why they failed. The
        # app-icon route was the only
        # per-VM apps route without the
        # 400 "invalid VM name" (an empty
        # 404 like a missing icon), and
        # both picker-cancelled answers
        # (dialog/pick-app, setup/storage
        # with no path) were a bare
        # {"ok":false,"cancelled":true}
        # with no error field.
        self.assertIn(
            "invalid_vm_name_json()", self.daemon)
        self.assertIn(
            "picker_cancelled_json(", self.daemon)
        self.assertIn(
            "kStoragePickerCancelledErrorWindows",
            self.daemon)
        self.assertIn(
            "kAppPickerCancelledErrorWindows",
            self.daemon)
        self.assertNotIn(
            '"{\\"ok\\":false,\\"cancelled\\":true}"',
            self.daemon)
        linux = read("src/lsm-runtime/src/lsmd_linux.cpp")
        self.assertIn(
            "invalid_vm_name_json()", linux)
        self.assertIn(
            "kStoragePickerCancelledErrorLinux",
            linux)
        self.assertIn(
            "kAppPickerCancelledErrorLinux", linux)
        header = read(
            "src/lsm-runtime/include/lsm/"
            "daemon_error_answers.hpp")
        self.assertIn("Parity item 102", header)
        self.assertIn(
            '"No file picker (zenity/kdialog) "',
            header)
        self.assertIn(
            '"available or selection cancelled."',
            header)
        tests = read(
            "tests/lsm_daemon_error_answers_tests.cpp")
        self.assertIn("item 102", tests)
        self.assertIn(
            "102. \u2705 Windows daemon error\n"
            "    answers follow", self.parity)
        self.assertIn("parity item 102", self.docs)


    def test_cli_usage_exit_code_follows_linux(self):
        # Parity item 103: an unknown
        # top-level command, or a known
        # command missing its required
        # argument, exits 2 on Linux (the
        # usage-error code every subcommand
        # handler already returns); the
        # Windows CLI exited 1, the
        # runtime-failure code.
        self.assertIn(
            "cli_usage_exit_code(cmd)", self.cli)
        self.assertNotIn(
            "    print_usage();\n    return 1;\n}",
            self.cli)
        linux = read(
            "src/lsm-runtime/src/lsm_cli_linux.cpp")
        self.assertIn(
            "cli_usage_exit_code(cmd)", linux)
        header = read(
            "src/lsm-runtime/include/lsm/"
            "cli_usage_answers.hpp")
        self.assertIn("Parity item 103", header)
        self.assertIn("kCliUsageExitCode = 2", header)
        tests = read(
            "tests/lsm_cli_usage_answers_tests.cpp")
        self.assertIn("item 103", tests)
        self.assertIn(
            "103. \u2705 Windows CLI usage exit code\n"
            "    follows", self.parity)
        self.assertIn("parity item 103", self.docs)


    def test_update_status_follows_linux(self):
        # Parity item 104: Linux
        # /api/update/status answers
        # platform before error and
        # error before checked_at, with
        # Linux escaping; the Windows
        # updater omitted platform,
        # swapped error/checked_at and
        # dropped control characters.
        win = read(
            "src/lsm-runtime/src/updater.cpp")
        self.assertIn(
            "update_status_json(", win)
        self.assertIn('"windows"', win)
        self.assertNotIn("jesc", win)
        linux = read(
            "src/lsm-runtime/src/"
            "updater_linux.cpp")
        self.assertIn(
            "update_status_json(", linux)
        self.assertIn('"linux"', linux)
        header = read(
            "src/lsm-runtime/include/lsm/"
            "update_status_answers.hpp")
        self.assertIn("Parity item 104", header)
        self.assertIn(
            ',\\"platform\\":\\"', header)
        tests = read(
            "tests/"
            "lsm_update_status_answers_tests.cpp")
        self.assertIn("item 104", tests)
        self.assertIn(
            "104. \u2705 Windows update status\n"
            "    answer follows", self.parity)
        self.assertIn("parity item 104", self.docs)

    def test_smbios_apply_follows_linux(self):
        # Parity item 105: Linux reads
        # the SMBIOS apply key=value body
        # by presence (empty model is a
        # 400 generate failure, empty
        # overrides clear); the Windows
        # daemon read it by non-empty
        # value and answered an unknown
        # model 409.
        win = read(
            "src/lsm-runtime/src/lsmd.cpp")
        self.assertIn(
            "smbios_apply_identity(kv", win)
        self.assertIn(
            "smbios_apply_success_json(", win)
        self.assertNotIn(
            'get("model").empty()', win)
        linux = read(
            "src/lsm-runtime/src/"
            "lsmd_linux.cpp")
        self.assertEqual(
            linux.count(
                "smbios_apply_identity(kv"),
            2)
        header = read(
            "src/lsm-runtime/include/lsm/"
            "smbios_apply_answers.hpp")
        self.assertIn("Parity item 105", header)
        tests = read(
            "tests/"
            "lsm_smbios_apply_answers_tests.cpp")
        self.assertIn("item 105", tests)
        self.assertIn(
            "105. \u2705 Windows SMBIOS apply\n"
            "    request follows", self.parity)
        self.assertIn("parity item 105", self.docs)

    def test_daemon_json_string_follows_linux(self):
        # Parity item 106: Linux decodes
        # JSON string escapes (\n, \t,
        # \r, \uXXXX to UTF-8) and
        # reads a non-string value as
        # empty; the Windows daemon
        # copied the character after a
        # backslash verbatim and stole
        # the next string in the body
        # for a non-string value.
        win = read(
            "src/lsm-runtime/src/lsmd.cpp")
        self.assertIn(
            "lsm::runtime::daemon_json_string(",
            win)
        self.assertNotIn("json_string_value", win)
        linux = read(
            "src/lsm-runtime/src/"
            "lsmd_linux.cpp")
        self.assertIn(
            "lsm::runtime::daemon_json_string(",
            linux)
        header = read(
            "src/lsm-runtime/include/lsm/"
            "daemon_json_string.hpp")
        self.assertIn("Parity item 106", header)
        tests = read(
            "tests/"
            "lsm_daemon_json_string_tests.cpp")
        self.assertIn("item 106", tests)
        self.assertIn(
            "106. \u2705 Windows daemon JSON string\n"
            "    fields follow", self.parity)
        self.assertIn("parity item 106", self.docs)

    def test_daemon_query_follows_linux(self):
        # Parity item 107: Linux decodes
        # only '%XX' with two hex digits
        # ('+' is a space), keeps other
        # '%' sequences literal and
        # matches the key literally; the
        # Windows daemon decoded the key
        # and fed the characters after
        # '%' to std::stoi unchecked, so
        # '%zz' threw out of the handler
        # and '%2G' read as byte 0x02.
        win = read(
            "src/lsm-runtime/src/lsmd.cpp")
        self.assertIn(
            "lsm::runtime::daemon_query_get(",
            win)
        self.assertNotIn("url_decode", win)
        linux = read(
            "src/lsm-runtime/src/"
            "lsmd_linux.cpp")
        self.assertIn(
            "lsm::runtime::daemon_query_get(",
            linux)
        header = read(
            "src/lsm-runtime/include/lsm/"
            "daemon_query.hpp")
        self.assertIn("Parity item 107", header)
        tests = read(
            "tests/"
            "lsm_daemon_query_tests.cpp")
        self.assertIn("item 107", tests)
        self.assertIn(
            "107. \u2705 Windows daemon query strings\n"
            "    follow", self.parity)
        self.assertIn("parity item 107", self.docs)

    def test_daemon_json_value_follows_linux(self):
        # Parity item 108: Linux scans
        # the first four characters
        # after the colon for
        # "true"/"false" (a quoted
        # "false" disables agent_iso /
        # include_runtime) and falls
        # back on an overflowing
        # cpus/memory_mib; the Windows
        # readers fell back on a quoted
        # "false" (option stayed
        # enabled) and saturated
        # overflow to LLONG_MAX.
        win = read(
            "src/lsm-runtime/src/lsmd.cpp")
        self.assertIn(
            "lsm::runtime::daemon_json_bool(",
            win)
        self.assertIn(
            "lsm::runtime::daemon_json_ll(",
            win)
        self.assertNotIn("json_bool_value", win)
        self.assertNotIn("json_ll_value", win)
        linux = read(
            "src/lsm-runtime/src/"
            "lsmd_linux.cpp")
        self.assertIn(
            "lsm::runtime::daemon_json_bool(",
            linux)
        self.assertIn(
            "lsm::runtime::daemon_json_ll(",
            linux)
        header = read(
            "src/lsm-runtime/include/lsm/"
            "daemon_json_value.hpp")
        self.assertIn("Parity item 108", header)
        tests = read(
            "tests/"
            "lsm_daemon_json_value_tests.cpp")
        self.assertIn("item 108", tests)
        self.assertIn(
            "108. \u2705 Windows daemon JSON boolean/\n"
            "    number fields follow",
            self.parity)
        self.assertIn("parity item 108", self.docs)

    def test_daemon_http_request_follows_linux(self):
        # Parity item 109: Linux reads
        # headers within a 128 KiB
        # budget (431 past that, a
        # connection dying mid-headers
        # runs no handler), then exactly
        # Content-Length body bytes
        # from the header of that exact
        # name; the Windows reader
        # substring-searched the header
        # block for "content-length:",
        # capped headers and body
        # together at 256 KiB, gave up
        # after 2 s and ran the handler
        # on partial requests.
        win = read(
            "src/lsm-runtime/src/lsmd.cpp")
        self.assertIn(
            "lsm::runtime::daemon_http_parse_head(",
            win)
        self.assertIn(
            "lsm::runtime::kDaemonHttpHeaderLimit",
            win)
        self.assertIn(
            "lsm::runtime::"
            "daemon_http_headers_too_large_json(",
            win)
        self.assertNotIn(
            'lower.find("content-length:")', win)
        linux = read(
            "src/lsm-runtime/src/"
            "lsmd_linux.cpp")
        self.assertIn(
            "lsm::runtime::daemon_http_parse_head(",
            linux)
        self.assertIn(
            "lsm::runtime::kDaemonHttpHeaderLimit",
            linux)
        header = read(
            "src/lsm-runtime/include/lsm/"
            "daemon_http_request.hpp")
        self.assertIn("Parity item 109", header)
        tests = read(
            "tests/"
            "lsm_daemon_http_request_tests.cpp")
        self.assertIn("item 109", tests)
        self.assertIn(
            "109. \u2705 Windows daemon HTTP request\n"
            "    parsing follows",
            self.parity)
        self.assertIn("parity item 109", self.docs)


    def test_daemon_args_follow_linux(self):
        # Parity item 110: Linux lsmd
        # honours --root/--port (also
        # forwarded by `lsm daemon ...`);
        # the Windows daemon took no
        # arguments and silently served
        # the default root/port, so a
        # daemon meant for an isolated
        # root could act on the real VM.
        win = read(
            "src/lsm-runtime/src/lsmd.cpp")
        self.assertIn(
            "int main(int argc, char** argv)",
            win)
        self.assertIn(
            "lsm::runtime::parse_daemon_args(",
            win)
        self.assertIn(
            'SetEnvironmentVariableA("WSM_ROOT"',
            win)
        self.assertIn(
            'SetEnvironmentVariableA('
            '"WSM_MANAGER_PORT"',
            win)
        self.assertIn(
            "const uint16_t manager_port = "
            "daemon_port;",
            win)
        linux = read(
            "src/lsm-runtime/src/"
            "lsmd_linux.cpp")
        self.assertIn(
            "lsm::runtime::parse_daemon_args(",
            linux)
        header = read(
            "src/lsm-runtime/include/lsm/"
            "daemon_args.hpp")
        self.assertIn("Parity item 110", header)
        tests = read(
            "tests/"
            "lsm_daemon_args_tests.cpp")
        self.assertIn("item 110", tests)
        self.assertIn(
            "110. \u2705 Windows daemon "
            "arguments follow\n"
            "    the Linux contract",
            self.parity)
        self.assertIn("parity item 110", self.docs)

    def test_daemon_http_response_follows_linux(self):
        # Parity item 111: Linux daemon
        # answers carry reason "X",
        # Content-Length first, a
        # charset-carrying JSON default
        # and CORS limited to the
        # Manager origin; the Windows
        # daemon answered with a
        # spelled-out reason, a
        # charset-less JSON default,
        # Access-Control-Allow-Origin
        # "*" and DELETE among the
        # allowed methods.
        win = read(
            "src/lsm-runtime/src/lsmd.cpp")
        self.assertIn(
            "lsm::runtime::"
            "daemon_http_response(",
            win)
        self.assertNotIn(
            "Access-Control-Allow-Origin: *",
            win)
        self.assertNotIn(
            '"application/json")', win)
        linux = read(
            "src/lsm-runtime/src/"
            "lsmd_linux.cpp")
        self.assertIn(
            "lsm::runtime::"
            "daemon_http_response(",
            linux)
        header = read(
            "src/lsm-runtime/include/lsm/"
            "daemon_http_response.hpp")
        self.assertIn("Parity item 111", header)
        self.assertIn(
            "Access-Control-Allow-Origin: ",
            header)
        tests = read(
            "tests/"
            "lsm_daemon_http_response_"
            "tests.cpp")
        self.assertIn("item 111", tests)
        self.assertIn(
            "111. \u2705 Windows daemon HTTP "
            "response\n"
            "    head follows the Linux "
            "contract",
            self.parity)
        self.assertIn("parity item 111", self.docs)


    def test_daemon_ui_file_follows_linux(self):
        # Parity item 112: Linux serves
        # one flat /ui/<name> file
        # (".." or "/" is a 400, types
        # are .css/.js/.png else
        # octet-stream, a missing or
        # empty file is a 404
        # text/plain); the Windows
        # daemon served nested paths,
        # typed .svg/.webp as images,
        # answered a missing file with
        # the unknown-route JSON, and
        # answered a missing or empty
        # setup.js/styles.css/app.js
        # with 200 and an empty body.
        win = read(
            "src/lsm-runtime/src/lsmd.cpp")
        self.assertIn(
            "lsm::runtime::"
            "daemon_ui_is_file_path(",
            win)
        self.assertIn(
            "lsm::runtime::"
            "daemon_ui_file(", win)
        self.assertIn(
            "daemon_ui_not_found_body(",
            win)
        self.assertNotIn(
            '"image/svg+xml"', win)
        self.assertNotIn(
            '"image/webp"', win)
        self.assertNotIn(
            'path == "/ui/setup.js"', win)
        self.assertNotIn(
            'path == "/ui/styles.css"',
            win)
        self.assertNotIn(
            'path == "/ui/app.js"', win)
        linux = read(
            "src/lsm-runtime/src/"
            "lsmd_linux.cpp")
        self.assertIn(
            "lsm::runtime::"
            "daemon_ui_file(", linux)
        header = read(
            "src/lsm-runtime/include/lsm/"
            "daemon_ui_file.hpp")
        self.assertIn("Parity item 112", header)
        self.assertIn(
            "UI file not found: ", header)
        tests = read(
            "tests/"
            "lsm_daemon_ui_file_"
            "tests.cpp")
        self.assertIn("item 112", tests)
        self.assertIn(
            "112. \u2705 Windows daemon /ui/ "
            "static\n"
            "    files follow the Linux "
            "contract",
            self.parity)
        self.assertIn("parity item 112", self.docs)


    def test_setup_plan_follows_linux(self):
        # Parity item 113: Linux
        # GET /api/setup/plan carries
        # both readiness spellings
        # (whpx_ready and kvm_ready,
        # the same value) with the
        # Linux escaping; the Windows
        # daemon answered without
        # kvm_ready and escaped its
        # strings its own way (CR and
        # control characters dropped,
        # tab escaped).
        win = read(
            "src/lsm-runtime/src/lsmd.cpp")
        self.assertIn(
            "lsm::runtime::"
            "setup_plan_json(", win)
        self.assertIn(
            "setup_plan_answers.hpp", win)
        # The hand-built plan (no
        # kvm_ready) is gone.
        self.assertNotIn(
            '\\"whpx_ready\\":', win)
        linux = read(
            "src/lsm-runtime/src/"
            "lsmd_linux.cpp")
        self.assertIn(
            "lsm::runtime::"
            "setup_plan_json(", linux)
        header = read(
            "src/lsm-runtime/include/lsm/"
            "setup_plan_answers.hpp")
        self.assertIn(
            "Parity item 113", header)
        self.assertIn(
            "kvm_ready", header)
        tests = read(
            "tests/"
            "lsm_setup_plan_answers_"
            "tests.cpp")
        self.assertIn("item 113", tests)
        self.assertIn(
            "113. \u2705 Windows setup plan\n"
            "    answer follows the Linux\n"
            "    contract",
            self.parity)
        self.assertIn(
            "parity item 113", self.docs)


    def test_runtime_command_answers_follow_linux(self):
        # Parity item 114: Linux
        # /api/runtime/doctor|list|
        # show|command (and the
        # /api/reims/* aliases)
        # answer ok/exit_code/output
        # with the Linux escaping,
        # so CRLF/tabbed runtime
        # output reads back as
        # printed; the Windows
        # daemon escaped the output
        # its own way (CR and
        # control characters
        # dropped, tab escaped).
        win = read(
            "src/lsm-runtime/src/lsmd.cpp")
        self.assertIn(
            "lsm::runtime::"
            "runtime_command_json(", win)
        self.assertIn(
            "lsm::runtime::"
            "runtime_command_endpoint(",
            win)
        self.assertIn(
            "runtime_command_answers.hpp",
            win)
        # The hand-built answer
        # (Windows escaping of the
        # output) is gone.
        self.assertNotIn(
            '\\"exit_code\\":', win)
        linux = read(
            "src/lsm-runtime/src/"
            "lsmd_linux.cpp")
        self.assertIn(
            "lsm::runtime::"
            "runtime_command_json(",
            linux)
        self.assertIn(
            "runtime_command_answers.hpp",
            linux)
        header = read(
            "src/lsm-runtime/include/lsm/"
            "runtime_command_answers.hpp")
        self.assertIn(
            "Parity item 114", header)
        self.assertIn(
            "/api/reims/command", header)
        tests = read(
            "tests/"
            "lsm_runtime_command_"
            "answers_tests.cpp")
        self.assertIn("item 114", tests)
        self.assertIn(
            "114. \u2705 Windows daemon "
            "runtime\n"
            "    command answers follow "
            "the\n"
            "    Linux contract",
            self.parity)
        self.assertIn(
            "parity item 114", self.docs)



    def test_vm_install_catalog_answers_follow_linux(self):
        # Parity item 115: Linux
        # GET /api/vm/install/catalog
        # answers ok/free_bytes/
        # storage_path/existing_vms
        # and the os catalog with
        # the Linux escaping; the
        # Windows daemon built the
        # same fields but escaped
        # its strings its own way
        # (CR and control characters
        # dropped, tab escaped), so
        # a storage path or VM name
        # did not read back the
        # same.
        win = read(
            "src/lsm-runtime/src/lsmd.cpp")
        self.assertIn(
            "lsm::runtime::"
            "vm_install_catalog_json(",
            win)
        self.assertIn(
            "vm_install_catalog_"
            "answers.hpp",
            win)
        # The hand-built answer
        # (Windows escaping) is
        # gone.
        self.assertNotIn(
            '\\"existing_vms\\":', win)
        linux = read(
            "src/lsm-runtime/src/"
            "lsmd_linux.cpp")
        self.assertIn(
            "lsm::runtime::"
            "vm_install_catalog_json(",
            linux)
        self.assertIn(
            "vm_install_catalog_"
            "answers.hpp",
            linux)
        header = read(
            "src/lsm-runtime/include/lsm/"
            "vm_install_catalog_"
            "answers.hpp")
        self.assertIn(
            "Parity item 115", header)
        self.assertIn(
            "/api/vm/install/catalog",
            header)
        tests = read(
            "tests/"
            "lsm_vm_install_catalog_"
            "answers_tests.cpp")
        self.assertIn("item 115", tests)
        self.assertIn(
            "115. \u2705 Windows VM "
            "install\n"
            "    catalog answer follows "
            "the\n"
            "    Linux contract",
            self.parity)
        self.assertIn(
            "parity item 115", self.docs)



    def test_usb_devices_answers_follow_linux(self):
        # Parity item 116: Linux
        # GET /api/usb/devices
        # answers bus/address/
        # vendor/product/kind/name/
        # manufacturer/serial/
        # speed/port/key/writable/
        # selected/attached (error
        # on a failed attach),
        # present:false only on an
        # absent remembered
        # selection, and
        # permission_needed, with
        # the Linux escaping; the
        # Windows daemon swapped
        # vendor/product, omitted
        # speed/port, added
        # present:true, left kind
        # unescaped and escaped
        # its other strings its
        # own way.
        win = read(
            "src/lsm-runtime/src/lsmd.cpp")
        self.assertIn(
            "lsm::runtime::"
            "usb_devices_json(",
            win)
        self.assertIn(
            "usb_devices_answers.hpp",
            win)
        # The hand-built answer
        # (Windows escaping,
        # present:true) is gone.
        self.assertNotIn(
            '\\"present\\":true', win)
        linux = read(
            "src/lsm-runtime/src/"
            "lsmd_linux.cpp")
        self.assertIn(
            "lsm::runtime::"
            "usb_devices_json(",
            linux)
        self.assertIn(
            "usb_devices_answers.hpp",
            linux)
        header = read(
            "src/lsm-runtime/include/lsm/"
            "usb_devices_answers.hpp")
        self.assertIn(
            "Parity item 116", header)
        self.assertIn(
            "/api/usb/devices", header)
        tests = read(
            "tests/"
            "lsm_usb_devices_"
            "answers_tests.cpp")
        self.assertIn("item 116", tests)
        self.assertIn(
            "116. \u2705 Windows USB "
            "devices\n"
            "    answer follows the Linux\n"
            "    contract",
            self.parity)
        self.assertIn(
            "parity item 116", self.docs)


    def test_vm_settings_answers_follow_linux(self):
        # Parity item 117: Linux
        # GET /api/vm/settings
        # answers name/current/
        # state/running/headless,
        # display mode, rootless
        # backend/scale, guest
        # performance, cpu pinning,
        # guest resolution/refresh,
        # scales, monitors,
        # cpus/memory, disk, smbios,
        # sip, agent ISO, guest
        # session, import, delete
        # inspection and applies,
        # with the Linux escaping,
        # and the delete block
        # reads running only when
        # the inspection succeeded;
        # the Windows daemon
        # escaped its strings its
        # own way and fell back to
        # the VM running flag when
        # the delete inspection
        # failed.
        win = read(
            "src/lsm-runtime/src/lsmd.cpp")
        self.assertIn(
            "lsm::runtime::"
            "vm_settings_json(",
            win)
        self.assertIn(
            "vm_settings_answers.hpp",
            win)
        # The hand-built answer
        # (Windows escaping,
        # delete-running fallback)
        # is gone.
        self.assertNotIn(
            "del_ok ? del_info.running"
            " : running",
            win)
        linux = read(
            "src/lsm-runtime/src/"
            "lsmd_linux.cpp")
        self.assertIn(
            "lsm::runtime::"
            "vm_settings_json(",
            linux)
        self.assertIn(
            "vm_settings_answers.hpp",
            linux)
        header = read(
            "src/lsm-runtime/include/lsm/"
            "vm_settings_answers.hpp")
        self.assertIn(
            "Parity item 117", header)
        self.assertIn(
            "/api/vm/settings", header)
        tests = read(
            "tests/"
            "lsm_vm_settings_"
            "answers_tests.cpp")
        self.assertIn("item 117", tests)
        self.assertIn(
            "117. \u2705 Windows VM "
            "settings\n"
            "    answer follows the Linux\n"
            "    contract",
            self.parity)
        self.assertIn(
            "parity item 117", self.docs)


    def test_vm_export_delete_answers_follow_linux(self):
        # Parity item 118: Linux
        # GET /api/vm/export-info,
        # POST /api/vm/export,
        # GET /api/vm/export/progress
        # and GET /api/vm/delete-info
        # answer with the Linux
        # escaping; the Windows
        # daemon escaped its strings
        # its own way (carriage
        # return/control dropped,
        # tab escaped).
        win = read(
            "src/lsm-runtime/src/lsmd.cpp")
        for fn in ("vm_export_info_json(",
                   "vm_export_started_json(",
                   "vm_export_progress_json(",
                   "vm_delete_info_json("):
            self.assertIn(
                "lsm::runtime::" + fn, win)
        self.assertIn(
            "vm_export_delete_answers.hpp",
            win)
        linux = read(
            "src/lsm-runtime/src/"
            "lsmd_linux.cpp")
        for fn in ("vm_export_info_json(",
                   "vm_export_started_json(",
                   "vm_export_progress_json(",
                   "vm_delete_info_json("):
            self.assertIn(
                "lsm::runtime::" + fn, linux)
        self.assertIn(
            "vm_export_delete_answers.hpp",
            linux)
        header = read(
            "src/lsm-runtime/include/lsm/"
            "vm_export_delete_answers.hpp")
        self.assertIn(
            "Parity items 118/120", header)
        self.assertIn(
            "/api/vm/export-info", header)
        self.assertIn(
            "/api/vm/delete-info", header)
        tests = read(
            "tests/"
            "lsm_vm_export_delete_"
            "answers_tests.cpp")
        self.assertIn("items 118/120", tests)
        self.assertIn(
            "118. \u2705 Windows VM "
            "export/delete\n"
            "    answers follow the Linux\n"
            "    contract",
            self.parity)
        self.assertIn(
            "parity item 118", self.docs)


    def test_vm_sip_answers_follow_linux(self):
        # Parity item 119: Linux
        # GET /api/vm/sip,
        # POST /api/vm/sip and
        # POST /api/vm/sip/restore
        # answer with the Linux
        # escaping; the Windows
        # daemon escaped its strings
        # its own way (carriage
        # return/control dropped,
        # tab escaped).
        win = read(
            "src/lsm-runtime/src/lsmd.cpp")
        for fn in ("vm_sip_status_json(",
                   "vm_sip_get_json(",
                   "vm_sip_queued_json(",
                   "vm_sip_applied_json(",
                   "vm_sip_restored_json(",
                   "vm_sip_needs_stop_json("):
            self.assertIn(
                "lsm::runtime::" + fn, win)
        self.assertIn(
            "vm_sip_answers.hpp", win)
        linux = read(
            "src/lsm-runtime/src/"
            "lsmd_linux.cpp")
        for fn in ("vm_sip_status_json(",
                   "vm_sip_get_json(",
                   "vm_sip_queued_json(",
                   "vm_sip_applied_json(",
                   "vm_sip_restored_json(",
                   "vm_sip_needs_stop_json("):
            self.assertIn(
                "lsm::runtime::" + fn, linux)
        self.assertIn(
            "vm_sip_answers.hpp", linux)
        header = read(
            "src/lsm-runtime/include/lsm/"
            "vm_sip_answers.hpp")
        self.assertIn(
            "Parity item 119", header)
        self.assertIn(
            "/api/vm/sip", header)
        self.assertIn(
            "/api/vm/sip/restore", header)
        tests = read(
            "tests/"
            "lsm_vm_sip_answers_tests.cpp")
        self.assertIn("item 119", tests)
        self.assertIn(
            "119. \u2705 Windows VM SIP\n"
            "    answers follow the Linux\n"
            "    contract",
            self.parity)
        self.assertIn(
            "parity item 119", self.docs)


    def test_vm_delete_answers_follow_linux(self):
        # Parity item 120: Linux
        # POST /api/vm/delete (and
        # its needs_stop refusal)
        # answers with the Linux
        # escaping; the Windows
        # daemon escaped its
        # strings its own way
        # (carriage return/control
        # dropped, tab escaped),
        # keeping its
        # restart_required field.
        win = read(
            "src/lsm-runtime/src/lsmd.cpp")
        for fn in ("vm_delete_deleted_json(",
                   "vm_delete_needs_stop_json("):
            self.assertIn(
                "lsm::runtime::" + fn, win)
        linux = read(
            "src/lsm-runtime/src/"
            "lsmd_linux.cpp")
        for fn in ("vm_delete_deleted_json(",
                   "vm_delete_needs_stop_json("):
            self.assertIn(
                "lsm::runtime::" + fn, linux)
        header = read(
            "src/lsm-runtime/include/lsm/"
            "vm_export_delete_answers.hpp")
        self.assertIn(
            "Parity items 118/120", header)
        self.assertIn(
            "/api/vm/delete", header)
        tests = read(
            "tests/"
            "lsm_vm_export_delete_"
            "answers_tests.cpp")
        self.assertIn("Item 120", tests)
        self.assertIn(
            "120. \u2705 Windows VM delete\n"
            "    answers follow the Linux\n"
            "    contract",
            self.parity)
        self.assertIn(
            "parity item 120", self.docs)

    def test_disk_answers_follow_linux(self):
        # Parity item 121: Linux
        # POST /api/vm/agent-iso,
        # /api/disk/import and
        # /api/disk/resize answer
        # with the Linux escaping,
        # SSH-first install routes
        # and a next_step naming
        # both routes; the Windows
        # daemon escaped its
        # strings its own way
        # (carriage return/control
        # dropped, tab escaped),
        # listed the ISO route
        # first and named only the
        # ISO route in next_step,
        # keeping its
        # WSM_GUEST_SSH_TARGET name.
        win = read(
            "src/lsm-runtime/src/lsmd.cpp")
        for fn in ("agent_iso_answer_json(",
                   "disk_import_answer_json(",
                   "disk_resize_answer_json("):
            self.assertIn(
                "lsm::runtime::" + fn, win)
        self.assertIn(
            '"WSM_GUEST_SSH_TARGET"', win)
        linux = read(
            "src/lsm-runtime/src/"
            "lsmd_linux.cpp")
        for fn in ("agent_iso_answer_json(",
                   "disk_import_answer_json(",
                   "disk_resize_answer_json("):
            self.assertIn(
                "lsm::runtime::" + fn, linux)
        self.assertIn(
            '"LSM_GUEST_SSH_TARGET"', linux)
        header = read(
            "src/lsm-runtime/include/lsm/"
            "disk_answers.hpp")
        self.assertIn(
            "Parity item 121", header)
        self.assertIn(
            "/api/vm/agent-iso", header)
        self.assertIn(
            "/api/disk/import", header)
        self.assertIn(
            "/api/disk/resize", header)
        tests = read(
            "tests/"
            "lsm_disk_answers_tests.cpp")
        self.assertIn("item 121", tests)
        self.assertIn(
            "121. \u2705 Windows agent-ISO/disk\n"
            "    answers follow the Linux\n"
            "    contract",
            self.parity)
        self.assertIn(
            "parity item 121", self.docs)

    def test_vm_select_answers_follow_linux(self):
        # Parity item 122: Linux
        # POST /api/vm/select
        # answers ok/current with
        # the Linux escaping; the
        # Windows daemon escaped
        # its strings its own way
        # (carriage return/control
        # dropped, tab escaped),
        # keeping its 409
        # restart_required answer
        # for another VM.
        win = read(
            "src/lsm-runtime/src/lsmd.cpp")
        for fn in ("vm_select_current_json(",
                   "vm_select_restart_"
                   "required_json("):
            self.assertIn(
                "lsm::runtime::" + fn, win)
        linux = read(
            "src/lsm-runtime/src/"
            "lsmd_linux.cpp")
        self.assertIn(
            "lsm::runtime::"
            "vm_select_current_json(",
            linux)
        header = read(
            "src/lsm-runtime/include/lsm/"
            "vm_select_answers.hpp")
        self.assertIn(
            "Parity item 122", header)
        self.assertIn(
            "/api/vm/select", header)
        tests = read(
            "tests/"
            "lsm_vm_select_answers_tests.cpp")
        self.assertIn("item 122", tests)
        self.assertIn(
            "122. \u2705 Windows VM select\n"
            "    answers follow the Linux\n"
            "    contract",
            self.parity)
        self.assertIn(
            "parity item 122", self.docs)


    def test_apps_shortcut_remove_answers_follow_linux(self):
        # Parity item 123: Linux
        # POST /api/apps/shortcut
        # answers ok/path/vm_name,
        # POST /api/apps/remove
        # answers ok/vm_name, and
        # the invalid-VM,
        # not-registered and
        # create-failed refusals
        # answer ok/error, with the
        # Linux escaping; the
        # Windows daemon escaped
        # its strings its own way
        # (carriage return/control
        # dropped, tab escaped),
        # keeping its 409 refusal
        # for a shortcut naming
        # another VM.
        win = read(
            "src/lsm-runtime/src/lsmd.cpp")
        for fn in ("apps_invalid_vm_"
                   "name_json(",
                   "apps_shortcut_not_"
                   "registered_json(",
                   "apps_shortcut_create_"
                   "failed_json(",
                   "apps_shortcut_"
                   "created_json(",
                   "apps_remove_json("):
            self.assertIn(
                "lsm::runtime::" + fn, win)
        linux = read(
            "src/lsm-runtime/src/"
            "lsmd_linux.cpp")
        for fn in ("apps_invalid_vm_"
                   "name_json(",
                   "apps_shortcut_not_"
                   "registered_json(",
                   "apps_shortcut_create_"
                   "failed_json(",
                   "apps_shortcut_"
                   "created_json(",
                   "apps_remove_json("):
            self.assertIn(
                "lsm::runtime::" + fn,
                linux)
        header = read(
            "src/lsm-runtime/include/lsm/"
            "apps_shortcut_remove_"
            "answers.hpp")
        self.assertIn(
            "Parity item 123", header)
        self.assertIn(
            "/api/apps/shortcut", header)
        self.assertIn(
            "/api/apps/remove", header)
        tests = read(
            "tests/"
            "lsm_apps_shortcut_remove_"
            "answers_tests.cpp")
        self.assertIn("item 123", tests)
        self.assertIn(
            "123. \u2705 Windows apps\n"
            "    shortcut/remove answers\n"
            "    follow the Linux contract",
            self.parity)
        self.assertIn(
            "parity item 123", self.docs)


    def test_setup_storage_answers_follow_linux(self):
        # Parity item 124: Linux
        # POST /api/setup/storage/validate
        # answers ok/storage (error
        # first on failure), POST
        # /api/setup/storage answers
        # ok/storage_path/storage,
        # and POST
        # /api/setup/import/inspect
        # answers ok/kind/candidates
        # or ok/kind/info/
        # required_bytes followed by
        # storage/storage_path, with
        # the empty-path and
        # inspect/change refusals
        # answering ok/error, all
        # with the Linux escaping;
        # the Windows daemon escaped
        # its strings its own way
        # (carriage return/control
        # dropped, tab escaped),
        # keeping its own storage
        # inspection, picker, busy
        # guard and switch
        # mechanics.
        fns = ("setup_storage_"
               "validate_empty_json(",
               "setup_storage_"
               "validate_failed_json(",
               "setup_storage_"
               "validate_ok_json(",
               "setup_storage_"
               "changed_json(",
               "setup_storage_"
               "error_json(",
               "setup_import_"
               "inspect_empty_json(",
               "setup_import_inspect_"
               "vm_folder_json(",
               "setup_import_inspect_"
               "disk_image_json(")
        win = read(
            "src/lsm-runtime/src/lsmd.cpp")
        for fn in fns:
            self.assertIn(
                "lsm::runtime::" + fn, win)
        linux = read(
            "src/lsm-runtime/src/"
            "lsmd_linux.cpp")
        for fn in fns:
            self.assertIn(
                "lsm::runtime::" + fn,
                linux)
        header = read(
            "src/lsm-runtime/include/lsm/"
            "setup_storage_"
            "answers.hpp")
        self.assertIn(
            "Parity item 124", header)
        self.assertIn(
            "/api/setup/storage/validate",
            header)
        self.assertIn(
            "/api/setup/storage", header)
        self.assertIn(
            "/api/setup/import/inspect",
            header)
        tests = read(
            "tests/"
            "lsm_setup_storage_"
            "answers_tests.cpp")
        self.assertIn("item 124", tests)
        self.assertIn(
            "124. \u2705 Windows setup storage\n"
            "    answers follow the Linux\n"
            "    contract",
            self.parity)
        self.assertIn(
            "parity item 124", self.docs)

    def test_path_answers_follow_linux(self):
        # Parity item 125: Linux
        # POST /api/diagnostics/export
        # and the success answer of
        # POST /api/dialog/pick-app
        # both answer ok/path with
        # the Linux escaping; the
        # Windows daemon escaped its
        # path its own way (carriage
        # return/control dropped,
        # tab escaped), keeping its
        # own export and picker
        # mechanics, the diagnostics
        # ok false, and the item 102
        # picker cancelled answer.
        fns = ("diagnostics_export_"
               "json(",
               "pick_app_json(")
        win = read(
            "src/lsm-runtime/src/lsmd.cpp")
        for fn in fns:
            self.assertIn(
                "lsm::runtime::" + fn, win)
        linux = read(
            "src/lsm-runtime/src/"
            "lsmd_linux.cpp")
        for fn in fns:
            self.assertIn(
                "lsm::runtime::" + fn,
                linux)
        # The Windows answers no
        # longer escape the path
        # with json_escape_str.
        win_diag = win.split(
            '"/api/diagnostics/export"',
            1)[1].split(
                '"/api/health"', 1)[0]
        self.assertIn(
            "diagnostics_export_json(",
            win_diag)
        self.assertNotIn(
            "json_escape_str", win_diag)
        win_pick = win.split(
            '"/api/dialog/pick-app"',
            1)[1].split(
                '"/api/apps"', 1)[0]
        self.assertIn(
            "pick_app_json(", win_pick)
        self.assertNotIn(
            "json_escape_str", win_pick)
        self.assertIn(
            "picker_cancelled_json(",
            win_pick)
        # The Linux answers no
        # longer build the path
        # inline with esc().
        linux_pick = linux.split(
            '"/api/dialog/pick-app"',
            1)[1].split(
                '"/api/settings/resources"',
                1)[0]
        self.assertIn(
            "pick_app_json(", linux_pick)
        self.assertNotIn(
            "esc(", linux_pick)
        self.assertIn(
            "picker_cancelled_json(",
            linux_pick)
        linux_diag = linux.split(
            '"/api/diagnostics/export"',
            1)[1].split(
                '"/api/usb/devices"', 1)[0]
        self.assertIn(
            "diagnostics_export_json(",
            linux_diag)
        self.assertNotIn(
            "esc(", linux_diag)
        header = read(
            "src/lsm-runtime/include/lsm/"
            "path_answers.hpp")
        self.assertIn(
            "Parity item 125", header)
        self.assertIn(
            "/api/diagnostics/export",
            header)
        self.assertIn(
            "/api/dialog/pick-app",
            header)
        tests = read(
            "tests/"
            "lsm_path_answers_tests.cpp")
        self.assertIn("item 125", tests)
        self.assertIn(
            "125. \u2705 Windows path answers\n"
            "    follow the Linux contract",
            self.parity)
        self.assertIn(
            "parity item 125", self.docs)

    def test_vm_install_answers_follow_linux(self):
        # Parity item 126: Linux
        # POST /api/vm/install success
        # answers ok/vm_name/progress
        # and POST
        # /api/guest/offline-repair
        # success answers
        # ok/repair/progress, with
        # the Linux escaping; the
        # Windows daemon escaped its
        # vm_name its own way
        # (carriage return/control
        # dropped, tab escaped) and
        # built the repair answer as
        # a literal, keeping its own
        # install and repair
        # mechanics, error answers
        # and status codes.
        fns = ("vm_install_json(",
               "offline_repair_started_"
               "json()")
        win = read(
            "src/lsm-runtime/src/lsmd.cpp")
        for fn in fns:
            self.assertIn(
                "lsm::runtime::" + fn, win)
        linux = read(
            "src/lsm-runtime/src/"
            "lsmd_linux.cpp")
        for fn in fns:
            self.assertIn(
                "lsm::runtime::" + fn,
                linux)
        # Both Windows install
        # answers (GoldenGate and
        # Tahoe) use the shared
        # function, no longer
        # json_escape_str.
        win_install = win.split(
            'path == "/api/vm/install"',
            1)[1].split(
                '"/api/guest/permissions"',
                1)[0]
        self.assertEqual(
            win_install.count(
                "vm_install_json("), 2)
        self.assertNotIn(
            "json_escape_str",
            win_install)
        win_repair = win.split(
            '"/api/guest/offline-repair"',
            1)[1].split(
                '"/api/vm/action"', 1)[0]
        self.assertIn(
            "offline_repair_started_"
            "json()",
            win_repair)
        self.assertNotIn(
            "json_escape_str", win_repair)
        # The Linux answers no
        # longer build inline with
        # esc().
        linux_repair = linux.split(
            'path=="/api/guest/'
            'offline-repair"',
            1)[1].split(
                'path=="/api/guest/'
                'permissions"',
                1)[0]
        self.assertIn(
            "offline_repair_started_"
            "json()",
            linux_repair)
        self.assertNotIn(
            "esc(", linux_repair)
        linux_install = linux.split(
            'path=="/api/vm/install"',
            1)[1].split(
                'path=="/api/vms"', 1)[0]
        self.assertIn(
            "vm_install_json(",
            linux_install)
        self.assertNotIn(
            "esc(", linux_install)
        header = read(
            "src/lsm-runtime/include/lsm/"
            "vm_install_answers.hpp")
        self.assertIn(
            "Parity item 126", header)
        self.assertIn(
            "/api/vm/install", header)
        self.assertIn(
            "/api/guest/offline-repair",
            header)
        tests = read(
            "tests/"
            "lsm_vm_install_answers_"
            "tests.cpp")
        self.assertIn("item 126", tests)
        self.assertIn(
            "126. \u2705 Windows VM install "
            "answers\n"
            "    follow the Linux contract",
            self.parity)
        self.assertIn(
            "parity item 126", self.docs)

    def test_daemon_error_answers_follow_linux(self):
        # Parity item 127: Linux
        # err_json() answers
        # {"ok":false,"error":"..."}
        # with the Linux escaping;
        # the Windows daemon built
        # the same shape but escaped
        # its message its own way
        # (carriage return/control
        # dropped, tab escaped), in
        # its err_json lambda and
        # the inline copies of it,
        # keeping its own error
        # texts and status codes.
        win = read(
            "src/lsm-runtime/src/lsmd.cpp")
        linux = read(
            "src/lsm-runtime/src/"
            "lsmd_linux.cpp")
        self.assertIn(
            "lsm::runtime::"
            "daemon_error_json(", win)
        self.assertIn(
            "lsm::runtime::"
            "daemon_error_json(e)",
            linux)
        # No inline ok/error answer
        # is built with the Windows
        # escaping any more.
        self.assertNotIn(
            '{\\"ok\\":false,'
            '\\"error\\":\\"" + '
            "json_escape_str", win)
        header = read(
            "src/lsm-runtime/include/lsm/"
            "daemon_error_answers.hpp")
        self.assertIn(
            "Parity item 127", header)
        self.assertIn(
            "daemon_error_json", header)
        tests = read(
            "tests/"
            "lsm_daemon_error_answers_"
            "tests.cpp")
        self.assertIn("item 127", tests)
        self.assertIn(
            "127. \u2705 Windows daemon "
            "error answers\n"
            "    follow the Linux contract",
            self.parity)
        self.assertIn(
            "parity item 127", self.docs)


    def test_daemon_misc_answers_follow_linux(self):
        # Parity item 128: the last
        # answers built with the
        # Windows escaping (hdd
        # note, system storage,
        # Windows-only import
        # progress / VM status /
        # setup frame / input-test
        # extras) now follow the
        # Linux contract, and
        # json_escape_str is gone.
        win = read(
            "src/lsm-runtime/src/lsmd.cpp")
        linux = read(
            "src/lsm-runtime/src/"
            "lsmd_linux.cpp")
        self.assertNotIn(
            "json_escape_str", win)
        for fn in (
                "vm_settings_hdd_note_json",
                "system_storage_json"):
            self.assertIn(
                "lsm::runtime::" + fn + "(",
                win)
            self.assertIn(
                "lsm::runtime::" + fn + "(",
                linux)
        for fn in (
                "setup_progress_import_"
                "extra_json",
                "vm_status_windows_"
                "extra_json",
                "setup_frame_error_json",
                "stream_input_test_json"):
            self.assertIn(
                "lsm::runtime::" + fn + "(",
                win)
        header = read(
            "src/lsm-runtime/include/lsm/"
            "daemon_misc_answers.hpp")
        self.assertIn(
            "Parity item 128", header)
        tests = read(
            "tests/"
            "lsm_daemon_misc_answers_"
            "tests.cpp")
        self.assertIn("item 128", tests)
        self.assertIn(
            "128. \u2705 Windows daemon "
            "misc answers\n"
            "    follow the Linux contract",
            self.parity)
        self.assertIn(
            "parity item 128", self.docs)

    def test_share_answers_follow_linux(self):
        # Parity item 129: the
        # Windows GET /api/share
        # dropped the guest_url
        # field the Linux answer
        # carries; both daemons
        # now build the share
        # answers through the
        # shared header.
        win = read(
            "src/lsm-runtime/src/lsmd.cpp")
        linux = read(
            "src/lsm-runtime/src/"
            "lsmd_linux.cpp")
        # Parity item 249: the
        # Linux POST likewise
        # answers through the
        # verified-persistence
        # wrapper (item 244 on
        # Windows), which keeps the
        # toggle success bytes
        # verbatim.
        for fn in (
                "share_status_json",
                "share_toggle_answer_json"):
            self.assertIn(
                "lsm::runtime::" + fn + "(",
                linux)
        self.assertIn(
            "lsm::runtime::"
            "share_status_json(",
            win)
        # Parity item 244: the
        # Windows POST answers
        # through the verified-
        # persistence wrapper,
        # which keeps the toggle
        # success bytes verbatim.
        self.assertIn(
            "lsm::runtime::"
            "share_toggle_answer_json(",
            win)
        self.assertIn(
            "share.guest_url()", win)
        self.assertNotIn(
            '",\\"mac_path\\":'
            '\\"~/Windows\\"}"', win)
        header = read(
            "src/lsm-runtime/include/lsm/"
            "share_answers.hpp")
        self.assertIn(
            "Parity item 129", header)
        tests = read(
            "tests/"
            "lsm_share_answers_"
            "tests.cpp")
        self.assertIn("item 129", tests)
        self.assertIn(
            "129. \u2705 Windows share "
            "answers\n"
            "    follow the Linux contract",
            self.parity)
        self.assertIn(
            "parity item 129", self.docs)

    def test_app_launch_invalid_vm_follows_linux(self):
        # Parity item 130: the
        # Windows POST
        # /api/apps/launch never
        # validated the named VM,
        # so an invalid name fell
        # into the other-VM 409
        # restart_required instead
        # of the Linux 400 invalid
        # VM name answer; both
        # daemons now decide
        # through the shared gate.
        win = read(
            "src/lsm-runtime/src/lsmd.cpp")
        linux = read(
            "src/lsm-runtime/src/"
            "lsmd_linux.cpp")
        for fn in (
                "app_launch_vm_gate",
                "app_launch_invalid_vm_json"):
            self.assertIn(
                "lsm::runtime::" + fn + "(",
                win)
            self.assertIn(
                "lsm::runtime::" + fn + "(",
                linux)
        self.assertIn(
            "kAppLaunchInvalidVmHttpCode",
            win)
        self.assertIn(
            "kAppLaunchInvalidVmHttpCode",
            linux)
        header = read(
            "src/lsm-runtime/include/lsm/"
            "app_launch_status.hpp")
        self.assertIn(
            "Parity item 130", header)
        tests = read(
            "tests/"
            "lsm_app_launch_status_"
            "tests.cpp")
        self.assertIn("item 130", tests)
        self.assertIn(
            "130. \u2705 Windows app launch\n"
            "    invalid-VM refusal follows",
            self.parity)
        self.assertIn(
            "parity item 130", self.docs)

    def test_daemon_route_methods_follow_linux(self):
        # Parity item 131: the
        # Linux daemon matches its
        # read routes on the path
        # alone (any method reads)
        # and its settings/share
        # routes write on POST and
        # read for every other
        # method; the Windows
        # daemon required GET for
        # all of them, so the same
        # request was a 404 unknown
        # route there. Both
        # daemons now classify
        # through the shared
        # header.
        win = read(
            "src/lsm-runtime/src/lsmd.cpp")
        linux = read(
            "src/lsm-runtime/src/"
            "lsmd_linux.cpp")
        self.assertIn(
            "lsm::runtime::"
            "daemon_route_reads_with_method(",
            win)
        for fn in (
                "daemon_route_any_method",
                "daemon_route_read_fallback"):
            self.assertIn(
                "lsm::runtime::" + fn + "(",
                linux)
        # No GET-only guard is left
        # on a path-only or
        # read-fallback route.
        for route in (
                "/api/health", "/api/system",
                "/api/system/storage",
                "/api/setup/plan",
                "/api/guest/permissions",
                "/api/vms", "/api/vm/status",
                "/api/vm/log",
                "/api/vm/cmdline",
                "/api/apps/install/status",
                "/api/update/status",
                "/api/usb/devices",
                "/api/smbios/models",
                "/api/smbios/generate",
                "/api/smbios/show",
                "/api/smbios/esp-show",
                "/api/disk/inspect",
                "/api/stream/status",
                "/api/settings/resources",
                "/api/settings/display-mode",
                "/api/settings/display-backend",
                "/api/settings/display-scale",
                "/api/settings/ui-scale",
                "/api/settings/idle-shutdown",
                "/api/settings/auto-start",
                "/api/share"):
            self.assertNotIn(
                'method == "GET" && '
                'path == "' + route + '"',
                win)
        header = read(
            "src/lsm-runtime/include/lsm/"
            "daemon_route_methods.hpp")
        self.assertIn(
            "Parity item 131", header)
        tests = read(
            "tests/"
            "lsm_daemon_route_methods_"
            "tests.cpp")
        self.assertIn("item 131", tests)
        self.assertIn(
            "131. \u2705 Windows daemon route\n"
            "    methods follow the Linux",
            self.parity)
        self.assertIn(
            "parity item 131", self.docs)

    def test_compositor_test_answers_follow_linux(self):
        # Parity item 132: the
        # Windows POST
        # /api/compositor/test-window
        # ignored the window-create
        # result and answered a
        # failed frame present with
        # 200 {"ok":false} and no
        # error, where Linux
        # answers a failure with a
        # 409 carrying the error;
        # both daemons now build
        # the answers through the
        # shared header.
        win = read(
            "src/lsm-runtime/src/lsmd.cpp")
        linux = read(
            "src/lsm-runtime/src/"
            "lsmd_linux.cpp")
        for fn in (
                "compositor_test_success_json",
                "compositor_test_error_json",
                "kCompositorTestFailureHttpCode"):
            self.assertIn(
                "lsm::runtime::" + fn,
                win)
            self.assertIn(
                "lsm::runtime::" + fn,
                linux)
        self.assertIn(
            "compositor."
            "create_or_update_window(",
            win)
        self.assertNotIn(
            "present_bgra_frame(9001, 560, 340, "
            "560 * 4, px.data());\n"
            "            resp = http_response(200,",
            win)
        header = read(
            "src/lsm-runtime/include/lsm/"
            "compositor_test_answers.hpp")
        self.assertIn(
            "Parity item 132", header)
        tests = read(
            "tests/"
            "lsm_compositor_test_answers_"
            "tests.cpp")
        self.assertIn("item 132", tests)
        self.assertIn(
            "132. \u2705 Windows compositor\n"
            "    test-window answers follow",
            self.parity)
        self.assertIn(
            "parity item 132", self.docs)


    def test_setup_progress_window_route_methods_follow_linux(self):
        # Parity item 133: the
        # Linux setup progress
        # routes (/api/setup/progress
        # and its
        # /api/provision/status
        # alias) and window list
        # routes (/api/windows and
        # its /api/stream/windows
        # alias) match on the path
        # alone, like the item 131
        # read routes; the Windows
        # daemon required GET for
        # all four, so the same
        # request with another
        # method was a 404 unknown
        # route there. Both daemons
        # now classify the four
        # routes through the shared
        # header.
        win = read(
            "src/lsm-runtime/src/lsmd.cpp")
        linux = read(
            "src/lsm-runtime/src/"
            "lsmd_linux.cpp")
        for route in (
                "/api/setup/progress",
                "/api/provision/status",
                "/api/windows",
                "/api/stream/windows"):
            self.assertIn(
                'path == "' + route + '"',
                read(
                    "src/lsm-runtime/include/"
                    "lsm/"
                    "daemon_route_methods.hpp"))
        self.assertIn(
            "setup_progress_endpoint(path) &&\n"
            "                   lsm::runtime::"
            "daemon_route_reads_with_method(",
            win)
        self.assertIn(
            "window_list_endpoint(path) &&\n"
            "                   lsm::runtime::"
            "daemon_route_reads_with_method(",
            win)
        self.assertNotIn(
            'method == "GET" &&\n'
            '                   lsm::runtime::'
            "setup_progress_endpoint(path)",
            win)
        self.assertNotIn(
            'method == "GET" &&\n'
            '                   lsm::runtime::'
            "window_list_endpoint(path)",
            win)
        self.assertIn(
            "setup_progress_endpoint(path)&&"
            "lsm::runtime::"
            "daemon_route_any_method(path)",
            linux)
        self.assertIn(
            "window_list_endpoint(path)&&"
            "lsm::runtime::"
            "daemon_route_any_method(path)",
            linux)
        header = read(
            "src/lsm-runtime/include/lsm/"
            "daemon_route_methods.hpp")
        self.assertIn(
            "Parity item 133", header)
        tests = read(
            "tests/"
            "lsm_daemon_route_methods_"
            "tests.cpp")
        self.assertIn("item 133", tests)
        self.assertIn(
            "133. \u2705 Windows setup progress\n"
            "    and window list route",
            self.parity)
        self.assertIn(
            "parity item 133", self.docs)


    def test_daemon_kv_bodies_follow_linux(self):
        # Parity item 134: Linux
        # reads key=value bodies
        # literally (first '=',
        # no trimming, last value
        # wins; one trailing
        # carriage return dropped
        # except on the SMBIOS
        # apply and disk
        # import/resize routes,
        # which keep it). The
        # Windows daemon trimmed
        # line, key and value, so
        # "action = start" was
        # accepted there and
        # refused on Linux. Both
        # daemons now read through
        # the shared header.
        win = read(
            "src/lsm-runtime/src/lsmd.cpp")
        linux = read(
            "src/lsm-runtime/src/"
            "lsmd_linux.cpp")
        header = read(
            "src/lsm-runtime/include/lsm/"
            "daemon_kv.hpp")
        self.assertIn(
            "Parity item 134", header)
        self.assertIn(
            "daemon_parse_kv(body)", win)
        self.assertIn(
            "daemon_parse_kv(body)", linux)
        self.assertEqual(
            win.count(
                "daemon_parse_kv_raw("),
            3)
        self.assertEqual(
            linux.count(
                "daemon_parse_kv_raw(body)"),
            4)
        self.assertNotIn(
            "kv[trim_copy(line.substr(0, eq))]",
            win)
        tests = read(
            "tests/"
            "lsm_daemon_kv_tests.cpp")
        self.assertIn("item 134", tests)
        self.assertIn(
            "134. \u2705 Windows daemon\n"
            "    key=value bodies follow",
            self.parity)
        self.assertIn(
            "parity item 134", self.docs)


    def test_daemon_license_accepted_follows_linux(self):
        # Parity item 135: Linux
        # counts both license
        # spellings everywhere the
        # flag is read (the
        # Manager's JSON and the
        # key=value form, as a
        # substring match). The
        # Windows daemon read both
        # on setup/begin but only
        # the JSON spelling on
        # vm/install. Both daemons
        # now read through the
        # shared header.
        win = read(
            "src/lsm-runtime/src/lsmd.cpp")
        linux = read(
            "src/lsm-runtime/src/"
            "lsmd_linux.cpp")
        header = read(
            "src/lsm-runtime/include/lsm/"
            "vm_install_answers.hpp")
        self.assertIn(
            "Parity item 135", header)
        self.assertEqual(
            win.count(
                "daemon_license_accepted(body)"),
            2)
        self.assertEqual(
            linux.count(
                "daemon_license_accepted(body)"),
            3)
        self.assertNotIn(
            'body.find("\\"license_accepted\\":true")',
            win)
        self.assertNotIn(
            'body.find("\\"license_accepted\\":true")',
            linux)
        tests = read(
            "tests/"
            "lsm_vm_install_answers_tests.cpp")
        self.assertIn("item 135", tests)
        self.assertIn(
            "135. \u2705 Windows daemon\n"
            "    license-accepted reading",
            self.parity)
        self.assertIn(
            "parity item 135", self.docs)

    def test_stream_input_test_action_follows_linux(self):
        # Parity item 136: Linux
        # reads the input-test
        # action literally (first
        # "\"action\":\"", up to
        # the next quote, no
        # spacing tolerated, no
        # escape decoding). The
        # Windows daemon used the
        # general JSON string
        # reader. Both daemons now
        # read through the shared
        # header.
        win = read(
            "src/lsm-runtime/src/lsmd.cpp")
        linux = read(
            "src/lsm-runtime/src/"
            "lsmd_linux.cpp")
        header = read(
            "src/lsm-runtime/include/lsm/"
            "daemon_misc_answers.hpp")
        self.assertIn(
            "Parity item 136", header)
        self.assertEqual(
            win.count(
                "stream_input_test_action(body)"),
            1)
        self.assertEqual(
            linux.count(
                "stream_input_test_action(body)"),
            1)
        self.assertNotIn(
            'daemon_json_string(body, "action")',
            win)
        tests = read(
            "tests/"
            "lsm_daemon_misc_answers_tests.cpp")
        self.assertIn("item 136", tests)
        self.assertIn(
            "136. \u2705 Windows stream\n"
            "    input-test action reading",
            self.parity)
        self.assertIn(
            "parity item 136", self.docs)

    def test_smbios_esp_apply_target_follows_linux(self):
        # Parity item 137: Linux
        # selects the esp-apply
        # target by presence -- a
        # present vm= wins over
        # path= (an empty vm= is
        # the 400), a present-but-
        # empty path= is literal.
        # The Windows daemon read
        # both by non-empty value
        # and let path= win. Both
        # daemons now select
        # through the shared
        # header.
        win = read(
            "src/lsm-runtime/src/lsmd.cpp")
        linux = read(
            "src/lsm-runtime/src/"
            "lsmd_linux.cpp")
        header = read(
            "src/lsm-runtime/include/lsm/"
            "smbios_apply_answers.hpp")
        self.assertIn(
            "Parity item 137", header)
        self.assertEqual(
            win.count(
                "smbios_esp_apply_target("),
            1)
        self.assertEqual(
            linux.count(
                "smbios_esp_apply_target("),
            1)
        tests = read(
            "tests/"
            "lsm_smbios_apply_answers_tests.cpp")
        self.assertIn("item 137", tests)
        self.assertIn(
            "137. \u2705 Windows SMBIOS\n"
            "    esp-apply target selection",
            self.parity)
        self.assertIn(
            "parity item 137", self.docs)

    def test_disk_import_target_follows_linux(self):
        # Parity item 138: Linux
        # reads the disk import
        # dest/name by presence --
        # a present-but-empty
        # dest= or name= is the
        # literal empty target,
        # only an absent key takes
        # the default. The Windows
        # daemon read both by
        # non-empty value and
        # silently imported into
        # the served VM. Both
        # daemons now select
        # through the shared
        # header.
        win = read(
            "src/lsm-runtime/src/lsmd.cpp")
        linux = read(
            "src/lsm-runtime/src/"
            "lsmd_linux.cpp")
        header = read(
            "src/lsm-runtime/include/lsm/"
            "disk_answers.hpp")
        self.assertIn(
            "Parity item 138", header)
        self.assertEqual(
            win.count(
                "disk_import_target("),
            1)
        self.assertEqual(
            linux.count(
                "disk_import_target("),
            1)
        tests = read(
            "tests/"
            "lsm_disk_answers_tests.cpp")
        self.assertIn("item 138", tests)
        self.assertIn(
            "138. \u2705 Windows disk\n"
            "    import target selection",
            self.parity)
        self.assertIn(
            "parity item 138", self.docs)

    def test_vm_action_gate_follows_linux(self):
        # Parity item 139: Linux
        # POST /api/vm/action
        # validates the VM name,
        # then the action, and
        # never the VM folder's
        # existence -- stop on a
        # missing VM is the 200
        # already_stopped, an
        # unknown action the 400.
        # The Windows daemon
        # inserted a 404 folder
        # check between them.
        # Both daemons now decide
        # through the shared gate.
        win = read(
            "src/lsm-runtime/src/lsmd.cpp")
        linux = read(
            "src/lsm-runtime/src/"
            "lsmd_linux.cpp")
        header = read(
            "src/lsm-runtime/include/lsm/"
            "vm_power_answers.hpp")
        self.assertIn(
            "Parity item 139", header)
        self.assertEqual(
            win.count("vm_action_gate("), 1)
        self.assertEqual(
            linux.count("vm_action_gate("), 1)
        # The Windows vm/action
        # handler no longer answers
        # the folder 404.
        action = win.split(
            'path == "/api/vm/action"', 1)[1]
        action = action.split(
            'path == "/api/vm/export-info"', 1)[0]
        self.assertNotIn(
            '"VM not found: "', action)
        tests = read(
            "tests/"
            "lsm_vm_power_answers_tests.cpp")
        self.assertIn("item 139", tests)
        self.assertIn(
            "139. \u2705 Windows VM\n"
            "    action gate",
            self.parity)
        self.assertIn(
            "parity item 139", self.docs)

    def test_apps_shortcut_body_follows_linux(self):
        # Parity item 140: Linux
        # POST /api/apps/shortcut
        # reads the body as the
        # app id literally, so a
        # trailing newline names
        # no registered app (404).
        # The Windows daemon
        # trimmed the shortcut
        # body only. Both daemons
        # now read the shortcut/
        # remove id through the
        # shared reader.
        win = read(
            "src/lsm-runtime/src/lsmd.cpp")
        linux = read(
            "src/lsm-runtime/src/"
            "lsmd_linux.cpp")
        header = read(
            "src/lsm-runtime/include/lsm/"
            "apps_shortcut_remove_answers.hpp")
        self.assertIn(
            "Parity item 140", header)
        self.assertEqual(
            win.count("apps_body_app_id("), 2)
        self.assertEqual(
            linux.count("apps_body_app_id("), 2)
        # The Windows shortcut
        # handler no longer trims
        # the body.
        shortcut = win.split(
            'path == "/api/apps/shortcut"', 1)[1]
        shortcut = shortcut.split(
            'path == "/api/apps/launch"', 1)[0]
        self.assertNotIn(
            "trim_copy", shortcut)
        tests = read(
            "tests/"
            "lsm_apps_shortcut_remove_"
            "answers_tests.cpp")
        self.assertIn("item 140", tests)
        self.assertIn(
            "140. \u2705 Windows apps\n"
            "    shortcut body",
            self.parity)
        self.assertIn(
            "parity item 140", self.docs)

    def test_usb_body_follows_linux(self):
        # Parity item 141: Linux
        # POST /api/usb/attach|detach
        # reads the selector with
        # usb_trim(): trailing
        # space/tab/CR/LF drop,
        # only leading space/tab,
        # so a leading newline
        # names no device (404).
        # The Windows daemon
        # trimmed leading CR/LF
        # too. Both daemons now
        # read the body through
        # the shared reader.
        win = read(
            "src/lsm-runtime/src/lsmd.cpp")
        linux = read(
            "src/lsm-runtime/src/"
            "lsmd_linux.cpp")
        header = read(
            "src/lsm-runtime/include/lsm/"
            "usb_daemon_answers.hpp")
        self.assertIn(
            "Parity item 141", header)
        self.assertEqual(
            win.count("usb_body_selector("), 2)
        self.assertEqual(
            linux.count("usb_body_selector("), 1)
        usb = win.split(
            'path == "/api/usb/grant-permission"',
            1)[1]
        usb = usb.split(
            'path == "/api/smbios/models"',
            1)[0]
        self.assertNotIn(
            "find_first_not_of", usb)
        tests = read(
            "tests/"
            "lsm_usb_daemon_answers_"
            "tests.cpp")
        self.assertIn("item 141", tests)
        self.assertIn(
            "141. \u2705 Windows USB\n"
            "    attach/detach body",
            self.parity)
        self.assertIn(
            "parity item 141", self.docs)

    def test_usb_devices_dispatch_follows_linux(self):
        # Parity item 142: Linux
        # /api/usb/devices reads
        # the list with any
        # method; attach/detach
        # are POST-only. The
        # Windows daemon gated
        # the list on GET, so
        # another method on
        # /api/usb/devices fell
        # through to detach.
        # Both daemons now
        # dispatch through the
        # shared classifier.
        win = read(
            "src/lsm-runtime/src/lsmd.cpp")
        linux = read(
            "src/lsm-runtime/src/"
            "lsmd_linux.cpp")
        header = read(
            "src/lsm-runtime/include/lsm/"
            "usb_daemon_answers.hpp")
        self.assertIn(
            "Parity item 142", header)
        self.assertIn(
            "usb_route_action(", header)
        self.assertEqual(
            win.count("usb_route_action("), 2)
        self.assertEqual(
            linux.count("usb_route_action("), 1)
        usb = win.split(
            'path == "/api/usb/grant-permission"',
            1)[1]
        usb = usb.split(
            'path == "/api/smbios/models"',
            1)[0]
        self.assertNotIn(
            'method == "GET"', usb)
        self.assertIn(
            "UsbRouteAction::List", usb)
        tests = read(
            "tests/"
            "lsm_usb_daemon_answers_"
            "tests.cpp")
        self.assertIn("item 142", tests)
        self.assertIn(
            "142. \u2705 Windows USB devices\n"
            "    route dispatch",
            self.parity)
        self.assertIn(
            "parity item 142", self.docs)

    def test_usb_cli_selector_trim_follows_linux(self):
        # Parity item 143: the
        # Linux CLI passes the
        # usb attach/detach
        # selector raw to the
        # daemon, whose
        # usb_trim() drops
        # trailing space/tab/
        # CR/LF but only leading
        # space/tab. The Windows
        # CLI resolved locally
        # with a generic
        # all-whitespace trim,
        # so a leading-newline
        # selector attached/
        # detached there. The
        # shared resolver now
        # reads it through
        # usb_body_selector.
        header = read(
            "src/lsm-runtime/include/lsm/"
            "usb_cli.hpp")
        # Parity item 187 superseded
        # the local resolution: the
        # selector now reaches the
        # daemon raw, whose
        # usb_body_selector applies
        # the same item 141/143 trim.
        self.assertNotIn(
            "usb_cli_resolve", header)
        self.assertNotIn(
            "usb_cli_detail::trim", header)
        self.assertIn(
            'daemon_http("POST", "/api/usb/"'
            ' + sub, argv[3], resp)',
            self.cli)
        daemon_header = read(
            "src/lsm-runtime/include/lsm/"
            "usb_daemon_answers.hpp")
        self.assertIn(
            "usb_body_selector", daemon_header)
        linux_cli = read(
            "src/lsm-runtime/src/"
            "lsm_cli_linux.cpp")
        self.assertIn(
            'http_request("POST","/api/usb/"'
            '+sub,argv[3])', linux_cli)
        tests = read(
            "tests/lsm_usb_daemon_answers_"
            "tests.cpp")
        self.assertIn("usb_body_selector", tests)
        self.assertIn(
            "143. \u2705 Windows USB CLI\n"
            "    selector trim",
            self.parity)
        self.assertIn(
            "parity item 143", self.docs)

    def test_vm_settings_integers_follow_linux(self):
        # Parity item 144: the
        # Linux daemon reads the
        # VM settings integer
        # values (cpus /
        # memory_mib / hdd_gib)
        # whole, so a trailing
        # space is the 400
        # integer refusal and an
        # overflowing value
        # fails instead of
        # saturating. The
        # Windows daemon trimmed
        # the value first, so
        # the same body was
        # accepted there. Both
        # daemons now read the
        # integers through the
        # shared daemon_parse_ll.
        header = read(
            "src/lsm-runtime/include/lsm/"
            "daemon_kv.hpp")
        self.assertIn(
            "Parity item 144", header)
        self.assertIn(
            "daemon_parse_ll", header)
        self.assertIn(
            "std::stoll(s, &used)",
            header)
        self.assertIn(
            "daemon_parse_ll(text, out)",
            self.daemon)
        linux_daemon = read(
            "src/lsm-runtime/src/"
            "lsmd_linux.cpp")
        self.assertIn(
            "daemon_parse_ll(s,out)",
            linux_daemon)
        tests = read(
            "tests/lsm_daemon_kv_tests.cpp")
        self.assertIn("item 144", tests)
        self.assertIn(
            "144. \u2705 Windows VM settings\n"
            "    integer values",
            self.parity)
        self.assertIn(
            "parity item 144", self.docs)

    def test_cli_option_scan_start_follows_linux(self):
        # Parity item 145: the
        # Linux CLI scans each
        # subcommand's options
        # only after its
        # positional arguments
        # (smbios from argv[3],
        # disk/vm import from
        # argv[4], disk resize /
        # smbios esp-restore
        # flags from argv[5]), so
        # a positional spelled
        # like a flag (an image
        # named --dest, a resize
        # image named
        # --allow-shrink) is
        # never read as that
        # option or flag. The
        # Windows CLI scanned
        # from argv[2] for every
        # command. Both CLIs now
        # scan through the shared
        # cli_opt_from /
        # cli_flag_from at the
        # Linux start index.
        header = read(
            "src/lsm-runtime/include/lsm/"
            "cli_opt_scan.hpp")
        self.assertIn(
            "Parity item 145", header)
        self.assertIn(
            "cli_opt_from", header)
        self.assertIn(
            "cli_flag_from", header)
        self.assertIn(
            "cli_opt(argc, argv, 4, \"--dest\")",
            self.cli)
        self.assertIn(
            "cli_flag(argc, argv, 5, "
            "\"--allow-shrink\")",
            self.cli)
        self.assertIn(
            "cli_flag(argc, argv, 5, "
            "\"--allow-running-replace\")",
            self.cli)
        self.assertNotIn(
            "for (int i = 2; i + 1 < argc",
            self.cli)
        linux_cli = read(
            "src/lsm-runtime/src/"
            "lsm_cli_linux.cpp")
        self.assertIn(
            "cli_opt_from(argc,argv,3,name)",
            linux_cli)
        self.assertIn(
            "cli_opt_from(argc,argv,4,n)",
            linux_cli)
        self.assertIn(
            "cli_flag_from(argc,argv,5,"
            "\"--allow-shrink\")",
            linux_cli)
        tests = read(
            "tests/lsm_cli_opt_scan_tests.cpp")
        self.assertIn("item 145", tests)
        self.assertIn(
            "145. \u2705 Windows CLI option\n"
            "    scan start",
            self.parity)
        self.assertIn(
            "parity item 145", self.docs)

    def test_display_mode_body_follows_linux(self):
        # Parity item 146: Linux
        # reads the display-mode
        # endpoint body literally
        # (the bare mode, trailing
        # newline/CR/space dropped)
        # and refuses the per-VM
        # settings form's
        # display_mode=window
        # spelling, which belongs
        # to /api/vm/settings. The
        # Windows daemon stripped
        # that prefix and switched
        # the mode for a body Linux
        # refuses 400. Both daemons
        # now read through the
        # shared display_mode_
        # from_body / display_mode_
        # valid.
        header = read(
            "src/lsm-runtime/include/lsm/"
            "display_mode_answers.hpp")
        self.assertIn(
            "Parity item 146", header)
        self.assertIn(
            "display_mode_from_body", header)
        self.assertIn(
            "display_mode_valid", header)
        self.assertIn(
            "display_mode_from_body(\n"
            "                    "
            "extract_http_body(req))",
            self.daemon)
        self.assertNotIn(
            'const std::string prefix = '
            '"display_mode=";',
            self.daemon)
        linux_daemon = read(
            "src/lsm-runtime/src/"
            "lsmd_linux.cpp")
        self.assertIn(
            "display_mode_from_body(body)",
            linux_daemon)
        self.assertIn(
            "display_mode_valid(mode)",
            linux_daemon)
        tests = read(
            "tests/"
            "lsm_display_mode_answers_tests.cpp")
        self.assertIn("item 146", tests)
        self.assertIn(
            "146. \u2705 Windows display-mode\n"
            "    body",
            self.parity)
        self.assertIn(
            "parity item 146", self.docs)


    def test_display_scale_backend_bodies_follow_linux(self):
        # Parity item 147: Linux
        # reads the display-scale
        # and display-backend
        # endpoint bodies literally
        # (the bare value, trailing
        # newline/CR/space dropped)
        # and refuses the per-VM
        # settings form's
        # rootless_scale=1.5 /
        # rootless_backend=auto
        # spellings, which belong
        # to /api/vm/settings. The
        # Windows daemon stripped
        # those prefixes and set
        # the scale / accepted the
        # backend for bodies Linux
        # refuses 400. Both daemons
        # now read through the
        # shared display_scale_
        # from_body / display_
        # backend_from_body.
        header = read(
            "src/lsm-runtime/include/lsm/"
            "display_scale_answers.hpp")
        self.assertIn(
            "Parity item 147", header)
        self.assertIn(
            "display_scale_from_body", header)
        self.assertIn(
            "display_scale_valid", header)
        backend_header = read(
            "src/lsm-runtime/include/lsm/"
            "display_backend.hpp")
        self.assertIn(
            "Parity item 147", backend_header)
        self.assertNotIn(
            'const std::string prefix = '
            '"rootless_backend=";',
            backend_header)
        self.assertIn(
            "display_scale_from_body(\n"
            "                    "
            "extract_http_body(req))",
            self.daemon)
        self.assertNotIn(
            'const std::string prefix = '
            '"rootless_scale=";',
            self.daemon)
        linux_daemon = read(
            "src/lsm-runtime/src/"
            "lsmd_linux.cpp")
        self.assertIn(
            "display_scale_from_body(body)",
            linux_daemon)
        self.assertIn(
            "display_scale_valid(scale)",
            linux_daemon)
        self.assertIn(
            "display_backend_from_body(body)",
            linux_daemon)
        self.assertIn(
            "display_backend_valid(backend)",
            linux_daemon)
        tests = read(
            "tests/"
            "lsm_display_scale_answers_tests.cpp")
        self.assertIn("item 147", tests)
        backend_tests = read(
            "tests/"
            "lsm_display_backend_tests.cpp")
        self.assertIn("item 147", backend_tests)
        self.assertIn(
            "147. \u2705 Windows display-scale /\n"
            "    display-backend bodies",
            self.parity)
        self.assertIn(
            "parity item 147", self.docs)


    def test_vm_settings_rootless_backend_value_exact(self):
        # Parity item 148: Linux
        # reads the per-VM settings
        # form's rootless_backend
        # value exactly (parse_kv
        # keeps its spaces), so
        # "rootless_backend=auto "
        # is refused 400. The
        # Windows form reused the
        # display-backend endpoint
        # decision, whose body
        # reading drops trailing
        # newline/CR/space, so the
        # same value was accepted
        # (200 / 409) there. The
        # form now decides on the
        # exact value through the
        # shared header; the
        # endpoint keeps the body
        # reading.
        header = read(
            "src/lsm-runtime/include/lsm/"
            "display_backend.hpp")
        self.assertIn(
            "Parity item 148", header)
        self.assertIn(
            "display_backend_windows_"
            "decision_for_value",
            header)
        self.assertIn(
            "display_backend_windows_"
            "decision_for_value(\n"
            "                    "
            'get("rootless_backend"))',
            self.daemon)
        linux_daemon = read(
            "src/lsm-runtime/src/"
            "lsmd_linux.cpp")
        self.assertIn(
            "display_backend_valid(backend)",
            linux_daemon)
        tests = read(
            "tests/"
            "lsm_display_backend_tests.cpp")
        self.assertIn("item 148", tests)
        self.assertIn(
            "148. \u2705 Windows per-VM settings\n"
            "    `rootless_backend` value",
            self.parity)
        self.assertIn(
            "parity item 148", self.docs)


    def test_btm_profile_path_answers_quoted(self):
        # Parity item 149: Linux
        # streams the std::filesystem
        # path itself, which prints
        # quoted (std::quoted), so
        # btm-profile answers
        # 'Wrote "com.lsm...mobileconfig"'
        # with the same quoting in
        # both error lines. The
        # Windows command printed the
        # path bare. Both CLIs now
        # format through the shared
        # header; the brand word
        # stays each OS's own.
        header = read(
            "src/lsm-runtime/include/lsm/"
            "btm_profile.hpp")
        self.assertIn(
            "Parity item 149", header)
        for fn in (
                "btm_profile_path_display",
                "btm_profile_exists_error",
                "btm_profile_cannot_write_error",
                "btm_profile_wrote_message"):
            self.assertIn(fn, header)
        linux_cli = read(
            "src/lsm-runtime/src/"
            "lsm_cli_linux.cpp")
        for fn in (
                "btm_profile_exists_error",
                "btm_profile_cannot_write_error",
                "btm_profile_wrote_message"):
            self.assertIn(fn, linux_cli)
        self.assertNotIn(
            '<< "Wrote " << out.string()',
            self.cli)
        tests = read(
            "tests/"
            "lsm_btm_profile_tests.cpp")
        self.assertIn("item 149", tests)
        self.assertIn(
            "149. \u2705 Windows `guest-agent\n"
            "    btm-profile` path answers",
            self.parity)
        self.assertIn(
            "parity item 149", self.docs)



    def test_progress_guidance_lines(self):
        # Parity item 150: the
        # commands that start
        # background work name the
        # command that shows the
        # progress on Linux (manager
        # --setup after setup,
        # setup-progress --watch
        # after install/repair).
        # Windows named
        # setup-progress after setup
        # and pointed install/repair
        # at the raw
        # "GET /api/setup/progress"
        # endpoint. Both CLIs now
        # print through the shared
        # header.
        header = read(
            "src/lsm-runtime/include/lsm/"
            "setup_progress_cli.hpp")
        self.assertIn(
            "Parity item 150", header)
        for fn in (
                "setup_started_message",
                "install_started_message",
                "repair_running_message"):
            self.assertIn(fn, header)
        linux_cli = read(
            "src/lsm-runtime/src/"
            "lsm_cli_linux.cpp")
        for fn in (
                "setup_started_message",
                "install_started_message",
                "repair_running_message"):
            self.assertIn(fn, linux_cli)
            self.assertIn(fn, self.cli)
        self.assertNotIn(
            "Progress: GET /api/setup/progress",
            self.cli)
        tests = read(
            "tests/"
            "lsm_setup_progress_cli_tests.cpp")
        self.assertIn("item 150", tests)
        self.assertIn(
            "150. \u2705 Windows progress guidance\n"
            "    lines follow the Linux contract",
            self.parity)
        self.assertIn(
            "parity item 150", self.docs)

    def test_cli_result_lines(self):
        # Parity item 151: the CLI
        # result lines follow the
        # Linux contract -- the
        # apps-sync success line with
        # its next-step guidance, the
        # offline vm delete success
        # line with the GiB size, the
        # qmp-status failure line, and
        # bench exiting 1 when no
        # frame was presented.
        # Windows dropped the
        # guidance and the size, said
        # "QMP AF_UNIX query failed:"
        # and exited 0 from bench
        # regardless. Both CLIs now
        # answer through the shared
        # header.
        header = read(
            "src/lsm-runtime/include/lsm/"
            "cli_result_lines.hpp")
        self.assertIn(
            "Parity item 151", header)
        for fn in (
                "apps_sync_success_message",
                "qmp_status_failure_message",
                "vm_delete_success_message",
                "bench_exit_code"):
            self.assertIn(fn, header)
        linux_cli = read(
            "src/lsm-runtime/src/"
            "lsm_cli_linux.cpp")
        for fn in (
                "apps_sync_success_message",
                "qmp_status_failure_message",
                "vm_delete_success_message",
                "bench_exit_code"):
            self.assertIn(fn, linux_cli)
            self.assertIn(fn, self.cli)
        self.assertNotIn(
            "QMP AF_UNIX query failed",
            self.cli)
        tests = read(
            "tests/"
            "lsm_cli_result_lines_tests.cpp")
        self.assertIn("item 151", tests)
        self.assertIn(
            "151. \u2705 Windows CLI result lines\n"
            "    follow the Linux contract",
            self.parity)
        self.assertIn(
            "parity item 151", self.docs)


    def test_cli_delete_current_line(self):
        # Parity item 152: an offline
        # vm delete of the current VM
        # answers Current VM: <next>
        # (or (none)) before the
        # deleted line, like Linux.
        # Windows moved selected-vm
        # silently and, with none
        # persisted, neither named nor
        # recorded the next VM. Both
        # CLIs now decide and answer
        # through the shared header.
        header = read(
            "src/lsm-runtime/include/lsm/"
            "cli_result_lines.hpp")
        self.assertIn(
            "Parity item 152", header)
        for fn in (
                "vm_delete_was_current",
                "vm_delete_current_message"):
            self.assertIn(fn, header)
        linux_cli = read(
            "src/lsm-runtime/src/"
            "lsm_cli_linux.cpp")
        for fn in (
                "vm_delete_was_current",
                "vm_delete_current_message"):
            self.assertIn(fn, linux_cli)
            self.assertIn(fn, self.cli)
        self.assertNotIn(
            '"Current VM: "',
            self.cli)
        tests = read(
            "tests/"
            "lsm_cli_result_lines_tests.cpp")
        self.assertIn("item 152", tests)
        self.assertIn(
            "152. \u2705 Windows offline `vm delete`\n"
            "    of the current VM answers",
            self.parity)
        self.assertIn(
            "parity item 152", self.docs)


    def test_setup_storage_gate(self):
        # Parity item 153: the
        # storage change gate reads
        # the path first (picker /
        # cancelled) and then refuses
        # naming setup, the import or
        # macOS in that order, like
        # Linux. Windows checked one
        # combined busy condition
        # before the picker and
        # answered every refusal with
        # the setup wording. Both
        # daemons now decide through
        # the shared header; Windows
        # keeps its setup lock folded
        # into the setup input.
        header = read(
            "src/lsm-runtime/include/lsm/"
            "setup_storage_answers.hpp")
        self.assertIn(
            "Parity item 153", header)
        self.assertIn(
            "setup_storage_gate", header)
        for wording in (
                "Stop setup before ",
                "Stop the import before ",
                "Stop macOS before "):
            self.assertIn(wording, header)
        linux_daemon = read(
            "src/lsm-runtime/src/"
            "lsmd_linux.cpp")
        self.assertIn(
            "setup_storage_gate",
            linux_daemon)
        self.assertIn(
            "setup_storage_gate",
            self.daemon)
        self.assertIn(
            "setup_lock_active",
            self.daemon)
        self.assertNotIn(
            '"Stop setup before '
            'changing its storage '
            'location."',
            self.daemon)
        self.assertNotIn(
            '"Stop setup before '
            'changing its storage '
            'location."',
            linux_daemon)
        tests = read(
            "tests/"
            "lsm_setup_storage_"
            "answers_tests.cpp")
        self.assertIn("item 153", tests)
        self.assertIn(
            "153. \u2705 Windows storage "
            "change\n"
            "    gate follows the Linux",
            self.parity)
        self.assertIn(
            "parity item 153", self.docs)

    def test_vm_install_gate(self):
        # Parity item 154: the gate
        # in front of POST
        # /api/vm/install refuses
        # every OS kind alike in the
        # Linux order -- setup
        # running, then an import or
        # install running, then an
        # unusable storage location
        # -- and a planned (legacy)
        # kind is refused only by
        # the shared install check.
        # Windows refused legacy
        # first in its own wording,
        # combined the Tahoe busy
        # refusal into one wording,
        # and ignored a failed Tahoe
        # storage inspection. Both
        # daemons now decide through
        # the shared header.
        header = read(
            "src/lsm-runtime/include/lsm/"
            "vm_install_answers.hpp")
        self.assertIn(
            "Parity item 154", header)
        self.assertIn(
            "vm_install_gate", header)
        for wording in (
                "macOS setup is already ",
                "An import or install is ",
                "Storage location cannot "):
            self.assertIn(wording, header)
        linux_daemon = read(
            "src/lsm-runtime/src/"
            "lsmd_linux.cpp")
        self.assertIn(
            "vm_install_gate",
            linux_daemon)
        self.assertIn(
            "vm_install_gate",
            self.daemon)
        self.assertNotIn(
            "cannot be installed by "
            "WSM yet",
            self.daemon)
        tests = read(
            "tests/"
            "lsm_vm_install_"
            "answers_tests.cpp")
        self.assertIn("item 154", tests)
        self.assertIn(
            "154. \u2705 Windows vm/install gate\n"
            "    follows the Linux contract",
            self.parity)
        self.assertIn(
            "parity item 154", self.docs)

    def test_cli_import_open_no_shortcut(self):
        # Parity item 155: `lsm import`
        # and `lsm open` register the
        # app and create no shortcut
        # on Linux, answering
        # `Imported: ...` plus the
        # `No shortcut created` next
        # step. Windows created a
        # Start Menu shortcut in both
        # (announced by import, silent
        # in open, which also answered
        # `Registered & ready to
        # launch` and failed as `Open
        # failed`). Both CLIs now
        # answer through the shared
        # header and neither creates a
        # shortcut here.
        header = read(
            "src/lsm-runtime/include/lsm/"
            "cli_result_lines.hpp")
        self.assertIn(
            "Parity item 155", header)
        self.assertIn(
            "app_import_success_message",
            header)
        self.assertIn(
            "No shortcut created; use ",
            header)
        linux_cli = read(
            "src/lsm-runtime/src/"
            "lsm_cli_linux.cpp")
        self.assertIn(
            "app_import_success_message",
            linux_cli)
        self.assertIn(
            "app_import_success_message",
            self.cli)
        self.assertNotIn(
            "Registered & ready to "
            "launch", self.cli)
        self.assertNotIn(
            '"Open failed: "', self.cli)
        self.assertNotIn(
            "and create Start Menu "
            "shortcut", self.cli)
        tests = read(
            "tests/"
            "lsm_cli_result_lines_tests.cpp")
        self.assertIn("item 155", tests)
        self.assertIn(
            "155. \u2705 Windows CLI "
            "import/open\n"
            "    create no shortcut",
            self.parity)
        self.assertIn(
            "parity item 155", self.docs)

    def test_manager_app_install_no_shortcut(self):
        # Parity item 156: the Linux
        # install job records the app
        # and its icon only -- no
        # desktop shortcut on install
        # or launch, only the
        # Manager's per-app "Create
        # desktop shortcut" creates
        # one. The Windows job also
        # wrote Start menu and
        # Desktop shortcuts for every
        # installed or scan-seeded
        # built-in app, under the
        # stage "Adding to Start menu
        # and Desktop". Both OSes now
        # pin the decision and the
        # recording stage in the
        # shared header, and the
        # Windows job creates no
        # shortcut here.
        header = read(
            "src/lsm-runtime/include/lsm/"
            "app_install_status.hpp")
        self.assertIn(
            "Parity item 156", header)
        self.assertIn(
            "app_install_creates_shortcut",
            header)
        self.assertIn(
            "app_install_library_stage",
            header)
        self.assertIn(
            '"Adding to library"', header)
        installer = read(
            "src/lsm-runtime/src/"
            "app_installer.cpp")
        self.assertIn(
            "app_install_library_stage()",
            installer)
        self.assertNotIn(
            "create_app_start_menu_shortcut",
            installer)
        self.assertNotIn(
            "Adding to Start menu",
            installer)
        linux_daemon = read(
            "src/lsm-runtime/src/"
            "lsmd_linux.cpp")
        self.assertIn(
            "parity item 156", linux_daemon)
        tests = read(
            "tests/"
            "lsm_app_install_status_tests.cpp")
        self.assertIn("item 156", tests)
        self.assertIn(
            "156. \u2705 Windows Manager app\n"
            "    install creates no shortcut",
            self.parity)
        self.assertIn(
            "parity item 156", self.docs)


    def test_offline_repair_busy_gate(self):
        # Parity item 157: the busy
        # refusal in front of POST
        # /api/guest/offline-repair
        # names the job that is
        # running. Linux has no
        # daemon pre-check: its
        # provisioner refuses a
        # setup/repair already
        # running as "macOS
        # setup/repair is already
        # running", and an import
        # alone does not stop the
        # repair. Windows keeps its
        # safety-side import refusal
        # but answered both cases
        # with one combined wording.
        # Both OSes now decide
        # through the shared header.
        header = read(
            "src/lsm-runtime/include/lsm/"
            "vm_install_answers.hpp")
        self.assertIn(
            "Parity item 157", header)
        self.assertIn(
            "offline_repair_gate", header)
        for wording in (
                "macOS setup/repair is ",
                "An import is already "):
            self.assertIn(wording, header)
        linux_provisioner = read(
            "src/lsm-runtime/src/"
            "provisioner_linux.cpp")
        self.assertIn(
            "offline_repair_gate",
            linux_provisioner)
        self.assertIn(
            "offline_repair_gate",
            self.daemon)
        self.assertNotIn(
            "macOS setup or an import "
            "is already running",
            self.daemon)
        tests = read(
            "tests/"
            "lsm_vm_install_"
            "answers_tests.cpp")
        self.assertIn("item 157", tests)
        self.assertIn(
            "157. \u2705 Windows offline-repair\n"
            "    busy gate follows the Linux",
            self.parity)
        self.assertIn(
            "parity item 157", self.docs)


    def test_setup_import_gate(self):
        # Parity item 158: the gate
        # in front of POST
        # /api/setup/import (and
        # /api/vm/import) validates
        # the request first on both
        # routes -- VM name, then
        # CPU/memory range, then
        # display mode -- and only
        # then refuses for a setup
        # or an import already
        # running, in the Linux
        # order and wording. The
        # Windows daemon refused a
        # busy setup/import before
        # any validation. Both
        # OSes now decide through
        # the shared header.
        header = read(
            "src/lsm-runtime/include/lsm/"
            "vm_import_export_contract.hpp")
        self.assertIn(
            "Parity item 158", header)
        self.assertIn(
            "vm_import_gate", header)
        for wording in (
                "CPU or memory value is out of range.",
                "Display mode must be window or desktop.",
                "macOS setup is already running.",
                "An import is already running."):
            self.assertIn(wording, header)
        linux = read(
            "src/lsm-runtime/src/"
            "lsmd_linux.cpp")
        self.assertIn(
            "vm_import_gate", linux)
        self.assertIn(
            "vm_import_gate", self.daemon)
        tests = read(
            "tests/"
            "lsm_vm_import_export_"
            "contract_tests.cpp")
        self.assertIn("item 158", tests)
        self.assertIn(
            "158. \u2705 Windows setup/import\n"
            "    gate follows the Linux",
            self.parity)
        self.assertIn(
            "parity item 158", self.docs)


    def test_setup_begin_gate(self):
        # Parity item 159: the busy
        # refusal in front of POST
        # /api/setup/begin (and its
        # /api/provision/start
        # alias) follows the Linux
        # order. Linux parses the
        # account/locale settings,
        # then the csr options, and
        # only then does its
        # provisioner refuse an
        # unaccepted license and a
        # setup already running
        # ("macOS setup is already
        # running", no period); an
        # import alone does not
        # stop setup. Windows
        # refused a running import
        # before any parsing and
        # answered setup-busy as
        # "Setup is already
        # running.". The import
        # refusal is kept (safety
        # side, not loosened) but
        # evaluated after parsing
        # and license acceptance;
        # both OSes decide the
        # wording through the
        # shared header.
        header = read(
            "src/lsm-runtime/include/lsm/"
            "vm_install_answers.hpp")
        self.assertIn(
            "Parity item 159", header)
        self.assertIn(
            "setup_begin_gate", header)
        for wording in (
                "macOS setup is already ",
                "An import is already "):
            self.assertIn(wording, header)
        segment = self.daemon[
            self.daemon.index(
                '"/api/setup/begin"'):
            self.daemon.index(
                '"/api/setup/repair"')]
        self.assertLess(
            segment.index(
                "parse_fresh_install_"
                "settings_json"),
            segment.index(
                "parse_csr_options_json"))
        self.assertLess(
            segment.index(
                "parse_csr_options_json"),
            segment.index(
                "setup_begin_gate"))
        self.assertLess(
            segment.index(
                "setup_begin_gate"),
            segment.index(
                "provisioner.begin"))
        self.assertIn(
            "accepted && import_running()",
            segment)
        self.assertNotIn(
            'import_running() ? '
            '"An import is already '
            'running."',
            self.daemon)
        linux_provisioner = read(
            "src/lsm-runtime/src/"
            "provisioner_linux.cpp")
        self.assertIn(
            "setup_begin_gate",
            linux_provisioner)
        windows_provisioner = read(
            "src/lsm-runtime/src/"
            "provisioner.cpp")
        self.assertIn(
            "setup_begin_gate",
            windows_provisioner)
        tests = read(
            "tests/"
            "lsm_vm_install_"
            "answers_tests.cpp")
        self.assertIn("item 159", tests)
        self.assertIn(
            "159. \u2705 Windows setup/begin busy gate\n"
            "    follows the Linux contract",
            self.parity)
        self.assertIn(
            "parity item 159", self.docs)


    def test_provisioner_busy_gates(self):
        # Parity item 160: the busy
        # refusals inside the
        # provisioner follow the
        # Linux order and wording.
        # Additional-VM install:
        # Linux refuses a setup
        # already running before
        # the license, account
        # validation, VM name and
        # existing-VM checks;
        # Windows checked all of
        # those first. First-boot
        # repair: Linux answers a
        # setup already running as
        # "setup already running"
        # (no period); Windows
        # checked its SSH-tools
        # prerequisite first and
        # answered "Setup is
        # already running.". The
        # SSH-tools prerequisite is
        # kept (not loosened),
        # evaluated only once the
        # repair holds the running
        # slot; each OS keeps its
        # own repair mechanics.
        header = read(
            "src/lsm-runtime/include/lsm/"
            "vm_install_answers.hpp")
        self.assertIn(
            "Parity item 160", header)
        self.assertIn(
            "setup_repair_gate", header)
        self.assertIn(
            '"setup already "', header)
        windows_provisioner = read(
            "src/lsm-runtime/src/"
            "provisioner.cpp")
        self.assertNotIn(
            '"Setup is already running."',
            windows_provisioner)
        additional = windows_provisioner[
            windows_provisioner.index(
                "Provisioner::begin_additional"):
            windows_provisioner.index(
                "void Provisioner::run()")]
        self.assertLess(
            additional.index("if (busy())"),
            additional.index(
                "additional_vm_begin_gate"))
        self.assertLess(
            additional.index("busy()"),
            additional.index(
                "validate_fresh_install_"
                "settings"))
        self.assertIn(
            "setup_begin_gate(true, false)",
            additional)
        repair = windows_provisioner[
            windows_provisioner.index(
                "Provisioner::repair_first_boot"):
            windows_provisioner.index(
                "Provisioner::"
                "finish_goldengate_first_boot")]
        self.assertLess(
            repair.index(
                "setup_repair_gate"),
            repair.index(
                "ssh_tools_available"))
        self.assertIn("running_ = false", repair)
        linux_provisioner = read(
            "src/lsm-runtime/src/"
            "provisioner_linux.cpp")
        self.assertIn(
            "setup_repair_gate",
            linux_provisioner)
        tests = read(
            "tests/"
            "lsm_vm_install_"
            "answers_tests.cpp")
        self.assertIn("item 160", tests)
        self.assertIn(
            "160. \u2705 Windows provisioner busy\n"
            "    gates follow the Linux contract",
            self.parity)
        self.assertIn(
            "parity item 160", self.docs)



    def test_additional_vm_exists_gate(self):
        # Parity item 161: the
        # existing-VM check inside
        # begin_additional counts
        # either marker on Linux
        # (vm.toml or disk.qcow2),
        # so a leftover disk alone
        # is refused unmodified;
        # Windows checked vm.toml
        # only, so that folder
        # passed its second gate
        # and setup proceeded onto
        # the existing disk. An
        # empty leftover folder
        # still proceeds on both.
        header = read(
            "src/lsm-runtime/include/lsm/"
            "vm_install_answers.hpp")
        self.assertIn(
            "Parity item 161", header)
        self.assertIn(
            "additional_vm_exists_gate",
            header)
        self.assertIn(
            "vm_toml_exists || disk_exists",
            header)
        windows_provisioner = read(
            "src/lsm-runtime/src/"
            "provisioner.cpp")
        additional = windows_provisioner[
            windows_provisioner.index(
                "Provisioner::begin_additional"):
            windows_provisioner.index(
                "void Provisioner::run()")]
        # Item 162: Windows now
        # answers through the
        # begin gate, which wraps
        # the exists gate.
        self.assertIn(
            "additional_vm_begin_gate",
            additional)
        self.assertIn(
            'fs::exists(vm_dir + "\\\\vm.toml")',
            additional)
        self.assertIn(
            'fs::exists(vm_dir + "\\\\disk.qcow2")',
            additional)
        self.assertLess(
            additional.index(
                "additional_vm_begin_gate"),
            additional.index("start_setup"))
        linux_provisioner = read(
            "src/lsm-runtime/src/"
            "provisioner_linux.cpp")
        linux_additional = linux_provisioner[
            linux_provisioner.index(
                "Provisioner::begin_additional"):
            linux_provisioner.index(
                "namespace {",
                linux_provisioner.index(
                    "Provisioner::begin_additional"))]
        self.assertIn(
            "additional_vm_begin_gate",
            linux_additional)
        self.assertIn(
            'fs::exists(dir/"vm.toml")',
            linux_additional)
        self.assertIn(
            'fs::exists(dir/"disk.qcow2")',
            linux_additional)
        tests = read(
            "tests/"
            "lsm_vm_install_"
            "answers_tests.cpp")
        self.assertIn("item 161", tests)
        self.assertIn(
            "161. \u2705 Windows additional-VM\n"
            "    existing check follows the\n"
            "    Linux contract",
            self.parity)
        self.assertIn(
            "parity item 161", self.docs)


    def test_additional_vm_begin_order(self):
        # Parity item 162: after
        # the busy refusal (item
        # 160), Linux refuses the
        # VM name and the
        # existing VM (item 161)
        # before the unaccepted
        # license and the account
        # validation (begin());
        # Windows checked the
        # license and account
        # fields first, and its
        # name rule let "."/".."
        # through. The stricter
        # Windows charset/length
        # rule and the legacy
        # fixed-account install
        # are kept.
        header = read(
            "src/lsm-runtime/include/lsm/"
            "vm_install_answers.hpp")
        self.assertIn(
            "Parity item 162", header)
        gate = header[
            header.index(
                "additional_vm_begin_gate("):]
        self.assertLess(
            gate.index('"invalid VM name"'),
            gate.index(
                "additional_vm_exists_gate"))
        self.assertLess(
            gate.index(
                "additional_vm_exists_gate"),
            gate.index("!license_accepted"))
        self.assertLess(
            gate.index("!license_accepted"),
            gate.index(
                "!settings_error.empty()"))
        windows_provisioner = read(
            "src/lsm-runtime/src/"
            "provisioner.cpp")
        additional = windows_provisioner[
            windows_provisioner.index(
                "Provisioner::begin_additional"):
            windows_provisioner.index(
                "void Provisioner::run()")]
        self.assertLess(
            additional.index("busy()"),
            additional.index(
                "additional_vm_begin_gate"))
        self.assertIn(
            'vm_name != "."', additional)
        self.assertIn(
            'vm_name != ".."', additional)
        self.assertIn(
            "license_accepted,\n"
            "        settings_error)",
            additional)
        self.assertNotIn(
            "Apple's license must be",
            additional)
        linux_provisioner = read(
            "src/lsm-runtime/src/"
            "provisioner_linux.cpp")
        linux_additional = linux_provisioner[
            linux_provisioner.index(
                "Provisioner::begin_additional"):
            linux_provisioner.index(
                "namespace {",
                linux_provisioner.index(
                    "Provisioner::begin_additional"))]
        self.assertLess(
            linux_additional.index(
                "additional_vm_begin_gate"),
            linux_additional.index(
                "return begin("))
        tests = read(
            "tests/"
            "lsm_vm_install_"
            "answers_tests.cpp")
        self.assertIn("item 162", tests)
        self.assertIn(
            "162. \u2705 Windows additional-VM\n"
            "    refusal order follows the\n"
            "    Linux contract",
            self.parity)
        self.assertIn(
            "parity item 162", self.docs)

    def test_app_install_body_literal(self):
        # Parity item 163: the
        # Linux install-job body
        # is the path literally
        # (only "" is the 400);
        # Windows trimmed the
        # add-builtin body and
        # the install job trimmed
        # space/quote/CR/LF, so
        # the same body installed
        # on Windows and failed
        # on Linux. The Windows
        # busy refusal and
        # guest-path vetting are
        # kept.
        header = read(
            "src/lsm-runtime/include/lsm/"
            "app_install_status.hpp")
        self.assertIn(
            "Parity item 163", header)
        self.assertIn(
            "app_install_body_path(", header)
        self.assertIn(
            "app_install_body_missing(",
            header)
        windows_daemon = read(
            "src/lsm-runtime/src/lsmd.cpp")
        self.assertEqual(
            windows_daemon.count(
                "app_install_body_path("), 2)
        self.assertEqual(
            windows_daemon.count(
                "app_install_body_missing("), 2)
        self.assertNotIn(
            "app.back() == '\\r'",
            windows_daemon)
        installer = read(
            "src/lsm-runtime/src/"
            "app_installer.cpp")
        self.assertIn(
            "app_install_body_path(raw)",
            installer)
        self.assertNotIn(
            "path.pop_back()", installer)
        self.assertIn(
            "is_guest_app_path(a)", installer)
        linux_daemon = read(
            "src/lsm-runtime/src/"
            "lsmd_linux.cpp")
        self.assertIn(
            "app_install_body_missing(body)",
            linux_daemon)
        self.assertIn(
            "app_install_body_path(body)",
            linux_daemon)
        tests = read(
            "tests/"
            "lsm_app_install_"
            "status_tests.cpp")
        self.assertIn("item 163", tests)
        self.assertIn(
            "163. \u2705 Windows app-install\n"
            "    body follows the\n"
            "    Linux contract",
            self.parity)
        self.assertIn(
            "parity item 163", self.docs)

    def test_smbios_apply_read_back_follows_linux(self):
        # Parity item 164: Linux
        # ignores the non-ESP apply
        # read-back result (200
        # success either way) and
        # answers only a failed
        # esp-apply read-back 500;
        # Windows answered both
        # 500. Both daemons now
        # decide through the
        # shared header. The
        # Windows confirm and vm=
        # targeting are kept.
        header = read(
            "src/lsm-runtime/include/lsm/"
            "smbios_apply_answers.hpp")
        self.assertIn(
            "Parity item 164", header)
        self.assertIn(
            "smbios_apply_read_back_"
            "answers_500(", header)
        windows_daemon = read(
            "src/lsm-runtime/src/lsmd.cpp")
        self.assertEqual(
            windows_daemon.count(
                "smbios_apply_read_back_"
                "answers_500("), 1)
        self.assertIn(
            'get("confirm") != "apply"',
            windows_daemon)
        linux_daemon = read(
            "src/lsm-runtime/src/"
            "lsmd_linux.cpp")
        self.assertEqual(
            linux_daemon.count(
                "smbios_apply_read_back_"
                "answers_500("), 2)
        tests = read(
            "tests/"
            "lsm_smbios_apply_answers_tests.cpp")
        self.assertIn("item 164", tests)
        self.assertIn(
            "164. \u2705 Windows SMBIOS\n"
            "    apply read-back follows\n"
            "    the Linux contract",
            self.parity)
        self.assertIn(
            "parity item 164", self.docs)


    def test_desktop_open_restart_follows_linux(self):
        # Parity item 165: a running
        # VM with no desktop window
        # answers 409 needs_restart
        # on both OSes (item 98) and
        # the Manager confirms then
        # resends restart_if_headless.
        # Linux restarts into the
        # desktop (200 "restarted");
        # Windows never read the
        # flag on either route and
        # answered the same 409
        # forever. Both daemons now
        # read the confirmation and
        # decide through the shared
        # header; Windows keeps its
        # seamless unpark when a
        # window can be raised.
        header = read(
            "src/lsm-runtime/include/lsm/"
            "desktop_open_answers.hpp")
        self.assertIn(
            "Parity item 165", header)
        self.assertIn(
            "desktop_open_restart_"
            "requested(", header)
        self.assertIn(
            "desktop_open_restart_kv_"
            "requested(", header)
        self.assertIn(
            "desktop_open_running_"
            "decision(", header)
        windows_daemon = read(
            "src/lsm-runtime/src/lsmd.cpp")
        self.assertEqual(
            windows_daemon.count(
                "desktop_open_running_"
                "decision("), 2)
        self.assertIn(
            "desktop_open_restart_"
            "requested(", windows_daemon)
        self.assertIn(
            "desktop_open_restart_kv_"
            "requested(", windows_daemon)
        self.assertIn(
            "restart_current_desktop()",
            windows_daemon)
        self.assertIn(
            'desktop_open_success_json(\n'
            '                "restarted")',
            windows_daemon)
        linux_daemon = read(
            "src/lsm-runtime/src/"
            "lsmd_linux.cpp")
        self.assertEqual(
            linux_daemon.count(
                "desktop_open_running_"
                "decision("), 1)
        self.assertIn(
            "desktop_open_restart_"
            "requested(body)", linux_daemon)
        self.assertEqual(
            linux_daemon.count(
                "desktop_open_restart_kv_"
                "requested("), 2)
        tests = read(
            "tests/"
            "lsm_desktop_open_"
            "answers_tests.cpp")
        self.assertIn("item 165", tests)
        self.assertIn(
            "165. \u2705 Windows desktop-open "
            "restart\n"
            "    confirmation follows the "
            "Linux\n"
            "    contract",
            self.parity)
        self.assertIn(
            "parity item 165", self.docs)

    def test_vm_settings_rootless_scale_atof(self):
        # Parity item 166: Linux
        # checks the per-VM settings
        # form's rootless_scale with
        # atof() directly, so a
        # numeric prefix with
        # trailing junk ("1.5x") is
        # accepted and stored
        # verbatim; Windows required
        # the whole trimmed value to
        # parse as one number and
        # refused the same form 400.
        # Both daemons now decide
        # through the shared header.
        header = read(
            "src/lsm-runtime/include/lsm/"
            "display_scale_answers.hpp")
        self.assertIn(
            "Parity item 166", header)
        self.assertIn(
            "vm_settings_rootless_"
            "scale_valid(", header)
        windows_daemon = read(
            "src/lsm-runtime/src/lsmd.cpp")
        self.assertEqual(
            windows_daemon.count(
                "vm_settings_rootless_"
                "scale_valid("), 1)
        self.assertNotIn(
            "parse_double", windows_daemon)
        linux_daemon = read(
            "src/lsm-runtime/src/"
            "lsmd_linux.cpp")
        self.assertEqual(
            linux_daemon.count(
                "vm_settings_rootless_"
                "scale_valid("), 1)
        tests = read(
            "tests/"
            "lsm_display_scale_"
            "answers_tests.cpp")
        self.assertIn("item 166", tests)
        self.assertIn(
            "166. \u2705 Windows vm/settings form\n"
            "    rootless_scale reading follows\n"
            "    the Linux contract",
            self.parity)
        self.assertIn(
            "parity item 166", self.docs)

    def test_usb_missing_selector_gate(self):
        # Parity item 167: Linux
        # decides usb attach/detach
        # without a selector as the
        # usage error (exit 2) before
        # any device-list fetch;
        # Windows fetched devices
        # first, so daemon-down/USB-
        # unavailable answered exit 1.
        header = read(
            "src/lsm-runtime/include/lsm/"
            "usb_cli.hpp")
        self.assertIn(
            "Parity item 167", header)
        self.assertIn(
            "usb_cli_missing_selector(",
            header)
        windows_cli = read(
            "src/lsm-runtime/src/"
            "lsm_cli.cpp")
        gate = windows_cli.index(
            "usb_cli_missing_selector(")
        fetch = windows_cli.index(
            '"/api/usb/devices"')
        self.assertLess(gate, fetch)
        linux_cli = read(
            "src/lsm-runtime/src/"
            "lsm_cli_linux.cpp")
        self.assertEqual(
            linux_cli.count(
                "usb_cli_missing_selector("),
            1)
        tests = read(
            "tests/"
            "lsm_usb_cli_tests.cpp")
        self.assertIn("item 167", tests)
        self.assertIn(
            "167. \u2705 Windows usb attach/detach\n"
            "    missing-selector gate follows\n"
            "    the Linux contract",
            self.parity)
        self.assertIn(
            "parity item 167", self.docs)


    def test_vm_sip_cli_daemon_delegation(self):
        # Parity item 168: with the
        # daemon up, Linux vm sip
        # delegates (show JSON,
        # apply/restore queue for the
        # next start even without
        # --queue); Windows always ran
        # offline.
        header = read(
            "src/lsm-runtime/include/lsm/"
            "vm_sip_cli.hpp")
        self.assertIn(
            "Parity item 168", header)
        for fn in ("vm_sip_cli_daemon_path(",
                   "vm_sip_cli_daemon_body(",
                   "vm_sip_cli_daemon_exit_code("):
            self.assertIn(fn, header)
        windows_cli = read(
            "src/lsm-runtime/src/"
            "lsm_cli.cpp")
        # show and apply/restore both
        # delegate before the offline
        # running-VM refusal.
        self.assertEqual(
            windows_cli.count(
                "vm_sip_cli_daemon_path("),
            2)
        delegate = windows_cli.rindex(
            "vm_sip_cli_daemon_body(")
        refusal = windows_cli.index(
            "is running; stop it first")
        self.assertLess(delegate, refusal)
        linux_cli = read(
            "src/lsm-runtime/src/"
            "lsm_cli_linux.cpp")
        self.assertEqual(
            linux_cli.count(
                "vm_sip_cli_daemon_path("),
            2)
        self.assertEqual(
            linux_cli.count(
                "vm_sip_cli_daemon_body("),
            1)
        tests = read(
            "tests/"
            "lsm_vm_catalog_cli_tests.cpp")
        self.assertIn("item 168", tests)
        self.assertIn(
            "168. \u2705 Windows vm sip CLI\n"
            "    daemon delegation follows\n"
            "    the Linux contract",
            self.parity)
        self.assertIn(
            "parity item 168", self.docs)



    def test_smbios_generate_override_flags(self):
        # Parity item 169: only
        # set/apply/esp-apply read
        # the CLI override flags;
        # generate ignores them and
        # does not validate, as on
        # Linux. Windows applied and
        # validated them on generate.
        header = read(
            "src/lsm-runtime/include/lsm/"
            "smbios_apply_answers.hpp")
        self.assertIn(
            "Parity item 169", header)
        self.assertIn(
            "smbios_cli_accepts_overrides(",
            header)
        windows_cli = read(
            "src/lsm-runtime/src/"
            "lsm_cli.cpp")
        self.assertEqual(
            windows_cli.count(
                "smbios_cli_accepts_overrides("),
            1)
        self.assertNotIn(
            "smbios_validate(", windows_cli)
        linux_cli = read(
            "src/lsm-runtime/src/"
            "lsm_cli_linux.cpp")
        self.assertEqual(
            linux_cli.count(
                "smbios_cli_accepts_overrides("),
            2)
        tests = read(
            "tests/"
            "lsm_smbios_apply_answers_tests.cpp")
        self.assertIn("item 169", tests)
        self.assertIn(
            "169. \u2705 Windows smbios generate\n"
            "    override flags follow the\n"
            "    Linux contract",
            self.parity)
        self.assertIn(
            "parity item 169", self.docs)



    def test_usb_legacy_numeric_selector(self):
        # Parity item 170: the legacy
        # numeric USB selector is read
        # the Linux way -- tokens after
        # the vendor ignored, a
        # missing/non-numeric vendor
        # defaulting to Apple -- by
        # both daemons and the CLI,
        # keeping the exact identity
        # match and Windows range
        # checks. Windows rejected the
        # extra token.
        header = read(
            "src/lsm-runtime/include/lsm/"
            "usb_daemon_answers.hpp")
        self.assertIn(
            "Parity item 170", header)
        self.assertIn(
            "usb_legacy_selector_parse(",
            header)
        windows_daemon = read(
            "src/lsm-runtime/src/"
            "lsmd.cpp")
        self.assertEqual(
            windows_daemon.count(
                "usb_legacy_selector_parse("),
            1)
        linux_daemon = read(
            "src/lsm-runtime/src/"
            "lsmd_linux.cpp")
        self.assertEqual(
            linux_daemon.count(
                "usb_legacy_selector_parse("),
            1)
        # Parity item 187: the CLI no
        # longer parses the selector;
        # the raw body reaches the
        # daemon's legacy reading.
        cli_header = read(
            "src/lsm-runtime/include/lsm/"
            "usb_cli.hpp")
        self.assertEqual(
            cli_header.count(
                "usb_legacy_selector_parse("),
            0)
        tests = read(
            "tests/"
            "lsm_usb_daemon_answers_tests.cpp")
        self.assertIn("item 170", tests)
        cli_tests = read(
            "tests/"
            "lsm_usb_cli_tests.cpp")
        self.assertIn("item 187", cli_tests)
        self.assertIn(
            "170. \u2705 Windows USB legacy numeric\n"
            "    selector follows the Linux\n"
            "    contract",
            self.parity)
        self.assertIn(
            "parity item 170", self.docs)


    def test_vm_settings_target_name_only(self):
        # Parity item 171: GET/POST
        # /api/vm/settings read the
        # target VM from ?name= alone
        # (absent/empty = served VM);
        # ?vm= is not read. Windows
        # fell back to ?vm=, so the
        # same request read/wrote
        # another VM's settings.
        header = read(
            "src/lsm-runtime/include/lsm/"
            "vm_settings_answers.hpp")
        self.assertIn(
            "Parity item 171", header)
        self.assertIn(
            "vm_settings_query_name(",
            header)
        windows_daemon = read(
            "src/lsm-runtime/src/"
            "lsmd.cpp")
        self.assertEqual(
            windows_daemon.count(
                "vm_settings_query_name("),
            2)
        linux_daemon = read(
            "src/lsm-runtime/src/"
            "lsmd_linux.cpp")
        self.assertEqual(
            linux_daemon.count(
                "vm_settings_query_name("),
            2)
        tests = read(
            "tests/"
            "lsm_vm_settings_answers_tests.cpp")
        self.assertIn("item 171", tests)
        self.assertIn(
            "171. \u2705 Windows VM settings target\n"
            "    follows the Linux contract",
            self.parity)
        self.assertIn(
            "parity item 171", self.docs)


    def test_setup_import_agent_iso_reading(self):
        # Parity item 172: POST
        # /api/setup/import reads
        # agent_iso against the route
        # fallback (source mounted
        # state / true); an absent,
        # null or otherwise
        # unrecognised value keeps the
        # fallback. Windows treated
        # the field's mere presence as
        # specified against a fixed
        # true, mounting an agent ISO
        # the source VM did not have.
        header = read(
            "src/lsm-runtime/include/lsm/"
            "vm_import_export_contract.hpp")
        self.assertIn(
            "Parity item 172", header)
        self.assertIn(
            "vm_import_agent_iso_from_body(",
            header)
        windows_daemon = read(
            "src/lsm-runtime/src/"
            "lsmd.cpp")
        self.assertEqual(
            windows_daemon.count(
                "vm_import_agent_iso_from_body("),
            2)
        self.assertNotIn(
            "agent_iso_specified",
            windows_daemon)
        linux_daemon = read(
            "src/lsm-runtime/src/"
            "lsmd_linux.cpp")
        self.assertEqual(
            linux_daemon.count(
                "vm_import_agent_iso_from_body("),
            2)
        tests = read(
            "tests/"
            "lsm_vm_import_export_contract_tests.cpp")
        self.assertIn("item 172", tests)
        self.assertIn(
            "172. \u2705 Windows setup/import agent_iso\n"
            "    reading follows the Linux",
            self.parity)
        self.assertIn(
            "parity item 172", self.docs)

    def test_smbios_apply_target_reading(self):
        # Parity item 173: POST
        # /api/smbios/apply reads its
        # target by presence; a
        # present-but-empty path=
        # fails the apply instead of
        # silently applying to the
        # vm=/current VM's config, and
        # an invalid vm= beside a
        # present path= is not a 400.
        header = read(
            "src/lsm-runtime/include/lsm/"
            "smbios_apply_answers.hpp")
        self.assertIn(
            "Parity item 173", header)
        self.assertIn(
            "smbios_apply_target(", header)
        windows_daemon = read(
            "src/lsm-runtime/src/"
            "lsmd.cpp")
        self.assertEqual(
            windows_daemon.count(
                "smbios_apply_target("),
            1)
        self.assertIn(
            "!apply_target.path_present",
            windows_daemon)
        linux_daemon = read(
            "src/lsm-runtime/src/"
            "lsmd_linux.cpp")
        self.assertEqual(
            linux_daemon.count(
                "smbios_apply_target("),
            1)
        tests = read(
            "tests/"
            "lsm_smbios_apply_answers_tests.cpp")
        self.assertIn("item 173", tests)
        self.assertIn(
            "173. \u2705 Windows smbios/apply target\n"
            "    reading follows the Linux",
            self.parity)
        self.assertIn(
            "parity item 173", self.docs)

    def test_apps_icon_cache_fallback(self):
        # Parity item 174: GET
        # /api/apps/icon answers from
        # the cached <id>.png whenever
        # the registry route yields no
        # PNG, an unregistered id
        # included, like Linux; an
        # empty/invalid id stays 404.
        header = read(
            "src/lsm-runtime/include/lsm/"
            "app_icon_cache.hpp")
        self.assertIn(
            "Parity item 174", header)
        self.assertIn(
            "app_icon_cache_fallback_path(",
            header)
        windows_daemon = read(
            "src/lsm-runtime/src/"
            "lsmd.cpp")
        self.assertEqual(
            windows_daemon.count(
                "app_icon_cache_fallback_path("),
            1)
        self.assertIn(
            "lsm_root, id, png.empty())",
            windows_daemon)
        self.assertIn(
            "read_file_text(fallback)",
            windows_daemon)
        linux_daemon = read(
            "src/lsm-runtime/src/"
            "lsmd_linux.cpp")
        self.assertEqual(
            linux_daemon.count(
                "return read_file(out);"),
            1)
        tests = read(
            "tests/"
            "lsm_app_icon_cache_tests.cpp")
        self.assertIn("item 174", tests)
        self.assertIn(
            "174. \u2705 Windows apps/icon cache\n"
            "    fallback follows the Linux",
            self.parity)
        self.assertIn(
            "parity item 174", self.docs)


    def test_manager_cli_detached_exit(self):
        # Parity item 175: `lsm manager`
        # starts the Manager detached
        # and exits 0 at once (1 when it
        # cannot start), like Linux,
        # instead of waiting for the
        # window to close and returning
        # the Manager's exit code.
        header = read(
            "src/lsm-runtime/include/lsm/"
            "manager_cli_answers.hpp")
        self.assertIn(
            "Parity item 175", header)
        self.assertIn(
            "manager_cli_setup_requested(",
            header)
        self.assertIn(
            "manager_cli_exit_code(", header)
        windows_cli = read(
            "src/lsm-runtime/src/"
            "lsm_cli.cpp")
        self.assertEqual(
            windows_cli.count(
                "manager_cli_exit_code("), 1)
        self.assertIn(
            "DETACHED_PROCESS", windows_cli)
        linux_cli = read(
            "src/lsm-runtime/src/"
            "lsm_cli_linux.cpp")
        self.assertEqual(
            linux_cli.count(
                "manager_cli_exit_code("), 1)
        self.assertEqual(
            linux_cli.count(
                "manager_cli_setup_requested("),
            2)
        tests = read(
            "tests/"
            "lsm_manager_cli_answers_tests.cpp")
        self.assertIn("item 175", tests)
        self.assertIn(
            "175. \u2705 Windows `lsm manager`\n"
            "    launch/exit follows the Linux",
            self.parity)
        self.assertIn(
            "parity item 175", self.docs)


    def test_legacy_app_registry_owner(self):
        # Parity item 176: the legacy
        # single apps.json migrates
        # once to the persisted
        # current VM, like Linux,
        # never to a VM one CLI
        # command merely targets.
        header = read(
            "src/lsm-runtime/include/lsm/"
            "served_vm.hpp")
        self.assertIn(
            "Parity item 176", header)
        self.assertIn(
            "legacy_app_registry_owner_vm(",
            header)
        windows_cli = read(
            "src/lsm-runtime/src/"
            "lsm_cli.cpp")
        self.assertEqual(
            windows_cli.count(
                "legacy_app_registry_owner_vm("),
            1)
        self.assertIn(
            "cli_persisted_current_vm(root)",
            windows_cli)
        self.assertNotIn(
            "migrate_legacy_app_registry(root, vm)",
            windows_cli)
        linux_cli = read(
            "src/lsm-runtime/src/"
            "lsm_cli_linux.cpp")
        self.assertEqual(
            linux_cli.count(
                "legacy_app_registry_owner_vm("),
            1)
        self.assertIn(
            "settings_current_vm(root)",
            linux_cli)
        tests = read(
            "tests/"
            "lsm_served_vm_tests.cpp")
        self.assertIn("item 176", tests)
        self.assertIn(
            "176. \u2705 Windows legacy app\n"
            "    registry owner follows the",
            self.parity)
        self.assertIn(
            "parity item 176", self.docs)


    def test_setup_storage_changed_inspect(self):
        # Parity item 177: a
        # successful POST
        # /api/setup/storage
        # answers a storage
        # object describing the
        # new location named by
        # storage_path, like
        # Linux, not the old
        # root being left.
        header = read(
            "src/lsm-runtime/include/lsm/"
            "setup_storage_answers.hpp")
        self.assertIn(
            "Parity item 177", header)
        self.assertIn(
            "setup_storage_changed_"
            "inspect_path(",
            header)
        self.assertIn(
            "setup_storage_changed_"
            "inspect_path(",
            self.daemon)
        self.assertEqual(
            self.daemon.count(
                "setup_storage_changed_"
                "inspect_path("),
            1)
        linux_daemon = read(
            "src/lsm-runtime/src/"
            "lsmd_linux.cpp")
        self.assertIn(
            "setup_storage_changed_"
            "inspect_path(new_root)",
            linux_daemon)
        tests = read(
            "tests/"
            "lsm_setup_storage_"
            "answers_tests.cpp")
        self.assertIn("item 177", tests)
        self.assertIn(
            "177. \u2705 Windows setup/storage\n"
            "    success storage object",
            self.parity)
        self.assertIn(
            "parity item 177", self.docs)

    def test_vm_action_queued_sip(self):
        # Parity item 178: a
        # queued SIP change is
        # applied before a
        # stopped VM's start,
        # desktop or restart
        # through POST
        # /api/vm/action,
        # whichever VM it names,
        # like Linux, instead of
        # the Windows other-VM
        # branch booting ahead of
        # the periodic tick with
        # the old settings.
        header = read(
            "src/lsm-runtime/include/lsm/"
            "vm_power_answers.hpp")
        self.assertIn(
            "Parity item 178", header)
        self.assertIn(
            "vm_action_applies_"
            "queued_sip(",
            header)
        self.assertIn(
            "vm_action_queued_"
            "sip_error(",
            header)
        self.assertIn(
            "vm_action_applies_"
            "queued_sip(",
            self.daemon)
        self.assertEqual(
            self.daemon.count(
                "vm_action_applies_"
                "queued_sip("),
            1)
        self.assertIn(
            "apply_pending_csr(",
            self.daemon)
        linux_daemon = read(
            "src/lsm-runtime/src/"
            "lsmd_linux.cpp")
        self.assertIn(
            "vm_action_applies_"
            "queued_sip(running,action)",
            linux_daemon)
        tests = read(
            "tests/"
            "lsm_vm_power_"
            "answers_tests.cpp")
        self.assertIn("item 178", tests)
        self.assertIn(
            "178. \u2705 Windows vm/action\n"
            "    queued SIP apply follows",
            self.parity)
        self.assertIn(
            "parity item 178", self.docs)


    def test_agent_iso_cli_repairs_runtime_assets_first(self):
        # Parity item 179: `lsm agent-iso` repairs the reims
        # runtime assets before running the script, like
        # Linux, instead of failing inside agent-iso.ps1 on a
        # root missing runtime components.
        header = read(
            "src/lsm-runtime/include/lsm/"
            "import_agent_iso_cli.hpp")
        self.assertIn(
            "Parity item 179", header)
        self.assertIn(
            "agent_iso_cli_repairs_"
            "runtime_assets(",
            header)
        self.assertIn(
            "agent_iso_cli_repair_"
            "error_line(",
            header)
        self.assertIn(
            "agent_iso_cli_repairs_"
            "runtime_assets(sub)",
            self.cli)
        self.assertIn(
            "ensure_reims_runtime_"
            "assets(",
            self.cli)
        linux_cli = read(
            "src/lsm-runtime/src/"
            "lsm_cli_linux.cpp")
        self.assertIn(
            "agent_iso_cli_repairs_"
            "runtime_assets(sub)",
            linux_cli)
        tests = read(
            "tests/"
            "lsm_import_agent_iso_"
            "cli_tests.cpp")
        self.assertIn("item 179", tests)
        self.assertIn(
            "179. \u2705 Windows agent-iso CLI\n"
            "    runtime-assets repair",
            self.parity)
        self.assertIn(
            "parity item 179", self.docs)

    def test_vm_select_rejection_code_follows_linux(self):
        # Parity item 180: a
        # vm/select rejection is
        # the Linux 400, a missing
        # VM included, not 404.
        header = read(
            "src/lsm-runtime/include/lsm/"
            "vm_select_answers.hpp")
        self.assertIn(
            "Parity item 180", header)
        self.assertIn(
            "vm_select_rejection(", header)
        self.assertIn(
            "lsm::runtime::"
            "vm_select_rejection(",
            self.daemon)
        linux = read(
            "src/lsm-runtime/src/"
            "lsmd_linux.cpp")
        self.assertIn(
            "lsm::runtime::"
            "vm_select_rejection(",
            linux)
        tests = read(
            "tests/"
            "lsm_vm_select_answers_tests.cpp")
        self.assertIn("item 180", tests)
        self.assertIn(
            "180. \u2705 Windows vm/select\n"
            "    rejection code follows the",
            self.parity)
        self.assertIn(
            "parity item 180", self.docs)

    def test_offline_repair_user_validation_follows_linux(self):
        # Parity item 181: the
        # offline-repair `user`
        # field is validated in
        # the Linux rule/wording
        # before the busy gate,
        # not ignored.
        header = read(
            "src/lsm-runtime/include/lsm/"
            "vm_install_answers.hpp")
        self.assertIn(
            "Parity item 181", header)
        self.assertIn(
            "offline_repair_user_gate(",
            header)
        self.assertIn(
            "lsm::runtime::"
            "offline_repair_user_gate(",
            self.daemon)
        linux = read(
            "src/lsm-runtime/src/"
            "provisioner_linux.cpp")
        self.assertIn(
            "offline_repair_user_gate(",
            linux)
        tests = read(
            "tests/"
            "lsm_vm_install_answers_tests.cpp")
        self.assertIn("item 181", tests)
        self.assertIn(
            "181. \u2705 Windows offline-repair\n"
            "    `user` validation follows",
            self.parity)
        self.assertIn(
            "parity item 181", self.docs)



    def test_cli_reims_ctl_lookup_searches_home_and_path(self):
        # Parity item 202: the Linux CLI
        # searches the root locations, then
        # $HOME/.cargo/bin and
        # $HOME/.local/bin, then PATH (bare
        # name via execvp); the Windows CLI
        # searched the root alone (bin
        # before runtime/reims-ctl/bin), so
        # a cargo-installed reims-ctl.exe
        # was "not found under <root>".
        header = read(
            "src/lsm-runtime/include/lsm/"
            "reims_ctl_lookup.hpp")
        self.assertIn("Parity item 202", header)
        for fn in (
                "reims_ctl_candidates",
                "reims_ctl_path_candidates",
                "find_reims_ctl_in",
                "reims_ctl_not_found_error"):
            self.assertIn(fn, header)
        # Both CLIs run the shared search;
        # the Windows root-only list and
        # its old refusal are gone.
        self.assertIn(
            '#include "lsm/reims_ctl_lookup.hpp"',
            self.cli)
        self.assertIn(
            "lsm::runtime::reims_ctl_candidates(",
            self.cli)
        self.assertIn(
            "lsm::runtime::"
            "reims_ctl_path_candidates(",
            self.cli)
        self.assertIn(
            "lsm::runtime::"
            "reims_ctl_not_found_error(root)",
            self.cli)
        self.assertNotIn(
            '"Error: reims-ctl.exe not found '
            'under "',
            self.cli)
        linux = read(
            "src/lsm-runtime/src/"
            "lsm_cli_linux.cpp")
        self.assertIn(
            '#include "lsm/reims_ctl_lookup.hpp"',
            linux)
        self.assertIn(
            "lsm::runtime::reims_ctl_candidates(",
            linux)
        # The Linux bare-name PATH fallback
        # stays.
        self.assertIn(
            'found.empty()?"reims-ctl":found',
            linux)
        tests = read(
            "tests/"
            "lsm_reims_ctl_lookup_tests.cpp")
        self.assertIn("item 202", tests)
        self.assertIn(
            "202. \u2705 Windows CLI reims-ctl lookup searches\n"
            "    home and PATH",
            self.parity)
        self.assertIn(
            "parity item 202", self.docs)


    def test_windows_only_cli_commands_exit_1_on_failure(self):
        # Parity item 203: relink-shortcuts
        # printed FAILED lines yet exited 0,
        # and qmp-dump / snap-manager wrote
        # through an unchecked ofstream and
        # printed their success line with
        # exit 0 over no file (snap-manager
        # also discarded every GDI result).
        header = read(
            "src/lsm-runtime/include/lsm/"
            "windows_cli_exit.hpp")
        self.assertIn("Parity item 203", header)
        for fn in (
                "relink_shortcuts_exit_code",
                "cli_write_binary_file",
                "cli_output_write_failure_message",
                "snap_manager_geometry_ok",
                "snap_manager_capture_ok"):
            self.assertIn(fn, header)
        self.assertIn(
            '#include "lsm/windows_cli_exit.hpp"',
            self.cli)
        # relink counts FAILED and exits by it.
        self.assertIn(
            "lsm::runtime::"
            "relink_shortcuts_exit_code(failed)",
            self.cli)
        # Both file commands write checked and
        # refuse instead of the success line.
        self.assertEqual(
            self.cli.count(
                "lsm::runtime::cli_write_binary_file("),
            2)
        self.assertIn(
            '"QMP screendump failed", argv[2])',
            self.cli)
        self.assertIn(
            '"WSM window capture failed", argv[2])',
            self.cli)
        self.assertIn(
            "lsm::runtime::snap_manager_geometry_ok(w, hh)",
            self.cli)
        self.assertIn(
            "lsm::runtime::snap_manager_capture_ok(hh, blt, lines)",
            self.cli)
        # The unchecked ofstream writes are gone.
        self.assertNotIn(
            "std::ofstream f(argv[2]", self.cli)
        tests = read(
            "tests/"
            "lsm_windows_cli_exit_tests.cpp")
        self.assertIn("item 203", tests)
        self.assertIn(
            "203. \u2705 Windows-only CLI commands exit 1 on\n"
            "    failure",
            self.parity)
        self.assertIn(
            "parity item 203", self.docs)

    def test_daemon_vm_folder_listing_requires_vm_toml_behind_link(self):
        # Parity item 204: the Linux daemon's
        # vm_names() listing counts a linked VM
        # folder only when its target holds
        # vm.toml; the Windows daemon's duplicated
        # enumerations had no link check, so a
        # junction/symlink to a non-VM folder
        # counted as an existing VM.
        header = read(
            "src/lsm-runtime/include/lsm/"
            "vm_folder_listing.hpp")
        self.assertIn("Parity item 204", header)
        for fn in ("vm_folder_listed",
                   "vm_folder_names",
                   "FILE_ATTRIBUTE_REPARSE_POINT"):
            self.assertIn(fn, header)
        # Both daemons use the shared listing.
        self.assertIn(
            '#include "lsm/vm_folder_listing.hpp"',
            self.daemon)
        self.assertIn(
            "lsm::runtime::vm_folder_names(",
            self.daemon)
        # Every vm_names() equivalent on Windows:
        # CSR tick, SSH port allocation, Golden
        # Gate install check, assembly other-VM
        # resources, catalog, Tahoe install
        # check, delete remaining-VMs.
        self.assertEqual(
            self.daemon.count("vm_names()"), 8)
        linux = read("src/lsm-runtime/src/lsmd_linux.cpp")
        self.assertIn(
            '#include "lsm/vm_folder_listing.hpp"',
            linux)
        self.assertIn(
            "lsm::runtime::vm_folder_names(", linux)
        tests = read(
            "tests/"
            "lsm_vm_folder_listing_tests.cpp")
        self.assertIn("item 204", tests)
        self.assertIn(
            "204. \u2705 Windows daemon VM-folder listing\n"
            "    requires vm.toml behind a link",
            self.parity)
        self.assertIn(
            "parity item 204", self.docs)


    def test_setup_install_account_fields_count_by_presence(self):
        # Parity item 205: present-but-empty
        # account/locale fields in a setup/begin
        # or Tahoe vm/install body parse and
        # refuse as on Linux; only a body with
        # none of the seven fields keeps the
        # fixed-account install (item 13). The
        # Windows daemon read the fields by
        # non-empty value, so an all-empty form
        # started the fixed account install.
        header = read(
            "src/lsm-runtime/include/lsm/"
            "fresh_install_account_fields.hpp")
        self.assertIn("Parity item 205", header)
        for fn in ("daemon_json_field_present",
                   "fresh_install_account_fields_present"):
            self.assertIn(fn, header)
        for key in ("username", "password",
                    "display_name", "language",
                    "region", "keyboard",
                    "timezone"):
            self.assertIn('"%s"' % key, header)
        # Both Windows decisions use the shared
        # presence rule; the non-empty-value
        # reading is gone.
        self.assertIn(
            '#include "lsm/'
            'fresh_install_account_fields.hpp"',
            self.daemon)
        self.assertEqual(
            self.daemon.count(
                "fresh_install_account_fields_"
                "present(body)"),
            2)
        self.assertNotIn(
            'daemon_json_string(body, "username")',
            self.daemon)
        tests = read(
            "tests/"
            "lsm_fresh_install_account_fields_"
            "tests.cpp")
        self.assertIn("item 205", tests)
        self.assertIn(
            "205. \u2705 Windows setup/install "
            "account fields\n"
            "    count by presence, not by value",
            self.parity)
        self.assertIn(
            "parity item 205", self.docs)


    def test_compact_reservation_refuses_unfulfillable(self):
        # Parity item 206: the Windows
        # compact reservation still
        # schedules a running macOS, but a
        # busy setup/import/app-install or
        # a missing qemu-img/disk refuses
        # 409 (missing wording verbatim
        # from Linux) and an unwritable
        # marker is a 500, instead of an
        # unconditional scheduled 200.
        header = read(
            "src/lsm-runtime/include/lsm/"
            "vm_compact_answers.hpp")
        self.assertIn("Parity item 206", header)
        for fn in ("vm_compact_gate",
                   "vm_compact_schedule_gate",
                   "vm_compact_write_marker"):
            self.assertIn(fn, header)
        for text in (
                "Stop macOS before compacting ",
                "qemu-img or macOS disk is ",
                "could not write compact request"):
            self.assertIn(text, header)
        self.assertIn(
            '#include "lsm/'
            'vm_compact_answers.hpp"',
            self.daemon)
        self.assertIn(
            "vm_compact_schedule_gate(",
            self.daemon)
        self.assertIn(
            "vm_compact_write_marker(",
            self.daemon)
        self.assertNotIn(
            'compact_pending_path(\n'
            '                              lsm_root, current_vm))\n'
            '                << "asked',
            self.daemon)
        linux = read(
            "src/lsm-runtime/src/lsmd_linux.cpp")
        self.assertIn(
            '#include "lsm/vm_compact_answers.hpp"',
            linux)
        self.assertIn(
            "lsm::runtime::vm_compact_gate(",
            linux)
        tests = read(
            "tests/"
            "lsm_vm_compact_answers_tests.cpp")
        self.assertIn("item 206", tests)
        self.assertIn(
            "206. \u2705 Windows compact reservation "
            "refuses\n"
            "    what it cannot fulfil",
            self.parity)
        self.assertIn(
            "parity item 206", self.docs)

    def test_current_vm_stop_failure_text(self):
        # Parity item 207: the current VM's
        # stop failure is the bare Linux
        # "could not stop macOS" and a
        # restart whose stop fails is
        # "VM restart failed for <name>:
        # <detail>", instead of one shared
        # Windows "could not stop macOS:
        # <detail>" for both.
        header = read(
            "src/lsm-runtime/include/lsm/"
            "vm_power_answers.hpp")
        self.assertIn("Parity item 207", header)
        for fn in ("vm_action_failure_error",
                   "vm_action_current_stop_error"):
            self.assertIn(fn, header)
        self.assertIn(
            "vm_action_current_stop_error(",
            self.daemon)
        self.assertNotIn(
            '"could not stop macOS: " + e',
            self.daemon)
        linux = read(
            "src/lsm-runtime/src/lsmd_linux.cpp")
        self.assertIn(
            "lsm::runtime::"
            "vm_action_current_stop_error(",
            linux)
        self.assertIn(
            "lsm::runtime::"
            "vm_action_failure_error(",
            linux)
        tests = read(
            "tests/"
            "lsm_vm_power_answers_tests.cpp")
        self.assertIn("item 207", tests)
        self.assertIn(
            "207. \u2705 Windows current-VM stop "
            "failure\n"
            "    text follows the Linux contract",
            self.parity)
        self.assertIn(
            "parity item 207", self.docs)

    def test_share_cli_strict_arguments(self):
        # Parity item 208: `lsm share` parses
        # the arguments after the positional
        # strictly, like every other CLI
        # subcommand on both OSes, instead of
        # scanning for --vm/--read-only and
        # ignoring the rest -- a mistyped
        # --read-onlyy shared read-write and a
        # value-less --vm / --vm=NAME fell
        # back to the resolved VM past the
        # item 199 gate.
        header = read(
            "src/lsm-runtime/include/lsm/"
            "share_cli.hpp")
        self.assertIn("Parity item 208", header)
        self.assertIn("parse_share_cli_args", header)
        self.assertIn(
            '"Error: unknown share argument: "', header)
        share_at = self.cli.index(
            "static int run_share_cli")
        share = self.cli[share_at:share_at + 4000]
        self.assertIn("parse_share_cli_args(sub, rest)", share)
        self.assertIn("parsed.read_only", share)
        self.assertNotIn(
            'cli_opt(argc, argv,\n'
            '        (sub == "add" || sub == "remove") ? 4 : 3, "--vm")',
            share)
        self.assertNotIn(
            'cli_flag(argc, argv, 4, "--read-only")', share)
        # The refusal is decided before the
        # item 199 gate and any config load.
        self.assertLess(
            share.index("parse_share_cli_args(sub, rest)"),
            share.index("shared_folder_vm_gate("))
        self.assertLess(
            share.index("parse_share_cli_args(sub, rest)"),
            share.index("load_shared_folders(root, vm)"))
        tests = read(
            "tests/lsm_shared_folders_tests.cpp")
        self.assertIn("item 208", tests)
        self.assertIn(
            "208. \u2705 Windows `lsm share` parses its\n"
            "    arguments strictly",
            self.parity)
        self.assertIn(
            "parity item 208", self.docs)

    def test_template_save_is_gated(self):
        # Parity item 209: the Windows-only
        # POST /api/template/save refuses a
        # running macOS, a busy
        # setup/import/app-install, a
        # missing disk/NVRAM and a legacy
        # job already running with 409
        # before overwriting the template,
        # and a copy that cannot start is
        # a 409 with the error, instead of
        # an ungated Copy-Item -Force and
        # 200 {"ok":false}.
        header = read(
            "src/lsm-runtime/include/lsm/"
            "template_save_answers.hpp")
        self.assertIn("Parity item 209", header)
        for fn in ("template_save_gate",
                   "template_save_command",
                   "powershell_single_quoted"):
            self.assertIn(fn, header)
        for text in (
                "before saving a template ",
                "macOS disk or NVRAM is missing.",
                "A provisioning job is already ",
                "could not start saving the "):
            self.assertIn(text, header)
        self.assertIn(
            '#include "lsm/'
            'template_save_answers.hpp"',
            self.daemon)
        save_at = self.daemon.index(
            'path == "/api/template/save"')
        save = self.daemon[save_at:save_at + 3000]
        self.assertIn("template_save_gate(", save)
        self.assertIn("template_save_command(", save)
        self.assertIn("kTemplateSaveStartError", save)
        # The gate is decided before the
        # template directory is created or
        # the copy is started, and the old
        # ungated inline Copy-Item command
        # (unescaped single-quoted paths,
        # bare 200 {"ok":false}) is gone.
        self.assertLess(
            save.index("template_save_gate("),
            save.index("create_directories"))
        self.assertLess(
            save.index("template_save_gate("),
            save.index("start_command"))
        self.assertNotIn("Copy-Item '", save)
        self.assertNotIn(
            'http_response(200, std::string('
            '"{\\"ok\\":") + (ok ? "true" : "false")',
            save)
        tests = read(
            "tests/"
            "lsm_template_save_answers_tests.cpp")
        self.assertIn("item 209", tests)
        self.assertIn(
            "209. \u2705 Windows template save "
            "refuses\n"
            "    what it cannot copy consistently",
            self.parity)
        self.assertIn(
            "parity item 209", self.docs)

    def test_windows_only_cli_strict_arguments(self):
        # Parity item 210: the five
        # Windows-only CLI commands refuse
        # an argument past their documented
        # form with the strict-parse line
        # every other subcommand uses,
        # before any side effect, instead
        # of ignoring it and running --
        # `relink-shortcuts --dry-run`
        # deleted and recreated every
        # shortcut.
        header = read(
            "src/lsm-runtime/include/lsm/"
            "windows_cli_args.hpp")
        self.assertIn("Parity item 210", header)
        self.assertIn(
            "windows_cli_unknown_argument", header)
        self.assertIn(
            '"Error: unknown " + cmd + " argument: "',
            header)
        # Each command decides through the
        # shared reading, with its
        # documented argument count, before
        # its first side effect.
        for cmd, expected, side_effect in (
                ("snap-manager", 1, "FindWindowW"),
                ("qmp-reset-hold", 2,
                 "qmp_reset_hold_parse_combo"),
                ("relink-shortcuts", 0,
                 "remove_app_shortcuts"),
                ("hide-runtime-windows", 0,
                 "CreateToolhelp32Snapshot"),
                ("qmp-dump", 1,
                 "capture_screendump_ppm")):
            at = self.cli.index(
                'cmd == "%s"' % cmd)
            block = self.cli[at:at + 6000]
            call = ("windows_cli_reject_extra_args"
                    "(cmd, %d, argc, argv)" % expected)
            self.assertIn(call, block)
            self.assertLess(
                block.index(call),
                block.index(side_effect))
        tests = read(
            "tests/lsm_windows_cli_args_tests.cpp")
        self.assertIn("item 210", tests)
        self.assertIn(
            "210. \u2705 Windows-only CLI commands "
            "refuse\n"
            "    arguments past their documented form",
            self.parity)
        self.assertIn(
            "parity item 210", self.docs)

    def test_setup_input_validated_before_qmp(self):
        # Parity item 211: the Windows-only
        # POST /api/setup/click refuses a
        # malformed body with 400 before QMP
        # instead of clicking 0,0 through
        # atoi, POST /api/setup/key refuses
        # anything that is not one QEMU
        # qcode instead of embedding the raw
        # body into the QMP JSON, and a
        # failed click or key is a 409 with
        # the error instead of 200
        # {"ok":false}.
        header = read(
            "src/lsm-runtime/include/lsm/"
            "setup_input_answers.hpp")
        self.assertIn("Parity item 211", header)
        for fn in ("parse_setup_click_body",
                   "parse_setup_key_body"):
            self.assertIn(fn, header)
        for text in (
                "invalid setup click coordinates",
                "could not send the setup click",
                "invalid setup key",
                "could not send the setup key"):
            self.assertIn(text, header)
        self.assertIn(
            '#include "lsm/'
            'setup_input_answers.hpp"',
            self.daemon)
        click_at = self.daemon.index(
            'path == "/api/setup/click"')
        click = self.daemon[click_at:click_at + 2000]
        self.assertIn(
            "parse_setup_click_body(", click)
        self.assertIn(
            "kSetupClickInvalidError", click)
        self.assertIn(
            "kSetupClickFailureError", click)
        # Validation is decided before the
        # click is sent, and the old atoi
        # fall-through and bare 200
        # {"ok":false} are gone.
        self.assertLess(
            click.index("parse_setup_click_body("),
            click.index("send_mouse_click("))
        self.assertNotIn("std::atoi(", click)
        self.assertNotIn(
            'http_response(200, std::string('
            '"{\\"ok\\":") + (ok ? "true" : "false")',
            click)
        key_at = self.daemon.index(
            'path == "/api/setup/key"')
        key = self.daemon[key_at:key_at + 2000]
        self.assertIn(
            "parse_setup_key_body(", key)
        self.assertIn(
            "kSetupKeyInvalidError", key)
        self.assertIn(
            "kSetupKeyFailureError", key)
        self.assertLess(
            key.index("parse_setup_key_body("),
            key.index("send_key_qcode("))
        self.assertNotIn(
            'http_response(200, std::string('
            '"{\\"ok\\":") + (ok ? "true" : "false")',
            key)
        tests = read(
            "tests/"
            "lsm_setup_input_answers_tests.cpp")
        self.assertIn("item 211", tests)
        self.assertIn(
            "211. ✅ Windows setup click/key "
            "validate\n"
            "    before touching QMP",
            self.parity)
        self.assertIn(
            "parity item 211", self.docs)

    def test_add_builtin_names_its_refusal(self):
        # Parity item 212: Linux runs
        # install/import/add-builtin through
        # one handler with no guest-path
        # vetting and no busy refusal.
        # Windows keeps both guards (item
        # 163) but start_builtin returned 0
        # for either refusal, so an invalid
        # guest path was answered with the
        # busy 409 even when nothing was
        # running. The outcome now names the
        # refusal: invalid path 400 before
        # the busy state, busy 409 wording
        # unchanged.
        header = read(
            "src/lsm-runtime/include/lsm/"
            "app_install_status.hpp")
        self.assertIn("Parity item 212", header)
        for fn in ("app_builtin_start_gate",
                   "AppBuiltinStartResult",
                   "app_builtin_start_http_code",
                   "app_builtin_invalid_path_json",
                   "app_builtin_busy_json"):
            self.assertIn(fn, header)
        for text in (
                "invalid guest app path",
                "LSM is busy adding another app. "
                "Try again when it finishes."):
            self.assertIn(text, header)
        installer_h = read(
            "src/lsm-runtime/include/lsm/"
            "app_installer.hpp")
        self.assertIn(
            "AppBuiltinStartResult start_builtin",
            installer_h)
        installer = read(
            "src/lsm-runtime/src/"
            "app_installer.cpp")
        self.assertIn(
            "app_builtin_start_gate(", installer)
        # The path is vetted before the busy
        # flag is claimed, and the old
        # combined 0 return is gone.
        self.assertLess(
            installer.index(
                "app_builtin_start_gate("),
            installer.index("busy_.exchange(true)",
                            installer.index(
                                "start_builtin")))
        self.assertNotIn(
            "!is_guest_app_path(a) || "
            "busy_.exchange(true)",
            installer)
        route_at = self.daemon.index(
            'path == "/api/apps/add-builtin"')
        route = self.daemon[route_at:route_at + 3000]
        self.assertIn(
            "app_builtin_start_http_code(", route)
        self.assertIn(
            "app_builtin_invalid_path_json()",
            route)
        self.assertIn(
            "app_builtin_busy_json()", route)
        # The busy wording lives in the
        # shared header only, not inline in
        # the route.
        self.assertNotIn(
            "LSM is busy adding another app",
            route)
        tests = read(
            "tests/"
            "lsm_app_install_status_tests.cpp")
        self.assertIn("Item 212", tests)
        self.assertIn(
            "212. \u2705 Windows add-builtin names "
            "its refusal",
            self.parity)
        self.assertIn(
            "parity item 212", self.docs)


    def test_provision_stop_names_what_it_cannot_stop(self):
        # Parity item 213: the Windows-only
        # POST /api/provision/stop cancelled
        # only the legacy job, discarded the
        # TerminateProcess result, and
        # answered 200 {"ok":true} even
        # while a real setup/import/
        # app-install it cannot stop was
        # running. The decision now names
        # the running work with a 409, a
        # failed cancel is a 409, and
        # nothing running stays the
        # idempotent 200.
        header = read(
            "src/lsm-runtime/include/lsm/"
            "provision_stop_answers.hpp")
        self.assertIn("Parity item 213", header)
        for fn in ("provision_stop_decision",
                   "ProvisionStopDecision"):
            self.assertIn(fn, header)
        for text in (
                "macOS setup is running and ",
                "An import is running and ",
                "An app installation is running ",
                "cannot be stopped from ",
                "could not stop the provisioning "):
            self.assertIn(text, header)
        self.assertIn(
            '#include "lsm/'
            'provision_stop_answers.hpp"',
            self.daemon)
        route_at = self.daemon.index(
            'path == "/api/provision/stop"')
        route = self.daemon[route_at:route_at + 2000]
        self.assertIn(
            "provision_stop_decision(", route)
        self.assertIn(
            "provisioner.busy()", route)
        self.assertIn("import_running()", route)
        self.assertIn("installer.busy()", route)
        self.assertIn(
            "kProvisionStopCancelError", route)
        # The unconditional success answer
        # is gone: the 200 is one branch of
        # the decision, after the cancel.
        self.assertLess(
            route.index("provision.cancel()"),
            route.index('"{\\"ok\\":true}"'))
        self.assertNotIn(
            "provision.cancel();\n"
            "            resp = http_response(200",
            route)
        # cancel() reports its result and
        # the reader thread clears the
        # handle under the mutex before
        # closing it.
        self.assertIn("bool cancel() {",
                      self.daemon)
        self.assertIn(
            "return TerminateProcess(proc, 1)",
            self.daemon)
        tests = read(
            "tests/"
            "lsm_provision_stop_answers_tests.cpp")
        self.assertIn("item 213", tests)
        self.assertIn(
            "213. \u2705 Windows provision stop "
            "names what it",
            self.parity)
        self.assertIn(
            "parity item 213", self.docs)

    def test_stream_key_validates_before_queueing(self):
        # Parity item 214: the Windows-only
        # POST /api/stream/key answered 200
        # {"ok":true} before it validated:
        # debug_key silently did nothing
        # for a malformed body (a trailing
        # newline included), an empty body
        # queued an empty qcode press and
        # release, and an uppercase body
        # was queued for QMP to reject. The
        # shared item 211 qcode parser now
        # refuses a malformed body with a
        # 400 before anything is queued;
        # delivery stays asynchronous, so
        # there is no failure code.
        header = read(
            "src/lsm-runtime/include/lsm/"
            "stream_key_answers.hpp")
        self.assertIn("Parity item 214", header)
        for fn in ("parse_stream_key_body",
                   "kStreamKeyInvalidHttpCode",
                   "kStreamKeyInvalidError"):
            self.assertIn(fn, header)
        self.assertIn(
            "parse_setup_key_body(body)",
            header)
        self.assertIn(
            '"invalid stream key"', header)
        self.assertIn(
            '#include "lsm/'
            'stream_key_answers.hpp"',
            self.daemon)
        route_at = self.daemon.index(
            'path == "/api/stream/key"')
        route = self.daemon[route_at:route_at + 1200]
        self.assertIn(
            "parse_stream_key_body(", route)
        self.assertIn(
            "kStreamKeyInvalidError", route)
        # Validation precedes the queue,
        # and the raw body no longer goes
        # straight to debug_key.
        self.assertLess(
            route.index("parse_stream_key_body("),
            route.index("streamer.debug_key("))
        self.assertNotIn(
            "debug_key(extract_http_body(req))",
            route)
        tests = read(
            "tests/"
            "lsm_stream_key_answers_tests.cpp")
        self.assertIn("item 214", tests)
        self.assertIn(
            "214. \u2705 Windows stream key "
            "validates before",
            self.parity)
        self.assertIn(
            "parity item 214", self.docs)

    def test_stream_dump_validates_window_id(self):
        # Parity item 215: the Windows-only
        # POST /api/stream/dump fed its
        # body to strtoul unchecked: empty
        # or non-numeric became window id
        # 0 (404 {"ok":false}, no error
        # text), "123abc" truncated to a
        # different window, "-1" wrapped
        # to the largest id, and an id
        # past the 32-bit range saturated
        # onto it. A malformed body is now
        # a 400 before any lookup; a
        # well-formed id keeps the
        # previous 200/404 answers.
        header = read(
            "src/lsm-runtime/include/lsm/"
            "stream_dump_answers.hpp")
        self.assertIn("Parity item 215", header)
        for fn in ("parse_stream_dump_body",
                   "kStreamDumpInvalidHttpCode",
                   "kStreamDumpInvalidError",
                   "kStreamDumpNotFoundHttpCode"):
            self.assertIn(fn, header)
        self.assertIn(
            '"invalid stream dump window id"',
            header)
        self.assertIn(
            '#include "lsm/'
            'stream_dump_answers.hpp"',
            self.daemon)
        route_at = self.daemon.index(
            'path == "/api/stream/dump"')
        route = self.daemon[route_at:route_at + 1400]
        self.assertIn(
            "parse_stream_dump_body(", route)
        self.assertIn(
            "kStreamDumpInvalidError", route)
        # Validation precedes the lookup,
        # and the raw body no longer goes
        # through strtoul.
        self.assertLess(
            route.index("parse_stream_dump_body("),
            route.index("streamer.debug_dump_frame("))
        self.assertNotIn("std::strtoul", route)
        tests = read(
            "tests/"
            "lsm_stream_dump_answers_tests.cpp")
        self.assertIn("item 215", tests)
        self.assertIn(
            "215. \u2705 Windows stream dump "
            "validates its",
            self.parity)
        self.assertIn(
            "parity item 215", self.docs)

    def test_cli_daemon_autostart(self):
        # Parity item 216: Linux
        # auto-starts lsmd for setup,
        # vm install, launch,
        # guest-agent offline-repair,
        # usb list|attach|detach,
        # display-mode, display-backend
        # and display-scale; the Windows
        # CLI failed every one with
        # "start WSM Manager first"
        # exit 1 when no daemon ran.
        header = read(
            "src/lsm-runtime/include/lsm/"
            "cli_daemon_autostart.hpp")
        self.assertIn("Parity item 216", header)
        for fn in (
                "CliDaemonAutostartRoute",
                "kCliDaemonAutostartRouteCount",
                "kCliDaemonAutostartFailureMessage",
                "kCliDaemonAutostartFailureExitCode",
                "cli_daemon_health_answers",
                "cli_daemon_autostart_usb_subcommand"):
            self.assertIn(fn, header)
        self.assertIn(
            '"lsmd could not be started\\n"', header)
        # Both CLIs use the shared
        # contract; Linux keeps its
        # behaviour/strings.
        linux_cli = read(
            "src/lsm-runtime/src/lsm_cli_linux.cpp")
        self.assertIn(
            '#include "lsm/'
            'cli_daemon_autostart.hpp"', linux_cli)
        self.assertIn(
            "cli_daemon_health_answers(", linux_cli)
        self.assertEqual(
            linux_cli.count(
                "kCliDaemonAutostartFailureMessage"), 9)
        self.assertIn(
            '#include "lsm/'
            'cli_daemon_autostart.hpp"', self.cli)
        # Eight explicit call sites
        # (plus the forward declaration
        # and the definition); the HTTP
        # helper itself never spawns.
        self.assertEqual(
            self.cli.count("cli_ensure_daemon()"), 10)
        helper_at = self.cli.index(
            "static bool daemon_http(",
            self.cli.index("cli_daemon_up"))
        self.assertNotIn(
            "CreateProcessW",
            self.cli[helper_at:helper_at + 2000])
        # The spawn is the lsmlaunch
        # route: lsmd.exe beside the
        # CLI, detached, no window.
        ensure_at = self.cli.index(
            "static bool cli_ensure_daemon() {")
        ensure = self.cli[ensure_at:ensure_at + 1600]
        self.assertIn('L"lsmd.exe"', ensure)
        self.assertIn("DETACHED_PROCESS", ensure)
        self.assertIn("CREATE_NO_WINDOW", ensure)
        self.assertIn(
            "cli_daemon_health_answers", self.cli)
        # setup / vm install ensure
        # after the password prompt,
        # before the request body.
        for marker in ('"/api/setup/begin"',
                       '"/api/vm/install"'):
            at = self.cli.index(marker)
            before = self.cli[:at]
            self.assertLess(
                before.rindex(
                    "cli_finish_account_settings"),
                before.rindex("cli_ensure_daemon()"))
        tests = read(
            "tests/"
            "lsm_cli_daemon_autostart_tests.cpp")
        self.assertIn("item 216", tests)
        self.assertIn(
            "216. \u2705 Windows CLI auto-starts",
            self.parity)
        self.assertIn(
            "parity item 216", self.docs)

    def test_utf8_active_code_page_manifest(self):
        # Parity item 217: the four
        # shipped executables carry an
        # activeCodePage=UTF-8
        # manifest so argv and narrow
        # paths are UTF-8 like Linux
        # (and like the JSON bodies
        # and root.txt already are),
        # instead of the ANSI code
        # page turning characters
        # outside it into '?'.
        manifest = read(
            "src/lsm-runtime/lsm.manifest")
        self.assertIn("Parity item 217", manifest)
        self.assertIn("activeCodePage", manifest)
        self.assertIn(">UTF-8</activeCodePage>", manifest)
        self.assertIn(
            "http://schemas.microsoft.com/SMI/"
            "2019/WindowsSettings", manifest)
        runtime_cmake = read(
            "src/lsm-runtime/CMakeLists.txt")
        self.assertIn(
            "foreach(t lsm lsmd LsmManager lsmlaunch)",
            runtime_cmake)
        self.assertIn(
            'target_sources(${t} PRIVATE '
            '"${CMAKE_CURRENT_SOURCE_DIR}/lsm.manifest")',
            runtime_cmake)
        # The CLI switches its console
        # pages to UTF-8 and restores
        # them on exit (shared header).
        header = read(
            "src/lsm-runtime/include/lsm/"
            "cli_console_codepage.hpp")
        self.assertIn("Parity item 217", header)
        self.assertIn("kUtf8CodePage = 65001", header)
        self.assertIn(
            "console_codepage_switch", header)
        self.assertIn(
            "console_codepage_restore_needed", header)
        self.assertIn(
            '#include "lsm/cli_console_codepage.hpp"',
            self.cli)
        self.assertIn(
            "install_utf8_console_codepages();",
            self.cli)
        self.assertIn("SetConsoleCP(CP_UTF8)", self.cli)
        self.assertIn(
            "SetConsoleOutputCP(CP_UTF8)", self.cli)
        self.assertIn(
            "std::atexit(restore_console_codepages)",
            self.cli)
        # Windows CI proves the
        # embedding in all four exes
        # and the CLI behaviour on a
        # non-ACP path.
        self.assertIn(
            "Verify UTF-8 argv paths (parity item 217)",
            self.ci)
        self.assertIn("disk inspect $img", self.ci)
        tests = read(
            "tests/"
            "lsm_cli_console_codepage_tests.cpp")
        self.assertIn("item 217", tests)
        self.assertIn(
            "217. \u2705 Windows executables run",
            self.parity)
        self.assertIn(
            "parity item 217", self.docs)

    def test_guest_connected_follows_streamer(self):
        # Parity item 218: the Windows
        # daemon never starts its guest
        # bridge, so /api/windows,
        # stream/status guest_connected
        # and guest-session status/verify
        # read the shared predicate with
        # the streamer watching signal
        # instead of a permanently-false
        # is_connected().
        header = read(
            "src/lsm-runtime/include/lsm/"
            "guest_connected_answers.hpp")
        self.assertIn("Parity item 218", header)
        self.assertIn(
            "guest_connected_answer", header)
        self.assertIn(
            "guest_connected_for_vm", header)
        self.assertIn(
            "bridge_connected || streamer_watching",
            header)
        self.assertIn(
            '#include "lsm/guest_connected_answers.hpp"',
            self.daemon)
        # Every Windows bridge read is
        # wrapped with the streamer
        # signal (5 sites: guest-session
        # status/verify, vm/status,
        # stream/status, /api/windows).
        self.assertEqual(
            self.daemon.count(
                "guest_connected_answer("), 4)
        self.assertEqual(
            self.daemon.count(
                "guest_connected_for_vm("), 1)
        self.assertNotIn(
            "vm_name == current_vm &&\n"
            "                        guest_bridge.is_connected()",
            self.daemon)
        # Linux wires the same predicate
        # with no streamer signal.
        linux_daemon = read(
            "src/lsm-runtime/src/lsmd_linux.cpp")
        self.assertIn(
            '#include "lsm/guest_connected_answers.hpp"',
            linux_daemon)
        self.assertIn(
            "guest_connected_answer(bridge.is_connected(),false)",
            linux_daemon)
        self.assertIn(
            "guest_connected_for_vm(bridge_vm_name==name,"
            "bridge.is_connected(),false)",
            linux_daemon)
        tests = read(
            "tests/"
            "lsm_guest_connected_answers_tests.cpp")
        self.assertIn("item 218", tests)
        self.assertIn(
            "218. \u2705 Windows daemon guest-connected",
            self.parity)
        self.assertIn(
            "parity item 218", self.docs)

    def test_runtime_build_initialises_fresh_msys2_keyring(self):
        # Parity item 219: on a clean machine setup installed
        # MSYS2 with winget and immediately ran the reims-vgpu
        # build, whose pacman calls failed signature checks
        # against a never-initialised keyring. The build script
        # (the single path first-run setup and the legacy wrapper
        # take) now initialises the keyring first when pubring.gpg
        # is missing or implausibly small, and leaves a populated
        # keyring alone.
        ps1 = read("scripts/build-wsm-runtime.ps1")
        self.assertIn("parity item 219", ps1)
        # Idempotent judgement: populated pubring measured 44,079
        # bytes, --init alone leaves a few KB, fresh install has
        # none; the 16 KiB threshold sits between them.
        self.assertIn(
            '"etc\\pacman.d\\gnupg\\pubring.gpg"', ps1)
        self.assertIn("$keyringMinBytes = 16384", ps1)
        self.assertIn("function Test-Msys2KeyringReady", ps1)
        self.assertIn(
            "(Get-Item $keyringPubring).Length -ge "
            "$keyringMinBytes", ps1)
        # Both pacman-key steps, init before populate, in the
        # MSYS shell (keyring shared by every MSYSTEM); the build
        # stays CLANG64 afterwards.
        self.assertIn("pacman-key --init", ps1)
        self.assertIn("pacman-key --populate msys2", ps1)
        self.assertLess(ps1.index("set -e\npacman-key --init"),
                        ps1.rindex("pacman-key --populate msys2"))
        self.assertIn('$env:MSYSTEM = "MSYS"', ps1)
        self.assertLess(ps1.index('$env:MSYSTEM = "MSYS"'),
                        ps1.index('$env:MSYSTEM = "CLANG64"'))
        # Order: winget install, then keyring, then the build's
        # install-ctl.sh run.
        self.assertLess(
            ps1.index("winget install --id MSYS2.MSYS2"),
            ps1.index("set -e\npacman-key --init"))
        self.assertLess(
            ps1.rindex("pacman-key --populate msys2"),
            ps1.rindex("scripts/install-ctl.sh --yes"))
        # Already-initialised is a no-op, failures stop loudly:
        # pacman-key exit and a still-small pubring both throw
        # named errors instead of falling into the build.
        self.assertIn("already initialised; not re-initialising",
                      ps1)
        self.assertIn(
            "MSYS2 pacman keyring initialisation failed", ps1)
        self.assertIn(
            "refusing to build with an uninitialised MSYS2 "
            "keyring", ps1)
        # -DryRun says which of the two it would do.
        dry = ps1[ps1.index("if ($DryRun)"):
                  ps1.index("would run scripts/install-ctl.sh")]
        self.assertIn("would initialise the MSYS2 pacman "
                      "keyring", dry)
        self.assertIn("would not re-initialise it", dry)
        # First-run setup reaches the keyring only through this
        # script; no second pacman path exists to fix.
        self.assertIn("build-wsm-runtime.ps1", self.setup)
        self.assertNotIn("pacman", self.setup)
        wrapper = read("scripts/build-lsm-runtime.ps1")
        self.assertIn("build-wsm-runtime.ps1", wrapper)
        self.assertIn(
            "219. \u2705 Windows runtime build",
            self.parity)
        self.assertIn(
            "parity item 219", self.docs)

    def test_apps_remove_cleans_up_only_after_registry_removal(self):
        # Parity item 220: Linux removes the registry entry
        # first and the shortcuts only when that succeeded.
        # The Windows daemon deleted shortcuts, the cached
        # icon and the guest bundle itself before touching
        # the registry, so a failed registry save answered
        # ok:false with the app already destroyed. Both
        # daemons now decide the cleanup in the shared
        # header, after the removal.
        header = read(
            "src/lsm-runtime/include/lsm/"
            "apps_shortcut_remove_answers.hpp")
        self.assertIn("Parity item 220", header)
        self.assertIn("apps_remove_cleanup", header)
        self.assertIn(
            "apps_remove_guest_bundle_removable", header)
        self.assertIn(
            "if (!registry_removed) return cleanup;",
            header)
        # Windows: registry removal before every deletion,
        # and each deletion gated on the shared decision.
        route = self.daemon[
            self.daemon.index('"/api/apps/remove"'):]
        route = route[:route.index('"/api/apps/add-builtin"')]
        self.assertLess(
            route.index("reg.remove_app(app_id)"),
            route.index("remove_app_shortcuts"))
        self.assertLess(
            route.index("reg.remove_app(app_id)"),
            route.index("sudo rm -rf"))
        self.assertLess(
            route.index("reg.remove_app(app_id)"),
            route.index("app_icon_cache_path"))
        self.assertIn("cleanup.shortcuts", route)
        self.assertIn("cleanup.guest_bundle", route)
        self.assertIn("cleanup.icon_cache", route)
        self.assertIn("cleanup.record_hidden", route)
        self.assertIn("apps_remove_cleanup(", route)
        # The inline bundle guard moved to the header; the
        # daemon no longer re-decides it.
        self.assertNotIn('gone.id.rfind("com.apple."', route)
        # Linux keeps its order and bytes, through the same
        # shared decision.
        linux_daemon = read(
            "src/lsm-runtime/src/lsmd_linux.cpp")
        linux_route = linux_daemon[
            linux_daemon.index('"/api/apps/remove"'):]
        linux_route = linux_route[
            :linux_route.index('"/api/dialog/pick-app"')]
        self.assertLess(
            linux_route.index("reg.remove_app(app_id)"),
            linux_route.index("remove_app_shortcuts"))
        self.assertIn(
            "apps_remove_cleanup(ok,ok,true,false,false)",
            linux_route)
        tests = read(
            "tests/"
            "lsm_apps_shortcut_remove_answers_tests.cpp")
        self.assertIn("item 220", tests)
        self.assertIn(
            "220. \u2705 Windows apps/remove",
            self.parity)
        self.assertIn(
            "parity item 220", self.docs)

    def test_installed_means_both_disks_not_vm_toml(self):
        # Parity item 221: Linux judges installed by
        # disk.qcow2 + opencore.qcow2; Windows gated
        # the served state and the desktop/launch
        # refusals on vm.toml alone, so a diskless
        # VM folder answered "stopped" and the
        # desktop press rewrote display_mode before
        # failing generically.
        header = read(
            "src/lsm-runtime/include/lsm/"
            "vm_status_answers.hpp")
        self.assertIn("Parity item 221", header)
        self.assertIn("vm_disks_installed", header)
        self.assertIn("vm_status_served_state", header)
        desktop = read(
            "src/lsm-runtime/include/lsm/"
            "desktop_open_answers.hpp")
        self.assertIn(
            "desktop_open_refuses_not_installed",
            desktop)
        launch = read(
            "src/lsm-runtime/include/lsm/"
            "app_launch_status.hpp")
        self.assertIn(
            "app_launch_refuses_not_installed",
            launch)
        # Windows: one disk judgement for the served
        # VM, used by status, both desktop routes
        # (before the display_mode rewrite) and the
        # app-launch refusal.
        self.assertIn("vm_disks_installed_for", self.daemon)
        self.assertIn("vm_status_served_state(", self.daemon)
        self.assertEqual(
            self.daemon.count(
                "desktop_open_refuses_not_installed("),
            2)
        self.assertIn(
            "app_launch_refuses_not_installed(",
            self.daemon)
        route = self.daemon[
            self.daemon.index('"/api/desktop/open"'):]
        self.assertLess(
            route.index(
                "desktop_open_refuses_not_installed("),
            route.index(
                "save_desktop_mode_for_"
                "current_vm()"))
        # Linux keeps its judgement and order,
        # through the same shared helpers.
        linux_daemon = read(
            "src/lsm-runtime/src/lsmd_linux.cpp")
        self.assertIn("vm_disks_installed(", linux_daemon)
        self.assertIn(
            "desktop_open_refuses_not_installed(",
            linux_daemon)
        self.assertIn(
            "app_launch_refuses_not_installed(",
            linux_daemon)
        for name in (
                "lsm_vm_status_answers_tests.cpp",
                "lsm_desktop_open_answers_tests.cpp",
                "lsm_app_launch_status_tests.cpp"):
            self.assertIn("Item 221", read("tests/" + name))
        self.assertIn(
            "221. \u2705 Windows \"installed\"",
            self.parity)
        self.assertIn(
            "parity item 221", self.docs)


    def test_daemon_answers_sent_in_full(self):
        # Parity item 222: Linux sends every daemon
        # answer through a send_all loop; Windows
        # issued one send() per answer and discarded
        # the result, so a partial send truncated a
        # large response under a head promising the
        # full Content-Length.
        header = read(
            "src/lsm-runtime/include/lsm/"
            "daemon_http_send.hpp")
        self.assertIn("Parity item 222", header)
        self.assertIn("daemon_http_send_all", header)
        # Windows: all ten response sites go through
        # the shared loop; the only raw send() left
        # in the daemon is inside the wrapper.
        self.assertEqual(
            self.daemon.count(
                "send_all_response(client, resp);"),
            10)
        self.assertEqual(
            self.daemon.count("send(client,"), 1)
        self.assertIn(
            "daemon_http_send_all(", self.daemon)
        self.assertNotIn(
            "resp.c_str(), static_cast<int>(resp.size())",
            self.daemon)
        # Linux keeps its loop, through the same
        # shared helper.
        linux_daemon = read(
            "src/lsm-runtime/src/lsmd_linux.cpp")
        self.assertIn(
            "daemon_http_send_all(", linux_daemon)
        self.assertIn("MSG_NOSIGNAL", linux_daemon)
        self.assertIn(
            "Parity item 222",
            read("tests/lsm_daemon_http_send_tests.cpp"))
        self.assertIn(
            "222. \u2705 Windows daemon answers",
            self.parity)
        self.assertIn(
            "parity item 222", self.docs)


    def test_fs_open_answers_only_dispatched_open(self):
        # Parity item 224: Linux decides POST
        # /api/fs/open synchronously (200 once
        # dispatched, 409 naming an unavailable
        # xdg-open); Windows answered 200 at
        # once and a detached thread silently
        # discarded the request when the guest
        # watcher never came up within 60 s.
        header = read(
            "src/lsm-runtime/include/lsm/"
            "fs_open_answers.hpp")
        self.assertIn("Parity item 224", header)
        self.assertIn("fs_open_answer", header)
        self.assertIn(
            "kFsOpenGuestWaitSeconds = 60", header)
        # Windows: the wait and the reveal run
        # in the request, in share/start/wait/
        # reveal order, and the answer comes
        # from the shared decision; no detached
        # thread discards the request.
        route = self.daemon.split(
            'path == "/api/fs/open"')[1].split(
            'path == "/api/dialog/pick-app"')[0]
        self.assertIn("fs_open_answer(outcome)", route)
        self.assertIn("kFsOpenGuestWaitSeconds", route)
        self.assertIn("reveal_windows_drives()", route)
        self.assertNotIn("std::thread", route)
        self.assertLess(
            route.index("share.enabled()"),
            route.index("runtime.ensure_running"))
        self.assertLess(
            route.index("runtime.ensure_running"),
            route.index("streamer.watching()"))
        self.assertLess(
            route.index("streamer.watching()"),
            route.index("reveal_windows_drives()"))
        # The reveal reports its result instead
        # of discarding the guest exit code.
        streamer = read(
            "src/lsm-runtime/src/window_streamer.cpp")
        self.assertIn(
            "bool WindowStreamer::"
            "reveal_windows_drives()", streamer)
        # Linux keeps its synchronous decision,
        # through the same shared answer.
        linux_daemon = read(
            "src/lsm-runtime/src/lsmd_linux.cpp")
        self.assertIn("fs_open_answer(", linux_daemon)
        self.assertIn(
            "FsOpenOutcome::OpenerUnavailable",
            linux_daemon)
        self.assertIn(
            "Parity item 224",
            read("tests/lsm_fs_open_answers_tests.cpp"))
        self.assertIn(
            "224. \u2705 Windows fs/open answers",
            self.parity)
        self.assertIn(
            "parity item 224", self.docs)


    def test_bench_counts_only_presented_frames(self):
        # Parity item 227: item 151 made
        # bench exit 1 when no frame was
        # presented and the Linux
        # benchmark returns zero frames
        # when its window cannot be
        # created, but the Windows
        # benchmark discarded the create
        # and present results and
        # reported the loop count (120)
        # as frames, claiming success
        # for presents that never
        # happened.
        header = read(
            "src/lsm-compositor/include/lsm/"
            "bench_metrics.hpp")
        self.assertIn("Parity item 227", header)
        for fn in ("bench_record_sample",
                   "bench_metrics"):
            self.assertIn(fn, header)
        comp = read(
            "src/lsm-compositor/src/"
            "compositor.cpp")
        bench = comp.split(
            "benchmark_present")[1].split(
            "set_window_identity")[0]
        self.assertIn(
            'if (!create_or_update_window(desc, '
            '"LSM DirectComposition Benchmark")) '
            'return m;', bench)
        self.assertIn("bench_record_sample(", bench)
        self.assertIn("bench_metrics(samples_us)", bench)
        self.assertNotIn(
            "samples_us.push_back", bench)
        self.assertNotIn(
            "m.frames = samples_us.size()", bench)
        # Linux keeps its create-failure
        # zero-frames answer unchanged.
        linux_comp = read(
            "src/lsm-compositor/src/"
            "compositor_linux.cpp")
        self.assertIn(
            'if(!create_or_update_window(d,'
            '"LSM benchmark"))return m;',
            linux_comp)
        self.assertIn(
            "Parity item 227",
            read("tests/lsm_bench_metrics_tests.cpp"))
        self.assertIn(
            "227. \u2705 Windows `bench` counts only",
            self.parity)
        self.assertIn(
            "parity item 227", self.docs)


    def test_streamed_window_retries_failed_host_sync(self):
        # Parity item 228: Linux
        # retries a failed host
        # window create via the
        # guest descriptor heartbeat
        # (a failed create erases
        # the compositor entry), but
        # the Windows streamer
        # discarded the
        # create_or_update_window
        # result, marked the window
        # created, and only
        # re-synced on a guest move,
        # so a window that never
        # moved never appeared.
        header = read(
            "src/lsm-runtime/include/lsm/"
            "window_host_sync.hpp")
        self.assertIn("Parity item 228", header)
        for fn in ("window_host_sync_due",
                   "window_host_sync_record"):
            self.assertIn(fn, header)
        streamer = read(
            "src/lsm-runtime/src/"
            "window_streamer.cpp")
        # The next window list
        # retries an unsynced
        # window without a move.
        self.assertIn(
            "window_host_sync_due("
            "g.host_sync, moved)",
            streamer)
        # Both sync branches record
        # whether the request went
        # through; identity starts
        # only on the first success.
        self.assertEqual(
            streamer.count(
                "window_host_sync_record("), 2)
        self.assertNotIn("g.created", streamer)
        # The menu bar gate retries
        # a bar whose sync failed.
        self.assertIn(
            "window_host_sync_due("
            "bar->second.host_sync, false)",
            streamer)
        # A failed post frees its
        # payload, so per-list
        # retries cannot leak.
        comp = read(
            "src/lsm-compositor/src/"
            "compositor.cpp")
        create = comp.split(
            "bool RootlessCompositor::"
            "create_or_update_window")[1].split(
            "bool RootlessCompositor::"
            "destroy_window")[0]
        self.assertIn("delete payload;", create)
        # Linux keeps its heartbeat
        # retry unchanged: a failed
        # create erases the entry.
        linux_comp = read(
            "src/lsm-compositor/src/"
            "compositor_linux.cpp")
        self.assertIn(
            "impl_->wins.erase(desc.window_id);"
            "return false;",
            linux_comp)
        self.assertIn(
            "Parity item 228",
            read("tests/"
                 "lsm_window_host_sync_tests.cpp"))
        self.assertIn(
            "228. \u2705 Windows streamed windows",
            self.parity)
        self.assertIn(
            "parity item 228", self.docs)

    def test_hide_runtime_windows_counts_only_parked(self):
        # Parity item 229: the last
        # Windows-only command item
        # 203 missed counted every
        # visited QEMU window as
        # hidden and exited 0 with
        # no Win32 result checked,
        # so a failed snapshot read
        # as Hidden 0 across 0 and a
        # window still visible on
        # the desktop counted as
        # hidden.
        header = read(
            "src/lsm-runtime/include/lsm/"
            "windows_cli_exit.hpp")
        self.assertIn("Parity item 229", header)
        for fn in (
                "hide_runtime_window_outcome",
                "hide_runtime_windows_record",
                "hide_runtime_windows_exit_code",
                "hide_runtime_windows_"
                "failure_message"):
            self.assertIn(fn, header)
        cli = read(
            "src/lsm-runtime/src/lsm_cli.cpp")
        block = cli.split(
            'if (cmd == '
            '"hide-runtime-windows")')[1].split(
            'if (cmd == "doctor")')[0]
        # The unchecked visit count
        # and the unconditional
        # success exit are gone.
        self.assertNotIn("c->n++", block)
        self.assertNotIn("return 0;", block)
        # Both enumerations and the
        # per-window outcome feed
        # the shared result; a
        # partial process list and
        # a window that closed
        # mid-enumeration are told
        # apart from real failures.
        self.assertIn(
            "result.processes_enumerated =",
            block)
        self.assertIn(
            "ERROR_NO_MORE_FILES", block)
        self.assertIn(
            "result.windows_enumerated =",
            block)
        self.assertIn(
            "ERROR_INVALID_WINDOW_HANDLE",
            block)
        self.assertIn(
            "hide_runtime_windows_record(",
            block)
        self.assertIn(
            "hide_runtime_windows_exit_code("
            "result)",
            block)
        # The summary line is the
        # unchanged one, now over
        # the checked hidden count.
        self.assertIn(
            '"Hidden " << result.hidden << '
            '" runtime window(s) across "',
            block)
        self.assertIn(
            "Parity item 229",
            read("tests/"
                 "lsm_windows_cli_exit_tests.cpp"))
        self.assertIn(
            "229. \u2705 Windows",
            self.parity)
        self.assertIn(
            "parity item 229", self.docs)

    def test_vulkan_floor_gates_doctor_plan_preflight(self):
        # Parity item 230: a Vulkan
        # 1.1 driver passed doctor
        # and Stage 1/10 preflight,
        # downloaded ~18 GB, and
        # only failed at installer
        # boot when reims-vgpu
        # refused the device.
        header = read(
            "src/lsm-core/include/lsm/"
            "host_probe.hpp")
        self.assertIn("Parity item 230", header)
        for fn in (
                "vulkan_api_meets_requirement",
                "gpu_vulkan_ready",
                "vulkan_requirement_message"):
            self.assertIn(fn, header)
        # The probe no longer calls
        # any enumerated device
        # supported, and a device
        # meeting the floor outranks
        # a discrete one below it.
        probe = read(
            "src/lsm-core/src/"
            "host_probe.cpp")
        self.assertNotIn(
            "info.vulkan_supported = true;",
            probe)
        self.assertIn(
            "info.vulkan_supported = "
            "vulkan_api_meets_requirement(",
            probe)
        self.assertIn(
            '\\"vulkan_ready\\"', probe)
        # Doctor exits on the floor
        # and names it on stderr;
        # stdout stays JSON.
        doctor = self.cli.split(
            'if (cmd == "doctor")')[1].split(
            'if (cmd == "vm-cmd")')[0]
        self.assertIn(
            "gpu_vulkan_ready("
            "report.primary_gpu)", doctor)
        self.assertIn(
            "std::cerr << lsm::core::"
            "vulkan_requirement_message(",
            doctor)
        # Preflight stops before the
        # download, and the plan
        # carries the answer the
        # review screen gates on.
        provisioner = read(
            "src/lsm-runtime/src/"
            "provisioner.cpp")
        self.assertIn(
            "Vulkan preflight failed: ",
            provisioner)
        self.assertIn(
            "Setup stopped before "
            "downloading or starting "
            "macOS", provisioner)
        self.assertIn(
            "p.vulkan_ready = "
            "lsm::core::gpu_vulkan_ready(gpu);",
            provisioner)
        plan = read(
            "src/lsm-runtime/include/lsm/"
            "setup_plan_answers.hpp")
        for field in ('\\"vulkan_ready\\"',
                      '\\"vulkan_api\\"',
                      '\\"gpu_name\\"'):
            self.assertIn(field, plan)
        self.assertIn(
            "plan.vulkan_ready = "
            "p.vulkan_ready;", self.daemon)
        setup_js = read(
            "src/lsm-manager/setup.js")
        self.assertIn(
            "env.vulkan_ready === false",
            setup_js)
        self.assertIn(
            "Parity item 230",
            read("tests/"
                 "lsm_host_probe_tests.cpp"))
        self.assertIn(
            "230. \u2705 Windows",
            self.parity)
        self.assertIn(
            "parity item 230", self.docs)


    def test_compositor_verify_checks_create_and_window(self):
        # Parity item 231: Windows
        # compositor-verify discarded
        # the create result and
        # guessed with a fixed
        # Sleep(150) that the pump
        # thread had created the
        # window, failing healthy
        # compositors on a slow pump
        # thread and misreporting
        # create/window failures as a
        # generic present failure.
        # Linux creates synchronously
        # and exits 1 on failure
        # before presenting.
        header = read(
            "src/lsm-runtime/include/lsm/"
            "compositor_verify_answers.hpp")
        self.assertIn("Parity item 231", header)
        for fn in (
                "compositor_verify_outcome",
                "compositor_verify_exit_code",
                "compositor_verify_"
                "failure_message",
                "kCompositorVerifyWindow"
                "WaitAttempts"):
            self.assertIn(fn, header)
        cli = read(
            "src/lsm-runtime/src/lsm_cli.cpp")
        block = cli.split(
            'if (cmd == '
            '"compositor-verify")')[1].split(
            'if (cmd == "audio-verify")')[0]
        # The discarded create and
        # the fixed-sleep guess are
        # gone; the create result is
        # checked and the actual
        # window list is polled.
        self.assertNotIn("Sleep(150)", block)
        self.assertNotIn(
            "return presented ? 0 : 1;", block)
        self.assertIn(
            "const bool create_queued = "
            "comp.create_or_update_window(",
            block)
        self.assertIn("comp.list_windows()", block)
        self.assertIn(
            "kCompositorVerifyWindow"
            "WaitAttempts",
            block)
        self.assertIn(
            "compositor_verify_outcome(", block)
        self.assertIn(
            "compositor_verify_exit_code(", block)
        self.assertIn(
            "compositor_verify_"
            "failure_message(",
            block)
        # The success line is the
        # unchanged one.
        self.assertIn(
            '"Presented hardware frame: "',
            block)
        # Linux keeps its synchronous
        # checked create, unchanged.
        linux = read(
            "src/lsm-runtime/src/"
            "lsm_cli_linux.cpp")
        self.assertIn(
            "window creation failed", linux)
        self.assertIn(
            "Parity item 231",
            read("tests/"
                 "lsm_compositor_verify_"
                 "answers_tests.cpp"))
        self.assertIn(
            "231. \u2705 Windows",
            self.parity)
        self.assertIn(
            "parity item 231", self.docs)

    def test_shortcut_icon_conversion_failure_reported(self):
        # Parity item 233: Windows
        # relink-shortcuts,
        # app-shortcut and the
        # daemon shortcut route
        # discarded the icon
        # conversion result, so an
        # app whose source icon
        # exists but does not
        # convert got an iconless
        # shortcut reported as
        # linked / exit 0 / 200.
        # Linux names icon_path
        # itself; no conversion
        # step exists there.
        header = read(
            "src/lsm-runtime/include/lsm/"
            "app_icon_convert.hpp")
        self.assertIn("Parity item 233", header)
        for fn in (
                "app_icon_shortcut_icon",
                "app_icon_cache_usable",
                "app_icon_conversion_"
                "failure_message",
                "ConversionFailed"):
            self.assertIn(fn, header)
        cli = read(
            "src/lsm-runtime/src/lsm_cli.cpp")
        relink = cli.split(
            'if (cmd == '
            '"relink-shortcuts")')[1].split(
            'if (cmd == '
            '"hide-runtime-windows")')[0]
        self.assertIn(
            "app_icon_shortcut_icon(", relink)
        self.assertIn("!icon_failed", relink)
        shortcut = cli.split(
            'if (cmd == "app-shortcut"'
        )[1].split(
            'if ((cmd == "import"')[0]
        self.assertIn(
            "app_icon_shortcut_icon(", shortcut)
        self.assertIn(
            "app_icon_conversion_"
            "failure_message()", shortcut)
        daemon = read(
            "src/lsm-runtime/src/lsmd.cpp")
        route = daemon.split(
            'path == "/api/apps/shortcut"'
        )[1].split(
            'path == "/api/apps/launch"')[0]
        self.assertIn(
            "app_icon_shortcut_icon(", route)
        self.assertIn(
            "apps_shortcut_icon_"
            "failed_json()", route)
        # The discarded-result form
        # is gone from all three
        # sites (import/open are
        # parity item 269).
        for block in (relink, shortcut, route):
            self.assertIn(
                "const bool converted = "
                "!refresh ||", block)
            self.assertNotIn(
                "app_icon_cache_refresh_"
                "needed(ico, info.icon_path))\n"
                "                lsm::runtime::"
                "convert_icns_to_ico",
                block)
            self.assertNotIn(
                "app_icon_cache_refresh_"
                "needed(ico, a.icon_path))\n"
                "                lsm::runtime::"
                "convert_icns_to_ico",
                block)
        # Linux keeps naming
        # icon_path directly (via
        # the item 275 usable-icon
        # selection).
        linux = read(
            "src/lsm-runtime/src/"
            "lsm_cli_linux.cpp")
        self.assertIn(
            "app_shortcut_icon_path(",
            linux)
        self.assertIn(
            "Parity item 233",
            read("tests/"
                 "lsm_app_icon_convert_"
                 "tests.cpp"))
        self.assertIn(
            "233. \u2705 Windows",
            self.parity)
        self.assertIn(
            "parity item 233", self.docs)



    def test_icon_cache_warm_failure_named(self):
        # Parity item 269: the
        # remaining
        # convert_icns_to_ico
        # callers discarded the
        # result -- CLI import/open
        # on both OSes, the Linux
        # daemon install job and
        # both daemons' icon route
        # -- so a source icon that
        # does not convert left a
        # missing or stale cached
        # icon with nothing naming
        # it. Import/install still
        # succeed; the failure is a
        # named warning/log line.
        header = read(
            "src/lsm-runtime/include/lsm/"
            "app_icon_convert.hpp")
        self.assertIn("Parity item 269", header)
        for fn in (
                "app_icon_cache_warm",
                "app_icon_cache_warning",
                "FailedNoCache",
                "FailedStaleCache"):
            self.assertIn(fn, header)
        cli = read(
            "src/lsm-runtime/src/lsm_cli.cpp")
        imp = cli.split(
            'if ((cmd == "import"')[1].split(
            'if (cmd == "register-shell")')[0]
        self.assertIn(
            "app_icon_cache_warning(", imp)
        self.assertIn('"Warning: "', imp)
        self.assertNotIn(
            "\n            lsm::runtime::"
            "convert_icns_to_ico(info.icon_path, ico_out);",
            cli)
        linux_cli = read(
            "src/lsm-runtime/src/"
            "lsm_cli_linux.cpp")
        limp = linux_cli.split(
            'if((cmd=="import"')[1].split(
            'if(cmd=="app-shortcut"')[0]
        self.assertIn(
            "app_icon_cache_warning(", limp)
        self.assertIn('"Warning: "', limp)
        self.assertNotIn(
            "if(!info.icon_path.empty())"
            "lsm::runtime::convert_icns_to_ico",
            linux_cli)
        daemon = read(
            "src/lsm-runtime/src/lsmd.cpp")
        icon = daemon.split(
            "icon_png_cached(")[1].split(
            "export_diagnostics(")[0]
        self.assertIn(
            "app_icon_cache_warning(", icon)
        self.assertIn('"[lsmd] "', icon)
        self.assertNotIn(
            "\n        lsm::runtime::"
            "convert_icns_to_ico(info.icon_path, ico);",
            daemon)
        linux_daemon = read(
            "src/lsm-runtime/src/"
            "lsmd_linux.cpp")
        self.assertIn("Parity item 269", linux_daemon)
        self.assertGreaterEqual(
            linux_daemon.count(
                "daemon_log(warning)"), 2)
        self.assertNotIn(
            ")lsm::runtime::convert_icns_to_ico",
            linux_daemon)
        self.assertNotIn(
            "if(!info.icon_path.empty())"
            "lsm::runtime::convert_icns_to_ico",
            linux_daemon)
        self.assertIn(
            "Parity item 269",
            read("tests/"
                 "lsm_app_icon_convert_"
                 "tests.cpp"))
        self.assertIn(
            "269. \u2705", self.parity)
        self.assertIn(
            "parity item 269", self.docs)

    def test_icon_freshness_shared_and_installer_named(self):
        # Parity item 270: the
        # Windows app installer's
        # png_to_ico result was
        # discarded after the icon
        # PNG was copied from the
        # guest, and the Linux
        # daemon icon route
        # converted an .icns source
        # only when no cached PNG
        # existed, serving the
        # first conversion forever.
        # The item 201 freshness
        # decision is generalised
        # (app_icon_cache_*) and
        # asked by both OSes; the
        # installer names a failed
        # conversion through the
        # item 269 decision while
        # the install still
        # succeeds.
        header = read(
            "src/lsm-runtime/include/lsm/"
            "app_icon_convert.hpp")
        self.assertIn("Parity item 270", header)
        for fn in (
                "app_icon_cache_needs_refresh",
                "app_icon_cache_refresh_needed",
                "app_icon_cache_usable"):
            self.assertIn(fn, header)
        for old in (
                "app_icon_ico_needs_refresh",
                "app_icon_ico_refresh_needed",
                "app_icon_ico_usable"):
            self.assertNotIn(old, header)
        installer = read(
            "src/lsm-runtime/src/"
            "app_installer.cpp")
        self.assertIn(
            "Parity item 270", installer)
        self.assertIn(
            '#include "lsm/app_icon_convert.hpp"',
            installer)
        self.assertIn(
            "const bool converted = png_to_ico(png, ico);",
            installer)
        self.assertIn(
            "app_icon_cache_warning(", installer)
        self.assertIn(
            '"[lsmd] "', installer)
        self.assertNotIn(
            "png_to_ico(png, ico);",
            installer.replace(
                "const bool converted = "
                "png_to_ico(png, ico);", ""))
        linux_daemon = read(
            "src/lsm-runtime/src/"
            "lsmd_linux.cpp")
        icon = linux_daemon.split(
            "std::string icon_png(")[1].split(
            "bool add_hostfwds(")[0]
        self.assertIn(
            "Parity item 270", icon)
        self.assertIn(
            "app_icon_cache_refresh_needed"
            "(out.string(),info.icon_path)",
            icon)
        self.assertNotIn(
            "if(!fs::exists(out))", icon)
        # The Windows routes ask
        # the same decision.
        daemon = read(
            "src/lsm-runtime/src/lsmd.cpp")
        self.assertIn(
            "app_icon_cache_refresh_needed"
            "(ico, info.icon_path)", daemon)
        self.assertIn(
            "Parity item 270",
            read("tests/"
                 "lsm_app_icon_convert_"
                 "tests.cpp"))
        self.assertIn(
            "270. ✅", self.parity)
        self.assertIn(
            "parity item 270", self.docs)

    def test_installer_icon_fetch_failure_named(self):
        # Parity item 271: the
        # Windows app installer's
        # copy_from_guest icon fetch
        # was silent (item 270 named
        # only the png_to_ico after a
        # successful copy), so a
        # failed fetch registered
        # whatever stale PNG already
        # sat in the cache unnamed.
        # The fetch lands on a .tmp
        # sibling, renames over the
        # cached PNG only once whole,
        # and a failure logs the
        # shared app_icon_fetch_warning
        # line while the install
        # still succeeds. Linux has
        # no equivalent fetch.
        header = read(
            "src/lsm-runtime/include/lsm/"
            "app_icon_convert.hpp")
        self.assertIn("Parity item 271", header)
        self.assertIn(
            "app_icon_fetch_warning", header)
        self.assertIn(
            "could not fetch app icon for ",
            header)
        installer = read(
            "src/lsm-runtime/src/"
            "app_installer.cpp")
        self.assertIn(
            "Parity item 271", installer)
        self.assertIn(
            'const std::string png_tmp = png + ".tmp";',
            installer)
        self.assertIn(
            "streamer_.copy_from_guest(a.png, png_tmp)",
            installer)
        self.assertIn(
            "fs::rename(png_tmp, png, rename_ec);",
            installer)
        self.assertIn(
            "app_icon_fetch_warning(", installer)
        self.assertIn(
            "app_icon_cache_usable(png)", installer)
        # The fetch no longer writes
        # straight over the cached PNG.
        self.assertNotIn(
            "copy_from_guest(a.png, png)", installer)
        self.assertIn(
            "Parity item 271",
            read("tests/"
                 "lsm_app_icon_convert_"
                 "tests.cpp"))
        self.assertIn(
            "271. \u2705", self.parity)
        self.assertIn(
            "parity item 271", self.docs)

    def test_open_after_failure_named_empty_icon_not_counted(self):
        # Parity item 272: the
        # Windows install job
        # discarded launch_app()'s
        # result, finishing ok:true
        # "is installed" (Manager:
        # "is installed and
        # opening") over a window
        # that never appeared; and
        # exists()-only icon checks
        # registered/counted an
        # empty cached PNG as the
        # app's icon.
        header = read(
            "src/lsm-runtime/include/lsm/"
            "app_install_status.hpp")
        self.assertIn("Parity item 272", header)
        self.assertIn(
            "app_install_open_warning", header)
        self.assertIn(
            "app_install_final_stage", header)
        self.assertIn(
            "Couldn't open ", header)
        installer = read(
            "src/lsm-runtime/src/"
            "app_installer.cpp")
        self.assertIn(
            "Parity item 272", installer)
        self.assertIn(
            "const bool launched = "
            "streamer_.launch_app(ids.front(), lerr);",
            installer)
        self.assertIn(
            "app_install_open_warning(", installer)
        self.assertIn(
            "app_install_final_stage(", installer)
        self.assertIn(
            "st_.error = open_warning;", installer)
        self.assertIn(
            "app_icon_cache_usable(png) ? png",
            installer)
        self.assertNotIn(
            "fs::exists(png, ec) ? png", installer)
        # The guest error text is not
        # echoed into the warning.
        self.assertNotIn("lerr)", installer.split(
            "open_warning = app_install_open_warning(")[1]
            .split(";")[0].replace("lerr);", ""))
        linux = read(
            "src/lsm-runtime/src/lsmd_linux.cpp")
        self.assertIn("Parity item 272", linux)
        self.assertIn(
            "app_icon_cache_usable(cached.string())",
            linux)
        sync = read(
            "src/lsm-runtime/src/"
            "guest_app_sync_linux.cpp")
        self.assertIn("Parity item 272", sync)
        self.assertIn(
            "app_icon_cache_usable(previous.icon_path)",
            sync)
        self.assertIn(
            "app_icon_cache_usable(app.icon_path)",
            sync)
        registry = read(
            "src/lsm-runtime/src/app_registry.cpp")
        self.assertIn("Parity item 272", registry)
        self.assertIn(
            "app_icon_cache_usable(a.icon_path)",
            registry)
        manager = read("src/lsm-manager/app.js")
        self.assertIn("parity item 272", manager)
        self.assertIn("toast(s.error", manager)
        self.assertIn(
            "Parity item 272",
            read("tests/"
                 "lsm_app_install_status_"
                 "tests.cpp"))
        self.assertIn(
            "Parity item 272",
            read("tests/"
                 "lsm_app_icon_convert_"
                 "tests.cpp"))
        self.assertIn(
            "272. \u2705", self.parity)
        self.assertIn(
            "parity item 272", self.docs)

    def test_hidden_apps_prune_empty_scan_and_unverified_save(self):
        # Parity item 273: the app
        # scan pruned hidden-apps
        # entries against the scan
        # output unchecked -- the
        # scan command ends in
        # "; true", so a guest
        # hiccup with no APP lines
        # answered success and every
        # non-Apple hidden entry was
        # dropped, bringing removed
        # apps back on the next
        # scan; and the pruned list
        # was rewritten unchecked
        # with the in-memory list
        # swapped regardless, so a
        # failed/truncated write
        # silently lost entries.
        header = read(
            "src/lsm-runtime/include/lsm/"
            "hidden_apps.hpp")
        self.assertIn("Parity item 273", header)
        self.assertIn(
            "hidden_apps_pruned(", header)
        self.assertIn(
            "hidden_apps_prune_persisted(",
            header)
        self.assertIn(
            "hidden_apps_prune_log(", header)
        lsmd = read(
            "src/lsm-runtime/src/lsmd.cpp")
        self.assertIn("Parity item 273", lsmd)
        self.assertIn(
            "lsm::runtime::hidden_apps_pruned("
            "hidden, present)",
            lsmd)
        self.assertIn(
            "hidden_file + \".tmp\"", lsmd)
        self.assertIn(
            "std::filesystem::rename(tmp, "
            "hidden_file, rec);",
            lsmd)
        self.assertIn(
            "hidden_apps_prune_persisted(",
            lsmd)
        self.assertIn(
            "hidden_apps_prune_log(", lsmd)
        # The unchecked rewrite and
        # unconditional swap are gone.
        self.assertNotIn(
            "std::ofstream o(hidden_file, "
            "std::ios::trunc);",
            lsmd)
        self.assertNotIn("hidden.swap(keep);", lsmd)
        self.assertIn(
            "Parity item 273",
            read("tests/"
                 "lsm_hidden_apps_tests.cpp"))
        self.assertIn(
            "273. \u2705", self.parity)
        self.assertIn(
            "parity item 273", self.docs)

    def test_import_state_marker_verified_write(self):
        # Parity item 274: both
        # daemons wrote the per-VM
        # lsm-import-state.conf
        # resume marker unchecked, so
        # a failed/truncated write
        # silently lost the resume
        # point and a retry was
        # refused as a pre-existing
        # VM.
        header = read(
            "src/lsm-runtime/include/lsm/"
            "import_job_state.hpp")
        self.assertIn("Parity item 274", header)
        self.assertIn(
            "import_state_content(", header)
        self.assertIn(
            "import_state_persisted(", header)
        self.assertIn(
            "import_state_error(", header)
        lsmd = read(
            "src/lsm-runtime/src/lsmd.cpp")
        self.assertIn("Parity item 274", lsmd)
        self.assertIn(
            "state_file + \".tmp\"", lsmd)
        self.assertIn(
            "import_state_persisted(", lsmd)
        self.assertIn(
            "import_fail(lsm::runtime::"
            "import_state_error(",
            lsmd)
        self.assertNotIn(
            "std::ofstream st(vm_dir + "
            '"\\\\lsm-import-state.conf"',
            lsmd)
        linux = read(
            "src/lsm-runtime/src/"
            "lsmd_linux.cpp")
        self.assertIn("Parity item 274", linux)
        self.assertIn(
            '#include "lsm/import_job_state.hpp"',
            linux)
        self.assertIn(
            "import_state_persisted(", linux)
        self.assertIn(
            "fail(lsm::runtime::"
            "import_state_error(",
            linux)
        self.assertNotIn(
            'std::ofstream st(vm_dir/'
            '"lsm-import-state.conf"',
            linux)
        self.assertIn(
            "Parity item 274",
            read("tests/"
                 "lsm_import_job_state_tests.cpp"))
        self.assertIn(
            "274. \u2705", self.parity)
        self.assertIn(
            "parity item 274", self.docs)

    def test_empty_shortcut_icon_and_guest_mkdir_named(self):
        # Parity item 275: the Linux
        # shortcut routes selected
        # the icon by exists() alone
        # (empty icon_path/cache
        # chosen, Icon= naming an
        # empty file), and the
        # Windows app installer
        # discarded its guest mkdir
        # (inbox/icons) result.
        convert = read(
            "src/lsm-runtime/include/lsm/"
            "app_icon_convert.hpp")
        self.assertIn("Parity item 275", convert)
        self.assertIn(
            "app_shortcut_icon_path(", convert)
        self.assertIn(
            "app_icon_cache_usable(icon_path)",
            convert)
        status = read(
            "src/lsm-runtime/include/lsm/"
            "app_install_status.hpp")
        self.assertIn("Parity item 275", status)
        self.assertIn(
            "app_install_guest_workspace_error(",
            status)
        linux = read(
            "src/lsm-runtime/src/"
            "lsmd_linux.cpp")
        self.assertIn("Parity item 275", linux)
        self.assertIn(
            "app_shortcut_icon_path(", linux)
        self.assertNotIn(
            "icon=fs::exists(cached)", linux)
        cli = read(
            "src/lsm-runtime/src/"
            "lsm_cli_linux.cpp")
        self.assertIn("Parity item 275", cli)
        self.assertIn(
            "app_shortcut_icon_path(", cli)
        self.assertNotIn(
            "icon=fs::exists(cached)", cli)
        shell = read(
            "src/lsm-runtime/src/"
            "shell_integration_linux.cpp")
        self.assertIn("Parity item 275", shell)
        self.assertIn(
            "app_icon_cache_usable(icon)", shell)
        self.assertNotIn(
            "fs::exists(icon)", shell)
        installer = read(
            "src/lsm-runtime/src/"
            "app_installer.cpp")
        self.assertIn(
            "Parity item 275", installer)
        self.assertIn(
            "fail(app_install_guest_"
            "workspace_error())",
            installer)
        self.assertNotIn(
            '\n    streamer_.guest_exec('
            '"mkdir -p',
            installer)
        self.assertIn(
            "Parity item 275",
            read("tests/"
                 "lsm_app_icon_convert_tests.cpp"))
        self.assertIn(
            "Parity item 275",
            read("tests/"
                 "lsm_app_install_status_tests.cpp"))
        self.assertIn(
            "Parity item 275",
            read("tests/lsm_linux_tests.cpp"))
        self.assertIn(
            "275. \u2705", self.parity)
        self.assertIn(
            "parity item 275", self.docs)

    def test_first_connect_guest_mkdir_named(self):
        # Parity item 276: the
        # WindowStreamer first-connect
        # guest mkdir (icons/inbox)
        # result was discarded and a
        # failed lsm-trim copy skipped
        # trim/prewarm/share mount
        # silently.
        status = read(
            "src/lsm-runtime/include/lsm/"
            "app_install_status.hpp")
        self.assertIn("Parity item 276", status)
        self.assertIn(
            "guest_first_connect_warning(",
            status)
        streamer = read(
            "src/lsm-runtime/src/"
            "window_streamer.cpp")
        self.assertIn(
            "Parity item 276", streamer)
        self.assertIn(
            "guest_first_connect_warning("
            "workspace_ok, trim_copied)",
            streamer)
        self.assertIn(
            "const bool workspace_ok",
            streamer)
        self.assertIn(
            "const bool trim_copied",
            streamer)
        self.assertIn(
            "Parity item 276",
            read("tests/"
                 "lsm_app_install_status_tests.cpp"))
        self.assertIn(
            "276. \u2705", self.parity)
        self.assertIn(
            "parity item 276", self.docs)

    def test_update_auto_toggle_persisted(self):
        # Parity item 277: both
        # daemons discarded the
        # update/auto save result
        # (Windows auto-update
        # marker, Linux
        # update-auto.txt) and
        # answered {"ok":true}
        # regardless.
        header = read(
            "src/lsm-runtime/include/lsm/"
            "daemon_toggle_answers.hpp")
        self.assertIn("Parity item 277", header)
        self.assertIn(
            "update_auto_toggle_persisted(",
            header)
        for path in (
                "src/lsm-runtime/src/updater.cpp",
                "src/lsm-runtime/src/"
                "updater_linux.cpp",
                "src/lsm-runtime/src/lsmd.cpp",
                "src/lsm-runtime/src/"
                "lsmd_linux.cpp"):
            src = read(path)
            self.assertIn("Parity item 277", src)
            self.assertIn("set_automatic(", src)
        self.assertIn(
            "bool set_automatic(bool on);",
            read("src/lsm-runtime/include/lsm/"
                 "updater.hpp"))
        self.assertIn(
            "Parity item 277",
            read("tests/"
                 "lsm_daemon_toggle_answers_"
                 "tests.cpp"))
        self.assertIn(
            "277. \u2705", self.parity)
        self.assertIn(
            "parity item 277", self.docs)

    def test_dropped_files_and_share_mount_named(self):
        # Parity item 278:
        # open_dropped_files discarded
        # the guest mkdir, per-file
        # copy and final open results
        # (failed files were silent
        # continues), and mount_share
        # discarded its mount/unmount
        # result so reveal could open
        # the empty mount folder and
        # report success.
        status = read(
            "src/lsm-runtime/include/lsm/"
            "app_install_status.hpp")
        self.assertIn("Parity item 278", status)
        self.assertIn(
            "dropped_files_warning(", status)
        self.assertIn(
            "share_mount_warning(", status)
        streamer = read(
            "src/lsm-runtime/src/"
            "window_streamer.cpp")
        self.assertIn(
            "Parity item 278", streamer)
        self.assertIn(
            "dropped_files_warning(", streamer)
        self.assertIn(
            "share_mount_warning(on, ok)",
            streamer)
        self.assertIn(
            "if (!mount_share()) return false;",
            streamer)
        self.assertIn(
            "bool mount_share();",
            read("src/lsm-runtime/include/lsm/"
                 "window_streamer.hpp"))
        self.assertIn(
            "Parity item 278",
            read("tests/"
                 "lsm_app_install_status_tests.cpp"))
        self.assertIn(
            "278. \u2705", self.parity)
        self.assertIn(
            "parity item 278", self.docs)

    def test_clipboard_push_and_recent_save_named(self):
        # Parity item 279:
        # set_guest_clipboard discarded
        # its guest pbcopy result with
        # the dedup record set before
        # the push, so a failed push
        # was silent and the same copy
        # could never retry;
        # remember_recent rewrote the
        # recent-apps list unchecked.
        status = read(
            "src/lsm-runtime/include/lsm/"
            "app_install_status.hpp")
        self.assertIn("Parity item 279", status)
        self.assertIn(
            "guest_clipboard_push_warning(", status)
        self.assertIn(
            "guest_clipboard_push_clears_dedup(",
            status)
        self.assertIn(
            "recent_apps_save_persisted(", status)
        self.assertIn(
            "recent_apps_save_warning(", status)
        streamer = read(
            "src/lsm-runtime/src/"
            "window_streamer.cpp")
        self.assertIn(
            "Parity item 279", streamer)
        self.assertIn(
            "guest_clipboard_push_warning(ok)",
            streamer)
        self.assertIn(
            "recent_apps_save_warning(persisted)",
            streamer)
        self.assertIn(
            "Parity item 279",
            read("tests/"
                 "lsm_app_install_status_tests.cpp"))
        self.assertIn(
            "279. \u2705", self.parity)
        self.assertIn(
            "parity item 279", self.docs)

    def test_post_setup_cleanup_failures_named(self):
        # Parity item 280:
        # post_setup_cleanup discarded
        # its guest shrink copy/run
        # result silently, and wrote
        # the setup-cleaned marker even
        # when installer images failed
        # to remove, so they were never
        # retried. Prewarm was audited
        # as intentional best-effort.
        header = read(
            "src/lsm-runtime/include/lsm/"
            "post_setup_cleanup.hpp")
        self.assertIn("Parity item 280", header)
        self.assertIn(
            "post_setup_guest_cleanup_log(", header)
        self.assertIn(
            "post_setup_installer_cleanup_complete(",
            header)
        self.assertIn(
            "post_setup_installer_cleanup_log(", header)
        streamer = read(
            "src/lsm-runtime/src/"
            "window_streamer.cpp")
        self.assertIn(
            "Parity item 280", streamer)
        self.assertIn(
            "post_setup_guest_cleanup_log(", streamer)
        self.assertIn(
            "post_setup_installer_cleanup_log(",
            streamer)
        self.assertIn(
            "Parity item 280",
            read("tests/"
                 "lsm_post_setup_cleanup_tests.cpp"))
        self.assertIn(
            "280. \u2705", self.parity)
        self.assertIn(
            "parity item 280", self.docs)

    def test_guest_trim_failure_named(self):
        # Parity item 281: the
        # first-connect lsm-trim run
        # discarded its exit code
        # except for gating cleanup,
        # and trim_report_ had no
        # reader, so a trim that
        # never applied was silent.
        header = read(
            "src/lsm-runtime/include/lsm/"
            "app_install_status.hpp")
        self.assertIn("Parity item 281", header)
        self.assertIn(
            "guest_trim_warning(", header)
        streamer = read(
            "src/lsm-runtime/src/"
            "window_streamer.cpp")
        self.assertIn(
            "Parity item 281", streamer)
        self.assertIn(
            "guest_trim_warning(", streamer)
        self.assertIn(
            "Parity item 281",
            read("tests/"
                 "lsm_app_install_status_tests.cpp"))
        self.assertIn(
            "281. \u2705", self.parity)
        self.assertIn(
            "parity item 281", self.docs)

    def test_share_link_failure_named(self):
        # Parity item 282: the
        # mount_share follow-up
        # link/sidebar command
        # discarded its result
        # (it ended in `true`)
        # and touched the
        # .finder-sidebar marker
        # even when a step had
        # failed, so missing
        # links/sidebar entries
        # were silent and never
        # retried.
        header = read(
            "src/lsm-runtime/include/lsm/"
            "app_install_status.hpp")
        self.assertIn("Parity item 282", header)
        self.assertIn(
            "share_link_warning(", header)
        streamer = read(
            "src/lsm-runtime/src/"
            "window_streamer.cpp")
        self.assertIn(
            "Parity item 282", streamer)
        self.assertIn(
            "share_link_warning(linked)",
            streamer)
        self.assertIn(
            "lsm_sidebar_fail", streamer)
        self.assertIn(
            "Parity item 282",
            read("tests/"
                 "lsm_app_install_status_tests.cpp"))
        self.assertIn(
            "282. \u2705", self.parity)
        self.assertIn(
            "parity item 282", self.docs)

    def test_setup_assistant_dismiss_failure_named(self):
        # Parity item 283: the
        # unhandled Setup
        # Assistant dismiss
        # command discarded its
        # result (it ended in
        # `true`), so a relaunch
        # flag that would not
        # clear or a leftover
        # assistant that would
        # not end was silent and
        # never retried.
        header = read(
            "src/lsm-runtime/include/lsm/"
            "app_install_status.hpp")
        self.assertIn("Parity item 283", header)
        self.assertIn(
            "setup_assistant_dismiss_warning(",
            header)
        streamer = read(
            "src/lsm-runtime/src/"
            "window_streamer.cpp")
        self.assertIn(
            "Parity item 283", streamer)
        self.assertIn(
            "setup_assistant_dismiss_warning(",
            streamer)
        self.assertIn(
            "lsm_mb_code", streamer)
        self.assertIn(
            "Parity item 283",
            read("tests/"
                 "lsm_app_install_status_tests.cpp"))
        self.assertIn(
            "283. \u2705", self.parity)
        self.assertIn(
            "parity item 283", self.docs)

    def test_windowless_quit_and_covered_raise_named(self):
        # Parity item 284: the
        # last-window-closed guest
        # SIGTERM and the
        # completely-covered-click
        # guest open discarded
        # their results, so an app
        # left running windowless
        # or a consumed click
        # whose raise never landed
        # was silent.
        header = read(
            "src/lsm-runtime/include/lsm/"
            "app_install_status.hpp")
        self.assertIn("Parity item 284", header)
        self.assertIn(
            "windowless_app_quit_warning(",
            header)
        self.assertIn(
            "covered_window_raise_warning(",
            header)
        streamer = read(
            "src/lsm-runtime/src/"
            "window_streamer.cpp")
        self.assertIn(
            "Parity item 284", streamer)
        self.assertIn(
            "windowless_app_quit_warning(",
            streamer)
        self.assertIn(
            "covered_window_raise_warning(",
            streamer)
        self.assertIn(
            "ps -p ", streamer)
        self.assertIn(
            "Parity item 284",
            read("tests/"
                 "lsm_app_install_status_tests.cpp"))
        self.assertIn(
            "284. \u2705", self.parity)
        self.assertIn(
            "parity item 284", self.docs)

    def test_window_identity_and_destroy_named(self):
        # Parity item 285: the
        # taskbar identity thread
        # dropped its final failure
        # after 20 retries and
        # set_window_identity
        # reported success when the
        # property store or icon
        # load failed; a gone
        # window / hidden menu bar
        # was untracked whether or
        # not destroy_window's
        # PostMessage landed,
        # leaving a ghost host
        # window never retried.
        header = read(
            "src/lsm-runtime/include/lsm/"
            "app_install_status.hpp")
        self.assertIn("Parity item 285", header)
        for fn in ("window_identity_warning(",
                   "gone_window_destroy_warning(",
                   "menubar_destroy_warning("):
            self.assertIn(fn, header)
        streamer = read(
            "src/lsm-runtime/src/"
            "window_streamer.cpp")
        self.assertIn(
            "Parity item 285", streamer)
        for fn in ("window_identity_warning(",
                   "gone_window_destroy_warning(",
                   "menubar_destroy_warning("):
            self.assertIn(fn, streamer)
        # A failed destroy keeps the
        # tracking entry for the
        # next list / iteration.
        self.assertIn(
            "if (compositor_.destroy_window("
            "kIdBase | wid)) {", streamer)
        self.assertIn(
            "destroy_warned",
            read("src/lsm-runtime/include/lsm/"
                 "window_streamer.hpp"))
        comp = read(
            "src/lsm-compositor/src/"
            "compositor.cpp")
        self.assertIn(
            "Parity item 285", comp)
        self.assertIn(
            "id_set = SUCCEEDED(props->SetValue(",
            comp)
        self.assertIn(
            "if (!big && !little) applied = false;",
            comp)
        self.assertIn(
            "Parity item 285",
            read("tests/"
                 "lsm_app_install_status_tests.cpp"))
        self.assertIn(
            "285. \u2705", self.parity)
        self.assertIn(
            "parity item 285", self.docs)

    def test_bridge_destroy_and_clear_named(self):
        # Parity item 286: the
        # Windows guest bridge
        # discarded destroy_window's
        # result on WindowDestroyed
        # with no tracking of its
        # own, so a failed
        # PostMessage left a ghost
        # host window never
        # retried; clear_windows
        # likewise discarded every
        # destroy result behind a
        # clear that claimed
        # success.
        header = read(
            "src/lsm-runtime/include/lsm/"
            "app_install_status.hpp")
        self.assertIn("Parity item 286", header)
        self.assertIn(
            "bridge_window_destroy_warning(",
            header)
        bridge = read(
            "src/lsm-runtime/src/"
            "guest_bridge.cpp")
        self.assertIn(
            "Parity item 286", bridge)
        self.assertIn("pending_destroy", bridge)
        self.assertIn(
            "bridge_window_destroy_warning(",
            bridge)
        self.assertIn(
            "window-stream.log",
            read("src/lsm-runtime/src/lsmd.cpp"))
        comp = read(
            "src/lsm-compositor/src/"
            "compositor.cpp")
        self.assertIn(
            "Parity item 286", comp)
        self.assertIn(
            "bool RootlessCompositor::"
            "clear_windows()", comp)
        self.assertIn(
            "bool clear_windows();",
            read("src/lsm-compositor/include/lsm/"
                 "compositor.hpp"))
        self.assertIn(
            "Parity item 286",
            read("tests/"
                 "lsm_app_install_status_tests.cpp"))
        self.assertIn(
            "286. \u2705", self.parity)
        self.assertIn(
            "parity item 286", self.docs)

    def test_bridge_create_clipboard_close_named(self):
        # Parity item 287: the guest bridge
        # discarded create_or_update_window's
        # and the clipboard bridge's results,
        # and close-test discarded the
        # destroy result behind the success
        # bytes.
        header = read(
            "src/lsm-runtime/include/lsm/"
            "app_install_status.hpp")
        self.assertIn("Parity item 287", header)
        for fn in ("bridge_window_create_warning(",
                   "bridge_clipboard_warning("):
            self.assertIn(fn, header)
        for bridge in ("guest_bridge.cpp",
                       "guest_bridge_linux.cpp"):
            text = read(
                "src/lsm-runtime/src/" + bridge)
            self.assertIn("Parity item 287", text)
            self.assertIn(
                "bridge_window_create_warning(",
                text)
            self.assertIn(
                "bridge_clipboard_warning(", text)
            self.assertIn("create_warned", text)
        answers = read(
            "src/lsm-runtime/include/lsm/"
            "compositor_test_answers.hpp")
        self.assertIn("Parity item 287", answers)
        self.assertIn(
            "compositor_close_test_succeeded(",
            answers)
        lsmd = read("src/lsm-runtime/src/lsmd.cpp")
        self.assertIn(
            "compositor_close_test_succeeded(",
            lsmd)
        self.assertIn(
            "bridge_clipboard_warning(", lsmd)
        services = read(
            "src/lsm-services/src/services.cpp")
        self.assertIn("Parity item 287", services)
        self.assertIn(
            "if (!SetClipboardData(", services)
        self.assertIn(
            "Parity item 287",
            read("tests/"
                 "lsm_app_install_status_tests.cpp"))
        self.assertIn(
            "Parity item 287",
            read("tests/lsm_compositor_test_"
                 "answers_tests.cpp"))
        self.assertIn(
            "287. \u2705", self.parity)
        self.assertIn(
            "parity item 287", self.docs)

    def test_compositor_control_posts_named(self):
        # Parity item 288: the compositor's
        # show/hide and rescale posts to its
        # pump thread were discarded after
        # exchanging the new value in, so a
        # failed post read as already applied
        # and was never retried; the stop()
        # quit posts were discarded in front
        # of an unconditional join().
        header = read(
            "src/lsm-runtime/include/lsm/"
            "app_install_status.hpp")
        self.assertIn("Parity item 288", header)
        for fn in ("windows_visibility_warning(",
                   "ui_scale_apply_warning("):
            self.assertIn(fn, header)
        comp_h = read(
            "src/lsm-compositor/include/lsm/"
            "compositor.hpp")
        self.assertIn(
            "bool set_windows_visible(", comp_h)
        self.assertIn(
            "bool set_ui_scale(", comp_h)
        comp = read(
            "src/lsm-compositor/src/"
            "compositor.cpp")
        self.assertIn("Parity item 288", comp)
        for token in ("visible_post_pending",
                      "rescale_post_pending",
                      "PostThreadMessageW"):
            self.assertIn(token, comp)
        linux = read(
            "src/lsm-compositor/src/"
            "compositor_linux.cpp")
        self.assertIn("Parity item 288", linux)
        self.assertIn(
            "bool RootlessCompositor::"
            "set_windows_visible(", linux)
        self.assertIn(
            "bool RootlessCompositor::"
            "set_ui_scale(", linux)
        services = read(
            "src/lsm-services/src/services.cpp")
        self.assertIn("Parity item 288", services)
        self.assertIn(
            "PostThreadMessageW", services)
        lsmd = read("src/lsm-runtime/src/lsmd.cpp")
        self.assertIn(
            "windows_visibility_warning(", lsmd)
        self.assertIn(
            "ui_scale_apply_warning(", lsmd)
        self.assertIn(
            "Parity item 288",
            read("tests/"
                 "lsm_app_install_status_tests.cpp"))
        self.assertIn(
            "288. \u2705", self.parity)
        self.assertIn(
            "parity item 288", self.docs)

    def test_compositor_pump_create_named(self):
        # Parity item 289: the Windows pump's
        # CreateWindowExW failure was discarded
        # after the queued create already read
        # as synced, so the window stayed
        # missing silently while creation was
        # retried.
        comp_h = read(
            "src/lsm-compositor/include/lsm/"
            "compositor.hpp")
        self.assertIn("Parity item 289", comp_h)
        self.assertIn(
            "compositor_window_create_warning(",
            comp_h)
        self.assertIn(
            "set_create_failure_log_path(",
            comp_h)
        comp = read(
            "src/lsm-compositor/src/"
            "compositor.cpp")
        self.assertIn("Parity item 289", comp)
        for token in ("create_warned",
                      "create_failure_log_path",
                      "compositor_window_create_"
                      "warning(false, warned)"):
            self.assertIn(token, comp)
        self.assertNotIn("if (!hwnd) return;", comp)
        linux = read(
            "src/lsm-compositor/src/"
            "compositor_linux.cpp")
        self.assertIn("Parity item 289", linux)
        self.assertIn(
            "set_create_failure_log_path", linux)
        lsmd = read("src/lsm-runtime/src/lsmd.cpp")
        self.assertIn(
            "set_create_failure_log_path(", lsmd)
        self.assertIn(
            "Parity item 289",
            read("tests/"
                 "lsm_app_install_status_tests.cpp"))
        self.assertIn(
            "289. \u2705", self.parity)
        self.assertIn(
            "parity item 289", self.docs)

    def test_clipboard_input_swapchain_send_named(self):
        # Parity item 290: the Linux host-to-guest
        # clipboard send, both-OS bridge key/button
        # sends and the Windows ensure_swapchain
        # wiring discarded their results, so a copy,
        # a key/button or a whole window's display
        # could vanish silently while connected /
        # created.
        hdr = read(
            "src/lsm-runtime/include/lsm/"
            "app_install_status.hpp")
        self.assertIn("Parity item 290", hdr)
        self.assertIn(
            "host_clipboard_send_warning(", hdr)
        self.assertIn(
            "bridge_input_send_warning(", hdr)
        comp_h = read(
            "src/lsm-compositor/include/lsm/"
            "compositor.hpp")
        self.assertIn("Parity item 290", comp_h)
        self.assertIn(
            "compositor_swapchain_warning(", comp_h)
        comp = read(
            "src/lsm-compositor/src/"
            "compositor.cpp")
        self.assertIn("Parity item 290", comp)
        for token in ("swapchain_warned",
                      "swapchain_failed(entry)"):
            self.assertIn(token, comp)
        linux = read(
            "src/lsm-runtime/src/lsmd_linux.cpp")
        self.assertIn("Parity item 290", linux)
        self.assertIn(
            "host_clipboard_send_warning(", linux)
        self.assertIn(
            "bridge_input_send_warning(", linux)
        lsmd = read("src/lsm-runtime/src/lsmd.cpp")
        self.assertIn("Parity item 290", lsmd)
        self.assertIn(
            "bridge_input_send_warning(", lsmd)
        self.assertIn(
            "Parity item 290",
            read("tests/"
                 "lsm_app_install_status_tests.cpp"))
        self.assertIn(
            "290. \u2705", self.parity)
        self.assertIn(
            "parity item 290", self.docs)

    def test_present_action_text_send_named(self):
        # Parity item 291: the Windows present
        # stage (GetBuffer/Present), discrete
        # window-action sends and Linux
        # committed-text sends discarded their
        # results, so a blank/stale window, an
        # un-closed window or lost typed text
        # vanished silently while connected.
        hdr = read(
            "src/lsm-runtime/include/lsm/"
            "app_install_status.hpp")
        self.assertIn("Parity item 291", hdr)
        self.assertIn(
            "bridge_window_action_send_warning(",
            hdr)
        self.assertIn(
            "bridge_input_text_send_warning(", hdr)
        comp_h = read(
            "src/lsm-compositor/include/lsm/"
            "compositor.hpp")
        self.assertIn("Parity item 291", comp_h)
        self.assertIn(
            "compositor_present_warning(", comp_h)
        comp = read(
            "src/lsm-compositor/src/"
            "compositor.cpp")
        self.assertIn("Parity item 291", comp)
        for token in ("present_warned",
                      "present_failed()"):
            self.assertIn(token, comp)
        linux = read(
            "src/lsm-runtime/src/lsmd_linux.cpp")
        self.assertIn("Parity item 291", linux)
        self.assertIn(
            "bridge_window_action_send_warning(",
            linux)
        self.assertIn(
            "bridge_input_text_send_warning(",
            linux)
        self.assertIn(
            "could not send text to guest", linux)
        lsmd = read("src/lsm-runtime/src/lsmd.cpp")
        self.assertIn("Parity item 291", lsmd)
        self.assertIn(
            "bridge_window_action_send_warning(",
            lsmd)
        self.assertIn(
            "Parity item 291",
            read("tests/"
                 "lsm_app_install_status_tests.cpp"))
        self.assertIn(
            "291. \u2705", self.parity)
        self.assertIn(
            "parity item 291", self.docs)

    def test_guest_state_sync_send_named(self):
        # Parity item 292: the guest state-sync
        # sends (rootless visibility on both
        # OSes, guest performance and capture
        # density on Linux) discarded their
        # send_frame results, so a connected
        # failure left the guest in the old
        # capture/effects/scale state silently;
        # the density dedup was also recorded
        # before its send.
        hdr = read(
            "src/lsm-runtime/include/lsm/"
            "app_install_status.hpp")
        self.assertIn("Parity item 292", hdr)
        for token in (
                "rootless_visible_send_warning(",
                "guest_performance_send_warning(",
                "capture_density_send_warning(",
                "capture_density_recorded("):
            self.assertIn(token, hdr)
        linux = read(
            "src/lsm-runtime/src/lsmd_linux.cpp")
        self.assertIn("Parity item 292", linux)
        for token in (
                "rootless_visible_send_warning(",
                "guest_performance_send_warning(",
                "capture_density_send_warning(",
                "capture_density_recorded(",
                "rootless_visible_send_warned",
                "guest_performance_send_warned",
                "capture_density_send_warned"):
            self.assertIn(token, linux)
        lsmd = read("src/lsm-runtime/src/lsmd.cpp")
        self.assertIn("Parity item 292", lsmd)
        self.assertIn(
            "rootless_visible_send_warning(", lsmd)
        self.assertIn(
            "rootless_visible_send_warned", lsmd)
        self.assertIn(
            "Parity item 292",
            read("tests/"
                 "lsm_app_install_status_tests.cpp"))
        self.assertIn(
            "292. \u2705", self.parity)
        self.assertIn(
            "parity item 292", self.docs)

    def test_streamer_silent_edges_named(self):
        # Parity item 293: oversized clipboard
        # copies (both directions), a drop onto
        # a vanished guest window and an
        # unmatched resize-drag start discarded
        # their failure silently, and input-test
        # text answered 200 for oversized text
        # that never reached the guest.
        hdr = read(
            "src/lsm-runtime/include/lsm/"
            "app_install_status.hpp")
        self.assertIn("Parity item 293", hdr)
        for token in (
                "clipboard_text_too_large(",
                "clipboard_too_large_warning(",
                "resize_drag_start_warning("):
            self.assertIn(token, hdr)
        streamer = read(
            "src/lsm-runtime/src/"
            "window_streamer.cpp")
        self.assertIn("Parity item 293", streamer)
        for token in (
                "clipboard_text_too_large(",
                "clipboard_too_large_warning(",
                "resize_drag_start_warning(",
                'out("X")',
                'line == "X"'):
            self.assertIn(token, streamer)
        lsmd = read("src/lsm-runtime/src/lsmd.cpp")
        self.assertIn("Parity item 293", lsmd)
        self.assertIn(
            "clipboard_text_too_large(", lsmd)
        self.assertIn(
            "Parity item 293",
            read("tests/"
                 "lsm_app_install_status_tests.cpp"))
        self.assertIn(
            "293. \u2705", self.parity)
        self.assertIn(
            "parity item 293", self.docs)

    def test_daemon_auxiliary_startup_named(self):
        # Parity item 294: the daemon's auxiliary
        # services failed at startup silently --
        # the Windows clipboard monitor reported
        # started unconditionally, both daemons
        # discarded the monitor/audio start
        # results, and the tray icon and shutdown
        # watcher discarded their window/icon
        # creation.
        hdr = read(
            "src/lsm-runtime/include/lsm/"
            "app_install_status.hpp")
        self.assertIn("Parity item 294", hdr)
        for token in (
                "clipboard_monitor_start_warning(",
                "audio_bridge_start_warning(",
                "tray_icon_warning(",
                "session_watcher_warning("):
            self.assertIn(token, hdr)
        services = read(
            "src/lsm-services/src/services.cpp")
        self.assertIn("Parity item 294", services)
        for token in (
                "ERROR_CLASS_ALREADY_EXISTS",
                "AddClipboardFormatListener",
                "ready.store(-1)"):
            self.assertIn(token, services)
        tray = read(
            "src/lsm-runtime/include/lsm/"
            "tray_icon.hpp")
        self.assertIn("Parity item 294", tray)
        self.assertIn("on_failure", tray)
        self.assertIn(
            "Shell_NotifyIconW(NIM_ADD", tray)
        lsmd = read("src/lsm-runtime/src/lsmd.cpp")
        self.assertIn("Parity item 294", lsmd)
        for token in (
                "clipboard_monitor_start_warning(",
                "audio_bridge_start_warning(",
                "tray_icon_warning(",
                "session_watcher_warning("):
            self.assertIn(token, lsmd)
        lsmd_linux = read(
            "src/lsm-runtime/src/lsmd_linux.cpp")
        self.assertIn("Parity item 294", lsmd_linux)
        for token in (
                "clipboard_monitor_start_warning(",
                "audio_bridge_start_warning("):
            self.assertIn(token, lsmd_linux)
        self.assertIn(
            "Parity item 294",
            read("tests/"
                 "lsm_app_install_status_tests.cpp"))
        self.assertIn(
            "294. \u2705", self.parity)
        self.assertIn(
            "parity item 294", self.docs)

    def test_covered_focus_and_audio_init_leftovers(self):
        # Parity item 295: a covered-window raise
        # named every failure as a held-back click
        # (scroll/focus reach it too), a covered
        # bundle-less window consumed input
        # silently forever and never got the
        # title-bar focus click, the window list
        # kept the first owner/bundle it saw, and
        # the audio bridge kept failed-start
        # leftovers (Windows clients/COM/device
        # name, a discarded GetBufferSize; Linux a
        # player that could not exec or had died).
        hdr = read(
            "src/lsm-runtime/include/lsm/"
            "app_install_status.hpp")
        self.assertIn("Parity item 295", hdr)
        for token in (
                "CoveredWindowInput",
                "covered_window_unraisable_warning("):
            self.assertIn(token, hdr)
        streamer = read(
            "src/lsm-runtime/src/window_streamer.cpp")
        self.assertIn("Parity item 295", streamer)
        for token in (
                "covered_window_unraisable_warning(",
                "CoveredWindowInput::Scroll",
                "CoveredWindowInput::Focus",
                "if (!s.bundle.empty()) g.bundle = s.bundle;"):
            self.assertIn(token, streamer)
        services = read(
            "src/lsm-services/src/services.cpp")
        self.assertIn("Parity item 295", services)
        for token in (
                "GetBufferSize(&impl_->buffer_frames)",
                "impl_->device_name.clear();",
                "ReleaseBuffer(to_write, 0)"):
            self.assertIn(token, services)
        services_linux = read(
            "src/lsm-services/src/services_linux.cpp")
        self.assertIn("Parity item 295", services_linux)
        for token in (
                "FD_CLOEXEC",
                "impl_->device.clear();"):
            self.assertIn(token, services_linux)
        self.assertIn(
            "Parity item 295",
            read("tests/"
                 "lsm_app_install_status_tests.cpp"))
        self.assertIn(
            "295. \u2705", self.parity)
        self.assertIn(
            "parity item 295", self.docs)

    def test_audio_retry_and_vanished_window_key(self):
        # Parity item 296: the audio bridge was
        # initialized once at daemon start, so a
        # device plugged in later or a dead PCM
        # player stayed silent until the daemon
        # restarted (Windows also kept its claim
        # after a device error); and on_key never
        # checked the guest window still exists, so
        # a press on a vanished window typed into
        # the guest's frontmost app.
        services_hpp = read(
            "src/lsm-services/include/lsm/"
            "services.hpp")
        self.assertIn("Parity item 296", services_hpp)
        self.assertIn(
            "audio_bridge_retry_due(", services_hpp)
        for path in (
                "src/lsm-services/src/services.cpp",
                "src/lsm-services/src/"
                "services_linux.cpp"):
            src = read(path)
            self.assertIn("Parity item 296", src)
            self.assertIn(
                "audio_bridge_retry_due(", src)
            self.assertIn("initialize_locked(", src)
        hdr = read(
            "src/lsm-runtime/include/lsm/"
            "app_install_status.hpp")
        self.assertIn("Parity item 296", hdr)
        self.assertIn(
            "vanished_window_key_warning(", hdr)
        streamer = read(
            "src/lsm-runtime/src/window_streamer.cpp")
        self.assertIn("Parity item 296", streamer)
        self.assertIn(
            "vanished_window_key_warning(", streamer)
        self.assertIn(
            "Parity item 296",
            read("tests/"
                 "lsm_app_install_status_tests.cpp"))
        self.assertIn(
            "296. \u2705", self.parity)
        self.assertIn(
            "parity item 296", self.docs)

    def test_vanished_window_click_scroll(self):
        # Parity item 297: on_mouse_button and
        # on_scroll returned false on a failed
        # guest-window lookup, so a click/scroll
        # on a vanished streamer window fell
        # through to the guest-agent bridge and
        # was posted at window-local coordinates
        # as absolute guest coordinates.
        hdr = read(
            "src/lsm-runtime/include/lsm/"
            "app_install_status.hpp")
        self.assertIn("Parity item 297", hdr)
        self.assertIn(
            "vanished_window_pointer_warning(", hdr)
        streamer = read(
            "src/lsm-runtime/src/window_streamer.cpp")
        self.assertIn("Parity item 297", streamer)
        self.assertIn(
            "vanished_window_pointer_warning(",
            streamer)
        self.assertIn(
            "last_vanished_pointer_warn_ms_",
            read("src/lsm-runtime/include/lsm/"
                 "window_streamer.hpp"))
        self.assertIn(
            "Parity item 297",
            read("tests/"
                 "lsm_app_install_status_tests.cpp"))
        self.assertIn(
            "297. \u2705", self.parity)
        self.assertIn(
            "parity item 297", self.docs)

    def test_clipboard_monitor_restart(self):
        # Parity item 298: a GetMessage error exit
        # killed the Windows clipboard monitor
        # silently for the daemon's life and left a
        # joinable thread stop() skipped, so the
        # destructor terminated and a later start
        # overwrote a joinable thread.
        svc_hdr = read(
            "src/lsm-services/include/lsm/"
            "services.hpp")
        self.assertIn("Parity item 298", svc_hdr)
        self.assertIn(
            "clipboard_monitor_should_restart(",
            svc_hdr)
        self.assertIn(
            "set_on_monitor_failure", svc_hdr)
        svc = read("src/lsm-services/src/services.cpp")
        self.assertIn("Parity item 298", svc)
        self.assertIn(
            "clipboard_monitor_should_restart(",
            svc)
        self.assertIn("on_failure", svc)
        linux = read(
            "src/lsm-services/src/services_linux.cpp")
        self.assertIn("Parity item 298", linux)
        self.assertIn(
            "set_on_monitor_failure", linux)
        hdr = read(
            "src/lsm-runtime/include/lsm/"
            "app_install_status.hpp")
        self.assertIn("Parity item 298", hdr)
        self.assertIn(
            "clipboard_monitor_died_warning(", hdr)
        daemon = read("src/lsm-runtime/src/lsmd.cpp")
        self.assertIn("Parity item 298", daemon)
        self.assertIn(
            "clipboard_monitor_died_warning(",
            daemon)
        self.assertIn(
            "Parity item 298",
            read("tests/"
                 "lsm_app_install_status_tests.cpp"))
        self.assertIn(
            "298. \u2705", self.parity)
        self.assertIn(
            "parity item 298", self.docs)

    def test_bridge_pointer_coordinates(self):
        # Parity item 299: Windows bridge
        # (non-streamer) click/scroll/move arrived
        # window-local but the guest agent posts
        # bridge input at absolute guest
        # coordinates, landing near the top-left
        # of the guest screen; input-test also
        # double-counted the origin for streamer
        # windows.
        hdr = read(
            "src/lsm-runtime/include/lsm/"
            "app_install_status.hpp")
        self.assertIn("Parity item 299", hdr)
        self.assertIn(
            "bridge_pointer_guest_point(", hdr)
        comp_hdr = read(
            "src/lsm-compositor/include/lsm/"
            "compositor.hpp")
        self.assertIn("window_guest_origin", comp_hdr)
        for path in (
                "src/lsm-compositor/src/compositor.cpp",
                "src/lsm-compositor/src/"
                "compositor_linux.cpp"):
            self.assertIn(
                "window_guest_origin", read(path))
        daemon = read("src/lsm-runtime/src/lsmd.cpp")
        self.assertIn("Parity item 299", daemon)
        self.assertIn(
            "bridge_pointer_guest_point(", daemon)
        self.assertIn(
            "Parity item 299",
            read("src/lsm-compositor/src/"
                 "compositor.cpp"))
        self.assertIn(
            "Parity item 299",
            read("tests/"
                 "lsm_app_install_status_tests.cpp"))
        self.assertIn(
            "299. \u2705", self.parity)
        self.assertIn(
            "parity item 299", self.docs)

    def test_bridge_held_input_released_on_focus_lost(self):
        # Parity item 300: bridge-held keys/buttons
        # stuck in the guest when host focus/capture
        # was lost; only the streamer QMP path
        # released held input, and the Windows
        # compositor never reported a stolen
        # capture.
        hdr = read(
            "src/lsm-runtime/include/lsm/"
            "app_install_status.hpp")
        self.assertIn("Parity item 300", hdr)
        self.assertIn("HeldBridgeInput", hdr)
        self.assertIn("take_releases", hdr)
        for path in (
                "src/lsm-runtime/src/lsmd.cpp",
                "src/lsm-runtime/src/lsmd_linux.cpp"):
            daemon = read(path)
            self.assertIn("Parity item 300", daemon)
            self.assertIn("held_bridge_input", daemon)
            self.assertIn("take_releases", daemon)
        comp = read(
            "src/lsm-compositor/src/compositor.cpp")
        self.assertIn("Parity item 300", comp)
        self.assertIn("WM_CAPTURECHANGED", comp)
        self.assertIn("WM_CANCELMODE", comp)
        self.assertIn(
            "suppress_capture_changed", comp)
        self.assertIn(
            "Parity item 300",
            read("tests/"
                 "lsm_app_install_status_tests.cpp"))
        self.assertIn(
            "300. \u2705", self.parity)
        self.assertIn(
            "parity item 300", self.docs)

    def test_bridge_window_geometry_args(self):
        # Parity item 301: WM_MOVE/WM_SIZE
        # report the client area, so a framed
        # bridge window echoed its frame
        # offset/shortfall to the guest on
        # every sync and crept/shrank each
        # round; args are the window rectangle
        # and a matching geometry is not sent.
        hdr = read(
            "src/lsm-compositor/include/lsm/"
            "compositor.hpp")
        self.assertIn("Parity item 301", hdr)
        self.assertIn(
            "window_geometry_points", hdr)
        self.assertIn(
            "window_geometry_action_due", hdr)
        comp = read(
            "src/lsm-compositor/src/"
            "compositor.cpp")
        self.assertIn("Parity item 301", comp)
        self.assertIn("GetWindowRect", comp)
        self.assertIn("window_size_action_due", comp)  # item 304
        self.assertNotIn(
            "LOWORD(lParam) / k", comp)
        self.assertIn(
            "Parity item 301",
            read("tests/"
                 "lsm_app_install_status_tests.cpp"))
        self.assertIn(
            "301. \u2705", self.parity)
        self.assertIn(
            "parity item 301", self.docs)

    def test_horizontal_scroll_reaches_guest(self):
        # Parity item 302: Windows handled only
        # WM_MOUSEWHEEL and the streamer dropped
        # delta_x, so horizontal scrolling never
        # reached the guest; X11 buttons 6/7 fell
        # through as button presses and a wheel
        # release as a button release.
        hdr = read(
            "src/lsm-compositor/include/lsm/"
            "compositor.hpp")
        self.assertIn("Parity item 302", hdr)
        self.assertIn(
            "horizontal_wheel_delta_x", hdr)
        comp = read(
            "src/lsm-compositor/src/"
            "compositor.cpp")
        self.assertIn("Parity item 302", comp)
        self.assertIn("WM_MOUSEHWHEEL", comp)
        linux = read(
            "src/lsm-compositor/src/"
            "compositor_linux.cpp")
        self.assertIn("Parity item 302", linux)
        self.assertIn("se.delta_x=b==6?1.0f:-1.0f", linux)
        streamer = read(
            "src/lsm-runtime/src/"
            "window_streamer.cpp")
        self.assertIn("Parity item 302", streamer)
        self.assertIn('"wheel-left"', streamer)
        self.assertIn('"wheel-right"', streamer)
        self.assertIn(
            "wheel_remainder_x_",
            read("src/lsm-runtime/include/lsm/"
                 "window_streamer.hpp"))
        batches = read(
            "src/lsm-runtime/include/lsm/"
            "input_batches.hpp")
        self.assertIn("Parity item 302", batches)
        self.assertIn("wheel_direction", batches)
        self.assertIn(
            "Parity item 302",
            read("tests/"
                 "lsm_app_install_status_tests.cpp"))
        self.assertIn(
            "Parity item 302",
            read("tests/lsm_app_sync_tests.cpp"))
        self.assertIn(
            "302. \u2705", self.parity)
        self.assertIn(
            "parity item 302", self.docs)

    def test_framed_bridge_window_client_size(self):
        # Parity item 303: a framed bridge
        # window was placed by its window
        # rectangle at bounds x scale, so its
        # client area was smaller by the
        # Windows frame and the frame's right
        # and bottom strips were clipped; the
        # window now expands by the measured
        # insets and geometry reads back from
        # the client rectangle.
        hdr = read(
            "src/lsm-compositor/include/lsm/"
            "compositor.hpp")
        self.assertIn("Parity item 303", hdr)
        self.assertIn(
            "window_rect_for_client", hdr)
        self.assertIn(
            "client_rect_for_window", hdr)
        self.assertIn(
            "frame_insets_from_rects", hdr)
        comp = read(
            "src/lsm-compositor/src/"
            "compositor.cpp")
        self.assertIn("Parity item 303", comp)
        self.assertIn("AdjustWindowRectEx", comp)
        self.assertIn("refresh_frame_insets", comp)
        self.assertIn("ClientToScreen", comp)
        self.assertIn(
            "Parity item 303",
            read("tests/"
                 "lsm_app_install_status_tests.cpp"))
        self.assertIn(
            "303. \u2705", self.parity)
        self.assertIn(
            "parity item 303", self.docs)

    def test_caption_hit_test_frame_density(self):
        # Parity item 304: hit_caption gets
        # guest points but sampled the
        # retained frame (bounds x density
        # pixels) as if they were frame
        # pixels, and the detected
        # yellow/green centres were stored
        # in frame pixels, so at density
        # other than 1 the sampling read
        # the wrong place and the traffic
        # lights never hit. A maximized
        # host window also sent its
        # work-area size/origin to the
        # guest as Resize/Move.
        hdr = read(
            "src/lsm-compositor/include/lsm/"
            "compositor.hpp")
        self.assertIn("Parity item 304", hdr)
        self.assertIn("caption_frame_point", hdr)
        self.assertIn("caption_guest_point", hdr)
        self.assertIn("caption_scan_extent", hdr)
        self.assertIn("window_size_action_due", hdr)
        streamer = read(
            "src/lsm-runtime/src/"
            "window_streamer.cpp")
        self.assertIn("Parity item 304", streamer)
        self.assertIn(
            "compositor::caption_frame_point",
            streamer)
        self.assertIn(
            "compositor::caption_guest_point",
            streamer)
        self.assertIn(
            "compositor::caption_scan_extent",
            streamer)
        comp = read(
            "src/lsm-compositor/src/"
            "compositor.cpp")
        self.assertIn("Parity item 304", comp)
        self.assertIn("window_size_action_due", comp)
        self.assertIn("IsZoomed", comp)
        self.assertIn(
            "Parity item 304",
            read("tests/"
                 "lsm_app_install_status_tests.cpp"))
        self.assertIn(
            "304. \u2705", self.parity)
        self.assertIn(
            "parity item 304", self.docs)

    def test_caption_crop_offset_and_resize_band(self):
        # Parity item 305: the retained
        # frame is the crop clipped to the
        # guest screen, so item 304's
        # frame/bounds scaling compressed
        # the caption sampling and inflated
        # the detected traffic-light
        # centres for a window hanging off
        # the right/bottom edge (and never
        # accounted for a left/top clip);
        # the WM_NCHITTEST resize band also
        # excluded the title bar with a
        # bare 52 host pixels instead of
        # 52 guest points x UI scale.
        hdr = read(
            "src/lsm-compositor/include/lsm/"
            "compositor.hpp")
        self.assertIn("Parity item 305", hdr)
        self.assertIn("CaptionCrop", hdr)
        self.assertIn(
            "caption_frame_point_cropped", hdr)
        self.assertIn(
            "caption_guest_point_cropped", hdr)
        self.assertIn(
            "caption_sample_step_density", hdr)
        self.assertIn(
            "resize_band_below_caption", hdr)
        self.assertIn("resize_band_host_px", hdr)
        streamer = read(
            "src/lsm-runtime/src/"
            "window_streamer.cpp")
        self.assertIn("Parity item 305", streamer)
        self.assertIn(
            "compositor::caption_crop_offset",
            streamer)
        self.assertIn(
            "compositor::"
            "caption_frame_point_cropped",
            streamer)
        self.assertIn(
            "compositor::"
            "caption_guest_point_cropped",
            streamer)
        self.assertIn(
            "crop_offset_x", streamer)
        comp = read(
            "src/lsm-compositor/src/"
            "compositor.cpp")
        self.assertIn("Parity item 305", comp)
        self.assertIn(
            "resize_band_below_caption", comp)
        self.assertIn("resize_band_host_px", comp)
        self.assertNotIn("pt.y > 52", comp)
        self.assertIn(
            "Parity item 305",
            read("tests/"
                 "lsm_app_install_status_tests.cpp"))
        self.assertIn(
            "305. \u2705", self.parity)
        self.assertIn(
            "parity item 305", self.docs)

    def test_drawn_frame_input_points(self):
        # Parity item 306: pointer points
        # are drawn-frame points (0 at the
        # crop's left/top edge), but the
        # streamer added the guest window
        # origin verbatim, so input on a
        # left/top-clipped window landed
        # the clipped amount too far
        # left/up; fullscreen map_point
        # also mapped onto the full bounds
        # instead of the drawn crop.
        hdr = read(
            "src/lsm-compositor/include/lsm/"
            "compositor.hpp")
        self.assertIn("Parity item 306", hdr)
        self.assertIn(
            "drawn_frame_guest_point", hdr)
        self.assertIn(
            "drawn_frame_window_point", hdr)
        self.assertIn(
            "drawn_source_extent", hdr)
        streamer = read(
            "src/lsm-runtime/src/"
            "window_streamer.cpp")
        self.assertIn("Parity item 306", streamer)
        self.assertIn(
            "compositor::"
            "drawn_frame_guest_point",
            streamer)
        self.assertIn(
            "compositor::"
            "drawn_frame_window_point",
            streamer)
        self.assertNotIn("g.x + ev.x", streamer)
        comp = read(
            "src/lsm-compositor/src/"
            "compositor.cpp")
        self.assertIn("Parity item 306", comp)
        self.assertIn("drawn_source_extent", comp)
        self.assertIn(
            "Parity item 306",
            read("tests/"
                 "lsm_app_install_status_tests.cpp"))
        self.assertIn(
            "306. \u2705", self.parity)
        self.assertIn(
            "parity item 306", self.docs)

    def test_guest_scripts_resolve_from_dev_build(self):
        # Parity item 232: lsmd.exe
        # running from
        # build\\windows\\bin\\Release
        # inside a checkout, data
        # root elsewhere with no
        # share tree, reached none
        # of the checkout guest
        # scripts and fresh install
        # died at Stage 4/10 with
        # "The installer preparation
        # script is missing"
        # (DESKTOP-AQUBLRL,
        # 2026-12-28).
        header = read(
            "src/lsm-runtime/include/lsm/"
            "guest_script_lookup.hpp")
        self.assertIn("parity item 232", header)
        # Share tree beside the exe
        # itself, then a bounded,
        # deduped ancestor walk for
        # share/src trees after the
        # explicit candidates.
        self.assertIn(
            's.exe_dir / "share" / "lsm"',
            header)
        self.assertIn(
            "s.exe_dir.parent_path()",
            header)
        self.assertIn(
            "anc != anc.root_path()",
            header)
        self.assertIn("lexically_normal", header)
        tests = read(
            "tests/"
            "lsm_guest_script_lookup_"
            "tests.cpp")
        self.assertIn("parity item 232", tests)
        self.assertIn(
            '"build" / "windows" / "bin" / "Release"',
            tests)
        self.assertIn(
            "232. \u2705 Guest provisioning",
            self.parity)
        self.assertIn(
            "parity item 232", self.docs)

    def test_fresh_install_audit_ab(self):
        # Parity item 235: fresh-install audit A+B provisioner /
        # payload defects. Pin the load-bearing pieces of each
        # fix so a refactor cannot silently drop one.
        prov = read("src/lsm-runtime/src/provisioner.cpp")
        # A1: settled wait + 600 s boot deadline, no lit>2% exit.
        self.assertNotIn("lit > 0.02", prov)
        self.assertIn("boot_deadline", prov)
        self.assertIn("RecoverySettled", prov)
        self.assertIn("open_recovery_terminal(boot_deadline)", prov)
        # A3: Linux-recommended guest resources.
        self.assertIn("compute_recommended_guest_resources", prov)
        # A4/A14: 30 min sign-in + restart extension, 900 s offline.
        self.assertIn("deadline_s = 30 * 60", prov)
        self.assertIn("extend_deadline", prov)
        self.assertIn("wait_verdict(this, dump, 900", prov)
        # A5: agent survival before Ready, required-asset preflight.
        self.assertIn("guest agent verified running", prov)
        self.assertIn("missing_required_fresh_install_assets", prov)
        # A6: startosinstall confirmation, two-frame red.
        self.assertIn("startosinstall launch confirmed", prov)
        self.assertIn("red_frames >= 2", prov)
        self.assertIn("did not clear; not typing", prov)
        # A9/A10: existing-VM verification, resumable capacity.
        self.assertIn("existing macOS runtime is incomplete", prov)
        self.assertIn("partial_bytes", prov)
        self.assertIn("kCompleteInstallerMin", prov)
        # A11: reims timeout + child-only env block.
        self.assertIn("timed out after", prov)
        self.assertIn("env_block", prov)
        self.assertNotIn('SetEnvironmentVariableA("XDG_DATA_HOME"', prov)
        # A12: QMP client rebuilt per Terminal attempt; stale
        # in-folder socket probed before suppressing the scan.
        self.assertIn("in_folder_usable",
                      read("src/lsm-core/src/qmp_unix.cpp"))
        # A8: Vulkan extensions gate preflight.
        host = read("src/lsm-core/include/lsm/host_probe.hpp")
        self.assertIn("gpu_vulkan_extensions_ready", host)
        self.assertIn("VK_KHR_external_memory_win32", host)
        # B-D2/D3/D5: shared ancestor-walk lookups.
        lookup = read("src/lsm-runtime/include/lsm/"
                      "guest_script_lookup.hpp")
        for name in ("guest_asset_candidates", "agent_iso_ps1_candidates",
                     "guest_agent_payload_dir_candidates"):
            self.assertIn(name, lookup)
        self.assertIn("find_agent_iso_ps1", self.cli)
        self.assertIn("find_agent_iso_ps1", self.daemon)
        self.assertIn("find_guest_agent_script",
                      read("src/lsm-runtime/src/"
                           "guest_session_policy_linux.cpp"))
        # B-D4: goldengate ancestor + packaging/linux candidates.
        gg = read("src/lsm-runtime/include/lsm/goldengate_install.hpp")
        self.assertIn("packaging\\\\linux", gg)
        # B-D6: setup supplies python/tesseract; GG script searches
        # MSYS2 candidates explicitly.
        self.assertIn("Python.Python.3.12", self.setup)
        self.assertIn("UB-Mannheim.TesseractOCR", self.setup)
        ggps1 = read("scripts/goldengate-install.ps1")
        self.assertIn("C:\\msys64\\mingw64\\bin\\python.exe", ggps1)
        self.assertIn("C:\\msys64\\mingw64\\bin\\tesseract.exe", ggps1)
        # B-D7/D9: hao staging + VERSION in the installer payload.
        self.assertIn("hao-embed-toolchain.tar.gz", self.build)
        self.assertIn("WSM_HAO_TOOLCHAIN_TARBALL", self.build)
        self.assertIn('share\\lsm\\VERSION', self.build)
        # B-D8: one exe candidate list for shortcut + doctor.
        self.assertIn("function Find-InstallExe", self.setup)
        self.assertIn('Find-InstallExe "lsm.exe"', self.setup)
        # B-D10: legacy payload carries the asset set.
        self.assertIn("copy_fresh_install_assets(root_, dir, err)", prov)
        # Docs record the item.
        self.assertIn("235. \u2705 Fresh-install audit", self.parity)
        self.assertIn("parity item 235", self.docs)


    def test_linux_bench_counts_only_presented(self):
        # Parity item 234: item 227
        # made the Windows benchmark
        # count only presented
        # frames, but the Linux
        # benchmark still discarded
        # every present_bgra_frame
        # result and recorded a
        # sample unconditionally, so
        # an all-failed 60-frame pass
        # claimed 60 frames, printed
        # latency figures for
        # presents that never
        # happened, and exited 0
        # despite item 151.
        header = read(
            "src/lsm-compositor/include/lsm/"
            "bench_metrics.hpp")
        self.assertIn(
            "Parity item 234", header)
        linux_comp = read(
            "src/lsm-compositor/src/"
            "compositor_linux.cpp")
        self.assertIn(
            '#include "lsm/bench_metrics.hpp"',
            linux_comp)
        bench = linux_comp.split(
            "benchmark_present")[1].split(
            "clear_windows")[0]
        # Create failure still
        # answers zero frames.
        self.assertIn(
            'if(!create_or_update_window(d,'
            '"LSM benchmark"))return m;',
            bench)
        self.assertIn(
            "bool presented="
            "present_bgra_frame(", bench)
        self.assertIn(
            "bench_record_sample(times,"
            "presented,", bench)
        self.assertIn(
            "bench_metrics(times)", bench)
        self.assertNotIn(
            "times.push_back", bench)
        self.assertNotIn(
            "m.frames=times.size()", bench)
        # fps keeps the Linux
        # denominator (1e6/avg).
        self.assertIn(
            "m.fps=m.avg_us>0?1e6/m.avg_us:0",
            bench)
        self.assertIn(
            "Parity item 234",
            read("tests/"
                 "lsm_bench_metrics_tests.cpp"))
        self.assertIn(
            "234. \u2705 Linux `bench` counts only",
            self.parity)
        self.assertIn(
            "parity item 234", self.docs)


    def test_windows_desktop_raise_is_verified(self):
        # Parity item 236: the
        # Windows daemon's
        # show_runtime_windows_once
        # set raised=true
        # unconditionally after
        # discarding every Win32
        # result, so desktop/open
        # could answer already_open
        # raised:true over a QEMU
        # window that stayed parked
        # off-screen or click-through.
        header = read(
            "src/lsm-runtime/include/lsm/"
            "desktop_open_answers.hpp")
        self.assertIn(
            "Parity item 236", header)
        self.assertIn(
            "runtime_window_raise_outcome",
            header)
        self.assertIn(
            "runtime_windows_raised", header)
        daemon = read(
            "src/lsm-runtime/src/lsmd.cpp")
        show = daemon.split(
            "bool show_runtime_windows_once()"
        )[1].split(
            "struct ProvisionState")[0]
        # Every unpark step is
        # checked and fed to the
        # shared predicate; the
        # unconditional raised flag
        # is gone.
        self.assertIn(
            "class_read = GetClassNameW(h, cls, 64) > 0;",
            show)
        self.assertIn(
            "rect_read = GetWindowRect(h, &r) != FALSE;",
            show)
        self.assertIn(
            "style_read = ex != 0 || GetLastError() == 0;",
            show)
        self.assertIn(
            "style_written = SetWindowLongPtrW(h, GWL_EXSTYLE, ex) != 0 ||",
            show)
        self.assertIn(
            "moved = SetWindowPos(h, HWND_TOP, x, y, w, hh,",
            show)
        self.assertIn(
            "runtime_window_raise_outcome(",
            show)
        self.assertIn(
            "runtime_window_raise_record(ctx->result, outcome);",
            show)
        self.assertIn(
            "return lsm::runtime::runtime_windows_raised(ctx.result);",
            show)
        self.assertNotIn("ctx->raised = true;", show)
        self.assertNotIn("bool raised;", show)
        # Foreground activation is
        # best-effort after the
        # verified move only: the
        # foreground lock can refuse
        # a background daemon over a
        # shown desktop.
        self.assertIn(
            "RuntimeWindowRaiseOutcome::Raised)\n"
            "                SetForegroundWindow(h);",
            show)
        self.assertIn(
            "Parity item 236",
            read("tests/"
                 "lsm_desktop_open_answers_tests.cpp"))
        self.assertIn(
            "236. \u2705 Windows desktop/open claims",
            self.parity)
        self.assertIn(
            "parity item 236", self.docs)
    def test_fresh_install_audit_c_setup_runtime(self):
        # Parity item 237: fresh-install audit C (setup/runtime).
        setup = self.setup
        runtime = read("scripts/build-wsm-runtime.ps1")
        # (1) WHPX unknown vs disabled without elevation, dll /
        # HypervisorPresent / doctor fallbacks, feature-only
        # self-elevation.
        for needle in ("function Get-WhpxState",
                       "enabled-not-presenting",
                       "WinHvPlatform.dll",
                       "HypervisorPresent",
                       '"dll_present"',
                       '"hypervisor_present"',
                       "function Invoke-ElevatedWindowsOperation",
                       '-Verb RunAs',
                       "elevating only the HypervisorPlatform"):
            self.assertIn(needle, setup)
        self.assertNotIn("re-run WSM Setup as administrator", setup)
        # (2) Store python stub rejected, --version verified.
        for needle in ("function Test-RealTool",
                       "WindowsApps",
                       "'Python 3\\.'",
                       "Get-Command $n -All"):
            self.assertIn(needle, setup)
        # (3) WSL array unrolling bug.
        self.assertIn("return ,$names", setup)
        self.assertIn("return ,@()", setup)
        # (4) Per-user context: other-profile root refused,
        # writability verified before pinning, pin failure fails.
        for needle in ('Add-Result "user-context"',
                       "inside $($Matches[1])'s profile",
                       "function Test-WritableDir",
                       "could not pin the data root",
                       "read-back"):
            self.assertIn(needle, setup)
        # (5) Clone recovery + stale-pin runtime rebuild.
        for needle in ("fetch origin",
                       "checkout -f $ReimsRef",
                       "clone --no-checkout",
                       "moving interrupted clone without .git aside",
                       "wsm-runtime-pin.txt",
                       "placed runtime was built from",
                       "-ExpectedRef $ReimsRef"):
            self.assertIn(needle, setup)
        for needle in ("[string]$ExpectedRef",
                       "wsm-runtime-pin.txt",
                       "expected pinned reference"):
            self.assertIn(needle, runtime)
        # (6) Capacity per drive, existing bytes subtracted,
        # dry-run reports only, UNC refused.
        for needle in ("function Get-BuildCapacityProblem",
                       "reported only in check-only/dry-run",
                       "function Test-UncPath",
                       "UNC paths are not supported"):
            self.assertIn(needle, setup)
        for needle in ("function Get-CapacityProblem",
                       "reported only in -DryRun",
                       "UNC paths are not supported"):
            self.assertIn(needle, runtime)
        # (7) Resume serializes every parameter.
        for needle in ("-SkipWebView2", "-SkipVcRedist",
                       "-SkipOpenSsh", "-WslDistro",
                       "-ReimsRepo", "-ReimsRef", "-ForceRoot"):
            resume = setup.split("Serialize every parameter")[1]
            self.assertIn(needle, resume.split("RunOnce")[0]
                          if "RunOnce" in resume else resume)
        # (8) MSYS2 discovery + -Msys2Dir pass-through, winget
        # preflight explicit.
        for needle in ("function Find-Msys2Dir",
                       "-Msys2Dir $(ConvertTo-QuotedArg $msys2Dir)",
                       'Add-Result "winget"',
                       "winget is unavailable and"):
            self.assertIn(needle, setup)
        self.assertIn("function Find-Msys2Dir", runtime)
        self.assertIn("winget is unavailable", runtime)
        # (9) Timeouts, GIT_TERMINAL_PROMPT=0, single-instance
        # mutex in both scripts.
        for text in (setup, runtime):
            self.assertIn('GIT_TERMINAL_PROMPT = "0"', text)
            self.assertIn("Threading.Mutex", text)
            self.assertIn("Invoke-ConsoleWithTimeout", text)
            self.assertIn("Invoke-WithTimeout", text)
        self.assertIn("another WSM Setup is already running", setup)
        # (10) Relative paths absolutized in both scripts.
        for text in (setup, runtime):
            self.assertIn("function ConvertTo-AbsolutePath", text)
        self.assertIn("$WsmRoot = ConvertTo-AbsolutePath $WsmRoot",
                      setup)
        # (11) WebView2 / VC++ minimum versions.
        for needle in ("WebView2MinVersion", "VcRedistMinVersion",
                       "function Test-VersionAtLeast",
                       "below minimum"):
            self.assertIn(needle, setup)
        # (12) QEMU probes timed out, no cmd /c invocation.
        for text in (setup, runtime):
            self.assertNotIn('cmd /c "', text)
            self.assertIn('"-device help" 30000', text)
            self.assertIn('"-accel help" 30000', text)
        # (13) -Strict covers every item centrally + doctor.
        self.assertIn(
            '$status -in @("missing", "action-required", "failed")',
            setup)
        self.assertIn("strict: lsm doctor did not pass", setup)
        # (14) Refresh-Path merges instead of overwriting.
        refresh = setup.split("function Refresh-Path")[1].split(
            "function Invoke-WithTimeout")[0]
        self.assertIn("Merge, never overwrite", refresh)
        self.assertIn("$env:Path,", refresh)
        # Docs record the item.
        self.assertIn("237. \u2705 Fresh-install audit C",
                      self.parity)
        self.assertIn("parity item 237", self.docs)
    def test_fresh_install_audit_c(self):
        # Parity item 239: fresh-install audit C (setup UI /
        # picker / storage / stage contract) defects.
        setup = read("src/lsm-manager/setup.js")
        app = read("src/lsm-manager/app.js")
        index = read("src/lsm-manager/index.html")
        lsmd = read("src/lsm-runtime/src/lsmd.cpp")
        launcher = read(
            "src/lsm-runtime/src/lsm_manager_launcher.cpp")
        # (1) Windows picker: lsm-dialog capture, native
        # dialog, ack before modal, result, cancel.
        self.assertIn("lsm-dialog://", launcher)
        self.assertIn("add_NavigationStarting", launcher)
        self.assertIn("CLSID_FileOpenDialog", launcher)
        self.assertIn("FOS_PICKFOLDERS", launcher)
        self.assertIn("lsm-dialog-ack", launcher)
        self.assertIn("lsm-dialog-result", launcher)
        self.assertIn("g_picker_dialog->Close(E_ABORT)", launcher)
        self.assertIn("parse_dialog_filter", launcher)
        self.assertIn("chrome.webview.postMessage", setup)
        self.assertIn("chrome.webview.postMessage", app)
        # (2) Selected-storage free space unified.
        self.assertIn(
            "inspect_storage_path(\n"
            "                path_utf8(lsm::runtime::runtime_storage_path(lsm_root))",
            lsmd)
        self.assertIn("storage_min_free_bytes(body)", lsmd)
        self.assertIn("runtime_storage_path(lsm_root)", lsmd)
        # (3) Plan block + retry, review/low-space re-read.
        self.assertIn("planBlockMessage", setup)
        self.assertIn("assets_error", setup)
        self.assertIn("Check free space again", setup)
        self.assertIn('S.env = await api("/api/setup/plan");', setup)
        plan = read(
            "src/lsm-runtime/include/lsm/setup_plan_answers.hpp")
        self.assertIn("recorded_settings", plan)
        self.assertIn("assets_error", plan)
        # (4) api normalisation, ok===true, poll failures.
        self.assertIn("without a usable reply", setup)
        self.assertIn("if (r.ok !== true)", setup)
        self.assertIn("pollFailures", setup)
        self.assertIn("Lost contact with the local setup service",
                      setup)
        # (5) Storage validate == apply, warning/error shown,
        # mode-specific floor.
        self.assertIn("check_runtime_storage", lsmd)
        self.assertIn("info.warning", setup)
        self.assertIn("info.error", setup)
        self.assertIn("required_bytes: S.mode", setup)
        storage = read("src/lsm-runtime/src/runtime_storage.cpp")
        self.assertIn("check_runtime_storage", storage)
        self.assertIn("kFreshInstallStorageMinFreeBytes",
                      read("src/lsm-runtime/include/lsm/"
                           "runtime_storage.hpp"))
        # (6) ~ expansion unified, current storage no-op.
        home = read("src/lsm-runtime/include/lsm/home_path.hpp")
        self.assertIn("expand_home_path", home)
        self.assertIn("expand_home_path", lsmd)
        self.assertIn("runtime_storage_is_current", lsmd)
        self.assertIn("runtime_storage_is_current", storage)
        # (7) Password kept on refusal; daemon-identical UI
        # validation (reserved, byte lengths, boot_args cap).
        self.assertIn("Keep the password", setup)
        self.assertIn('"_mbsetupuser"', setup)
        self.assertIn("byteLen(S.account.display_name) > 64", setup)
        self.assertIn("byteLen(pw) > 128", setup)
        self.assertIn("at most 512 bytes", setup)
        # (8) Import kind follows the inspected source.
        self.assertIn("S.syncImportKind", setup)
        self.assertIn('c.kind = "disk"', setup)
        # (9) Explicit SIP choice always applies.
        opts = read("src/lsm-runtime/include/lsm/setup_options.hpp")
        self.assertIn("explicit_choice", opts)
        self.assertIn(
            "options.explicit_choice = true",
            read("src/lsm-runtime/src/setup_options_sip.cpp"))
        # (10) Explicit stages, UI name map first, import
        # bytes tmp/total.
        self.assertIn('import_set(3, "copy"', lsmd)
        self.assertIn('import_set(5, "opencore"', lsmd)
        self.assertIn("phases.find((p) => p.id === stageId)", setup)
        progress = read(
            "src/lsm-runtime/include/lsm/setup_progress_answers.hpp")
        self.assertIn(".importing.", progress)
        self.assertIn("bytes_total", lsmd)
        # (11) Done detail by mode; Repair hits the endpoint.
        self.assertIn("S.doneDetail", setup)
        self.assertIn('id="runtime-repair"', index)
        self.assertIn('"/api/setup/repair"', app)
        self.assertNotIn('<a class="btn" href="/setup">Repair</a>',
                         index)
        # (12) WHPX wording / Windows placeholders.
        self.assertIn("Windows Hypervisor Platform (WHPX)", setup)
        self.assertIn("homePlaceholder", setup)
        self.assertIn("Windows folders in macOS", lsmd)
        # (13) Resume seed from recorded non-secret settings.
        self.assertIn("recorded_settings", setup)
        self.assertIn("load_fresh_install_state", lsmd)
        # (14) Review resources = actual creation values.
        self.assertIn(
            "compute_recommended_guest_resources(\n"
            "                want_cpus, want_memory)", lsmd)
        # (15) Import VM name pre-validated in the UI.
        self.assertIn("function validVmName", setup)
        self.assertIn("validVmName(c.vm_name)", setup)
        self.assertIn("236. \u2705", self.parity)
        self.assertIn("parity item 239", self.docs)


    def test_provisioner_reims_env_keeps_registry(self):
        # Parity item 240: the child-only env block must come from
        # the Win32 environment; _environ never sees
        # REIMS_CTL_CONFIG_DIR set via SetEnvironmentVariableA.
        prov = read("src/lsm-runtime/src/provisioner.cpp")
        self.assertIn("GetEnvironmentStringsA", prov)
        self.assertIn("REIMS_CTL_CONFIG_DIR", prov)
        self.assertIn("240. \u2705", self.parity)
        self.assertIn("parity item 240", self.docs)

    def test_compositor_test_window_polls_for_window(self):
        # Parity item 242: the Windows
        # daemon POST
        # /api/compositor/test-window
        # guessed with a fixed
        # Sleep(120) that the pump
        # thread had created the test
        # window before presenting --
        # the fixed-sleep guess item
        # 231 removed from the CLI.
        # Linux creates synchronously,
        # so the window exists before
        # the present; on Windows a
        # slow pump thread answered a
        # healthy compositor with 409
        # "could not present test
        # frame" and a window that
        # never appeared was
        # misreported as that same
        # present failure.
        win = read(
            "src/lsm-runtime/src/lsmd.cpp")
        block = win.split(
            'path == "/api/compositor/'
            'test-window"')[1].split(
            'path == "/api/compositor/'
            'close-test"')[0]
        # The fixed-sleep guess is
        # gone; the create result is
        # checked and the actual
        # window list is polled with
        # the item 231 wait budget.
        self.assertNotIn("Sleep(120)", block)
        self.assertIn(
            "const bool create_queued =", block)
        self.assertIn(
            "compositor.list_windows()", block)
        self.assertIn(
            "kCompositorVerifyWindow"
            "WaitAttempts",
            block)
        self.assertIn(
            "compositor_verify_outcome(", block)
        self.assertIn(
            "compositor_test_error_text(", block)
        # A create landing after the
        # wait is destroyed so it does
        # not outlive the verdict.
        self.assertIn(
            "compositor.destroy_window(9001)",
            block)
        # Success bytes and the 409
        # are unchanged.
        self.assertIn(
            "compositor_test_success_json()",
            block)
        self.assertIn(
            "kCompositorTestFailureHttpCode",
            block)
        header = read(
            "src/lsm-runtime/include/lsm/"
            "compositor_test_answers.hpp")
        self.assertIn("Parity item 242", header)
        self.assertIn(
            "compositor_test_error_text", header)
        self.assertIn(
            '"DirectComposition window "',
            header)
        self.assertIn(
            '"did not appear"', header)
        # The pre-existing create and
        # present texts are verbatim.
        self.assertIn(
            "could not present test frame",
            header)
        tests = read(
            "tests/"
            "lsm_compositor_test_answers_"
            "tests.cpp")
        self.assertIn("item 242", tests)
        self.assertIn(
            "242. \u2705 Windows", self.parity)
        self.assertIn(
            "parity item 242", self.docs)

    def test_say_lines_never_pollute_return_values(self):
        # Parity item 245: build-wsm-runtime.ps1's Say was
        # Write-Output, and Get-CapacityProblem reports the
        # per-drive capacity with Say before returning $null, so
        # the log line itself became $capacityProblem and every
        # runtime build refused with "capacity: drive C:\ free
        # 103.5 GB, additional needed 29.6 GB ...; refusing to
        # build" even with space to spare (G83 silent install,
        # 2026-12-29) -- first-run setup's qemu-runtime step
        # could never succeed. Say is Write-Host in every script
        # that defines it (build-wsm-installer.ps1 already was),
        # and no value-returning function in any host script may
        # Write-Output: the output stream is the return value.
        # (Write-Output in a function that returns nothing, like
        # goldengate-install.ps1's machine-parsed LSM_PROGRESS2
        # Progress-Line, stays allowed.)
        runtime = read("scripts/build-wsm-runtime.ps1")
        self.assertIn("function Get-CapacityProblem", runtime)
        # The capacity report line itself is kept, not deleted.
        self.assertIn('Say "capacity: drive $drive free', runtime)
        for rel in ("scripts/build-wsm-runtime.ps1",
                    "scripts/wsm-first-run-setup.ps1",
                    "scripts/build-wsm-installer.ps1"):
            self.assertIn(
                'function Say($m) { Write-Host "==> $m" }',
                read(rel), rel)

        def code_only(text):
            # Drop here-strings, quoted strings and comments so
            # brace matching sees only code.
            text = re.sub(r"@(['\"])\n.*?^\1@", "''", text,
                          flags=re.M | re.S)
            out = []
            i = 0
            while i < len(text):
                ch = text[i]
                if ch == "'":
                    i += 1
                    while i < len(text):
                        if text[i] == "'":
                            if text[i + 1:i + 2] == "'":
                                i += 2
                                continue
                            i += 1
                            break
                        i += 1
                    out.append("''")
                elif ch == '"':
                    i += 1
                    while i < len(text):
                        if text[i] == "`":
                            i += 2
                            continue
                        if text[i] == '"':
                            i += 1
                            break
                        i += 1
                    out.append('""')
                elif ch == "#":
                    while i < len(text) and text[i] != "\n":
                        i += 1
                else:
                    out.append(ch)
                    i += 1
            return "".join(out)

        offenders = []
        for path in sorted((ROOT / "scripts").glob("*.ps1")):
            code = code_only(path.read_text(encoding="utf-8-sig"))
            self.assertNotIn(
                "function Say($m) { Write-Output", code, path.name)
            for match in re.finditer(r"function\s+([\w-]+)", code):
                start = code.find("{", match.end())
                depth = 0
                end = start
                while end < len(code):
                    if code[end] == "{":
                        depth += 1
                    elif code[end] == "}":
                        depth -= 1
                        if depth == 0:
                            break
                    end += 1
                body = code[start:end]
                returns_value = re.search(
                    r"\breturn\s+(?![}\n;])\S", body)
                if returns_value and "Write-Output" in body:
                    offenders.append(
                        "%s: %s" % (path.name, match.group(1)))
        self.assertEqual([], offenders)
        self.assertIn("245. \u2705", self.parity)
        self.assertIn("parity item 245", self.docs)


    def test_intel_igpu_preset(self):
        # Parity item 243: Intel iGPU comfort preset -- shared
        # detection/tuning, both daemons expand preset=intel-igpu,
        # Manager button, fresh install auto-applies.
        header = read(
            "src/lsm-runtime/include/lsm/intel_igpu_preset.hpp")
        self.assertIn("intel_igpu_detected", header)
        self.assertIn('"1600x900"', header)
        self.assertIn('"performance"', header)
        for daemon in ("src/lsm-runtime/src/lsmd.cpp",
                       "src/lsm-runtime/src/lsmd_linux.cpp"):
            src = read(daemon)
            self.assertIn("intel_igpu_preset_value_valid", src)
            self.assertIn('fill("guest_resolution"', src)
            self.assertIn('fill("cpu_pinning"', src)
        for prov in ("src/lsm-runtime/src/provisioner.cpp",
                     "src/lsm-runtime/src/provisioner_linux.cpp"):
            src = read(prov)
            self.assertIn("Intel iGPU preset for fresh install", src)
            self.assertIn("intel_igpu_detected", src)
        self.assertIn('id="vm-intel-igpu-preset"',
                      read("src/lsm-manager/index.html"))
        self.assertIn("preset=intel-igpu",
                      read("src/lsm-manager/app.js"))
        self.assertIn("243. \u2705", self.parity)
        self.assertIn("parity item 243", self.docs)
    def test_share_toggle_verifies_persisted_marker(self):
        # Parity item 244: the Windows
        # POST /api/share handler
        # discarded the share-off
        # marker remove/write result
        # (and never created the
        # config folder the Linux
        # handler creates) and
        # answered {"ok":true,...}
        # regardless, so turning the
        # Windows drives off could
        # silently come back on at
        # the next daemon start. The
        # marker state is now read
        # back after the write and
        # only a verified toggle
        # earns the success answer.
        win = read(
            "src/lsm-runtime/src/lsmd.cpp")
        block = win.split(
            'method == "POST" && '
            'path == "/api/share"')[1].split(
            'path == "/api/vm/'
            'shared-folders"')[0]
        self.assertIn(
            "create_directories(", block)
        self.assertIn(
            "share_toggle_persisted(",
            block)
        self.assertIn(
            "share_toggle_http_code(",
            block)
        self.assertIn(
            "share_toggle_answer_json(",
            block)
        # The unconditional success
        # answer is gone from the
        # handler.
        self.assertNotIn(
            "share_toggle_json(on)",
            block)
        header = read(
            "src/lsm-runtime/include/lsm/"
            "share_answers.hpp")
        self.assertIn(
            "Parity item 244", header)
        self.assertIn(
            "share_toggle_persisted",
            header)
        self.assertIn(
            "Could not change sharing ",
            header)
        tests = read(
            "tests/"
            "lsm_share_answers_tests.cpp")
        self.assertIn("item 244", tests)
        self.assertIn(
            "244. \u2705 Windows",
            self.parity)
        self.assertIn(
            "parity item 244", self.docs)

    def test_linux_share_toggle_verifies_persisted_marker(self):
        # Parity item 249: the Linux
        # POST /api/share handler
        # discarded the share-off
        # marker remove/write result
        # and answered
        # {"ok":true,...} regardless,
        # so turning sharing off
        # could silently come back on
        # at the next daemon start
        # (and on could revert to
        # off). The marker state is
        # now read back after the
        # write through the same
        # shared verdict as Windows
        # (item 244) and only a
        # verified toggle earns the
        # success answer.
        linux = read(
            "src/lsm-runtime/src/"
            "lsmd_linux.cpp")
        block = linux.split(
            'path=="/api/share"')[1].split(
            'path=="/api/vm/'
            'shared-folders"')[0]
        self.assertIn(
            "share_toggle_persisted(",
            block)
        self.assertIn(
            "share_toggle_http_code(",
            block)
        self.assertIn(
            "share_toggle_answer_json(",
            block)
        # The unconditional success
        # answer is gone from the
        # handler.
        self.assertNotIn(
            "share_toggle_json(on)",
            block)
        header = read(
            "src/lsm-runtime/include/lsm/"
            "share_answers.hpp")
        self.assertIn(
            "Parity item 249", header)
        tests = read(
            "tests/"
            "lsm_share_answers_tests.cpp")
        self.assertIn("item 249", tests)
        self.assertIn(
            "249. \u2705 Linux",
            self.parity)
        self.assertIn(
            "parity item 249", self.docs)

    def test_idle_shutdown_toggle_verifies_persisted_marker(self):
        # Parity item 246: the Windows
        # POST /api/settings/idle-shutdown
        # handler discarded the marker
        # write/remove result and answered
        # {"ok":true} regardless, so
        # turning idle shutdown on could
        # silently stay off (and off could
        # silently stay on). The marker
        # state (present = on, as the GET
        # and the idle loop read it) is now
        # read back after the write and
        # only a verified toggle earns the
        # success answer.
        win = read(
            "src/lsm-runtime/src/lsmd.cpp")
        block = win.split(
            'method == "POST" && '
            'path == "/api/settings/'
            'idle-shutdown"')[1].split(
            'path == "/api/settings/'
            'resources"')[0]
        self.assertIn(
            "create_directories(", block)
        self.assertIn(
            "idle_shutdown_toggle_persisted(",
            block)
        self.assertIn(
            "idle_shutdown_toggle_http_code(",
            block)
        self.assertIn(
            "idle_shutdown_toggle_answer_json(",
            block)
        # The unconditional success
        # answer is gone from the
        # handler.
        self.assertNotIn(
            "daemon_toggle_success_json()",
            block)
        header = read(
            "src/lsm-runtime/include/lsm/"
            "daemon_toggle_answers.hpp")
        self.assertIn(
            "Parity item 246", header)
        self.assertIn(
            "idle_shutdown_toggle_persisted",
            header)
        self.assertIn(
            "Could not change idle shutdown ",
            header)
        tests = read(
            "tests/"
            "lsm_daemon_toggle_answers_tests.cpp")
        self.assertIn("item 246", tests)
        self.assertIn(
            "246. \u2705 Windows",
            self.parity)
        self.assertIn(
            "parity item 246", self.docs)

    def test_display_settings_verify_persisted(self):
        # Parity item 248: the Windows
        # display-mode/display-scale
        # saves discarded their write
        # results and answered 200
        # regardless. Display-mode
        # applied to the session
        # first (Dock apply re-reads
        # the file), so an
        # unpersisted mode reverted
        # silently at the next start;
        # display-scale apply re-read
        # the old file, so the
        # session stayed on the old
        # scale while the answer
        # claimed the new one. Both
        # now persist, read back raw
        # and apply only on verified
        # persistence.
        win = read(
            "src/lsm-runtime/src/lsmd.cpp")
        self.assertIn(
            "display_mode_persisted(", win)
        self.assertIn(
            "display_scale_persisted(", win)
        self.assertIn(
            "display_scale_legacy_alias(", win)
        self.assertIn(
            "persist_display_mode(", win)
        # No caller discards the
        # scale save any more.
        self.assertNotIn(
            "\n            save_display_scale(",
            win)
        self.assertNotIn(
            "\n                save_display_scale(",
            win)
        mode_block = win.split(
            'method == "POST" && '
            'path == "/api/settings/'
            'display-mode"')[1].split(
            'path == "/api/settings/'
            'display-backend"')[0]
        self.assertIn(
            "display_mode_persist_error_json(",
            mode_block)
        # Persist (verified) before
        # the session apply.
        self.assertLess(
            mode_block.index(
                "persist_display_mode(mode)"),
            mode_block.index(
                "apply_display_mode(mode, false)"))
        scale_block = win.split(
            'method == "POST" && '
            'path == "/api/settings/'
            'display-scale"')[1].split(
            'path == "/api/settings/'
            'display-mode"')[0]
        self.assertIn(
            "display_scale_persist_error_json(",
            scale_block)
        self.assertLess(
            scale_block.index(
                "save_display_scale(scale)"),
            scale_block.index(
                "apply_ui_scale()"))
        for header_name, needle in (
                ("display_mode_answers.hpp",
                 "display_mode_persisted"),
                ("display_scale_answers.hpp",
                 "display_scale_persisted")):
            header = read(
                "src/lsm-runtime/include/lsm/"
                + header_name)
            self.assertIn(
                "Parity item 248", header)
            self.assertIn(needle, header)
        for tests_name in (
                "lsm_display_mode_answers_tests.cpp",
                "lsm_display_scale_answers_tests.cpp"):
            tests = read("tests/" + tests_name)
            self.assertIn("item 248", tests)
        self.assertIn(
            "248. \u2705 Windows",
            self.parity)
        self.assertIn(
            "parity item 248", self.docs)



    def test_missing_installer_image_repaired(self):
        # Parity item 247: a never-installed
        # VM whose configured installer image
        # was removed from the shared
        # installers folder failed Stage 4/10
        # on every retry, because setup reused
        # the runtime definition and nothing
        # re-downloaded the image (G83
        # lsm-default, 2026-12-29). Both
        # provisioners now repair it before
        # boot and insert the image into the
        # existing VM.
        header = read(
            "src/lsm-runtime/include/lsm/"
            "installer_repair.hpp")
        self.assertIn(
            "Parity item 247", header)
        self.assertIn(
            "installer_repair_needed", header)
        self.assertIn(
            "vm_toml_installer_path", header)
        for src in (
                "src/lsm-runtime/src/"
                "provisioner.cpp",
                "src/lsm-runtime/src/"
                "provisioner_linux.cpp"):
            body = read(src)
            self.assertIn(
                "installer_repair_needed(", body)
            self.assertIn(
                "lsm-installer-fetch", body)
            self.assertIn("insert", body)
        tests = read(
            "tests/"
            "lsm_installer_repair_tests.cpp")
        self.assertIn("item 247", tests)
        self.assertIn(
            "247. \u2705 A never-installed VM",
            self.parity)
        self.assertIn(
            "parity item 247", self.docs)

    def test_linux_settings_save_verifies_persisted_file(self):
        # Parity item 250: Linux
        # save_settings() was void
        # and discarded the tmp-file
        # open, write and rename
        # results, so every settings
        # handler answered 200 even
        # when linux-settings.txt
        # was never written and the
        # change silently reverted
        # at the next daemon start.
        # The saver now reads the
        # file back raw through the
        # shared verdict and the
        # handlers withhold success
        # (named 500) when it did
        # not persist.
        linux = read(
            "src/lsm-runtime/src/"
            "lsmd_linux.cpp")
        self.assertIn(
            "bool save_settings(){", linux)
        self.assertIn(
            "linux_settings_persisted(",
            linux)
        self.assertIn(
            "linux_settings_http_code(",
            linux)
        # Every settings handler
        # names its failure; the
        # unconditional success
        # answers are gone.
        for label in (
                "idle shutdown", "startup",
                "display mode",
                "display backend",
                "display scale", "ui scale",
                "resource", "VM"):
            self.assertIn(
                'linux_settings_error_json('
                '"' + label + '")', linux)
        self.assertNotIn(
            "save_settings();return "
            "lsm::runtime::"
            "daemon_toggle_success_json()",
            linux)
        header = read(
            "src/lsm-runtime/include/lsm/"
            "linux_settings_answers.hpp")
        self.assertIn(
            "Parity item 250", header)
        self.assertIn(
            "linux_settings_persisted",
            header)
        tests = read(
            "tests/"
            "lsm_linux_settings_answers_"
            "tests.cpp")
        self.assertIn("item 250", tests)
        cmake = read("tests/CMakeLists.txt")
        self.assertEqual(
            cmake.count(
                "lsm_linux_settings_"
                "answers_tests"), 10)
        self.assertIn(
            "250. \u2705 Linux daemon "
            "settings", self.parity)
        self.assertIn(
            "parity item 250", self.docs)

    def test_desktop_open_mode_persist_failure_logged(self):
        # Parity item 252: the desktop
        # press is session-first on
        # both daemons, but Windows
        # discarded the per-VM
        # display_mode save result at
        # all four desktop sites and
        # Linux discarded
        # set_display_mode's verdict,
        # so an unpersisted desktop
        # silently reverted at the
        # next daemon start. The save
        # now reads back and a failure
        # is logged naming the VM;
        # success answers unchanged.
        header = read(
            "src/lsm-runtime/include/lsm/"
            "desktop_open_answers.hpp")
        self.assertIn(
            "Parity item 252", header)
        self.assertIn(
            "desktop_open_mode_persist_log",
            header)
        # Windows: one helper for the
        # four sites, logging through
        # the shared line; the bare
        # discarded saves are gone.
        self.assertEqual(
            self.daemon.count(
                "save_desktop_mode_for_"
                "current_vm();"), 4)
        self.assertIn(
            "desktop_open_mode_persist_log(",
            self.daemon)
        self.assertNotIn(
            'save_vm_setting(current_vm, '
            '"display_mode", "desktop");',
            self.daemon)
        # The per-VM save itself reads
        # back after close on both
        # daemons.
        self.assertIn(
            "vm_setting(name, key) == value",
            self.daemon)
        linux = read(
            "src/lsm-runtime/src/"
            "lsmd_linux.cpp")
        self.assertIn(
            "desktop_open_mode_persist_log("
            "cfg.name,set_display_mode("
            '"desktop",true))', linux)
        self.assertIn(
            "vm_setting(name,key)==value",
            linux)
        tests = read(
            "tests/"
            "lsm_desktop_open_answers_"
            "tests.cpp")
        self.assertIn("item 252", tests)
        self.assertIn(
            "252. \u2705 Desktop-open",
            self.parity)
        self.assertIn(
            "parity item 252", self.docs)

    def test_internal_save_failures_logged(self):
        # Parity item 253: the internal
        # saves no handler answers for
        # discarded their results on
        # both daemons (selected-vm,
        # import display_mode,
        # display-mode rollback,
        # imported-origin marker,
        # import-job state), so a save
        # that never landed silently
        # reverted at the next daemon
        # start. Answers unchanged; a
        # failure logs the shared line
        # naming the VM.
        header = read(
            "src/lsm-runtime/include/lsm/"
            "internal_save_answers.hpp")
        self.assertIn(
            "Parity item 253", header)
        for fn in ("selected_vm_persist_log",
                   "selected_vm_clear_log",
                   "imported_display_mode_"
                   "persist_log",
                   "display_mode_rollback_log",
                   "imported_origin_mark_log",
                   "import_job_persist_log"):
            self.assertIn(fn, header)
        # Windows: every internal
        # selected-vm save goes through
        # the logging wrapper (import
        # finish, both install starts,
        # both delete fixups); the only
        # bare calls left are the
        # wrapper and the checked
        # vm/select.
        self.assertEqual(
            self.daemon.count(
                "save_selected_vm_logged("), 5)
        self.assertEqual(
            self.daemon.count(
                "save_selected_vm("), 2)
        self.assertIn(
            "saved == name", self.daemon)
        self.assertEqual(
            self.daemon.count(
                "display_mode_rollback_log("), 2)
        for fn in ("selected_vm_clear_log(",
                   "imported_display_mode_"
                   "persist_log(",
                   "imported_origin_mark_log(",
                   "import_job_persist_log("):
            self.assertIn(fn, self.daemon)
        linux = read(
            "src/lsm-runtime/src/"
            "lsmd_linux.cpp")
        for fn in ("imported_display_mode_"
                   "persist_log(",
                   "import_job_persist_log("):
            self.assertIn(fn, linux)
        self.assertEqual(
            linux.count(
                "imported_origin_mark_log("), 2)
        tests = read(
            "tests/"
            "lsm_internal_save_answers_"
            "tests.cpp")
        self.assertIn("item 253", tests)
        cmake = read("tests/CMakeLists.txt")
        self.assertEqual(
            cmake.count(
                "lsm_internal_save_"
                "answers_tests"), 10)
        self.assertIn(
            "253. \u2705 Internal saves",
            self.parity)
        self.assertIn(
            "parity item 253", self.docs)


    def test_usb_selection_and_storage_saves_verified(self):
        # Parity item 254: the remaining
        # discarded saves. Both USB
        # selection saves returned void on
        # open/write/rename failure, so
        # attach answered pending/attached
        # and detach answered detached for
        # a change the next daemon start
        # silently reversed (an attach
        # forgotten, a detach resurrected
        # and re-attached by the tick).
        # The Linux env-file rewrite and
        # storage-location marker discarded
        # their stream results, and the
        # storage switch discarded
        # save_lsm_root after already
        # switching the session root.
        header = read(
            "src/lsm-runtime/include/lsm/"
            "usb_daemon_answers.hpp")
        self.assertIn(
            "Parity item 254", header)
        for fn in ("usb_selection_persisted",
                   "kUsbSelectionPersist"
                   "FailureHttpCode",
                   "kUsbSelectionPersistError"):
            self.assertIn(fn, header)
        # Windows: the save returns the
        # shared verdict on the read-back
        # and all three call sites (the
        # enumeration-unavailable detach,
        # attach, detach) check it.
        self.assertIn(
            "usb_selection_persisted(",
            self.daemon)
        self.assertEqual(
            self.daemon.count(
                "if (!usb_save_selection())"),
            3)
        self.assertEqual(
            self.daemon.count(
                "kUsbSelectionPersistError"),
            3)
        # The tmp file is written binary:
        # text mode CRLF would never match
        # the raw read-back verdict.
        self.assertIn(
            "std::ofstream f(tmp, "
            "std::ios::binary | "
            "std::ios::trunc);",
            self.daemon)
        linux = read(
            "src/lsm-runtime/src/"
            "lsmd_linux.cpp")
        self.assertIn(
            "bool save_usb_selection_locked()",
            linux)
        self.assertEqual(
            linux.count(
                "if(!save_usb_selection_locked())"),
            2)
        self.assertEqual(
            linux.count(
                "kUsbSelectionPersistError"),
            2)
        # No bare discarded USB save
        # remains on either daemon.
        self.assertNotIn(
            "\n                    "
            "usb_save_selection();",
            self.daemon)
        self.assertNotIn(
            "save_usb_selection_locked();",
            linux)
        # Linux secondary records log the
        # shared lines; the root record
        # is saved before the session
        # switch and refuses the change.
        internal = read(
            "src/lsm-runtime/include/lsm/"
            "internal_save_answers.hpp")
        for fn in ("env_file_persist_log",
                   "storage_marker_"
                   "persist_log"):
            self.assertIn(fn, internal)
            self.assertIn(fn + "(", linux)
        storage = read(
            "src/lsm-runtime/include/lsm/"
            "setup_storage_answers.hpp")
        self.assertIn(
            "kSetupStorageRootPersistError",
            storage)
        self.assertIn(
            "save_lsm_root(new_root)",
            linux)
        self.assertLess(
            linux.index(
                "save_lsm_root(new_root)"),
            linux.index(
                "root=new_root;"))
        self.assertNotIn(
            "save_lsm_root(root);", linux)
        paths = read(
            "src/lsm-core/include/lsm/"
            "paths.hpp")
        self.assertIn(
            "landed == new_root", paths)
        tests = read(
            "tests/"
            "lsm_usb_daemon_answers_"
            "tests.cpp")
        self.assertIn("item 254", tests)
        tests = read(
            "tests/"
            "lsm_internal_save_answers_"
            "tests.cpp")
        self.assertIn("item 254", tests)
        self.assertIn(
            "254. \u2705 USB selection",
            self.parity)
        self.assertIn(
            "parity item 254", self.docs)


    def test_legacy_owner_token_and_delete_fixup_saves_logged(self):
        # Parity item 255: the last discarded
        # internal saves. The legacy owner
        # claims (hidden/recent lists,
        # setup-cleaned/compact-pending
        # markers, app-library .legacy-owner,
        # saved-password owner) and their
        # copies were unchecked, so a claim
        # that never landed let a VM served
        # later claim the record too. The
        # share tokens were unchecked, so an
        # unlanded token regenerated at the
        # next start and killed the guest
        # mount. The offline CLI vm delete
        # fixups discarded their results
        # behind the success line. Answers
        # and success lines unchanged; a
        # failure logs/warns the shared line
        # naming the record and VM (never a
        # token or password value).
        header = read(
            "src/lsm-runtime/include/lsm/"
            "internal_save_answers.hpp")
        self.assertIn(
            "Parity item 255", header)
        for fn in ("internal_save_readback_"
                   "matches",
                   "legacy_owner_claim_log",
                   "legacy_record_copy_log",
                   "share_token_persist_log",
                   "vm_delete_current_fixup_log"):
            self.assertIn(fn, header)
        # Windows daemon: one claim/copy
        # helper pair serves hidden, recent
        # and both markers; both tokens log.
        self.assertEqual(
            self.daemon.count(
                "claim_legacy_owner(\""), 2)
        self.assertEqual(
            self.daemon.count(
                "copy_legacy_record(\""), 2)
        self.assertEqual(
            self.daemon.count(
                "share_token_persist_log("), 2)
        self.assertNotIn(
            "std::ofstream(hidden_owner_file",
            self.daemon)
        self.assertNotIn(
            "std::ofstream(recent_owner_file",
            self.daemon)
        self.assertNotIn(
            "std::ofstream(owner_file",
            self.daemon)
        # Shared app-library and password
        # claims verify by read-back and log
        # where every caller discards them.
        registry = read(
            "src/lsm-runtime/src/"
            "app_registry.cpp")
        self.assertIn(
            "legacy_owner_claim_log(", registry)
        self.assertIn(
            "internal_save_readback_matches(",
            registry)
        password = read(
            "src/lsm-runtime/include/lsm/"
            "runtime_password_paths.hpp")
        self.assertIn(
            "legacy_owner_claim_log(", password)
        self.assertEqual(
            password.count(
                "legacy_record_copy_log("), 2)
        # Linux daemon: both WebDAV tokens log.
        linux = read(
            "src/lsm-runtime/src/"
            "lsmd_linux.cpp")
        self.assertEqual(
            linux.count(
                "share_token_persist_log("), 2)
        # Offline CLI vm delete fixups warn on
        # both OSes; Linux also warns the env
        # rewrite through the item 254 line.
        cli_linux = read(
            "src/lsm-runtime/src/"
            "lsm_cli_linux.cpp")
        self.assertIn(
            "vm_delete_current_fixup_log(",
            cli_linux)
        self.assertIn(
            "env_file_persist_log(", cli_linux)
        cli = read(
            "src/lsm-runtime/src/lsm_cli.cpp")
        self.assertIn(
            "vm_delete_current_fixup_log(", cli)
        tests = read(
            "tests/"
            "lsm_internal_save_answers_"
            "tests.cpp")
        self.assertIn("item 255", tests)
        self.assertIn(
            "255. \u2705 Legacy owner",
            self.parity)
        self.assertIn(
            "parity item 255", self.docs)

    def test_shortcut_registry_ready_saves_verified(self):
        # Parity item 256: the remaining
        # unchecked writes. The
        # provisioner discarded
        # mark_runtime_ready (pre-close
        # stream state), the Windows
        # daemon startup discarded the
        # shell-association registry
        # writes and the auto-start Run
        # value, the auto-start handler
        # trusted its marker pre-close,
        # the Linux .desktop/mimeapps
        # writes were pre-close, the
        # Linux start-menu shortcut
        # discarded its Desktop copy and
        # the Linux import/repair flows
        # discarded the Manager
        # shortcut. Writes close and
        # read back; failures log the
        # shared line; answers unchanged.
        header = read(
            "src/lsm-runtime/include/lsm/"
            "internal_save_answers.hpp")
        self.assertIn(
            "Parity item 256", header)
        for fn in ("runtime_ready_"
                   "persist_log",
                   "shell_association_"
                   "persist_log",
                   "manager_shortcut_"
                   "persist_log",
                   "auto_start_registry_"
                   "persist_log"):
            self.assertIn(fn, header)
        # Runtime-ready marker, selection
        # and adopted cleaned marker read
        # back; the provisioner logs.
        ready = read(
            "src/lsm-core/include/lsm/"
            "runtime_ready.hpp")
        self.assertIn(
            "runtime_ready_marker_vm(root)"
            " == vm", ready)
        self.assertIn(
            "read_selected_vm(root) == vm",
            ready)
        self.assertIn(
            "landed != note", ready)
        provisioner = read(
            "src/lsm-runtime/src/"
            "provisioner.cpp")
        self.assertIn(
            "runtime_ready_persist_log(",
            provisioner)
        self.assertNotIn(
            "\n    lsm::core::"
            "mark_runtime_ready(root_, "
            "vm_);", provisioner)
        # Windows startup logs both
        # registrations; the Run value
        # and the auto-start marker read
        # back; registry writes read
        # back in the helper.
        self.assertIn(
            "shell_association_persist_"
            "log(", self.daemon)
        self.assertIn(
            "auto_start_registry_persist_"
            "log(", self.daemon)
        self.assertIn(
            "return present == enabled;",
            self.daemon)
        shell = read(
            "src/lsm-runtime/src/"
            "shell_integration.cpp")
        self.assertIn(
            "RegQueryValueExA(hKey,",
            shell)
        # Linux: .desktop and mimeapps
        # read back, the Desktop copy
        # counts, import/repair Manager
        # shortcut failures log.
        linux_shell = read(
            "src/lsm-runtime/src/"
            "shell_integration_linux.cpp")
        self.assertIn(
            "landed==generated",
            linux_shell)
        self.assertIn(
            "landed!=entry", linux_shell)
        self.assertIn(
            "landed!=existing",
            linux_shell)
        self.assertIn(
            "ok=write_desktop(desktop_dir()"
            "/file", linux_shell)
        linux = read(
            "src/lsm-runtime/src/"
            "lsmd_linux.cpp")
        self.assertEqual(
            linux.count(
                "manager_shortcut_persist_"
                "log("), 2)
        provisioner_linux = read(
            "src/lsm-runtime/src/"
            "provisioner_linux.cpp")
        self.assertIn(
            "manager_shortcut_persist_"
            "log(", provisioner_linux)
        tests = read(
            "tests/"
            "lsm_internal_save_answers_"
            "tests.cpp")
        self.assertIn("item 256", tests)
        self.assertIn(
            "256. \u2705 Shortcut/registry",
            self.parity)
        self.assertIn(
            "parity item 256", self.docs)

    def test_vm_delete_cleanup_leftovers_logged(self):
        # Parity item 257: deleting a VM
        # discarded every state-cleanup
        # removal (the shared Windows
        # cleanup and the Linux
        # daemon/CLI delete paths), so a
        # record that stayed -- app
        # library, shared-folder
        # config/token, guest SSH config,
        # saved password -- was inherited
        # by a VM recreated under the
        # same name behind the deleted
        # success answer. Removals verify
        # the record is gone; leftovers
        # log/warn the shared line.
        header = read(
            "src/lsm-runtime/include/lsm/"
            "internal_save_answers.hpp")
        self.assertIn(
            "Parity item 257", header)
        self.assertIn(
            "vm_delete_cleanup_leftover_"
            "log(", header)
        cleanup = read(
            "src/lsm-runtime/include/lsm/"
            "vm_delete_state_cleanup.hpp")
        self.assertIn(
            "std::vector<std::string> "
            "vm_delete_state_cleanup(",
            cleanup)
        self.assertIn("remove_checked(", cleanup)
        self.assertIn(
            "remove_all_checked(", cleanup)
        self.assertIn(
            '"saved password"', cleanup)
        self.assertIn(
            '"guest SSH config"', cleanup)
        self.assertIn(
            '"temporary-CSR state"', cleanup)
        # Only the checked helpers remove.
        self.assertEqual(
            cleanup.count(
                "std::filesystem::remove("), 1)
        self.assertEqual(
            cleanup.count(
                "std::filesystem::remove_all("),
            1)
        for src in (self.daemon, self.cli):
            self.assertIn(
                "vm_delete_cleanup_leftover_"
                "log(", src)
        linux = read(
            "src/lsm-runtime/src/"
            "lsmd_linux.cpp")
        linux_cli = read(
            "src/lsm-runtime/src/"
            "lsm_cli_linux.cpp")
        for src in (linux, linux_cli):
            self.assertIn(
                "vm_delete_cleanup_leftover_"
                "log(", src)
            self.assertIn("delete_gone(", src)
            self.assertIn(
                '"app registry"', src)
            self.assertIn(
                '"guest SSH config"', src)
        self.assertIn('"WebDAV token"', linux)
        tests = read(
            "tests/"
            "lsm_internal_save_answers_"
            "tests.cpp")
        self.assertIn("item 257", tests)
        self.assertIn(
            "257. \u2705 VM-delete cleanup",
            self.parity)
        self.assertIn(
            "parity item 257", self.docs)

    def test_marker_lifecycle_failures_logged(self):
        # Parity item 258: the one-shot
        # marker lifecycle discarded its
        # results -- the setup lock
        # write/removal, the post-setup
        # setup-cleaned/compact-pending
        # markers, clearing the compact
        # request (success and give-up)
        # and the compact-last note, the
        # apps/remove hidden-apps append
        # and icon-cache removals, the
        # lsm-installing checkpoint
        # write/removals, and the
        # saved-password cleanup (pending
        # record, stale saved password).
        # Writes close and read back,
        # removals verify the record is
        # gone, failures log/answer the
        # shared line naming the record
        # and VM.
        header = read(
            "src/lsm-runtime/include/lsm/"
            "internal_save_answers.hpp")
        self.assertIn("Parity item 258", header)
        for fn in ("setup_lock_persist_log(",
                   "setup_lock_clear_log(",
                   "post_setup_marker_persist_"
                   "log(",
                   "compact_pending_clear_log(",
                   "compact_last_persist_log(",
                   "hidden_apps_record_log(",
                   "app_icon_cache_clear_log(",
                   "install_checkpoint_persist_"
                   "log(",
                   "install_checkpoint_clear_"
                   "log(",
                   "password_pending_clear_"
                   "error(",
                   "stale_saved_password_clear_"
                   "log("):
            self.assertIn(fn, header)
        lock = read(
            "src/lsm-runtime/include/lsm/"
            "setup_lock.hpp")
        self.assertIn(
            "inline bool write_setup_lock(",
            lock)
        self.assertIn(
            "inline bool remove_own_setup_"
            "lock(",
            lock)
        provisioner = read(
            "src/lsm-runtime/src/"
            "provisioner.cpp")
        for needle in ("setup_lock_persist_log(",
                       "setup_lock_clear_log(",
                       "clear_installing_marker()",
                       "install_checkpoint_persist_"
                       "log(",
                       "stale_saved_password_"
                       "clear_log("):
            self.assertIn(needle, provisioner)
        # Only the checked helper removes
        # the checkpoint.
        self.assertEqual(
            provisioner.count(
                'fs::remove(vm_dir_ + '
                '"\\\\lsm-installing"'),
            0)
        streamer = read(
            "src/lsm-runtime/src/"
            "window_streamer.cpp")
        self.assertIn(
            "post_setup_marker_persist_log(",
            streamer)
        self.assertNotIn(
            "std::ofstream(cleaned)",
            streamer)
        self.assertNotIn(
            "std::ofstream(compact_pending)",
            streamer)
        for needle in ("compact_pending_clear_"
                       "log(",
                       "compact_last_persist_log(",
                       "hidden_apps_record_log(",
                       "app_icon_cache_clear_log("):
            self.assertIn(needle, self.daemon)
        password = read(
            "src/lsm-runtime/src/"
            "runtime_password.cpp")
        self.assertIn(
            "clear_pending_password_record(",
            password)
        self.assertIn(
            "password_pending_clear_error(",
            password)
        tests = read(
            "tests/"
            "lsm_internal_save_answers_"
            "tests.cpp")
        self.assertIn("item 258", tests)
        self.assertIn(
            "258. \u2705 One-shot marker",
            self.parity)
        self.assertIn(
            "parity item 258", self.docs)

    def test_webdav_mutations_verify_landed(self):
        # Parity item 259: WebDAV PUT/
        # DELETE/MOVE/COPY/MKCOL
        # answered success without
        # verifying the state landed
        # (see header). Both servers
        # decide through the shared
        # verdicts.
        header = read(
            "src/lsm-runtime/include/lsm/"
            "webdav_mutation_answers.hpp")
        self.assertIn("Parity item 259", header)
        for fn in ("webdav_put_persisted(",
                   "webdav_delete_status(",
                   "webdav_overwrite_ready(",
                   "webdav_mkcol_status("):
            self.assertIn(fn, header)
        for path in (
                "src/lsm-runtime/src/"
                "webdav_server.cpp",
                "src/lsm-runtime/src/"
                "webdav_server_linux.cpp"):
            src = read(path)
            for fn in ("webdav_put_persisted(",
                       "webdav_delete_status(",
                       "webdav_overwrite_ready(",
                       "webdav_mkcol_status("):
                self.assertIn(fn, src, path)
            self.assertNotIn(
                "remove_all(dtarget,ec);ec.clear()",
                src)
            self.assertNotIn(
                "remove_all(d.path, ec);\n"
                "                    ec.clear();",
                src)
        linux = read(
            "src/lsm-runtime/src/"
            "webdav_server_linux.cpp")
        self.assertNotIn(
            "create_directories(target,ec)",
            linux)
        self.assertNotIn(
            "remove_all(target,ec)>0", linux)
        tests = read(
            "tests/"
            "lsm_webdav_mutation_answers_"
            "tests.cpp")
        self.assertIn("item 259", tests)
        self.assertIn(
            "259. \u2705 WebDAV write",
            self.parity)
        self.assertIn(
            "parity item 259", self.docs)

    def test_secret_files_tightened_and_verified(self):
        # Parity item 260: Linux chmod
        # 0600/0700 results for the
        # fresh payload password/
        # kcpassword, the private guest
        # SSH key, the repair key and
        # both WebDAV tokens were
        # discarded, existing tokens
        # were never re-tightened, and
        # Windows tokens/payload/saved
        # password relied on inherited
        # ACLs. Both OSes tighten and
        # verify through the shared
        # helper; payload failure erases
        # the plaintext and stops setup.
        header = read(
            "src/lsm-runtime/include/lsm/"
            "secret_file_answers.hpp")
        self.assertIn("Parity item 260", header)
        for fn in ("secret_mode_tightened(",
                   "secret_permissions_log(",
                   "secret_permissions_error("):
            self.assertIn(fn, header)
        helper = read(
            "src/lsm-runtime/include/lsm/"
            "secret_file.hpp")
        self.assertIn("tighten_secret_path(", helper)
        self.assertIn(
            "restrict_to_current_account", helper)
        self.assertIn("secret_mode_tightened(", helper)
        fresh = read(
            "src/lsm-runtime/src/"
            "fresh_install_linux.cpp")
        self.assertIn("tighten_secret_path(p, mode)", fresh)
        self.assertIn("secure_erase_file(p)", fresh)
        self.assertIn(
            'secret_permissions_error("offline payload folder")',
            fresh)
        self.assertIn(
            'secret_permissions_error("private guest SSH key")',
            fresh)
        self.assertNotIn("chmod_best_effort(payload_dir", fresh)
        self.assertNotIn("chmod_best_effort(key", fresh)
        repair = read(
            "src/lsm-runtime/src/"
            "provisioner_linux.cpp")
        self.assertIn("tighten_secret_path(payload,0700,true)",
                      repair)
        self.assertIn("tighten_secret_path(key,0600)", repair)
        self.assertNotIn("::chmod(key.c_str(),0600)", repair)
        self.assertNotIn("::chmod(payload.c_str(),0700)", repair)
        linux_daemon = read(
            "src/lsm-runtime/src/lsmd_linux.cpp")
        self.assertIn("tighten_token(p,", linux_daemon)
        self.assertNotIn("::chmod(p.c_str(),0600)",
                         linux_daemon)
        windows_daemon = read(
            "src/lsm-runtime/src/lsmd.cpp")
        self.assertIn("secret_permissions_log(", windows_daemon)
        self.assertIn("tighten_secret_path(", windows_daemon)
        provisioner = read(
            "src/lsm-runtime/src/provisioner.cpp")
        self.assertIn(
            'secret_permissions_error("saved password")',
            provisioner)
        self.assertIn(
            'secret_permissions_error("offline payload password")',
            provisioner)
        password = read(
            "src/lsm-runtime/src/runtime_password.cpp")
        self.assertIn("tighten_secret_path(pending, 0600)",
                      password)
        self.assertIn("secret_permissions_error(", password)
        tests = read(
            "tests/"
            "lsm_secret_file_answers_"
            "tests.cpp")
        self.assertIn("item 260", tests)
        self.assertIn(
            "260. \u2705 Secret files",
            self.parity)
        self.assertIn(
            "parity item 260", self.docs)

    def test_app_library_save_verified(self):
        # Parity item 261: AppRegistry::save
        # threw on a blocked parent, truncated
        # the library in place and returned
        # true unchecked after write/close;
        # the Windows install job discarded
        # the result and claimed installed.
        header = read(
            "src/lsm-runtime/include/lsm/"
            "app_library_save_answers.hpp")
        self.assertIn("Parity item 261", header)
        for fn in ("app_library_save_persisted(",
                   "app_library_save_error("):
            self.assertIn(fn, header)
        self.assertIn('"could not save app registry"', header)
        registry = read(
            "src/lsm-runtime/src/app_registry.cpp")
        self.assertIn("app_library_save_persisted(", registry)
        self.assertIn("internal_save_readback_matches(json, back.str())",
                      registry)
        self.assertNotIn(
            "std::filesystem::create_directories("
            "std::filesystem::path(storage_file_).parent_path())",
            registry)
        installer = read(
            "src/lsm-runtime/src/app_installer.cpp")
        self.assertIn("if (!registry_.save())", installer)
        self.assertIn("fail(app_library_save_error())", installer)
        self.assertNotIn("            registry_.save();", installer)
        tests = read(
            "tests/"
            "lsm_app_library_save_answers_"
            "tests.cpp")
        self.assertIn("item 261", tests)
        self.assertIn(
            "261. \u2705 The app library save",
            self.parity)
        self.assertIn(
            "parity item 261", self.docs)

    def test_app_staging_copy_verified(self):
        # Parity item 262: register_app
        # discarded the fs/Applications
        # staging copy result and still
        # registered, and the no-app error
        # claimed the original was staged
        # even when the copy had failed.
        header = read(
            "src/lsm-runtime/include/lsm/"
            "app_staging_answers.hpp")
        self.assertIn("Parity item 262", header)
        for fn in ("app_staging_copy_landed(",
                   "app_staging_copy_error(",
                   "app_staging_no_app_error("):
            self.assertIn(fn, header)
        self.assertIn(
            '"Could not stage " + filename +',
            header)
        self.assertIn(
            "original in fs/Applications for ",
            header)
        registry = read(
            "src/lsm-runtime/src/app_registry.cpp")
        self.assertIn("app_staging_copy_landed(", registry)
        self.assertIn(
            "err = app_staging_copy_error(", registry)
        self.assertIn(
            "app_staging_no_app_error()", registry)
        self.assertNotIn(
            'fs::create_directories('
            'lsm::core::resolve_lsm_root() + '
            '"/fs/Applications", copy_ec);',
            registry)
        tests = read(
            "tests/"
            "lsm_app_staging_answers_"
            "tests.cpp")
        self.assertIn("item 262", tests)
        self.assertIn(
            "262. \u2705 register_app",
            self.parity)
        self.assertIn(
            "parity item 262", self.docs)

    def test_template_save_copy_verified(self):
        # Parity item 263: the template
        # save copy printed the saved line
        # and exited 0 over a
        # non-terminating Copy-Item
        # failure, so the legacy job
        # completed successfully over a
        # stale or half-copied template.
        header = read(
            "src/lsm-runtime/include/lsm/"
            "template_save_answers.hpp")
        self.assertIn("Parity item 263", header)
        for text in (
                "$ErrorActionPreference='Stop'",
                "Copy-Item -LiteralPath ",
                "macos-base.qcow2",
                "disk copy did not land",
                "NVRAM copy did not land",
                "Move-Item -LiteralPath ",
                "Reusable runtime template ",
                "save failed: ",
                "exit 1"):
            self.assertIn(text, header)
        # The old unconditional saved line
        # straight after the second
        # Copy-Item is gone; the saved
        # claim follows the verified move.
        self.assertNotIn(
            '" -Force; Write-Host \'Reusable "',
            header)
        self.assertLess(
            header.index("Move-Item -LiteralPath "),
            header.index('"saved to " +'))
        tests = read(
            "tests/"
            "lsm_template_save_answers_"
            "tests.cpp")
        self.assertIn("item 263", tests)
        self.assertIn(
            "263. \u2705 The template save copy",
            self.parity)
        self.assertIn(
            "parity item 263", self.docs)

    def test_legacy_payload_writes_verified(self):
        # Parity item 264: make_payload
        # streamed authorized_keys,
        # password and kcpassword (plus a
        # minted saved password and a
        # re-derived SSH public key)
        # unchecked; item 260 tightening
        # succeeds on an empty file, so a
        # failed write still answered
        # payload success.
        header = read(
            "src/lsm-runtime/include/lsm/"
            "payload_write_answers.hpp")
        self.assertIn("Parity item 264", header)
        for fn in ("payload_write_landed(",
                   "payload_write_error("):
            self.assertIn(fn, header)
        self.assertIn(
            '"Could not write the setup "',
            header)
        self.assertIn(
            '#include "lsm/'
            'payload_write_answers.hpp"',
            self.provisioner)
        self.assertIn(
            "payload_write_landed(good, "
            "read_all(path) == data)",
            self.provisioner)
        for name in ('"authorized_keys"',
                     '"password"',
                     '"kcpassword"',
                     '"id_ed25519.pub"',
                     '"saved password"'):
            self.assertIn(name, self.provisioner)
        # The old unchecked streams are
        # gone.
        self.assertNotIn(
            'std::ofstream(dir + "\\\\password"',
            self.provisioner)
        self.assertNotIn(
            'std::ofstream(pwfile, '
            'std::ios::binary | '
            'std::ios::trunc) << pw;',
            self.provisioner)
        tests = read(
            "tests/"
            "lsm_payload_write_answers_"
            "tests.cpp")
        self.assertIn("item 264", tests)
        self.assertIn(
            "264. \u2705 The legacy payload writes",
            self.parity)
        self.assertIn(
            "parity item 264", self.docs)

    def test_nested_container_extract_failure_named(self):
        # Parity item 265: register_app's
        # nested-container stages discarded
        # the run_7z result, so a corrupt
        # nested container (a .pkg inside a
        # .dmg, a Payload inside a .pkg)
        # left an empty stage and the import
        # answered the no-.app-inside error
        # instead of naming the extraction
        # failure.
        header = read(
            "src/lsm-runtime/include/lsm/"
            "app_extract_answers.hpp")
        self.assertIn("Parity item 265", header)
        for fn in ("app_extract_failed(",
                   "app_extract_error(",
                   "app_extract_nested_error("):
            self.assertIn(fn, header)
        self.assertIn(
            '"Failed to extract nested archive "',
            header)
        self.assertIn(
            '"Archive extractor not found "',
            header)
        registry = read(
            "src/lsm-runtime/src/app_registry.cpp")
        self.assertIn(
            '#include "lsm/'
            'app_extract_answers.hpp"',
            registry)
        self.assertIn(
            "app_extract_failed(rc, "
            "extract_dir_empty(extract_dir))",
            registry)
        self.assertIn(
            "const int stage_rc = run_7z(",
            registry)
        self.assertIn(
            "nested_extract_error = "
            "app_extract_nested_error(",
            registry)
        # The discarded nested result is
        # gone.
        self.assertNotIn(
            "                    run_7z("
            "next_containers[i].string(), "
            "stage_dir);",
            registry)
        tests = read(
            "tests/"
            "lsm_app_staging_answers_"
            "tests.cpp")
        self.assertIn("item 265", tests)
        self.assertIn(
            "265. \u2705 register_app",
            self.parity)
        self.assertIn(
            "parity item 265", self.docs)

    def test_guest_ssh_config_save_verified(self):
        # Parity item 266: the per-VM guest
        # SSH config save returned the
        # pre-close stream state, never read
        # the file back, and the
        # provisioners discarded the result
        # at every finishing site, so setup
        # finished ready over a missing or
        # stale SSH route.
        header = read(
            "src/lsm-runtime/include/lsm/"
            "guest_ssh_save_answers.hpp")
        self.assertIn("Parity item 266", header)
        for fn in ("guest_ssh_config_save_landed(",
                   "guest_ssh_config_persist_log("):
            self.assertIn(fn, header)
        self.assertIn(
            '"could not persist the guest "',
            header)
        registry = read(
            "src/lsm-runtime/src/app_registry.cpp")
        self.assertIn(
            '#include "lsm/'
            'guest_ssh_save_answers.hpp"',
            registry)
        self.assertIn(
            "guest_ssh_config_save_landed(stream_good,",
            registry)
        self.assertIn(
            "parse_guest_ssh_file(file, back)",
            registry)
        # The old pre-close return is gone.
        self.assertNotIn(
            "        if (!f) return false;\n"
            "    }\n"
            "    fs::permissions(file,",
            registry)
        # Every finishing site logs instead
        # of discarding: three on Windows,
        # three on Linux.
        self.assertEqual(
            self.provisioner.count(
                "guest_ssh_config_persist_log("),
            3)
        linux = read(
            "src/lsm-runtime/src/"
            "provisioner_linux.cpp")
        self.assertEqual(
            linux.count(
                "guest_ssh_config_persist_log("),
            3)
        self.assertNotIn(
            "        save_guest_ssh_config(root_, vm_,",
            self.provisioner)
        tests = read(
            "tests/"
            "lsm_guest_app_sync_tests.cpp")
        self.assertIn("item 266", tests)
        self.assertIn(
            "266. \u2705 The guest SSH config save",
            self.parity)
        self.assertIn(
            "parity item 266", self.docs)

    def test_cpu_pinning_save_verified(self):
        # Parity item 267: the Windows
        # cpu-pinning save returned the
        # pre-close stream state and never
        # read the file back, so a failed
        # flush answered saved and the
        # parse default (on) silently
        # reverted a lost "off" at the next
        # start. The Linux settings save
        # already reads back.
        header = read(
            "src/lsm-runtime/include/lsm/"
            "cpu_pinning.hpp")
        self.assertIn("Parity item 267", header)
        self.assertIn(
            "cpu_pinning_persisted(", header)
        lsmd = read("src/lsm-runtime/src/lsmd.cpp")
        self.assertIn(
            "lsm::runtime::cpu_pinning_persisted(",
            lsmd)
        # The old pre-close return is gone.
        self.assertNotIn(
            "out << lsm::runtime::"
            "cpu_pinning_serialize(enabled);\n"
            "        return static_cast<bool>(out);",
            lsmd)
        # The failure answer is unchanged.
        self.assertIn(
            '"could not save CPU pinning"', lsmd)
        tests = read(
            "tests/lsm_cpu_pinning_tests.cpp")
        self.assertIn("item 267", tests)
        self.assertIn(
            "267. \u2705 The CPU pinning save",
            self.parity)
        self.assertIn(
            "parity item 267", self.docs)

    def test_unit_test_asserts_active_in_release(self):
        # Parity item 268: CI builds Release on both OSes, where
        # NDEBUG compiled every assert() in the unit tests out --
        # including side-effecting calls inside assert(...),
        # which then never ran (item 262's register_app chain
        # included, found by item 265). Test targets only now
        # undefine NDEBUG; product Release flags are untouched,
        # and a canary fails if NDEBUG reaches a test again.
        cmake = read("tests/CMakeLists.txt")
        self.assertIn("Parity item 268", cmake)
        self.assertIn("function(lsm_enable_test_asserts)", cmake)
        self.assertIn("BUILDSYSTEM_TARGETS", cmake)
        self.assertIn(
            "target_compile_options(${_lsm_target} "
            "PRIVATE /UNDEBUG)", cmake)
        self.assertIn(
            "target_compile_options(${_lsm_target} "
            "PRIVATE -UNDEBUG)", cmake)
        # Both OS sections apply it: the Linux section returns
        # early, the Windows section runs to the end of file.
        self.assertEqual(cmake.count("lsm_enable_test_asserts()"), 2)
        self.assertEqual(
            cmake.count(
                "add_executable(lsm_assert_active_tests "
                "lsm_assert_active_tests.cpp)"), 2)
        # Product code must not gain the undefine.
        root_cmake = read("CMakeLists.txt")
        self.assertNotIn("UNDEBUG", root_cmake)
        canary = read("tests/lsm_assert_active_tests.cpp")
        self.assertIn("item 268", canary)
        self.assertIn("#ifdef NDEBUG", canary)
        self.assertIn("assert(bump());", canary)
        self.assertIn(
            "268. \u2705 The unit tests actually run",
            self.parity)
        self.assertIn("parity item 268", self.docs)

    def test_whpx_probe_tolerates_crlf_output(self):
        # Parity item 251: QEMU prints CRLF on Windows and .NET
        # regex $ anchors before \n only, so (?m)^whpx$ never
        # matched "whpx\r" in captured -accel help output. A
        # fully built, placed runtime threw "placed QEMU has no
        # whpx accelerator" in build-wsm-runtime.ps1 (G83 setup
        # re-run, 2026-12-29) and Test-RuntimePlaced judged the
        # placed runtime missing on every setup run, rebuilding
        # and failing verification in a loop. Both anchors must
        # tolerate the \r. Python re has the same $ semantics
        # (before \n, not before \r), so the extracted pattern
        # can be exercised directly.
        build_runtime = read("scripts/build-wsm-runtime.ps1")
        for body in (build_runtime, self.setup):
            self.assertIn('"(?m)^whpx\\r?$"', body)
            self.assertNotIn('"(?m)^whpx$"', body)
        pattern = re.compile(r"(?m)^whpx\r?$")
        crlf = ("Accelerators supported in QEMU binary:\r\n"
                "tcg\r\nwhpx\r\n")
        self.assertRegex(crlf, pattern)
        self.assertRegex(crlf.replace("\r\n", "\n"), pattern)
        self.assertNotRegex("tcg\r\nwhpx2\r\n", pattern)
        self.assertNotRegex("tcg\r\nxwhpx\r\n", pattern)
        # Audit pin: no (?m) pattern in scripts/*.ps1 may end in
        # a bare $ anchor again -- captured Windows output is
        # CRLF, so a multiline $ needs the \r? guard.
        for script in sorted((ROOT / "scripts").glob("*.ps1")):
            text = script.read_text(encoding="utf-8-sig")
            for literal in re.findall(r'"(\(\?m\)[^"]*)"', text):
                if literal.endswith("$"):
                    self.assertTrue(
                        literal.endswith("\\r?$"),
                        "%s: multiline anchor %r is not "
                        "CRLF-tolerant" % (script.name, literal))
        self.assertIn(
            "251. \u2705 The placed-QEMU whpx",
            self.parity)
        self.assertIn(
            "parity item 251", self.docs)


if __name__ == "__main__":
    unittest.main()
