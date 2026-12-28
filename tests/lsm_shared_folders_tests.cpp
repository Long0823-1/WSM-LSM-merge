// Shared-folder configuration layer (shared Linux/Windows code).
#include "lsm/shared_folder_cleanup.hpp"
#include "lsm/vm_delete_cleanup.hpp"
#include "lsm/vm_delete_state_cleanup.hpp"
#include "lsm/picker_autoboot.hpp"
#include "lsm/share_cli.hpp"
#include "lsm/shared_folders_linux.hpp"
#include <filesystem>
#include <fstream>
#include <iostream>
namespace fs = std::filesystem;
static int failures = 0;
#define CHECK(x) do { if (!(x)) { std::cerr << "FAIL " << __LINE__ << ": " #x "\n"; ++failures; } } while (0)
int main() {
  std::error_code ec;
  fs::path base = fs::temp_directory_path(ec) / "wsm-shared-folders-tests";
  fs::remove_all(base, ec);
  fs::path root = base / "root", docs = base / "My Docs";
  fs::create_directories(root / "runtime" / "reims-ctl" / "vms", ec);
  fs::create_directories(docs, ec);
  using namespace lsm::runtime;
  std::vector<SharedFolder> folders;
  SharedFolder added; std::string err;
  CHECK(add_shared_folder(folders, root.string(), docs.string(), true, added, err));
  CHECK(added.read_only);
  CHECK(save_shared_folders(root.string(), "Tahoe", folders, err));
  auto loaded = load_shared_folders(root.string(), "Tahoe");
  CHECK(loaded.size() == 1);
  if (loaded.size() == 1) {
    std::error_code eq_ec;
    CHECK(fs::equivalent(loaded[0].host_path, docs, eq_ec));
    CHECK(loaded[0].read_only);
    CHECK(loaded[0].exists);
  }
  // Per-VM isolation and rejection rules.
  CHECK(load_shared_folders(root.string(), "GoldenGate").empty());
  std::string canon;
  CHECK(!validate_shared_folder_path(root.string(), "relative", canon, err));
  CHECK(!validate_shared_folder_path(
      root.string(), (root / "runtime" / "reims-ctl" / "vms").string(), canon, err));
  CHECK(remove_shared_folder(folders, added.id));
  CHECK(folders.empty());

  // ---- Daemon API (shared Linux/Windows helper) ----
  // The status/error/message JSON is byte-identical to what the
  // Linux daemon returned before the helper was shared.
  {
    fs::create_directories(root / "runtime" / "reims-ctl" / "vms" / "Tahoe",
                           ec);
    // The config-layer checks above left a saved folder; reset it.
    CHECK(save_shared_folders(root.string(), "Tahoe", {}, err));
    CHECK(shared_folders_status_json("Tahoe", {}, false, false) ==
          "{\"ok\":true,\"vm_name\":\"Tahoe\",\"running\":false,"
          "\"mounted\":false,\"guest_path\":\"~/Linux\",\"folders\":[]}");
    CHECK(shared_folders_error_json("invalid VM name") ==
          "{\"ok\":false,\"error\":\"invalid VM name\"}");

    SharedFoldersApiContext ctx;
    ctx.root = root.string();
    ctx.default_vm = "Tahoe";
    ctx.single_vm = true;  // the Windows daemon
    bool running = false, mounted = false;
    int changes = 0;
    std::string picked;
    ctx.vm_exists = [&](const std::string& n) {
      return fs::is_directory(root / "runtime" / "reims-ctl" / "vms" / n);
    };
    ctx.running = [&](const std::string&) { return running; };
    ctx.mounted = [&](const std::string&) { return mounted; };
    ctx.pick_folder = [&] { return picked; };
    ctx.on_change = [&](const std::string&, bool) { ++changes; };
    int code = 0;

    std::string body = shared_folders_api_response(
        ctx, "GET", "/api/vm/shared-folders", "name=Tahoe", "", code);
    CHECK(code == 200);
    CHECK(body ==
          "{\"ok\":true,\"vm_name\":\"Tahoe\",\"running\":false,"
          "\"mounted\":false,\"guest_path\":\"~/Linux\",\"folders\":[]}");

    // Another existing VM (single-VM daemon): its saved config is
    // readable/writable, but running/mounted stay false even when
    // the served VM is running -- nothing is served into the wrong
    // guest. An invalid name is a 400, a missing VM a 404 (both
    // daemons), other methods 405.
    fs::create_directories(
        root / "runtime" / "reims-ctl" / "vms" / "GoldenGate", ec);
    running = true;
    mounted = true;
    body = shared_folders_api_response(ctx, "GET", "/api/vm/shared-folders",
                                       "name=GoldenGate", "", code);
    CHECK(code == 200);
    CHECK(body ==
          "{\"ok\":true,\"vm_name\":\"GoldenGate\",\"running\":false,"
          "\"mounted\":false,\"guest_path\":\"~/Linux\",\"folders\":[]}");
    running = false;
    mounted = false;
    body = shared_folders_api_response(ctx, "GET", "/api/vm/shared-folders",
                                       "name=..%2Fevil", "", code);
    CHECK(code == 400);
    CHECK(body == "{\"ok\":false,\"error\":\"invalid VM name\"}");
    body = shared_folders_api_response(ctx, "GET", "/api/vm/shared-folders",
                                       "name=NoSuchVm", "", code);
    CHECK(code == 404);
    CHECK(body == "{\"ok\":false,\"error\":\"VM not found: NoSuchVm\"}");
    body = shared_folders_api_response(ctx, "PUT", "/api/vm/shared-folders",
                                       "name=Tahoe", "", code);
    CHECK(code == 405);
    CHECK(body == "{\"ok\":false,\"error\":\"method not allowed\"}");

    // Add (read-only) while stopped: exact Linux message, on_change
    // fired, folder persisted and listed with its guest path.
    std::string add_body = "{\"path\":\"" + docs.string() +
                           "\",\"read_only\":true}";
    // JSON-escape backslashes for the Windows path form.
    for (size_t i = 0; (i = add_body.find('\\', i)) != std::string::npos;
         i += 2)
      add_body.insert(i, "\\");
    body = shared_folders_api_response(
        ctx, "POST", "/api/vm/shared-folders/add", "name=Tahoe", add_body,
        code);
    CHECK(code == 200);
    CHECK(changes == 1);
    CHECK(body.find("\"message\":\"Shared folders saved; they mount at "
                    "~/Linux when this VM starts.\"") != std::string::npos);
    CHECK(body.find("\"guest_path\":\"~/Linux/My-Docs\"") !=
          std::string::npos);
    CHECK(body.find("\"read_only\":true") != std::string::npos);
    auto after_add = load_shared_folders(root.string(), "Tahoe");
    CHECK(after_add.size() == 1);

    // Running + mounted status reflects the callbacks.
    running = true;
    mounted = true;
    body = shared_folders_api_response(ctx, "GET", "/api/vm/shared-folders",
                                       "", "", code);
    CHECK(code == 200);
    CHECK(body.find("\"running\":true,\"mounted\":true") !=
          std::string::npos);

    // Pick with no choice is the Linux 409; with a choice it adds.
    picked.clear();
    body = shared_folders_api_response(
        ctx, "POST", "/api/vm/shared-folders/pick", "name=Tahoe",
        "{\"path\":\"\",\"read_only\":false}", code);
    CHECK(code == 409);
    CHECK(body == "{\"ok\":false,\"error\":\"No folder was chosen.\"}");
    fs::path pics = base / "Pics";
    fs::create_directories(pics, ec);
    picked = pics.string();
    body = shared_folders_api_response(
        ctx, "POST", "/api/vm/shared-folders/pick", "name=Tahoe",
        "{\"path\":\"\",\"read_only\":false}", code);
    CHECK(code == 200);
    CHECK(body.find("\"message\":\"Shared folders updated; mounting in "
                    "macOS at ~/Linux.\"") != std::string::npos);
    CHECK(load_shared_folders(root.string(), "Tahoe").size() == 2);

    // Remove by JSON id and by bare body id; unknown id is a 404.
    body = shared_folders_api_response(
        ctx, "POST", "/api/vm/shared-folders/remove", "name=Tahoe",
        "{\"id\":\"Pics\"}", code);
    CHECK(code == 200);
    body = shared_folders_api_response(
        ctx, "POST", "/api/vm/shared-folders/remove", "name=Tahoe",
        "My-Docs", code);
    CHECK(code == 200);
    CHECK(load_shared_folders(root.string(), "Tahoe").empty());
    body = shared_folders_api_response(
        ctx, "POST", "/api/vm/shared-folders/remove", "name=Tahoe",
        "{\"id\":\"nope\"}", code);
    CHECK(code == 404);
    CHECK(body ==
          "{\"ok\":false,\"error\":\"shared folder not found\"}");
    // Add/remove for the other VM: saved-only (exact Linux
    // not-running message even while the served VM runs), persisted
    // in that VM's config, current VM untouched, on_change told the
    // VM name so the Windows daemon can skip serving it.
    running = true;
    mounted = true;
    const int changes_before = changes;
    body = shared_folders_api_response(
        ctx, "POST", "/api/vm/shared-folders/add", "name=GoldenGate",
        add_body, code);
    CHECK(code == 200);
    CHECK(changes == changes_before + 1);
    CHECK(body.find("\"message\":\"Shared folders saved; they mount at "
                    "~/Linux when this VM starts.\"") != std::string::npos);
    CHECK(body.find("\"running\":false,\"mounted\":false") !=
          std::string::npos);
    CHECK(load_shared_folders(root.string(), "GoldenGate").size() == 1);
    CHECK(load_shared_folders(root.string(), "Tahoe").empty());
    body = shared_folders_api_response(
        ctx, "POST", "/api/vm/shared-folders/remove", "name=GoldenGate",
        "{\"id\":\"My-Docs\"}", code);
    CHECK(code == 200);
    CHECK(load_shared_folders(root.string(), "GoldenGate").empty());
    running = false;
    mounted = false;
  }

  // ---- WebDAV share mapping (Windows server) ----
  {
    std::vector<SharedFolderMount> mounts = {
        {"home", base.string(), false},
        {"my-docs", docs.string(), true},
    };
    SharedFolderWebDavTarget t;
    CHECK(shared_folder_webdav_map(mounts, "/Linux/", t) && t.root);
    CHECK(shared_folder_webdav_map(mounts, "", t) && t.root);
    CHECK(shared_folder_webdav_map(mounts, "/Linux/my-docs", t));
    CHECK(!t.root && t.read_only && t.share_name == "my-docs");
    CHECK(shared_folder_webdav_map(mounts, "/home/root-file.txt", t));
    CHECK(!t.read_only && t.segs.size() == 2);
    CHECK(shared_folder_webdav_map(mounts, "/Linux/my-docs/.DS_Store", t) &&
          t.litter);
    CHECK(!shared_folder_webdav_map(mounts, "/Linux/unknown", t));
    CHECK(!shared_folder_webdav_map(mounts, "/Linux/my-docs/../home", t));
    CHECK(!shared_folder_webdav_map(mounts, "/Linux/my-docs/a\\b", t));
#ifndef _WIN32
    // A symlink inside a share must not escape it.
    fs::path outside = base / "outside";
    fs::create_directories(outside, ec);
    std::error_code link_ec;
    fs::create_directory_symlink(outside, docs / "escape", link_ec);
    if (!link_ec) {
      CHECK(!shared_folder_webdav_map(mounts, "/Linux/my-docs/escape", t));
      CHECK(!shared_folder_webdav_map(
          mounts, "/Linux/my-docs/escape/secret.txt", t));
      fs::remove(docs / "escape", ec);
    }
#endif
  }

  // ---- VM-delete cleanup (parity item 65) ----
  // Deleting a VM removes exactly its shared-folder config and
  // WebDAV token; a recreated same-name VM inherits neither.
  {
    CHECK(webdav_token_path("C:\\WSM", "Tahoe") ==
          "C:\\WSM\\runtime\\config\\webdav-token-Tahoe.txt");
    CHECK(webdav_token_path("", "Tahoe").empty());
    CHECK(webdav_token_path("C:\\WSM", "..\\evil").empty());
    const auto paths = shared_folder_cleanup_paths("C:\\WSM", "Tahoe");
    CHECK(paths.size() == 2);
    if (paths.size() == 2) {
      CHECK(paths[0] ==
            "C:\\WSM\\runtime\\config\\shared-folders-Tahoe.conf");
      CHECK(paths[1] ==
            "C:\\WSM\\runtime\\config\\webdav-token-Tahoe.txt");
    }
    // Another VM's files are never in the cleanup set.
    const auto other = shared_folder_cleanup_paths("C:\\WSM", "GoldenGate");
    CHECK(other.size() == 2 &&
          other[0].find("Tahoe") == std::string::npos &&
          other[1].find("Tahoe") == std::string::npos);
    // A VM name is data, not a path: nothing may escape the
    // config directory through delete.
    CHECK(shared_folder_cleanup_paths("C:\\WSM", "..\\..\\evil").empty());
    CHECK(shared_folder_cleanup_paths("C:\\WSM", "a/b").empty());
    CHECK(shared_folder_cleanup_paths("C:\\WSM", "").empty());
    CHECK(shared_folder_cleanup_paths("", "Tahoe").empty());
    // Serving stops only for the pinned served VM; deleting a
    // saved-only VM leaves the served shares alone.
    CHECK(shared_folder_serving_stops("Tahoe", "Tahoe"));
    CHECK(!shared_folder_serving_stops("GoldenGate", "Tahoe"));
    CHECK(!shared_folder_serving_stops("..\\evil", "..\\evil"));
    CHECK(!shared_folder_serving_stops("", ""));
  }

  // ---- VM-delete identity cleanup (parity item 66) ----
  // Deleting a VM removes exactly its guest-ssh config,
  // fresh-install state and temporary-CSR state; a recreated
  // same-name VM inherits none of them.
  {
    const auto paths =
        vm_delete_identity_cleanup_paths("C:\\WSM", "Tahoe");
    CHECK(paths.size() == 3);
    if (paths.size() == 3) {
      CHECK(paths[0] ==
            "C:\\WSM\\runtime\\config\\guest-ssh-Tahoe.conf");
      CHECK(paths[1] ==
            "C:\\WSM\\runtime\\config\\fresh-install-Tahoe.state");
      CHECK(paths[2] ==
            "C:\\WSM\\runtime\\config\\sip\\Tahoe.conf");
    }
    // Another VM's files are never in the cleanup set.
    const auto other =
        vm_delete_identity_cleanup_paths("C:\\WSM", "GoldenGate");
    CHECK(other.size() == 3 &&
          other[0].find("Tahoe") == std::string::npos &&
          other[1].find("Tahoe") == std::string::npos &&
          other[2].find("Tahoe") == std::string::npos);
    // A VM name is data, not a path: nothing may escape the
    // config directory through delete.
    CHECK(vm_delete_identity_cleanup_paths("C:\\WSM", "..\\..\\evil")
              .empty());
    CHECK(vm_delete_identity_cleanup_paths("C:\\WSM", "a/b").empty());
    CHECK(vm_delete_identity_cleanup_paths("C:\\WSM", "").empty());
    CHECK(vm_delete_identity_cleanup_paths("", "Tahoe").empty());
    // The runtime-ready marker goes only with the VM it names;
    // a legacy marker with no vm field was lsm-default's alone.
    CHECK(runtime_ready_marker_removable_on_delete("Tahoe", "Tahoe"));
    CHECK(!runtime_ready_marker_removable_on_delete("Tahoe",
                                                    "GoldenGate"));
    CHECK(runtime_ready_marker_removable_on_delete("",
                                                   "lsm-default"));
    CHECK(!runtime_ready_marker_removable_on_delete("", "Tahoe"));
    CHECK(!runtime_ready_marker_removable_on_delete("Tahoe",
                                                    "..\\evil"));
    CHECK(!runtime_ready_marker_removable_on_delete("", ""));
  }

  // ---- VM delete CLI contract (parity item 78) ----
  // The Windows CLI parses like Linux: --confirm/--stop only,
  // unknown arguments refused (never silently ignored, which
  // is how --stop used to vanish), the type-the-name prompt
  // only on a terminal, the daemon body Linux sends, the
  // offline running refusal, and the selected-vm fixup.
  {
    auto a = vm_delete_cli_parse_args({"--confirm", "Tahoe", "--stop"});
    CHECK(a.ok && a.confirm == "Tahoe" && a.stop);
    a = vm_delete_cli_parse_args({"--stop", "--confirm", "Tahoe"});
    CHECK(a.ok && a.confirm == "Tahoe" && a.stop);
    a = vm_delete_cli_parse_args({});
    CHECK(a.ok && a.confirm.empty() && !a.stop);
    a = vm_delete_cli_parse_args({"--confirm", "Tahoe", "--force"});
    CHECK(!a.ok && a.error ==
              "Error: unknown vm delete argument: --force\n");
    a = vm_delete_cli_parse_args({"--confirm"});
    CHECK(!a.ok && a.error ==
              "Error: unknown vm delete argument: --confirm\n");
    a = vm_delete_cli_parse_args({"Tahoe"});
    CHECK(!a.ok);

    auto d = vm_delete_cli_confirm_decision("Tahoe", "", true);
    CHECK(d.prompt && !d.proceed);
    d = vm_delete_cli_confirm_decision("Tahoe", "", false);
    CHECK(!d.proceed && d.exit_code == 2 && d.error ==
              "Error: deletion requires --confirm Tahoe\n");
    d = vm_delete_cli_confirm_decision("Tahoe", "GoldenGate", true);
    CHECK(!d.proceed && d.exit_code == 2 && d.error ==
              "Error: deletion was not confirmed; nothing was "
              "deleted.\n");
    d = vm_delete_cli_confirm_decision("Tahoe", "", false, true);
    CHECK(!d.proceed && d.exit_code == 2 && d.error ==
              "Error: deletion was not confirmed; nothing was "
              "deleted.\n");
    d = vm_delete_cli_confirm_decision("Tahoe", "Tahoe", false);
    CHECK(d.proceed);

    CHECK(vm_delete_cli_daemon_body("Tahoe", true) ==
          "confirm_name=Tahoe\nstop_if_running=true\n");
    CHECK(vm_delete_cli_daemon_body("Tahoe", false) ==
          "confirm_name=Tahoe\nstop_if_running=false\n");

    d = vm_delete_cli_offline_decision("Tahoe", true, false);
    CHECK(!d.proceed && d.exit_code == 1 && d.error ==
              "Error: VM 'Tahoe' is running; stop it first or pass "
              "--stop.\n");
    CHECK(vm_delete_cli_offline_decision("Tahoe", true, true).proceed);
    CHECK(vm_delete_cli_offline_decision("Tahoe", false, false)
              .proceed);

    auto fix = vm_delete_selected_fixup(
        "Tahoe", "Tahoe", {"GoldenGate", "lsm-default"});
    CHECK(fix && *fix == "GoldenGate");
    fix = vm_delete_selected_fixup("Tahoe", "Tahoe", {});
    CHECK(fix && fix->empty());
    CHECK(!vm_delete_selected_fixup("GoldenGate", "Tahoe", {"Tahoe"}));
    CHECK(!vm_delete_selected_fixup("", "Tahoe", {}));
  }
#ifdef _WIN32
  // The shared state cleanup removes exactly the deleted VM's
  // per-VM files and leaves another VM's alone.
  {
    namespace fs = std::filesystem;
    const fs::path root =
        fs::temp_directory_path() / "lsm-vm-delete-cleanup-test";
    std::error_code ec;
    fs::remove_all(root, ec);
    const fs::path config = root / "runtime" / "config";
    fs::create_directories(config / "apps", ec);
    fs::create_directories(config / "guest", ec);
    fs::create_directories(config / "sip", ec);
    const char* gone[] = {
        "hidden-apps-Tahoe.txt", "recent-apps-Tahoe.txt",
        "setup-cleaned-Tahoe", "compact-pending-Tahoe",
        "shared-folders-Tahoe.conf", "webdav-token-Tahoe.txt",
        "guest-ssh-Tahoe.conf", "fresh-install-Tahoe.state",
    };
    const char* kept[] = {
        "hidden-apps-GoldenGate.txt", "recent-apps-GoldenGate.txt",
        "shared-folders-GoldenGate.conf",
    };
    for (const char* f : gone) std::ofstream(config / f) << "x";
    for (const char* f : kept) std::ofstream(config / f) << "x";
    std::ofstream(config / "sip" / "Tahoe.conf") << "x";
    std::ofstream(config / "guest" / "password-Tahoe") << "x";
    std::ofstream(config / "guest" / "password-Tahoe.pending") << "x";
    std::ofstream(config / "guest" / "password-GoldenGate") << "x";
    std::ofstream(config / "apps" / "Tahoe.json") << "{}";
    vm_delete_state_cleanup(root.string(), "Tahoe", {"GoldenGate"});
    for (const char* f : gone) CHECK(!fs::exists(config / f));
    for (const char* f : kept) CHECK(fs::exists(config / f));
    CHECK(!fs::exists(config / "sip" / "Tahoe.conf"));
    CHECK(!fs::exists(config / "guest" / "password-Tahoe"));
    CHECK(!fs::exists(config / "guest" / "password-Tahoe.pending"));
    CHECK(fs::exists(config / "guest" / "password-GoldenGate"));
    CHECK(!fs::exists(config / "apps" / "Tahoe.json"));
    fs::remove_all(root, ec);
  }
#endif

  // ---- Picker auto-boot guard target (parity item 67) ----
  // A plain start restores a repair-temporary OpenCore picker
  // before booting; setup/repair starts and non-start commands
  // are never guarded, and an invalid name cannot aim the
  // guard outside the VMs directory.
  {
    CHECK(picker_autoboot_start_target("start Tahoe") == "Tahoe");
    CHECK(picker_autoboot_start_target("start --headless Tahoe") ==
          "Tahoe");
    CHECK(picker_autoboot_start_target("start lsm-default") ==
          "lsm-default");
    CHECK(picker_autoboot_start_target("start").empty());
    CHECK(picker_autoboot_start_target("start --headless").empty());
    CHECK(picker_autoboot_start_target("stop Tahoe").empty());
    CHECK(picker_autoboot_start_target("show Tahoe").empty());
    CHECK(picker_autoboot_start_target("set Tahoe --memory 8G")
              .empty());
    CHECK(picker_autoboot_start_target("start ..\\..\\evil")
              .empty());
    CHECK(picker_autoboot_start_target("start a/b").empty());
    CHECK(picker_autoboot_start_target("").empty());
    CHECK(picker_autoboot_should_run("start Tahoe", false));
    CHECK(!picker_autoboot_should_run("start Tahoe", true));
    CHECK(!picker_autoboot_should_run("stop Tahoe", false));
  }

  // ---- Picker auto-boot guard, CLI passthrough (Parity
  // item 84) ----
  // `lsm runtime start <vm>` is a normal start too: the argv
  // form follows the same target rule, and the failure line
  // is the Linux CLI's verbatim (the start proceeds anyway).
  {
    CHECK(picker_autoboot_cli_start_target({"start", "Tahoe"}) ==
          "Tahoe");
    CHECK(picker_autoboot_cli_start_target(
              {"start", "--headless", "Tahoe"}) == "Tahoe");
    CHECK(picker_autoboot_cli_start_target({"start"}).empty());
    CHECK(picker_autoboot_cli_start_target({"doctor"}).empty());
    CHECK(picker_autoboot_cli_start_target({"stop", "Tahoe"})
              .empty());
    CHECK(picker_autoboot_cli_start_target(
              {"start", "..\\..\\evil"})
              .empty());
    CHECK(picker_autoboot_cli_start_target({}).empty());
    CHECK(picker_autoboot_cli_failure_message("Tahoe", "boom") ==
          "OpenCore picker auto-boot check failed for Tahoe: "
          "boom (starting anyway)");
  }

  // ---- share --vm gate (Parity item 199) ----
  // The Linux daemon gate, in order: the standard VM-name
  // rule first (400 "invalid VM name"), existence second
  // (404 "VM not found: <name>"). The Windows CLI decides
  // through the same rule for an explicit --vm, answering
  // with the `lsm vm sip` invalid-name line/exit 2 and the
  // daemon's not-found text at exit 1, before any config
  // read/write -- a traversal name or a nonexistent VM
  // never reaches shared-folders-<vm>.conf.
  {
    using Gate = SharedFolderVmGate;
    CHECK(shared_folder_vm_gate("Tahoe", true) == Gate::Ok);
    CHECK(shared_folder_vm_gate("my.vm_2", true) == Gate::Ok);
    CHECK(shared_folder_vm_gate("Tahoe", false) ==
          Gate::NotFound);
    // An invalid name is refused even when a folder of
    // that shape exists, and before the existence answer.
    for (const char* bad :
         {"", ".", "..", "../Tahoe", "..\\..\\foo", "a/b",
          "a\\b", "-Tahoe", ".Tahoe", "a..b", "a b", "a:b"})
      CHECK(shared_folder_vm_gate(bad, true) ==
            Gate::InvalidName);
    CHECK(shared_folder_vm_gate(std::string(64, 'a'), true) ==
          Gate::InvalidName);
    CHECK(shared_folder_vm_gate(std::string(63, 'a'), true) ==
          Gate::Ok);
    CHECK(shared_folder_vm_gate_http_code(Gate::InvalidName) ==
          400);
    CHECK(shared_folder_vm_gate_http_code(Gate::NotFound) ==
          404);
    CHECK(shared_folder_vm_gate_error(Gate::InvalidName,
                                      "../Tahoe") ==
          "invalid VM name");
    CHECK(shared_folder_vm_gate_error(Gate::NotFound,
                                      "Nope") ==
          "VM not found: Nope");
    CHECK(share_cli_vm_exit_code(Gate::InvalidName) == 2);
    CHECK(share_cli_vm_exit_code(Gate::NotFound) == 1);
    CHECK(share_cli_vm_error(Gate::InvalidName, "../Tahoe") ==
          "Error: invalid VM name: ../Tahoe\n");
    CHECK(share_cli_vm_error(Gate::NotFound, "Nope") ==
          "Error: VM not found: Nope\n");
  }

  // ---- share argument parsing (Parity item 208) ----
  // Strict, like every other CLI subcommand on both OSes:
  // an unknown argument is refused before any side effect
  // instead of being scanned past -- a mistyped
  // --read-onlyy shared read-write, and a value-less --vm
  // or --vm=NAME fell back to the resolved VM past the
  // item 199 gate. --vm takes the next argument literally
  // (a missing value is the unknown argument, as a
  // missing --confirm value is for `vm delete`), a
  // repeated --vm keeps the last value, and --read-only
  // belongs to `add` alone.
  {
    const auto none = parse_share_cli_args("list", {});
    CHECK(none.ok && !none.vm_explicit && !none.read_only);
    const auto listed =
        parse_share_cli_args("list", {"--vm", "Tahoe"});
    CHECK(listed.ok && listed.vm_explicit &&
          listed.vm == "Tahoe" && !listed.read_only);
    const auto added = parse_share_cli_args(
        "add", {"--read-only", "--vm", "Tahoe"});
    CHECK(added.ok && added.read_only && added.vm == "Tahoe");
    const auto removed =
        parse_share_cli_args("remove", {"--vm", "Tahoe"});
    CHECK(removed.ok && removed.vm == "Tahoe" &&
          !removed.read_only);
    // A repeated --vm keeps the last value; the value is
    // literal even when spelled like a flag (the item 199
    // gate then refuses it), and an explicit empty value
    // stays explicit instead of falling back.
    const auto repeated = parse_share_cli_args(
        "list", {"--vm", "First", "--vm", "Second"});
    CHECK(repeated.ok && repeated.vm == "Second");
    const auto literal =
        parse_share_cli_args("list", {"--vm", "--read-only"});
    CHECK(literal.ok && literal.vm_explicit &&
          literal.vm == "--read-only" && !literal.read_only);
    const auto empty = parse_share_cli_args("add", {"--vm", ""});
    CHECK(empty.ok && empty.vm_explicit && empty.vm.empty());
    // Refusals carry the strict-parse line every other
    // subcommand uses; the caller answers exit 2.
    for (const auto& bad :
         {parse_share_cli_args("add", {"--read-onlyy"}),
          parse_share_cli_args("add", {"--vm"}),
          parse_share_cli_args("list", {"--vm"}),
          parse_share_cli_args("remove", {"--vm=OtherVM"}),
          parse_share_cli_args("list", {"--read-only"}),
          parse_share_cli_args("remove", {"--read-only"}),
          parse_share_cli_args("list", {"extra"}),
          parse_share_cli_args("add", {"--vm", "Tahoe", "x"})})
      CHECK(!bad.ok);
    CHECK(parse_share_cli_args("add", {"--read-onlyy"}).error ==
          "Error: unknown share argument: --read-onlyy\n");
    CHECK(parse_share_cli_args("add", {"--vm"}).error ==
          "Error: unknown share argument: --vm\n");
    CHECK(parse_share_cli_args("remove", {"--vm=OtherVM"})
              .error ==
          "Error: unknown share argument: --vm=OtherVM\n");
  }

  fs::remove_all(base, ec);
  if (failures) { std::cerr << failures << " failure(s)\n"; return 1; }
  std::cout << "lsm_shared_folders_tests: all checks passed\n";
  return 0;
}
