// Parity item 86: the app-install job contract carries
// vm_name on both OSes (start answer and install status),
// so the Manager never shows another VM's install job in
// the selected VM's library, and an empty install body is
// the Linux 400 "path is required". Linux JSON bytes are
// pinned verbatim. Parity item 91: import is the
// same install job as install (add-builtin the same
// job with the builtin flag), and an invalid VM
// name is the Linux 400 checked before the
// empty-body 400. Parity item 156: an install
// job creates no shortcut (only the explicit
// per-app operation does), and its recording
// stage promises none. Parity item 163: the
// install-job body is the path literally (only
// a truly empty body is missing). Parity item
// 212: the Windows add-builtin start names its
// refusal -- an invalid guest path is a 400
// decided before the busy state, only a vetted
// path can be the busy 409 (previous Windows
// wording verbatim); Linux has no such refusal
// (one handler, no vetting, no busy check).
#include "lsm/app_install_status.hpp"
#include "lsm/services.hpp"  // parity item 296
#include "lsm/compositor.hpp"  // parity item 289

#include <cassert>
#include <iostream>
#include <string>

int main() {
    using namespace lsm::runtime;

    // Idle status, Linux field order and spelling.
    AppInstallStatusFields idle;
    assert(app_install_status_json(idle) ==
           "{\"job\":0,\"running\":false,\"done\":false,"
           "\"ok\":false,\"opens\":true,\"percent\":0,"
           "\"stage\":\"\",\"file\":\"\",\"error\":\"\","
           "\"vm_name\":\"\",\"apps\":[]}");

    // A finished job names its VM and its apps; quotes and
    // newlines escape the Linux way.
    AppInstallStatusFields done;
    done.job = 7;
    done.done = true;
    done.ok = true;
    done.opens = false;
    done.percent = 100;
    done.stage = "Done";
    done.file = "Safari.app";
    done.vm_name = "tahoe-1";
    done.apps = {{"com.apple.Safari", "Safari"},
                 {"com.example.\"x\"", "Ex\nample"}};
    assert(app_install_status_json(done) ==
           "{\"job\":7,\"running\":false,\"done\":true,"
           "\"ok\":true,\"opens\":false,\"percent\":100,"
           "\"stage\":\"Done\",\"file\":\"Safari.app\","
           "\"error\":\"\",\"vm_name\":\"tahoe-1\",\"apps\":["
           "{\"id\":\"com.apple.Safari\",\"name\":\"Safari\"},"
           "{\"id\":\"com.example.\\\"x\\\"\","
           "\"name\":\"Ex\\nample\"}]}");

    // Start answer and empty-body answer, Linux verbatim.
    assert(app_install_start_json(3, "lsm-default") ==
           "{\"ok\":true,\"job\":3,"
           "\"vm_name\":\"lsm-default\"}");
    assert(std::string(app_install_path_required_json()) ==
           "{\"ok\":false,\"error\":\"path is required\"}");

    // Item 91: the install-job endpoint set, Linux
    // verbatim; import is not a separate synchronous
    // register, and only add-builtin is builtin.
    assert(app_install_endpoint("/api/apps/install"));
    assert(app_install_endpoint("/api/apps/import"));
    assert(app_install_endpoint("/api/apps/add-builtin"));
    assert(!app_install_endpoint("/api/apps/install/status"));
    assert(!app_install_endpoint("/api/apps/launch"));
    assert(!app_install_endpoint("/api/apps/importx"));
    assert(!app_install_endpoint_builtin("/api/apps/install"));
    assert(!app_install_endpoint_builtin("/api/apps/import"));
    assert(app_install_endpoint_builtin("/api/apps/add-builtin"));
    assert(std::string(app_install_invalid_vm_json()) ==
           "{\"ok\":false,\"error\":\"invalid VM name\"}");

    // Item 156: install records the app only; the
    // stage while recording names the library, not
    // a Start menu/Desktop shortcut.
    assert(!app_install_creates_shortcut());
    assert(std::string(app_install_library_stage()) ==
           "Adding to library");

    // Item 163: the body is the path literally;
    // trailing newline/spaces/quotes and leading
    // space/quote stay, and only "" is missing.
    assert(app_install_body_path("/tmp/X.app") == "/tmp/X.app");
    assert(app_install_body_path("/tmp/X.app\n") == "/tmp/X.app\n");
    assert(app_install_body_path("/tmp/X.app \r\n") ==
           "/tmp/X.app \r\n");
    assert(app_install_body_path("\"/tmp/X.app\"") ==
           "\"/tmp/X.app\"");
    assert(app_install_body_path(" /Applications/Safari.app") ==
           " /Applications/Safari.app");
    assert(app_install_body_missing(""));
    assert(!app_install_body_missing(" "));
    assert(!app_install_body_missing("\n"));
    assert(!app_install_body_missing("/Applications/Safari.app\n"));

    // Item 212: invalid path beats busy, busy
    // only refuses a vetted path, and the codes
    // and answers name the refusal.
    assert(app_builtin_start_gate(true, false) ==
           AppBuiltinStart::Started);
    assert(app_builtin_start_gate(true, true) ==
           AppBuiltinStart::Busy);
    assert(app_builtin_start_gate(false, false) ==
           AppBuiltinStart::InvalidPath);
    assert(app_builtin_start_gate(false, true) ==
           AppBuiltinStart::InvalidPath);
    assert(app_builtin_start_http_code(
               AppBuiltinStart::Started) == 200);
    assert(app_builtin_start_http_code(
               AppBuiltinStart::InvalidPath) == 400);
    assert(app_builtin_start_http_code(
               AppBuiltinStart::Busy) == 409);
    assert(std::string(app_builtin_invalid_path_json()) ==
           "{\"ok\":false,\"error\":"
           "\"invalid guest app path\"}");
    assert(std::string(app_builtin_busy_json()) ==
           "{\"ok\":false,\"error\":\"LSM is busy "
           "adding another app. Try again when it "
           "finishes.\"}");
    AppBuiltinStartResult refused;
    assert(refused.job == 0);

    // Parity item 272: a failed open-after-install is named;
    // no open requested or a launched app stays silent,
    // and the success stage bytes are unchanged.
    assert(app_install_open_warning("CotEditor", true, true).empty());
    assert(app_install_open_warning("CotEditor", false, false).empty());
    assert(app_install_open_warning("CotEditor", false, true).empty());
    assert(app_install_open_warning("CotEditor", true, false) ==
           "Couldn't open CotEditor after installing it; "
           "it is in your apps.");
    assert(app_install_open_warning("", true, false) ==
           "Couldn't open app after installing it; "
           "it is in your apps.");
    assert(app_install_final_stage("CotEditor", 1, false, false) ==
           "CotEditor is installed");
    assert(app_install_final_stage("Safari", 1, true, false) ==
           "Safari is ready");
    assert(app_install_final_stage("CotEditor", 3, false, false) ==
           "3 apps installed");
    assert(app_install_final_stage("CotEditor", 1, false, true) ==
           "CotEditor is installed, but it couldn't be opened");
    assert(app_install_final_stage("Safari", 1, true, true) ==
           "Safari is ready, but it couldn't be opened");
    assert(app_install_final_stage("CotEditor", 3, false, true) ==
           "3 apps installed, but CotEditor couldn't be opened");
    // Parity item 275: a failed guest mkdir (inbox/icons)
    // fails the job under its own name, not a later copy
    // error; no guest path is echoed.
    assert(std::string(app_install_guest_workspace_error()) ==
           "The installer workspace couldn't be prepared "
           "in the macOS runtime.");
    // Parity item 276: first-connect guest workspace /
    // trim-script copy failures are named, success is
    // silent; no guest path is echoed.
    assert(guest_first_connect_warning(true, true).empty());
    assert(guest_first_connect_warning(false, true) ==
           "Couldn't prepare the guest workspace "
           "folders in the macOS runtime; app "
           "installs may fail until they can be "
           "created.");
    assert(guest_first_connect_warning(true, false) ==
           "Couldn't copy the runtime trim script "
           "into the macOS runtime; trim, app "
           "prewarm and share mount were skipped "
           "for this connection.");
    assert(guest_first_connect_warning(false, false) ==
           "Couldn't prepare the guest workspace "
           "folders or copy the runtime trim "
           "script into the macOS runtime; trim, "
           "app prewarm and share mount were "
           "skipped for this connection.");
    // Parity item 278: dropped-file shortfalls and share
    // mount/unmount failures are named, success is silent;
    // no guest/host path or share URL is echoed.
    assert(dropped_files_warning(0, 0, true, false).empty());
    assert(dropped_files_warning(3, 3, true, true).empty());
    assert(dropped_files_warning(1, 1, true, true).empty());
    assert(dropped_files_warning(1, 0, true, false) ==
           "Couldn't open any of the 1 dropped file in the "
           "macOS runtime.");
    assert(dropped_files_warning(3, 0, false, false) ==
           "Couldn't open any of the 3 dropped files in the "
           "macOS runtime; the dropped-files folder couldn't "
           "be prepared there.");
    assert(dropped_files_warning(3, 2, true, true) ==
           "Opened 2 of the 3 dropped files in the macOS "
           "runtime; the rest couldn't be copied into it.");
    assert(dropped_files_warning(3, 2, false, true) ==
           "Opened 2 of the 3 dropped files in the macOS "
           "runtime; the rest couldn't be copied into it; "
           "the dropped-files folder couldn't be prepared "
           "there.");
    assert(dropped_files_warning(2, 2, true, false) ==
           "Couldn't open the 2 dropped files in the macOS "
           "runtime.");
    assert(dropped_files_warning(3, 2, true, false) ==
           "Couldn't open the 3 dropped files in the macOS "
           "runtime; only 2 could be copied into it.");
    assert(dropped_files_warning(2, 2, false, true) ==
           "Opened the 2 dropped files in the macOS runtime; "
           "the dropped-files folder couldn't be prepared "
           "there.");
    assert(share_mount_warning(true, true).empty());
    assert(share_mount_warning(false, true).empty());
    assert(share_mount_warning(true, false) ==
           "Couldn't mount the Windows folders share in the "
           "macOS runtime; Windows files won't be visible "
           "there until it mounts.");
    assert(share_mount_warning(false, false) ==
           "Couldn't unmount the Windows folders share in "
           "the macOS runtime; it may still be visible "
           "there.");
    // Parity item 282: a failed share link/sidebar
    // follow-up step is named, success is silent; no
    // guest/host path or guest error text is echoed.
    assert(share_link_warning(true).empty());
    assert(share_link_warning(false) ==
           "Couldn't finish setting up the Windows "
           "folders links in the macOS runtime; the "
           "Windows Desktop, Documents and Downloads "
           "links or Finder sidebar entries may be "
           "missing there.");
    // Parity item 281: a failed first-connect trim run
    // is named, success is silent; no guest path or
    // guest error text is echoed.
    assert(guest_trim_warning(true).empty());
    assert(guest_trim_warning(false) ==
           "Couldn't apply the runtime trim in the "
           "macOS runtime; background services and "
           "visual effects may stay on, and post-setup "
           "cleanup was skipped for this connection.");
    // The named failure rides the status JSON error
    // field while ok stays true (the install itself
    // succeeded).
    AppInstallStatusFields opened;
    opened.job = 7; opened.done = true; opened.ok = true;
    opened.percent = 100;
    opened.stage = app_install_final_stage("CotEditor", 1, false, true);
    opened.error = app_install_open_warning("CotEditor", true, false);
    opened.vm_name = "Tahoe";
    opened.apps.emplace_back("com.example.CotEditor", "CotEditor");
    assert(app_install_status_json(opened) ==
           "{\"job\":7,\"running\":false,\"done\":true,"
           "\"ok\":true,\"opens\":true,\"percent\":100,"
           "\"stage\":\"CotEditor is installed, but it "
           "couldn't be opened\",\"file\":\"\","
           "\"error\":\"Couldn't open CotEditor after "
           "installing it; it is in your apps.\","
           "\"vm_name\":\"Tahoe\",\"apps\":[{\"id\":"
           "\"com.example.CotEditor\",\"name\":\"CotEditor\"}]}");


    // Parity item 279: a guest clipboard push that never
    // landed is named (empty when it landed, text never
    // echoed), and only a failed push whose text is still
    // the dedup record clears it for a retry.
    assert(guest_clipboard_push_warning(true).empty());
    assert(guest_clipboard_push_warning(false) ==
           "Couldn't copy the Windows clipboard into "
           "the macOS runtime; pasting there will use "
           "the previous clipboard.");
    assert(guest_clipboard_push_clears_dedup(false, true));
    assert(!guest_clipboard_push_clears_dedup(false, false));
    assert(!guest_clipboard_push_clears_dedup(true, true));
    assert(!guest_clipboard_push_clears_dedup(true, false));

    // Parity item 279: the recent-apps save counts as
    // persisted only when the closed stream was good and
    // the read-back lines match what was written (CRLF
    // from the text-mode write judged as the same lines);
    // anything else is named, success is silent.
    assert(recent_apps_save_persisted(
        true, "com.example.A\ncom.example.B\n",
        "com.example.A\ncom.example.B\n", true));
    assert(recent_apps_save_persisted(
        true, "com.example.A\ncom.example.B\n",
        "com.example.A\r\ncom.example.B\r\n", true));
    assert(!recent_apps_save_persisted(
        false, "com.example.A\n", "com.example.A\n", true));
    assert(!recent_apps_save_persisted(
        true, "com.example.A\n", "com.example.A\n", false));
    assert(!recent_apps_save_persisted(
        true, "com.example.A\ncom.example.B\n",
        "com.example.A\n", true));
    assert(!recent_apps_save_persisted(
        true, "com.example.A\n", "", true));
    assert(!recent_apps_save_persisted(
        true, "com.example.A\n", "com.example.B\n", true));
    assert(recent_apps_save_warning(true).empty());
    assert(recent_apps_save_warning(false) ==
           "Couldn't save the recent-apps list for the "
           "macOS runtime; recently used apps may not "
           "be prewarmed at the next start.");

    // Parity item 283: a Setup Assistant dismiss step
    // that did not land is named per failed half (empty
    // when both landed); no guest path or guest error
    // text is echoed.
    assert(setup_assistant_dismiss_warning(true, true)
               .empty());
    assert(setup_assistant_dismiss_warning(false, true) ==
           "Couldn't clear the Setup Assistant "
           "relaunch flag in the macOS runtime; "
           "it may show again at the next login.");
    assert(setup_assistant_dismiss_warning(true, false) ==
           "Couldn't end the leftover Setup "
           "Assistant in the macOS runtime; it may "
           "stay on screen until it is answered.");
    assert(setup_assistant_dismiss_warning(false, false) ==
           "Couldn't clear the Setup Assistant "
           "relaunch flag or end the leftover "
           "Setup Assistant in the macOS "
           "runtime; it may stay on screen and "
           "show again at the next login.");

    // Parity item 284: a windowless-app quit or a
    // covered-window raise that did not land is named
    // by app display name (empty name falls back to
    // "app"); success is silent and no path or guest
    // error text is echoed.
    assert(windowless_app_quit_warning("Safari", true)
               .empty());
    assert(windowless_app_quit_warning("", true).empty());
    assert(windowless_app_quit_warning("Safari", false) ==
           "Couldn't quit Safari in the macOS runtime "
           "after its last window closed; it may still "
           "be running there with no window.");
    assert(windowless_app_quit_warning("", false) ==
           "Couldn't quit app in the macOS runtime "
           "after its last window closed; it may still "
           "be running there with no window.");
    assert(covered_window_raise_warning("Safari", true)
               .empty());
    assert(covered_window_raise_warning("", true).empty());
    assert(covered_window_raise_warning("Safari", false) ==
           "Couldn't bring Safari to the front in the "
           "macOS runtime; the click that asked for it "
           "was held back, so click its window again.");
    assert(covered_window_raise_warning("", false) ==
           "Couldn't bring app to the front in the "
           "macOS runtime; the click that asked for it "
           "was held back, so click its window again.");

    // Parity item 285: a taskbar identity that never
    // landed is named only while its window is still
    // tracked (closed meanwhile is silent), and a
    // host destroy that never landed is named once
    // per window while it is retried; success and
    // already-warned are silent, empty name falls
    // back to "app", no path or error text echoed.
    assert(window_identity_warning("Safari", true, true)
               .empty());
    assert(window_identity_warning("Safari", true, false)
               .empty());
    assert(window_identity_warning("Safari", false, false)
               .empty());
    assert(window_identity_warning("", false, false)
               .empty());
    assert(window_identity_warning("Safari", false, true) ==
           "Couldn't set the Windows taskbar identity "
           "or icon for Safari; its window may group "
           "under a generic icon.");
    assert(window_identity_warning("", false, true) ==
           "Couldn't set the Windows taskbar identity "
           "or icon for app; its window may group "
           "under a generic icon.");
    assert(gone_window_destroy_warning("Safari", true, false)
               .empty());
    assert(gone_window_destroy_warning("Safari", true, true)
               .empty());
    assert(gone_window_destroy_warning("Safari", false, true)
               .empty());
    assert(gone_window_destroy_warning("", false, true)
               .empty());
    assert(gone_window_destroy_warning("Safari", false, false) ==
           "Couldn't close the Windows window for "
           "Safari after it closed in the macOS "
           "runtime; it may stay on screen while "
           "closing is retried.");
    assert(gone_window_destroy_warning("", false, false) ==
           "Couldn't close the Windows window for "
           "app after it closed in the macOS "
           "runtime; it may stay on screen while "
           "closing is retried.");
    assert(menubar_destroy_warning(true, false).empty());
    assert(menubar_destroy_warning(true, true).empty());
    assert(menubar_destroy_warning(false, true).empty());
    assert(menubar_destroy_warning(false, false) ==
           "Couldn't hide the Windows menu bar strip; "
           "it may stay on screen while hiding is "
           "retried.");

    // Parity item 286: an agent-reported window whose
    // host destroy never landed is named once while
    // the bridge retries it; success and
    // already-warned are silent, and no window title
    // or id is echoed.
    assert(bridge_window_destroy_warning(true, false)
               .empty());
    assert(bridge_window_destroy_warning(true, true)
               .empty());
    assert(bridge_window_destroy_warning(false, true)
               .empty());
    assert(bridge_window_destroy_warning(false, false) ==
           "Couldn't close a Windows window after it "
           "closed in the macOS runtime; it may stay "
           "on screen while closing is retried.");

    // Parity item 287: a guest window whose host
    // create never landed is named once while the
    // descriptor heartbeat retries it, and a guest
    // copy that never reached the host clipboard
    // is named per failed copy; success and
    // already-warned are silent, and no title or
    // clipboard text is echoed.
    assert(bridge_window_create_warning(true, false)
               .empty());
    assert(bridge_window_create_warning(true, true)
               .empty());
    assert(bridge_window_create_warning(false, true)
               .empty());
    assert(bridge_window_create_warning(false, false) ==
           "Couldn't show a macOS runtime window "
           "on this PC; it may stay missing while "
           "showing it is retried.");
    assert(bridge_clipboard_warning(true).empty());
    assert(bridge_clipboard_warning(false) ==
           "Couldn't copy text from the macOS "
           "runtime to this PC's clipboard; "
           "pasting here may give older text.");

    // Parity item 288: a failed show/hide or
    // rescale control post to the compositor pump
    // is named per direction; an applied post is
    // silent in both directions.
    assert(windows_visibility_warning(true, true)
               .empty());
    assert(windows_visibility_warning(false, true)
               .empty());
    assert(windows_visibility_warning(true, false) ==
           "Couldn't show the macOS runtime "
           "windows on this PC; they may stay "
           "hidden while showing them is "
           "retried.");
    assert(windows_visibility_warning(false, false) ==
           "Couldn't hide the macOS runtime "
           "windows on this PC; they may stay "
           "on screen while hiding them is "
           "retried.");
    assert(ui_scale_apply_warning(true).empty());
    assert(ui_scale_apply_warning(false) ==
           "Couldn't apply the display scale "
           "to the macOS runtime windows on "
           "this PC; they may keep the "
           "previous size while applying it "
           "is retried.");

    // Parity item 289: a guest window whose
    // asynchronous pump-side host creation failed
    // is named once while creation is retried;
    // success and already-warned are silent, and
    // no window title is echoed.
    assert(lsm::compositor::
               compositor_window_create_warning(true, false)
               .empty());
    assert(lsm::compositor::
               compositor_window_create_warning(true, true)
               .empty());
    assert(lsm::compositor::
               compositor_window_create_warning(false, true)
               .empty());
    assert(lsm::compositor::
               compositor_window_create_warning(false, false) ==
           "Couldn't create a macOS runtime window "
           "on this PC; it may stay missing while "
           "creating it is retried.");

    // Parity item 290: a connected host-clipboard
    // send failure is named per copy; success and
    // disconnected (documented no-op) are silent,
    // and no clipboard text is echoed.
    assert(host_clipboard_send_warning(true, true).empty());
    assert(host_clipboard_send_warning(true, false).empty());
    assert(host_clipboard_send_warning(false, false).empty());
    assert(host_clipboard_send_warning(false, true) ==
           "Couldn't copy this PC's clipboard "
           "into the macOS runtime; pasting "
           "there will use the previous "
           "clipboard.");

    // Parity item 290: a connected key/button send
    // failure is named once per episode; success,
    // disconnected and already-warned are silent.
    assert(bridge_input_send_warning(true, true, false).empty());
    assert(bridge_input_send_warning(true, false, false).empty());
    assert(bridge_input_send_warning(false, false, false).empty());
    assert(bridge_input_send_warning(false, true, true).empty());
    assert(bridge_input_send_warning(false, true, false) ==
           "Couldn't send keyboard or mouse "
           "input to the macOS runtime; some "
           "input may have been lost.");

    // Parity item 290: a swapchain wiring failure
    // is named once per window; success and
    // already-warned are silent, no title echoed.
    assert(lsm::compositor::
               compositor_swapchain_warning(true, false)
               .empty());
    assert(lsm::compositor::
               compositor_swapchain_warning(true, true)
               .empty());
    assert(lsm::compositor::
               compositor_swapchain_warning(false, true)
               .empty());
    assert(lsm::compositor::
               compositor_swapchain_warning(false, false) ==
           "Couldn't prepare a macOS runtime "
           "window for display on this PC; it may "
           "stay blank while preparing it is "
           "retried.");

    // Parity item 291: a connected discrete
    // window-action send failure is named once
    // per episode; move/resize/focus (1-3),
    // unknown kinds, success, disconnected and
    // already-warned are silent.
    for (uint32_t action = 0; action <= 9; ++action) {
        const bool discrete = action >= 4 && action <= 7;
        assert(bridge_window_action_send_warning(
                   true, true, false, action).empty());
        assert(bridge_window_action_send_warning(
                   false, false, false, action).empty());
        assert(bridge_window_action_send_warning(
                   false, true, true, action).empty());
        assert(bridge_window_action_send_warning(
                   false, true, false, action).empty()
               == !discrete);
    }
    assert(bridge_window_action_send_warning(
               false, true, false, 7) ==
           "Couldn't send a window action to "
           "the macOS runtime; the window may "
           "not have closed, minimized, "
           "maximized or restored.");

    // Parity item 291: a connected committed-text
    // send failure is named once per episode;
    // success, disconnected and already-warned
    // are silent, no text echoed.
    assert(bridge_input_text_send_warning(true, true, false).empty());
    assert(bridge_input_text_send_warning(true, false, false).empty());
    assert(bridge_input_text_send_warning(false, false, false).empty());
    assert(bridge_input_text_send_warning(false, true, true).empty());
    assert(bridge_input_text_send_warning(false, true, false) ==
           "Couldn't send typed text to the "
           "macOS runtime; some text may have "
           "been lost.");

    // Parity item 291: a present-stage failure is
    // named once per window; success and
    // already-warned are silent, no title echoed.
    assert(lsm::compositor::
               compositor_present_warning(true, false)
               .empty());
    assert(lsm::compositor::
               compositor_present_warning(true, true)
               .empty());
    assert(lsm::compositor::
               compositor_present_warning(false, true)
               .empty());
    assert(lsm::compositor::
               compositor_present_warning(false, false) ==
           "Couldn't show a macOS runtime "
           "window's contents on this PC; it may "
           "stay blank or stale while showing "
           "them is retried.");

    // Parity item 292: guest state-sync send
    // failures are named once per episode;
    // success, disconnected and already-warned
    // are silent, both visibility directions
    // named, and the capture-density record
    // advances only when the send landed.
    for (bool visible : {false, true}) {
        assert(rootless_visible_send_warning(
                   true, true, false, visible).empty());
        assert(rootless_visible_send_warning(
                   true, false, false, visible).empty());
        assert(rootless_visible_send_warning(
                   false, false, false, visible).empty());
        assert(rootless_visible_send_warning(
                   false, true, true, visible).empty());
        assert(!rootless_visible_send_warning(
                    false, true, false, visible).empty());
    }
    assert(rootless_visible_send_warning(
               false, true, false, true) ==
           "Couldn't tell the macOS runtime to "
           "show its app windows; they may stay "
           "stale while this is retried.");
    assert(rootless_visible_send_warning(
               false, true, false, false) ==
           "Couldn't tell the macOS runtime to "
           "stop showing its app windows; it "
           "may keep streaming them behind the "
           "desktop while this is retried.");
    assert(guest_performance_send_warning(true, true, false).empty());
    assert(guest_performance_send_warning(true, false, false).empty());
    assert(guest_performance_send_warning(false, false, false).empty());
    assert(guest_performance_send_warning(false, true, true).empty());
    assert(guest_performance_send_warning(false, true, false) ==
           "Couldn't send the visual-effects "
           "setting to the macOS runtime; it "
           "may keep the previous setting while "
           "this is retried.");
    assert(capture_density_send_warning(true, true, false).empty());
    assert(capture_density_send_warning(true, false, false).empty());
    assert(capture_density_send_warning(false, false, false).empty());
    assert(capture_density_send_warning(false, true, true).empty());
    assert(capture_density_send_warning(false, true, false) ==
           "Couldn't send the capture scale "
           "to the macOS runtime; its windows "
           "may stay blurry or oversized while "
           "this is retried.");
    assert(capture_density_recorded(true, 1.8, 1.0) == 1.8);
    assert(capture_density_recorded(false, 1.8, 1.0) == 1.0);
    assert(capture_density_recorded(false, 1.8, 0.0) == 0.0);

    // Parity item 293: oversized clipboard copies
    // are named in both directions (disconnected
    // stays silent), the limit boundary is exact,
    // and an unmatched resize-drag start is named
    // while a started drag is silent.
    assert(!clipboard_text_too_large(0));
    assert(!clipboard_text_too_large(
        kClipboardTextLimit - 1));
    assert(!clipboard_text_too_large(
        kClipboardTextLimit));
    assert(clipboard_text_too_large(
        kClipboardTextLimit + 1));
    assert(clipboard_too_large_warning(true, false)
               .empty());
    assert(clipboard_too_large_warning(false, false)
               .empty());
    assert(clipboard_too_large_warning(true, true) ==
           "Couldn't copy the Windows clipboard "
           "into the macOS runtime; the copied "
           "text is too large to share, so "
           "pasting there will use the previous "
           "clipboard.");
    assert(clipboard_too_large_warning(false, true) ==
           "Couldn't copy the macOS clipboard "
           "to Windows; the copied text is too "
           "large to share, so pasting on "
           "Windows will use the previous "
           "clipboard.");
    assert(resize_drag_start_warning(true).empty());
    assert(resize_drag_start_warning(false) ==
           "Couldn't start resizing a macOS "
           "runtime window; the drag won't "
           "change its size in the runtime.");

    // Parity item 294: a daemon auxiliary service
    // that fails at startup is named (clipboard
    // monitor, audio bridge, tray icon, shutdown
    // watcher); a started one stays silent.
    assert(clipboard_monitor_start_warning(true).empty());
    assert(clipboard_monitor_start_warning(false) ==
           "Couldn't start watching this PC's "
           "clipboard; copies made here won't "
           "reach the macOS runtime.");
    assert(audio_bridge_start_warning(true).empty());
    assert(audio_bridge_start_warning(false) ==
           "Couldn't start the audio bridge "
           "on this PC; macOS sound may not "
           "play here.");
    assert(tray_icon_warning(true).empty());
    assert(tray_icon_warning(false) ==
           "Couldn't show the LSM tray icon; "
           "the tray menu may not be "
           "available.");
    assert(session_watcher_warning(true).empty());
    assert(session_watcher_warning(false) ==
           "Couldn't watch for Windows "
           "shutdown; macOS may not shut down "
           "cleanly when this PC shuts down "
           "or restarts.");

    // Parity item 295: a covered-window raise
    // names the input that asked (click wording
    // is item 284's verbatim), an unraisable
    // covered window (no bundle id) is named
    // once per episode, and success/already-
    // warned stay silent; empty name falls back
    // to "app", no bundle id echoed.
    assert(covered_window_raise_warning(
               "Safari", false, CoveredWindowInput::Click) ==
           covered_window_raise_warning("Safari", false));
    assert(covered_window_raise_warning(
               "Safari", true, CoveredWindowInput::Scroll)
               .empty());
    assert(covered_window_raise_warning(
               "Safari", false, CoveredWindowInput::Scroll) ==
           "Couldn't bring Safari to the front in "
           "the macOS runtime; the scroll that asked "
           "for it was held back, so scroll its "
           "window again.");
    assert(covered_window_raise_warning(
               "", false, CoveredWindowInput::Focus) ==
           "Couldn't bring app to the front in the "
           "macOS runtime; the focus change that "
           "asked for it was held back, so focus its "
           "window again.");
    assert(covered_window_unraisable_warning(
               "Safari", CoveredWindowInput::Click, true)
               .empty());
    assert(covered_window_unraisable_warning(
               "Safari", CoveredWindowInput::Click, false) ==
           "Couldn't bring Safari to the front in "
           "the macOS runtime; its window is covered "
           "there and no raise could be sent for it, "
           "so the click was held back.");
    assert(covered_window_unraisable_warning(
               "", CoveredWindowInput::Scroll, false) ==
           "Couldn't bring app to the front in the "
           "macOS runtime; its window is covered "
           "there and no raise could be sent for it, "
           "so the scroll was held back.");
    assert(covered_window_unraisable_warning(
               "Safari", CoveredWindowInput::Focus, false) ==
           "Couldn't bring Safari to the front in "
           "the macOS runtime; its window is covered "
           "there and no raise could be sent for it, "
           "so the focus change was held back.");

    // Parity item 296: a down audio bridge retries
    // on write (first retry immediate, then every
    // 5 s, never while initialized), and a key press
    // for a vanished guest window is named once per
    // episode while releases stay silent (they always
    // go through so held keys cannot stick).
    assert(!lsm::services::audio_bridge_retry_due(true, -1, 0));
    assert(!lsm::services::audio_bridge_retry_due(true, 0, 999999));
    assert(lsm::services::audio_bridge_retry_due(false, -1, 0));
    assert(!lsm::services::audio_bridge_retry_due(false, 1000, 5999));
    assert(lsm::services::audio_bridge_retry_due(false, 1000, 6000));
    assert(lsm::services::audio_bridge_retry_due(false, 1000, 999999));
    assert(vanished_window_key_warning(false, false).empty());
    assert(vanished_window_key_warning(false, true).empty());
    assert(vanished_window_key_warning(true, true).empty());
    assert(vanished_window_key_warning(true, false) ==
           "Couldn't send that keystroke to the "
           "macOS runtime; its window is no longer "
           "there, so the key was held back instead "
           "of going to another app.");

    // Parity item 297: a click/scroll on a host
    // window whose guest window has vanished is
    // named once per episode instead of falling
    // through to the bridge at window-local
    // coordinates; focus stays silent here (it is
    // consumed by on_window_action).
    assert(vanished_window_pointer_warning(
               CoveredWindowInput::Click, true).empty());
    assert(vanished_window_pointer_warning(
               CoveredWindowInput::Scroll, true).empty());
    assert(vanished_window_pointer_warning(
               CoveredWindowInput::Focus, false).empty());
    assert(vanished_window_pointer_warning(
               CoveredWindowInput::Focus, true).empty());
    assert(vanished_window_pointer_warning(
               CoveredWindowInput::Click, false) ==
           "Couldn't send that click to the macOS "
           "runtime; its window is no longer there, "
           "so the click was held back instead of "
           "landing in another app.");
    assert(vanished_window_pointer_warning(
               CoveredWindowInput::Scroll, false) ==
           "Couldn't send that scroll to the macOS "
           "runtime; its window is no longer there, "
           "so the scroll was held back instead of "
           "landing in another app.");

    // Parity item 298: only a GetMessage error
    // exit restarts the clipboard monitor (never
    // WM_QUIT, never while stopping), and the
    // death is named once per episode.
    assert(lsm::services::
               clipboard_monitor_should_restart(-1, false));
    assert(!lsm::services::
                clipboard_monitor_should_restart(-1, true));
    assert(!lsm::services::
                clipboard_monitor_should_restart(0, false));
    assert(!lsm::services::
                clipboard_monitor_should_restart(0, true));
    assert(!lsm::services::
                clipboard_monitor_should_restart(1, false));
    assert(clipboard_monitor_died_warning() ==
           "The clipboard watcher on this PC "
           "stopped unexpectedly; restarting it, "
           "so copies made here may briefly not "
           "reach the macOS runtime.");

    // Parity item 299: bridge pointer input is
    // translated from window-local to absolute
    // guest coordinates by the tracked origin;
    // an unknown origin is not delivered.
    {
        const auto at_origin =
            bridge_pointer_guest_point(true, 0, 0, 10, 20);
        assert(at_origin.deliver && at_origin.x == 10 &&
               at_origin.y == 20);
        const auto shifted =
            bridge_pointer_guest_point(true, 300, 140, 10, 20);
        assert(shifted.deliver && shifted.x == 310 &&
               shifted.y == 160);
        const auto negative =
            bridge_pointer_guest_point(true, -50, 30, 10, 20);
        assert(negative.deliver && negative.x == -40 &&
               negative.y == 50);
        const auto unknown =
            bridge_pointer_guest_point(false, 300, 140, 10, 20);
        assert(!unknown.deliver);
    }

    // Parity item 300: bridge presses whose send
    // landed are released in the guest on focus
    // lost instead of sticking there; only a
    // landed press is recorded and only a landed
    // release clears it.
    {
        HeldBridgeInput held;
        // Focus lost with nothing held sends
        // nothing, twice over.
        assert(held.empty());
        assert(held.take_releases().empty());
        assert(held.take_releases().empty());
        // Releasing something never pressed is a
        // no-op.
        held.note_key(7, 0x41, 0x00, false, true);
        held.note_button(7, 10, 20, 0, 1, false, true);
        assert(held.empty());
        // A press whose send failed is not
        // recorded (it never reached the guest).
        held.note_key(7, 0x41, 0x00, true, false);
        held.note_button(7, 10, 20, 0, 1, true, false);
        assert(held.empty());
        // Press then release: nothing left for
        // focus lost.
        held.note_key(7, 0x41, 0x00, true, true);
        held.note_button(7, 10, 20, 0, 1, true, true);
        assert(!held.empty());
        held.note_key(7, 0x41, 0x00, false, true);
        held.note_button(7, 12, 22, 0, 1, false, true);
        assert(held.empty());
        assert(held.take_releases().empty());
        // A release whose send failed stays
        // recorded, so focus lost retries it.
        held.note_key(7, 0x41, 0x00, true, true);
        held.note_key(7, 0x41, 0x00, false, false);
        assert(!held.empty());
        const auto retried = held.take_releases();
        assert(retried.keys.size() == 1 &&
               retried.buttons.empty());
        assert(held.empty());
    }
    {
        // Repeat presses of one key (host
        // auto-repeat) are one entry, released
        // once; distinct keys/buttons mix, and a
        // held button releases at the last point
        // it was seen.
        HeldBridgeInput held;
        held.note_key(7, 0xA0, 0x38, true, true);   // shift
        held.note_key(7, 0x41, 0x00, true, true);   // A
        held.note_key(7, 0x41, 0x00, true, true);   // repeat
        held.note_key(7, 0x41, 0x00, true, true);   // repeat
        held.note_button(7, 100, 200, 0, 1, true, true);
        held.note_button(7, 110, 210, 1, 2, true, true);
        held.note_pointer_move(300, 400);
        const auto releases = held.take_releases();
        assert(releases.keys.size() == 2);
        assert(releases.keys[0].mac_keycode == 0x00 &&
               releases.keys[0].vk_code == 0x41 &&
               releases.keys[0].window_id == 7);
        assert(releases.keys[1].mac_keycode == 0x38);
        assert(releases.buttons.size() == 2);
        assert(releases.buttons[0].button == 0 &&
               releases.buttons[0].x == 300 &&
               releases.buttons[0].y == 400 &&
               releases.buttons[0].clicks == 1);
        assert(releases.buttons[1].button == 1 &&
               releases.buttons[1].x == 300 &&
               releases.buttons[1].y == 400 &&
               releases.buttons[1].clicks == 2);
        // Cleared by the focus loss: a second one
        // (capture-changed echo) sends nothing,
        // and the late physical releases are
        // no-ops.
        assert(held.empty());
        assert(held.take_releases().empty());
        held.note_key(7, 0x41, 0x00, false, true);
        held.note_button(7, 300, 400, 0, 1, false, true);
        assert(held.empty());
        // Re-press after focus lost records and
        // releases afresh.
        held.note_key(8, 0x42, 0x0B, true, true);
        held.note_button(8, 50, 60, 2, 1, true, true);
        const auto again = held.take_releases();
        assert(again.keys.size() == 1 &&
               again.keys[0].mac_keycode == 0x0B &&
               again.keys[0].window_id == 8);
        assert(again.buttons.size() == 1 &&
               again.buttons[0].button == 2 &&
               again.buttons[0].x == 50 &&
               again.buttons[0].y == 60);
        assert(held.empty());
    }

    // Parity item 301: Move/Resize args are
    // the host window rectangle in runtime
    // points, and a geometry matching the
    // tracked bounds is a sync echo that is
    // not sent (a framed bridge window used
    // to echo its frame offset/shortfall to
    // the guest and creep/shrink each sync).
    {
        using lsm::compositor::window_geometry_action_due;
        using lsm::compositor::window_geometry_points;
        // Window-rect conversion, incl. a
        // negative (left-monitor) origin and a
        // degenerate scale.
        assert(window_geometry_points(300, 1.5) == 200);
        assert(window_geometry_points(-450, 1.5) == -300);
        assert(window_geometry_points(101, 2.0) == 51);
        assert(window_geometry_points(101, 0.0) == 101);
        assert(window_geometry_points(101, -1.0) == 101);
        // Exact echo and within-tolerance
        // rounding are not due, either axis.
        assert(!window_geometry_action_due(
            300, 140, 300, 140));
        assert(!window_geometry_action_due(
            300, 140, 302, 138));
        assert(!window_geometry_action_due(
            800, 600, 798, 602));
        // Past the tolerance on either axis
        // (a user drag/resize) is due.
        assert(window_geometry_action_due(
            300, 140, 303, 140));
        assert(window_geometry_action_due(
            300, 140, 300, 137));
        assert(window_geometry_action_due(
            800, 600, 803, 600));
        assert(window_geometry_action_due(
            800, 600, 800, 597));
        // A partly off-display tracked origin
        // echoes unchanged instead of being
        // clamped into the guest.
        assert(!window_geometry_action_due(
            -500, 10, -500, 10));
    }

    // Parity item 302: horizontal scrolling
    // reaches the guest. WM_MOUSEHWHEEL is
    // positive to the right; the shared
    // delta_x sign is negative for a
    // rightward scroll (the Linux Wayland
    // convention, matching the guest agent's
    // CGEvent axis 2), so the Windows delta
    // is negated, fractional deltas survive,
    // and a degenerate unit yields no scroll.
    {
        using lsm::compositor::horizontal_wheel_delta_x;
        assert(horizontal_wheel_delta_x(120, 120) == -1.0f);
        assert(horizontal_wheel_delta_x(-120, 120) == 1.0f);
        assert(horizontal_wheel_delta_x(60, 120) == -0.5f);
        assert(horizontal_wheel_delta_x(-30, 120) == 0.25f);
        assert(horizontal_wheel_delta_x(0, 120) == 0.0f);
        assert(horizontal_wheel_delta_x(120, 0) == 0.0f);
        assert(horizontal_wheel_delta_x(120, -120) == 0.0f);
    }

    // Parity item 303: a framed bridge window
    // expands by its frame insets so the client
    // area is the tracked bounds x scale (the
    // right/bottom strips were clipped), and
    // geometry reads back from the client rect.
    // Popup windows have zero insets and are
    // unchanged; degenerate insets clamp.
    {
        using lsm::compositor::client_rect_for_window;
        using lsm::compositor::frame_insets_from_rects;
        using lsm::compositor::window_rect_for_client;
        // Typical framed insets (caption on top).
        const auto insets = frame_insets_from_rects(
            {92, 61, 908, 708}, {100, 100, 900, 700});
        assert(insets.left == 8 && insets.top == 39);
        assert(insets.right == 8 && insets.bottom == 8);
        // Client 800x600 at (100,100) expands to
        // the window rect above, and back.
        const auto host = window_rect_for_client(
            {100, 100, 900, 700}, insets);
        assert(host.left == 92 && host.top == 61);
        assert(host.right == 908 && host.bottom == 708);
        const auto client =
            client_rect_for_window(host, insets);
        assert(client.left == 100 && client.top == 100);
        assert(client.right == 900 && client.bottom == 700);
        // Popup: zero insets, identity both ways.
        const auto popup = window_rect_for_client(
            {100, 100, 900, 700}, {});
        assert(popup.left == 100 && popup.top == 100);
        assert(popup.right == 900 && popup.bottom == 700);
        // Negative insets clamp to zero, and a
        // window smaller than its frame yields an
        // empty (not inverted) client.
        const auto clamped = window_rect_for_client(
            {0, 0, 10, 10}, {-5, -1, 0, 0});
        assert(clamped.left == 0 && clamped.top == 0);
        const auto tiny = client_rect_for_window(
            {0, 0, 10, 10}, {8, 39, 8, 8});
        assert(tiny.right == tiny.left);
        assert(tiny.bottom == tiny.top);
        // A client outside the window rect
        // (maximized borders) measures zero.
        const auto none = frame_insets_from_rects(
            {-8, -8, 1928, 1088}, {0, 31, 1920, 1080});
        assert(none.left == 8 && none.top == 39);
        assert(none.right == 8 && none.bottom == 8);
    }

    // Parity item 304: caption hit-test
    // coordinates are guest points, the
    // retained frame is bounds x density
    // pixels. Conversions are the identity
    // at density 1, scale at other
    // densities, and clamp; the detection
    // scan extent rounds up; a maximized
    // host window sends no Move/Resize.
    {
        using lsm::compositor::caption_frame_point;
        using lsm::compositor::caption_guest_point;
        using lsm::compositor::caption_sample_step;
        using lsm::compositor::caption_scan_extent;
        using lsm::compositor::window_size_action_due;
        // Density 1: identity both ways.
        auto p = caption_frame_point(49, 26, 800, 600, 800, 600);
        assert(p.x == 49 && p.y == 26);
        p = caption_guest_point(72, 26, 800, 600, 800, 600);
        assert(p.x == 72 && p.y == 26);
        // Density 2: guest point doubles into
        // the frame; a detected centre at
        // frame (98, 52) is guest (49, 26),
        // the yellow button's default.
        p = caption_frame_point(49, 26, 800, 600, 1600, 1200);
        assert(p.x == 98 && p.y == 52);
        p = caption_guest_point(98, 52, 800, 600, 1600, 1200);
        assert(p.x == 49 && p.y == 26);
        p = caption_guest_point(144, 52, 800, 600, 1600, 1200);
        assert(p.x == 72 && p.y == 26);
        // Density 0.5 and non-uniform axes.
        p = caption_frame_point(400, 300, 800, 600, 400, 300);
        assert(p.x == 200 && p.y == 150);
        p = caption_frame_point(100, 100, 800, 600, 1600, 600);
        assert(p.x == 200 && p.y == 100);
        // Out-of-range clamps to the frame;
        // degenerate dimensions yield -1.
        p = caption_frame_point(900, -5, 800, 600, 1600, 1200);
        assert(p.x == 1599 && p.y == 0);
        p = caption_frame_point(10, 10, 0, 600, 1600, 1200);
        assert(p.x == -1 && p.y == 20);
        p = caption_guest_point(10, 10, 800, 600, 0, 0);
        assert(p.x == -1 && p.y == -1);
        // Scan extent: identity at 1, scaled
        // and rounded up otherwise, degenerate
        // density keeps the point extent.
        assert(caption_scan_extent(110, 1.0) == 110);
        assert(caption_scan_extent(110, 2.0) == 220);
        assert(caption_scan_extent(56, 1.5) == 84);
        assert(caption_scan_extent(55, 1.5) == 83);
        assert(caption_scan_extent(110, 0.0) == 110);
        assert(caption_scan_extent(0, 2.0) == 0);
        // Sample step: 1 at density 1 (and
        // below), the density otherwise.
        assert(caption_sample_step(800, 800) == 1);
        assert(caption_sample_step(800, 1600) == 2);
        assert(caption_sample_step(800, 400) == 1);
        assert(caption_sample_step(0, 800) == 1);
        assert(caption_sample_step(800, 0) == 1);
        // WM_SIZE kinds: restored / maxshow /
        // maxhide are due; minimized and
        // maximized are host states.
        assert(window_size_action_due(0));
        assert(!window_size_action_due(1));
        assert(!window_size_action_due(2));
        assert(window_size_action_due(3));
        assert(window_size_action_due(4));
    }

    // Parity item 305: the retained frame
    // is the crop clipped to the guest
    // screen, so caption conversions use
    // the crop density + offset, not
    // frame/bounds; and the WM_NCHITTEST
    // resize band's title exclusion scales
    // with the UI scale (52 guest points in
    // host client pixels).
    {
        using lsm::compositor::CaptionCrop;
        using lsm::compositor::caption_crop_offset;
        using lsm::compositor::caption_frame_point_cropped;
        using lsm::compositor::caption_guest_point_cropped;
        using lsm::compositor::caption_sample_step_density;
        using lsm::compositor::caption_title_band_host_px;
        using lsm::compositor::resize_band_below_caption;
        using lsm::compositor::resize_band_host_px;
        // Crop offset: only left/top clips.
        auto o = caption_crop_offset(-30, -12);
        assert(o.x == 30 && o.y == 12);
        o = caption_crop_offset(100, 50);
        assert(o.x == 0 && o.y == 0);
        o = caption_crop_offset(0, -1);
        assert(o.x == 0 && o.y == 1);
        // Unclipped, density 1 and 2: the
        // item 304 values.
        CaptionCrop crop{0, 0, 1.0, 1.0};
        auto p = caption_frame_point_cropped(
            49, 26, crop, 800, 600);
        assert(p.x == 49 && p.y == 26);
        p = caption_guest_point_cropped(72, 26, crop);
        assert(p.x == 72 && p.y == 26);
        crop = {0, 0, 2.0, 2.0};
        p = caption_frame_point_cropped(
            49, 26, crop, 1600, 1200);
        assert(p.x == 98 && p.y == 52);
        p = caption_guest_point_cropped(98, 52, crop);
        assert(p.x == 49 && p.y == 26);
        // Half off the right/bottom edge:
        // frame 400x300 of an 800x600 window
        // at density 1. The yellow centre
        // stays guest (49, 26) -- frame/
        // bounds scaling put it at (98, 52)
        // -- and sampling is uncompressed.
        crop = {0, 0, 1.0, 1.0};
        p = caption_guest_point_cropped(49, 26, crop);
        assert(p.x == 49 && p.y == 26);
        p = caption_frame_point_cropped(
            300, 200, crop, 400, 300);
        assert(p.x == 300 && p.y == 200);
        // Clipped left/top by (30, 12) at
        // density 2: the yellow centre is
        // at frame ((49-30)*2, (26-12)*2)
        // and converts back to (49, 26);
        // a drawn point over it samples
        // that frame pixel.
        crop = {30, 12, 2.0, 2.0};
        p = caption_guest_point_cropped(38, 28, crop);
        assert(p.x == 49 && p.y == 26);
        p = caption_frame_point_cropped(
            19, 14, crop, 1540, 1176);
        assert(p.x == 38 && p.y == 28);
        // Clamp to the frame; degenerate
        // density/dimensions yield -1.
        p = caption_frame_point_cropped(
            900, -5, crop, 1540, 1176);
        assert(p.x == 1539 && p.y == 0);
        p = caption_frame_point_cropped(
            10, 10, {0, 0, 0.0, 1.0}, 800, 600);
        assert(p.x == -1 && p.y == -1);
        p = caption_frame_point_cropped(
            10, 10, crop, 0, 600);
        assert(p.x == -1 && p.y == 20);
        p = caption_guest_point_cropped(
            10, 10, {0, 0, 1.0, 0.0});
        assert(p.x == -1 && p.y == -1);
        // Sample step from density alone:
        // a clipped frame keeps it.
        assert(caption_sample_step_density(1.0) == 1);
        assert(caption_sample_step_density(2.0) == 2);
        assert(caption_sample_step_density(0.5) == 1);
        assert(caption_sample_step_density(0.0) == 1);
        // Title band in host pixels: 52 at
        // scale 1 (the old constant), scaled
        // otherwise; the resize band starts
        // strictly below it.
        assert(caption_title_band_host_px(1.0) == 52);
        assert(caption_title_band_host_px(2.0) == 104);
        assert(caption_title_band_host_px(0.5) == 26);
        assert(caption_title_band_host_px(0.0) == 52);
        assert(!resize_band_below_caption(52, 1.0));
        assert(resize_band_below_caption(53, 1.0));
        assert(!resize_band_below_caption(104, 2.0));
        assert(resize_band_below_caption(105, 2.0));
        assert(!resize_band_below_caption(26, 0.5));
        assert(resize_band_below_caption(27, 0.5));
        // Band width: the old max(5, 4*scale).
        assert(resize_band_host_px(1.0) == 5);
        assert(resize_band_host_px(2.0) == 8);
        assert(resize_band_host_px(0.5) == 5);
        assert(resize_band_host_px(3.0) == 12);
        assert(resize_band_host_px(0.0) == 5);
    }

    // Parity item 306: drawn-frame points
    // (0 at the crop's left/top edge)
    // convert to absolute guest points by
    // the crop's guest origin, not the
    // window origin, and fullscreen maps
    // onto the drawn crop extent, not the
    // full bounds.
    {
        using lsm::compositor::drawn_frame_guest_point;
        using lsm::compositor::drawn_frame_window_point;
        using lsm::compositor::drawn_source_extent;
        // Unclipped: the old g + ev values.
        auto p = drawn_frame_guest_point(10, 20, 100, 50);
        assert(p.x == 110 && p.y == 70);
        p = drawn_frame_window_point(10, 20, 100, 50);
        assert(p.x == 10 && p.y == 20);
        // Clipped left/top by (30, 12): the
        // crop's top-left drawn point is
        // guest (0, 0) and window (30, 12);
        // g + ev put it at (-30, -12).
        p = drawn_frame_guest_point(0, 0, -30, -12);
        assert(p.x == 0 && p.y == 0);
        p = drawn_frame_guest_point(49, 26, -30, -12);
        assert(p.x == 49 && p.y == 26);
        p = drawn_frame_window_point(19, 14, -30, -12);
        assert(p.x == 49 && p.y == 26);
        // One axis clipped only.
        p = drawn_frame_guest_point(5, 5, -30, 50);
        assert(p.x == 5 && p.y == 55);
        p = drawn_frame_window_point(5, 5, 100, -12);
        assert(p.x == 5 && p.y == 17);
        // Fullscreen source extent: the
        // drawn crop in points.
        assert(drawn_source_extent(800, 800, 1.0) == 800);
        assert(drawn_source_extent(800, 1600, 2.0) == 800);
        // Half off the right edge at
        // density 2: 400 points drawn.
        assert(drawn_source_extent(800, 800, 2.0) == 400);
        assert(drawn_source_extent(600, 300, 1.0) == 300);
        // No surface / degenerate density:
        // the old bounds extent.
        assert(drawn_source_extent(800, 0, 1.0) == 800);
        assert(drawn_source_extent(800, 800, 0.0) == 800);
        assert(drawn_source_extent(0, 800, 1.0) == 0);
        // A surface larger than the bounds
        // (rounding / shadow) caps at the
        // bounds; a tiny crop stays >= 1.
        assert(drawn_source_extent(800, 1700, 2.0) == 800);
        assert(drawn_source_extent(800, 1, 2.0) == 1);
    }

    // Parity item 307: the VK -> mac keycode
    // table is shared by both OSes. The
    // Windows copy mapped only letters,
    // digits, editing keys, left modifiers,
    // arrows and Delete, so punctuation,
    // F1-F12, numpad, Home/End/PgUp/PgDn,
    // Caps Lock, Insert and the right
    // Windows key reached the guest as
    // 0xFF and were dropped there.
    {
        using lsm::compositor::vk_to_mac_keycode;
        // Already-mapped keys keep their
        // exact mac keycode.
        assert(vk_to_mac_keycode('A') == 0x00);
        assert(vk_to_mac_keycode('M') == 0x2E);
        assert(vk_to_mac_keycode('1') == 0x12);
        assert(vk_to_mac_keycode('0') == 0x1D);
        assert(vk_to_mac_keycode(0x0D) == 0x24);
        assert(vk_to_mac_keycode(0x1B) == 0x35);
        assert(vk_to_mac_keycode(0x5B) == 0x37);
        assert(vk_to_mac_keycode(0x10) == 0x38);
        assert(vk_to_mac_keycode(0xA0) == 0x38);
        assert(vk_to_mac_keycode(0x12) == 0x3A);
        assert(vk_to_mac_keycode(0xA4) == 0x3A);
        assert(vk_to_mac_keycode(0x11) == 0x3B);
        assert(vk_to_mac_keycode(0xA2) == 0x3B);
        assert(vk_to_mac_keycode(0x25) == 0x7B);
        assert(vk_to_mac_keycode(0x2E) == 0x75);
        // Punctuation row (VK_OEM_*), the
        // Linux table verbatim.
        assert(vk_to_mac_keycode(0xBD) == 0x1B);
        assert(vk_to_mac_keycode(0xBB) == 0x18);
        assert(vk_to_mac_keycode(0xDB) == 0x21);
        assert(vk_to_mac_keycode(0xDD) == 0x1E);
        assert(vk_to_mac_keycode(0xBA) == 0x29);
        assert(vk_to_mac_keycode(0xDE) == 0x27);
        assert(vk_to_mac_keycode(0xC0) == 0x32);
        assert(vk_to_mac_keycode(0xDC) == 0x2A);
        assert(vk_to_mac_keycode(0xBC) == 0x2B);
        assert(vk_to_mac_keycode(0xBE) == 0x2F);
        assert(vk_to_mac_keycode(0xBF) == 0x2C);
        // Caps Lock / Insert / navigation.
        assert(vk_to_mac_keycode(0x14) == 0x39);
        assert(vk_to_mac_keycode(0x2D) == 0x72);
        assert(vk_to_mac_keycode(0x24) == 0x73);
        assert(vk_to_mac_keycode(0x23) == 0x77);
        assert(vk_to_mac_keycode(0x21) == 0x74);
        assert(vk_to_mac_keycode(0x22) == 0x79);
        // Numpad digits and operators.
        assert(vk_to_mac_keycode(0x60) == 0x52);
        assert(vk_to_mac_keycode(0x69) == 0x5C);
        assert(vk_to_mac_keycode(0x6A) == 0x43);
        assert(vk_to_mac_keycode(0x6B) == 0x45);
        assert(vk_to_mac_keycode(0x6D) == 0x4E);
        assert(vk_to_mac_keycode(0x6E) == 0x41);
        assert(vk_to_mac_keycode(0x6F) == 0x4B);
        // F1-F12.
        assert(vk_to_mac_keycode(0x70) == 0x7A);
        assert(vk_to_mac_keycode(0x71) == 0x78);
        assert(vk_to_mac_keycode(0x72) == 0x63);
        assert(vk_to_mac_keycode(0x7B) == 0x6F);
        // Right-side modifiers at their
        // right-side mac keycodes (the
        // Linux X11/Wayland paths already
        // produce VK_RSHIFT/VK_RCONTROL;
        // Windows sends VK_RWIN).
        assert(vk_to_mac_keycode(0x5C) == 0x36);
        assert(vk_to_mac_keycode(0xA1) == 0x3C);
        assert(vk_to_mac_keycode(0xA5) == 0x3D);
        assert(vk_to_mac_keycode(0xA3) == 0x3E);
        // Parity item 320: Japanese IME keys.
        // The real Windows JIS VKs map like the
        // Linux keysym path, and the private
        // VKs moved above the byte range --
        // 0xF2/0xF3 are the hiragana/katakana
        // and hankaku/zenkaku keys on Windows,
        // not yen / ro.
        assert(vk_to_mac_keycode(0x15) == 0x68);  // VK_KANA
        assert(vk_to_mac_keycode(0x16) == 0x68);  // VK_IME_ON
        assert(vk_to_mac_keycode(0x19) == 0x68);  // VK_KANJI
        assert(vk_to_mac_keycode(0x1A) == 0x66);  // VK_IME_OFF
        assert(vk_to_mac_keycode(0x1C) == 0x68);  // VK_CONVERT (henkan)
        assert(vk_to_mac_keycode(0x1D) == 0x66);  // VK_NONCONVERT (muhenkan)
        assert(vk_to_mac_keycode(0xF0) == 0x66);  // eisu position
        assert(vk_to_mac_keycode(0xF1) == 0x68);  // VK_DBE_KATAKANA
        assert(vk_to_mac_keycode(0xF2) == 0x68);  // hiragana/katakana key
        assert(vk_to_mac_keycode(0xF3) == 0x66);  // hankaku/zenkaku key
        using lsm::compositor::kPrivateVkEisu;
        using lsm::compositor::kPrivateVkKana;
        using lsm::compositor::kPrivateVkRo;
        using lsm::compositor::kPrivateVkYen;
        using lsm::compositor::windows_key_vk;
        assert(kPrivateVkEisu > 0xFF && kPrivateVkKana > 0xFF &&
               kPrivateVkYen > 0xFF && kPrivateVkRo > 0xFF);
        assert(vk_to_mac_keycode(kPrivateVkEisu) == 0x66);
        assert(vk_to_mac_keycode(kPrivateVkKana) == 0x68);
        assert(vk_to_mac_keycode(kPrivateVkYen) == 0x5D);
        assert(vk_to_mac_keycode(kPrivateVkRo) == 0x5E);
        // Yen / ro are told from the US
        // backslash / ISO less keys sharing
        // their VK by scancode; the shared
        // keys keep their old VK (and mac
        // keycode / drop).
        assert(windows_key_vk(0xDC, 0x7D) == kPrivateVkYen);
        assert(windows_key_vk(0xDC, 0x2B) == 0xDC);
        assert(vk_to_mac_keycode(windows_key_vk(0xDC, 0x2B)) == 0x2A);
        assert(windows_key_vk(0xE2, 0x73) == kPrivateVkRo);
        assert(windows_key_vk(0xE2, 0x56) == 0xE2);
        assert(vk_to_mac_keycode(windows_key_vk(0xE2, 0x56)) == 0xFF);
        assert(windows_key_vk('A', 0x1E) == 'A');
        assert(windows_key_vk(0x1C, 0x79) == 0x1C);
        // Unmapped stays 0xFF (guest drops).
        assert(vk_to_mac_keycode(0) == 0xFF);
        assert(vk_to_mac_keycode(0x07) == 0xFF);
        assert(vk_to_mac_keycode(0xFF) == 0xFF);
    }

    // Parity item 308: descriptor-sync and
    // rescale placement are suppressed while
    // the host window is maximized (its
    // work-area rectangle never matches the
    // tracked guest bounds, so placing it
    // there undid the maximize on the next
    // heartbeat), as they already were
    // in-move and in fullscreen.
    {
        using lsm::compositor::window_sync_placement_due;
        // Ordinary window: placement due.
        assert(window_sync_placement_due(
            false, false, false));
        // Each host-owned state suppresses
        // it on its own.
        assert(!window_sync_placement_due(
            true, false, false));
        assert(!window_sync_placement_due(
            false, true, false));
        assert(!window_sync_placement_due(
            false, false, true));
        // Combinations stay suppressed.
        assert(!window_sync_placement_due(
            true, true, true));
        assert(!window_sync_placement_due(
            false, true, true));
        assert(!window_sync_placement_due(
            true, false, true));
    }

    // Parity item 309: a maximized host
    // window aspect-fits and centres the
    // frame in the work-area client (Linux
    // host_fit_scale / host_offset_*)
    // instead of drawing at the tracked
    // bounds in the top-left; fullscreen
    // keeps its own fitted path and menus
    // never fit.
    {
        using lsm::compositor::host_maximized_fit_rect;
        using lsm::compositor::maximized_fit_drawing;
        assert(maximized_fit_drawing(false, true, false));
        assert(!maximized_fit_drawing(false, false, false));
        assert(!maximized_fit_drawing(true, true, false));
        assert(!maximized_fit_drawing(false, true, true));
        // Wide source: fills the width,
        // letterboxed top/bottom.
        auto fit = host_maximized_fit_rect(
            1600, 1000, 1000, 500);
        assert(fit.x == 0 && fit.y == 100 &&
               fit.width == 1600 && fit.height == 800);
        // Tall source: fills the height,
        // letterboxed left/right.
        fit = host_maximized_fit_rect(
            1600, 1000, 500, 1000);
        assert(fit.x == 550 && fit.y == 0 &&
               fit.width == 500 && fit.height == 1000);
        // Exact aspect fills the client.
        fit = host_maximized_fit_rect(
            1600, 1000, 800, 500);
        assert(fit.x == 0 && fit.y == 0 &&
               fit.width == 1600 && fit.height == 1000);
        // A source larger than the client
        // scales down, never cropped.
        fit = host_maximized_fit_rect(
            800, 600, 1600, 900);
        assert(fit.x == 0 && fit.y == 75 &&
               fit.width == 800 && fit.height == 450);
        // Degenerate sizes fit nothing.
        fit = host_maximized_fit_rect(0, 1000, 800, 500);
        assert(fit.width == 0 && fit.height == 0);
        fit = host_maximized_fit_rect(1600, 1000, 0, 500);
        assert(fit.width == 0 && fit.height == 0);
        fit = host_maximized_fit_rect(1600, -1, 800, 500);
        assert(fit.width == 0 && fit.height == 0);
    }

    // Parity item 310: restoring a maximized
    // host window must not send the
    // pre-maximize rectangle to the guest:
    // bounds/scale changes made while
    // maximized (placement held, item 308)
    // made that rectangle differ from the
    // tracked bounds, so item 301's echo
    // tolerance no longer dropped it and
    // the guest was rolled back. The first
    // Move and Size after leaving maximized
    // are suppressed; genuine drags after
    // that still send.
    {
        using lsm::compositor::WindowRestoreEchoGate;
        using lsm::compositor::window_geometry_action_due;
        using lsm::compositor::window_geometry_points;
        using lsm::compositor::window_restore_echo_expire;
        using lsm::compositor::window_restore_echo_suppress;
        // The rollback that used to send: an
        // 800-point window at scale 1, scale
        // raised to 2 while maximized, the
        // restore rectangle is still 800 px,
        // which reads as 400 points -- far
        // past the echo tolerance.
        assert(window_geometry_points(800, 2.0) == 400);
        assert(window_geometry_action_due(
            800, 600, 400, 300));
        // Ordinary Move/Size are not echoes.
        WindowRestoreEchoGate gate;
        assert(!window_restore_echo_suppress(
            gate, true, false));
        assert(!window_restore_echo_suppress(
            gate, false, false));
        // Maximize: work-area Move/Size are
        // suppressed (item 304), in either
        // order, and repeated maximized
        // messages stay suppressed.
        assert(window_restore_echo_suppress(
            gate, false, true));
        assert(window_restore_echo_suppress(
            gate, true, true));
        assert(window_restore_echo_suppress(
            gate, false, true));
        // Restore, Move first: both echoes
        // suppressed, then genuine drags
        // send again.
        assert(window_restore_echo_suppress(
            gate, true, false));
        assert(window_restore_echo_suppress(
            gate, false, false));
        assert(!window_restore_echo_suppress(
            gate, true, false));
        assert(!window_restore_echo_suppress(
            gate, false, false));
        // Restore, Size first: same.
        assert(window_restore_echo_suppress(
            gate, false, true));
        assert(window_restore_echo_suppress(
            gate, false, false));
        assert(window_restore_echo_suppress(
            gate, true, false));
        assert(!window_restore_echo_suppress(
            gate, false, false));
        // A restore reporting only Size
        // leaves the Move echo armed; the
        // next sync expires it instead of
        // eating a genuine drag.
        assert(window_restore_echo_suppress(
            gate, true, true));
        assert(window_restore_echo_suppress(
            gate, false, false));
        window_restore_echo_expire(gate, false);
        assert(!window_restore_echo_suppress(
            gate, true, false));
        // A maximized window observed by sync
        // arms the gate even without its
        // WM_SIZE; its restore is suppressed.
        window_restore_echo_expire(gate, true);
        assert(window_restore_echo_suppress(
            gate, true, false));
        assert(window_restore_echo_suppress(
            gate, false, false));
        // Maximized -> minimized -> back to
        // maximized -> restored: the
        // minimized Size consumes one echo,
        // returning to maximized re-arms,
        // and the final restore is still
        // fully suppressed.
        assert(window_restore_echo_suppress(
            gate, false, true));
        assert(window_restore_echo_suppress(
            gate, false, false));  // minimized
        window_restore_echo_expire(gate, false);
        assert(window_restore_echo_suppress(
            gate, false, true));  // maximized again
        assert(window_restore_echo_suppress(
            gate, true, false));
        assert(window_restore_echo_suppress(
            gate, false, false));
        assert(!window_restore_echo_suppress(
            gate, true, false));
    }

    // Parity item 311: host maximize/
    // fullscreen resizes the guest window
    // to the host aspect (Linux
    // apply_host_fs_state): Maximize mode 1
    // on entering or on a >0.5% aspect
    // change, mode 2 on leaving both.
    // Windows never sent Maximize, so a
    // maximized bridge window letterboxed
    // at the guest's old aspect (item 309
    // fitted drawing).
    {
        using lsm::compositor::HostFsGuestState;
        using lsm::compositor::host_fs_guest_mode;
        HostFsGuestState state;
        // Normal window: nothing to restore.
        assert(host_fs_guest_mode(
                   state, false, 800, 600) == 0);
        assert(!state.applied);
        // Maximize (work-area client): ensure.
        assert(host_fs_guest_mode(
                   state, true, 1920, 1040) == 1);
        assert(state.applied);
        assert(state.aspect_w == 1920);
        assert(state.aspect_h == 1040);
        // Heartbeat syncs at the same aspect
        // and within 0.5% do not resend.
        assert(host_fs_guest_mode(
                   state, true, 1920, 1040) == 0);
        assert(host_fs_guest_mode(
                   state, true, 1924, 1040) == 0);
        // Fullscreen aspect differs by more
        // than 0.5%: ensure again, keeping
        // the agent's original restore bounds.
        assert(host_fs_guest_mode(
                   state, true, 1920, 1080) == 1);
        assert(state.aspect_h == 1080);
        // Leaving fullscreen back to the
        // maximized aspect ensures that too.
        assert(host_fs_guest_mode(
                   state, true, 1920, 1040) == 1);
        // An active state with no usable
        // client size sends nothing and keeps
        // the applied state for the exact
        // size that follows.
        assert(host_fs_guest_mode(
                   state, true, 0, 0) == 0);
        assert(state.applied);
        assert(host_fs_guest_mode(
                   state, true, 1920, 1040) == 0);
        // Restore: mode 2 exactly once.
        assert(host_fs_guest_mode(
                   state, false, 800, 600) == 2);
        assert(!state.applied);
        assert(state.aspect_w == 0);
        assert(state.aspect_h == 0);
        assert(host_fs_guest_mode(
                   state, false, 800, 600) == 0);
        // Maximizing again after a restore
        // ensures again (the agent saves the
        // then-current bounds).
        assert(host_fs_guest_mode(
                   state, true, 1280, 720) == 1);
        assert(host_fs_guest_mode(
                   state, false, 0, 0) == 2);
        // A first ensure with a degenerate
        // size does not latch the state.
        assert(host_fs_guest_mode(
                   state, true, -1, 720) == 0);
        assert(!state.applied);
        assert(host_fs_guest_mode(
                   state, true, 1280, 720) == 1);
    }

    // Parity item 312: streamer windows
    // drag the guest window to the
    // host-aspect rectangle on Maximize
    // mode 1 and back to the saved bounds
    // on mode 2 (bridge windows use the
    // guest agent, item 311).
    {
        using lsm::compositor::GuestWindowRect;
        using lsm::compositor::guest_rect_at_target;
        using lsm::compositor::guest_rect_drag_plan;
        using lsm::compositor::host_aspect_guest_rect;
        using lsm::compositor::streamer_maximize_skip_warning;
        // 16:9 host on a 1848x1019 guest:
        // height-bound, centred, below the
        // menu bar.
        const auto rect = host_aspect_guest_rect(
            1848, 1019, 30, 1920, 1080);
        assert(rect.x == 44 && rect.y == 30);
        assert(rect.w == 1758 && rect.h == 989);
        // Wider maximized client: still
        // height-bound, less side margin.
        const auto wide = host_aspect_guest_rect(
            1848, 1019, 30, 1920, 1040);
        assert(wide.x == 11 && wide.y == 30);
        assert(wide.w == 1825 && wide.h == 989);
        // Portrait host aspect: narrow,
        // centred.
        const auto tall = host_aspect_guest_rect(
            1848, 1019, 30, 800, 1200);
        assert(tall.x == 594 && tall.y == 30);
        assert(tall.w == 659 && tall.h == 988);
        // Unknown menu height falls back to
        // 30 (the agent's); a known one is
        // used as-is.
        const auto fallback = host_aspect_guest_rect(
            1848, 1019, 0, 1920, 1080);
        assert(fallback.y == 30 && fallback.h == 989);
        const auto menu25 = host_aspect_guest_rect(
            1848, 1019, 25, 1920, 1080);
        assert(menu25.x == 40 && menu25.y == 25);
        assert(menu25.w == 1767 && menu25.h == 994);
        // Degenerate inputs: no rectangle.
        assert(host_aspect_guest_rect(
                   0, 1019, 30, 1920, 1080).w == 0);
        assert(host_aspect_guest_rect(
                   1848, 1019, 30, 0, 1080).w == 0);
        assert(host_aspect_guest_rect(
                   1848, 1019, 30, 1920, 0).w == 0);
        assert(host_aspect_guest_rect(
                   1848, 30, 30, 1920, 1080).w == 0);
        // At-target tolerance is the agent's
        // 2 pt on every edge.
        assert(guest_rect_at_target(
            {46, 32, 1756, 987}, rect));
        assert(!guest_rect_at_target(
            {47, 30, 1758, 989}, rect));
        assert(!guest_rect_at_target(
            {44, 30, 1758, 986}, rect));
        // Full plan: corner drag to the
        // target corner, then title drag by
        // the origin delta, grab clear of
        // the traffic lights.
        const auto plan = guest_rect_drag_plan(
            {100, 100, 800, 600}, rect);
        assert(!plan.blocked && plan.count == 2);
        assert(plan.steps[0].from_x == 899);
        assert(plan.steps[0].from_y == 699);
        assert(plan.steps[0].to_x == 1801);
        assert(plan.steps[0].to_y == 1018);
        assert(plan.steps[1].from_x == 951);
        assert(plan.steps[1].from_y == 108);
        assert(plan.steps[1].to_x == 895);
        assert(plan.steps[1].to_y == 38);
        // Already there: no steps, not
        // blocked (no restore bounds saved).
        const auto done = guest_rect_drag_plan(
            {45, 31, 1757, 988}, rect);
        assert(!done.blocked && done.count == 0);
        // Same corner, shifted origin: title
        // drag only.
        const auto move = guest_rect_drag_plan(
            {100, 100, 800, 600},
            {100, 200, 800, 500});
        assert(!move.blocked && move.count == 1);
        assert(move.steps[0].from_x == 500);
        assert(move.steps[0].from_y == 108);
        assert(move.steps[0].to_x == 500);
        assert(move.steps[0].to_y == 208);
        // Same origin, bigger: corner only.
        const auto grow = guest_rect_drag_plan(
            {100, 100, 800, 600},
            {100, 100, 1000, 700});
        assert(!grow.blocked && grow.count == 1);
        assert(grow.steps[0].to_x == 1099);
        assert(grow.steps[0].to_y == 799);
        // Restore to a small saved rectangle
        // from the maximized one.
        const auto back = guest_rect_drag_plan(
            rect, {100, 100, 800, 600});
        assert(!back.blocked && back.count == 2);
        assert(back.steps[0].to_x == 899);
        assert(back.steps[0].to_y == 699);
        assert(back.steps[1].to_x -
                   back.steps[1].from_x == 56);
        assert(back.steps[1].to_y -
                   back.steps[1].from_y == 70);
        // Target corner left of the window
        // origin: unreachable by drag.
        const auto blocked = guest_rect_drag_plan(
            {1500, 100, 300, 600},
            {44, 30, 800, 989});
        assert(blocked.blocked && blocked.count == 0);
        // Degenerate current/target.
        assert(guest_rect_drag_plan(
                   {0, 0, 2, 600}, rect).blocked);
        assert(guest_rect_drag_plan(
                   {100, 100, 800, 600},
                   GuestWindowRect{}).blocked);
        // Skip warnings name the app and the
        // direction, never a title.
        assert(streamer_maximize_skip_warning(
                   "Finder", false) ==
               "Couldn't resize Finder to the "
               "host aspect in the macOS runtime "
               "while input was held; toggle "
               "fullscreen/maximize again.");
        assert(streamer_maximize_skip_warning(
                   "", true) ==
               "Couldn't restore app from the "
               "host aspect in the macOS runtime "
               "while input was held; toggle "
               "fullscreen/maximize again.");
    }

    // Parity item 319: a non-resizable
    // guest window is not title-moved to
    // the maximize target at its old
    // size. The streamer verifies the
    // corner drag against the window list
    // (it cannot know resizability
    // beforehand); the agent asks kAXSize
    // settable directly.
    {
        using lsm::compositor::GuestWindowRect;
        using lsm::compositor::guest_ax_size_set_allows;
        using lsm::compositor::guest_resize_drag_outcome;
        using lsm::compositor::guest_title_move_plan;
        using lsm::compositor::
            streamer_maximize_not_resized_warning;
        const GuestWindowRect before{100, 100, 800, 600};
        const GuestWindowRect target{44, 30, 1758, 989};
        // Reached the target size: title
        // move due at once.
        assert(guest_resize_drag_outcome(
                   before, {100, 100, 1758, 989},
                   target, 50) == 1);
        assert(guest_resize_drag_outcome(
                   before, {100, 100, 1756, 987},
                   target, 50) == 1);
        // Partial (clamped) resize: due,
        // the move centres the actual size.
        assert(guest_resize_drag_outcome(
                   before, {100, 100, 1200, 800},
                   target, 50) == 1);
        assert(guest_resize_drag_outcome(
                   before, {100, 100, 803, 600},
                   target, 50) == 1);
        // Unchanged size: wait, then skip
        // once the verify wait expires.
        assert(guest_resize_drag_outcome(
                   before, before, target, 0) == 0);
        assert(guest_resize_drag_outcome(
                   before, {100, 100, 802, 598},
                   target, 1199) == 0);
        assert(guest_resize_drag_outcome(
                   before, before, target, 1200) == 2);
        assert(guest_resize_drag_outcome(
                   before, before, target, 5000) == 2);
        // Restore whose target size already
        // equals the current size (bounds
        // saved by an older build for a
        // window that only moved): due at
        // once so it still moves back.
        assert(guest_resize_drag_outcome(
                   {44, 30, 800, 600},
                   {44, 30, 800, 600},
                   before, 0) == 1);
        // Title move at the target size
        // lands on the target origin, grab
        // clear of the traffic lights.
        const auto full = guest_title_move_plan(
            {100, 100, 1758, 989}, target);
        assert(!full.blocked && full.count == 1);
        assert(full.steps[0].to_x -
                   full.steps[0].from_x == -56);
        assert(full.steps[0].to_y -
                   full.steps[0].from_y == -70);
        assert(full.steps[0].from_y == 108);
        // A clamped size is centred in the
        // target rectangle.
        const auto clamped = guest_title_move_plan(
            {100, 100, 1200, 800}, target);
        assert(clamped.count == 1);
        assert(clamped.steps[0].to_x -
                   clamped.steps[0].from_x ==
               44 + (1758 - 1200) / 2 - 100);
        assert(clamped.steps[0].to_y -
                   clamped.steps[0].from_y ==
               30 + (989 - 800) / 2 - 100);
        // Already centred / degenerate.
        assert(guest_title_move_plan(
                   target, target).count == 0);
        assert(guest_title_move_plan(
                   {100, 100, 0, 600}, target)
                   .blocked);
        assert(guest_title_move_plan(
                   before, GuestWindowRect{})
                   .blocked);
        // Warnings name the app and the
        // direction, never a title.
        assert(streamer_maximize_not_resized_warning(
                   "Finder", false) ==
               "Couldn't resize Finder to the "
               "host aspect in the macOS "
               "runtime; its window did not "
               "resize, so it was left where "
               "it was.");
        assert(streamer_maximize_not_resized_warning(
                   "", true) ==
               "Couldn't restore app from the "
               "host aspect in the macOS "
               "runtime; its window did not "
               "resize, so it was left where "
               "it was.");
        // Agent kAXSize-settable decision:
        // known non-settable + a size change
        // refuses; unknown, settable, or an
        // equal target size allows.
        assert(!guest_ax_size_set_allows(
            true, false, 800, 600, 1758, 989));
        assert(!guest_ax_size_set_allows(
            true, false, 800, 600, 800, 989));
        assert(guest_ax_size_set_allows(
            true, false, 800, 600, 802, 598));
        assert(guest_ax_size_set_allows(
            true, true, 800, 600, 1758, 989));
        assert(guest_ax_size_set_allows(
            false, false, 800, 600, 1758, 989));
    }

    // Parity item 313: mouse side buttons
    // (back/forward) reach the guest as
    // protocol buttons 3/4 on every host
    // path, instead of Windows dropping
    // WM_XBUTTON*, Wayland reading an
    // unlisted code as a left click, X11
    // forwarding raw 8/9, and the streamer
    // dropping buttons above 2.
    {
        using lsm::compositor::mouse_button_from_evdev_code;
        using lsm::compositor::mouse_button_from_windows_xbutton;
        using lsm::compositor::mouse_button_from_x11_button;
        using lsm::compositor::qmp_mouse_button_name;
        // Already-mapped buttons keep their
        // exact protocol values.
        assert(mouse_button_from_evdev_code(0x110) == 0);
        assert(mouse_button_from_evdev_code(0x111) == 1);
        assert(mouse_button_from_evdev_code(0x112) == 2);
        assert(mouse_button_from_x11_button(1) == 0);
        assert(mouse_button_from_x11_button(3) == 1);
        assert(mouse_button_from_x11_button(2) == 2);
        // Side buttons on each host path.
        assert(mouse_button_from_evdev_code(0x113) == 3);
        assert(mouse_button_from_evdev_code(0x114) == 4);
        assert(mouse_button_from_x11_button(8) == 3);
        assert(mouse_button_from_x11_button(9) == 4);
        assert(mouse_button_from_windows_xbutton(1) == 3);
        assert(mouse_button_from_windows_xbutton(2) == 4);
        // Unlisted codes are dropped, never
        // guessed as left/middle; X11 wheel
        // buttons stay scroll (item 302).
        assert(mouse_button_from_evdev_code(0x115) == -1);
        assert(mouse_button_from_evdev_code(0) == -1);
        assert(mouse_button_from_x11_button(4) == -1);
        assert(mouse_button_from_x11_button(7) == -1);
        assert(mouse_button_from_x11_button(10) == -1);
        assert(mouse_button_from_x11_button(0) == -1);
        assert(mouse_button_from_windows_xbutton(0) == -1);
        assert(mouse_button_from_windows_xbutton(3) == -1);
        // QMP names the streamer queues.
        assert(std::string(qmp_mouse_button_name(0)) == "left");
        assert(std::string(qmp_mouse_button_name(1)) == "right");
        assert(std::string(qmp_mouse_button_name(2)) == "middle");
        assert(std::string(qmp_mouse_button_name(3)) == "side");
        assert(std::string(qmp_mouse_button_name(4)) == "extra");
        assert(std::string(qmp_mouse_button_name(5)).empty());
        assert(std::string(qmp_mouse_button_name(-1)).empty());
    }

    // Parity item 317: bridge windows
    // forward buttons 3/4 to the guest
    // agent, which posted every button
    // above 1 as other/centre. The
    // CGMouseButton number now matches
    // the protocol button; undefined
    // buttons drop instead of guessing
    // centre.
    {
        using lsm::compositor::guest_cg_mouse_button;
        // Already-correct buttons keep
        // their exact CGMouseButton value.
        assert(guest_cg_mouse_button(0) == 0);
        assert(guest_cg_mouse_button(1) == 1);
        assert(guest_cg_mouse_button(2) == 2);
        // Side buttons post as themselves.
        assert(guest_cg_mouse_button(3) == 3);
        assert(guest_cg_mouse_button(4) == 4);
        // Undefined buttons are dropped.
        assert(guest_cg_mouse_button(5) == -1);
        assert(guest_cg_mouse_button(255) == -1);
        assert(guest_cg_mouse_button(-1) == -1);
    }

    // Parity item 318: side buttons over a
    // bridge window's caption arrive as
    // WM_NCXBUTTON* (HTCAPTION hit-test),
    // not the client WM_XBUTTON* of item
    // 313, and fell to DefWindowProc while
    // non-client right/middle were
    // forwarded. The non-client decision
    // now covers all three.
    {
        using lsm::compositor::
            windows_nonclient_mouse_button;
        // Already-forwarded right/middle
        // keep their exact values.
        auto nc = windows_nonclient_mouse_button(
            0x00A4, 0);  // WM_NCRBUTTONDOWN
        assert(nc.button == 1 && nc.pressed &&
               nc.clicks == 1);
        nc = windows_nonclient_mouse_button(
            0x00A5, 0);  // WM_NCRBUTTONUP
        assert(nc.button == 1 && !nc.pressed &&
               nc.clicks == 1);
        nc = windows_nonclient_mouse_button(
            0x00A6, 0);  // WM_NCRBUTTONDBLCLK
        assert(nc.button == 1 && nc.pressed &&
               nc.clicks == 2);
        nc = windows_nonclient_mouse_button(
            0x00A7, 0);  // WM_NCMBUTTONDOWN
        assert(nc.button == 2 && nc.pressed &&
               nc.clicks == 1);
        nc = windows_nonclient_mouse_button(
            0x00A8, 0);  // WM_NCMBUTTONUP
        assert(nc.button == 2 && !nc.pressed &&
               nc.clicks == 1);
        nc = windows_nonclient_mouse_button(
            0x00A9, 0);  // WM_NCMBUTTONDBLCLK
        assert(nc.button == 2 && nc.pressed &&
               nc.clicks == 2);
        // Side buttons on the caption reach
        // the guest as buttons 3/4.
        nc = windows_nonclient_mouse_button(
            0x00AB, 1);  // WM_NCXBUTTONDOWN, XBUTTON1
        assert(nc.button == 3 && nc.pressed &&
               nc.clicks == 1);
        nc = windows_nonclient_mouse_button(
            0x00AC, 1);  // WM_NCXBUTTONUP, XBUTTON1
        assert(nc.button == 3 && !nc.pressed &&
               nc.clicks == 1);
        nc = windows_nonclient_mouse_button(
            0x00AB, 2);  // WM_NCXBUTTONDOWN, XBUTTON2
        assert(nc.button == 4 && nc.pressed &&
               nc.clicks == 1);
        nc = windows_nonclient_mouse_button(
            0x00AD, 2);  // WM_NCXBUTTONDBLCLK, XBUTTON2
        assert(nc.button == 4 && nc.pressed &&
               nc.clicks == 2);
        // An undefined X id, and messages
        // that are not non-client buttons,
        // are dropped.
        nc = windows_nonclient_mouse_button(
            0x00AB, 0);
        assert(nc.button == -1);
        nc = windows_nonclient_mouse_button(
            0x00AB, 3);
        assert(nc.button == -1);
        nc = windows_nonclient_mouse_button(
            0x00A1, 1);  // WM_NCLBUTTONDOWN
        assert(nc.button == -1);
        nc = windows_nonclient_mouse_button(0, 1);
        assert(nc.button == -1);
    }

    // Parity item 315: guest-minimized
    // bridge windows minimize the host
    // window (taskbar icon stays) and a
    // host restore sends Restore, like
    // Linux, instead of SW_HIDE with no
    // way back from the taskbar.
    {
        using lsm::compositor::GuestMinimizeState;
        using lsm::compositor::guest_minimize_host_minimized;
        using lsm::compositor::guest_minimize_host_restored;
        using lsm::compositor::guest_minimize_summary_minimized;
        using lsm::compositor::guest_minimize_sync_action;
        using lsm::compositor::guest_minimized_descriptor;
        // Descriptor test: agent guest-
        // minimized is visible=0 style 0x7;
        // transient 0x20 and visible are not.
        assert(guest_minimized_descriptor(false, 0x7));
        assert(!guest_minimized_descriptor(false, 0x27));
        assert(!guest_minimized_descriptor(true, 0x7));
        GuestMinimizeState st{};
        // Shown window, guest minimizes:
        // minimize host, heartbeat dedupes
        // once iconic.
        assert(guest_minimize_sync_action(
                   st, false, 0x7, true, false, true) == 1);
        assert(st.guest_minimized);
        assert(guest_minimize_sync_action(
                   st, false, 0x7, true, true, true) == 0);
        assert(guest_minimize_summary_minimized(st, true));
        assert(guest_minimize_summary_minimized(st, false));
        // Taskbar restore sends Restore once;
        // the heartbeat must not re-minimize
        // while the guest re-announces.
        assert(guest_minimize_host_restored(st));
        assert(!guest_minimize_host_restored(st));
        assert(guest_minimize_sync_action(
                   st, false, 0x7, true, false, true) == 0);
        // Minimizing again by hand re-arms
        // the restore retry.
        guest_minimize_host_minimized(st);
        assert(guest_minimize_host_restored(st));
        // Guest re-announces visible: state
        // clears, shown window left alone.
        assert(guest_minimize_sync_action(
                   st, true, 0x7, true, false, true) == 0);
        assert(!st.guest_minimized && !st.restore_pending);
        assert(!guest_minimize_summary_minimized(st, false));
        assert(guest_minimize_summary_minimized(st, true));
        // Host-only minimize: restore sends
        // nothing, sync leaves it iconic.
        assert(!guest_minimize_host_restored(st));
        assert(guest_minimize_sync_action(
                   st, true, 0x7, true, true, true) == 0);
        // Guest un-minimizes itself while
        // host-minimized: host stays as left.
        GuestMinimizeState self{};
        assert(guest_minimize_sync_action(
                   self, false, 0x7, true, false, true) == 1);
        assert(guest_minimize_sync_action(
                   self, true, 0x7, true, true, true) == 0);
        assert(!self.guest_minimized);
        // Created guest-minimized / hidden:
        // minimize action (icon appears).
        GuestMinimizeState created{};
        assert(guest_minimize_sync_action(
                   created, false, 0x7, true,
                   false, false) == 1);
        // Desktop mode hides even guest-
        // minimized; returning re-applies
        // minimize instead of hide/show.
        GuestMinimizeState desk{};
        assert(guest_minimize_sync_action(
                   desk, false, 0x7, false, false, true) == 2);
        assert(desk.guest_minimized);
        assert(guest_minimize_sync_action(
                   desk, false, 0x7, true, false, false) == 1);
        // Transient invisible and Desktop
        // mode still hide; a hidden visible
        // window shows without activating.
        GuestMinimizeState tr{};
        assert(guest_minimize_sync_action(
                   tr, false, 0x27, true, false, true) == 2);
        assert(!tr.guest_minimized);
        assert(guest_minimize_sync_action(
                   tr, true, 0x7, false, false, true) == 2);
        assert(guest_minimize_sync_action(
                   tr, true, 0x7, true, false, false) == 3);
    }

    // Parity item 316: Desktop -> Window
    // return restores the state the user
    // left each window in (shared
    // window_mode_return_action): minimized
    // windows come back as taskbar icons,
    // not un-minimized or icon-less.
    {
        using lsm::compositor::window_mode_return_action;
        // Normal visible window: show.
        assert(window_mode_return_action(
                   true, 0x7, false, false) == 1);
        // Host-only minimized (guest visible):
        // show minimized, do not un-minimize.
        assert(window_mode_return_action(
                   true, 0x7, true, false) == 2);
        // Guest-minimized, host iconic or not:
        // show minimized so the icon returns.
        assert(window_mode_return_action(
                   false, 0x7, true, false) == 2);
        assert(window_mode_return_action(
                   false, 0x7, false, false) == 2);
        // Restore pending (user restored, guest
        // re-announce outstanding): show, do
        // not re-minimize.
        assert(window_mode_return_action(
                   false, 0x7, false, true) == 1);
        assert(window_mode_return_action(
                   false, 0x7, true, true) == 1);
        // Transient invisible: stay hidden,
        // minimized flags do not resurrect it.
        assert(window_mode_return_action(
                   false, 0x27, false, false) == 0);
        assert(window_mode_return_action(
                   false, 0x27, true, false) == 0);
        assert(window_mode_return_action(
                   false, 0x20, false, true) == 0);
        // Visible transient (menu): show.
        assert(window_mode_return_action(
                   true, 0x27, false, false) == 1);
        assert(window_mode_return_action(
                   true, 0x27, true, false) == 2);
    }

    std::cout << "lsm_app_install_status_tests: ok\n";
    return 0;
}
