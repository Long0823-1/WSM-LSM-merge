#pragma once
// Parity item 86: the app-install job contract is the Linux
// one -- POST /api/apps/install and /api/apps/add-builtin
// answer {"ok":true,"job":N,"vm_name":"<vm>"} (400
// "path is required" for an empty body), and
// GET /api/apps/install/status reports the job with its
// vm_name, which the Manager's pollInstall uses to keep
// another VM's install job out of the selected VM's library.
// The Windows daemon omitted vm_name from both answers, so
// that guard never fired on Windows and a served VM's
// install progress/completion was shown in whichever VM
// library was selected; an empty install body also started
// a job that then failed instead of answering 400. The JSON
// arithmetic lives here so both OSes pin it; the escaping
// and field order are the Linux daemon's verbatim, so Linux
// behaviour/strings are unchanged.
//
// Parity item 91: POST /api/apps/import is the same
// install job as POST /api/apps/install on Linux --
// one handler for install/import/add-builtin, the
// {"ok":true,"job":N,"vm_name":"<vm>"} start answer,
// 400 "invalid VM name" before 400 "path is
// required", and progress on
// GET /api/apps/install/status. The Windows daemon
// instead ran import synchronously: it only
// registered the bundle host-side (never installing
// it into macOS), created a Start-menu shortcut,
// and answered {"ok":true,"id":...,"name":...} (or
// a 400 register error), so a caller following the
// Linux contract got no job to poll and an app that
// was listed but not installed. Import now starts
// the same Windows install job as install; the
// endpoint classification lives here so both OSes
// pin it. Linux behaviour/strings are unchanged.
//
// Parity item 156: an install job creates no
// shortcut. The Linux install job records the app
// (and its icon) only -- "No desktop shortcut on
// install/launch either: only the Manager's
// per-app \"Create desktop shortcut\" creates
// one" -- while the Windows job also wrote Start
// menu and Desktop shortcuts for every installed
// or seeded built-in app, under the stage
// "Adding to Start menu and Desktop", so the same
// Manager install (and the daemon's app scan,
// which seeds through the same job) left
// shortcuts behind on Windows only, against the
// rule that a shortcut is created only by the
// explicit per-app operation. The decision and
// the recording stage live here so both OSes pin
// them; Linux behaviour/strings are unchanged.
//
// Parity item 163: the install-job body is the
// path literally. The Linux daemon checks only
// emptiness and hands the body to the job as
// posted, so a body carrying a trailing newline,
// spaces or quotes names that literal (missing)
// file and the job fails, and a whitespace-only
// body starts a job instead of answering the
// empty-body 400. The Windows daemon trimmed
// trailing CR/LF/space off the add-builtin body
// (a whitespace-only body was the 400, a
// newline-terminated guest path installed), and
// the Windows install job trimmed leading/
// trailing space/quote and trailing CR/LF off
// the install/import body, so the same body
// installed on Windows and failed on Linux.
// The body reading lives here so both OSes pin
// it; Linux behaviour/strings are unchanged,
// and the Windows busy refusal and guest-path
// vetting are kept, not loosened.
//
// Parity item 212: the Windows add-builtin
// start names its refusal. Linux runs
// install/import/add-builtin through one
// handler with no guest-path vetting and no
// busy refusal -- any non-empty body starts a
// job that registers the path as a built-in --
// while Windows keeps its guest-path vetting
// and one-job busy refusal (item 163). But
// start_builtin returned 0 for both refusals,
// so the daemon answered an invalid guest
// path with the busy 409 "LSM is busy adding
// another app." even when nothing was
// running, and a caller could not tell a bad
// path (never retryable) from a busy installer
// (retryable). The start outcome and its
// answers live here so both OSes pin them: an
// invalid guest path is a 400 naming the path
// problem (the common 400-invalid / 409-busy
// contract of the other routes; Linux has no
// such refusal to copy), decided before the
// busy state so it is the same answer whether
// or not a job is running, and the busy 409
// wording is the previous Windows answer
// verbatim. Linux behaviour/strings are
// unchanged.
#include <cstdint>
#include <map>
#include <mutex>
#include <string>
#include <utility>
#include <vector>

namespace lsm::runtime {

struct AppInstallStatusFields {
    uint64_t job = 0;
    bool running = false;
    bool done = false;
    bool ok = false;
    bool opens = true;
    int percent = 0;
    std::string stage;
    std::string file;
    std::string error;
    std::string vm_name;
    // (bundle id, display name) per installed app.
    std::vector<std::pair<std::string, std::string>> apps;
};

// The Linux daemon's esc(), verbatim.
inline std::string app_install_json_escape(const std::string& s) {
    std::string o;
    for (char c : s) {
        if (c == '"' || c == '\\') o += '\\';
        if (c == '\n') o += "\\n";
        else if (c == '\r') o += "\\r";
        else o += c;
    }
    return o;
}

inline std::string app_install_status_json(
    const AppInstallStatusFields& s) {
    std::string o = "{\"job\":" + std::to_string(s.job) +
        ",\"running\":" + (s.running ? "true" : "false") +
        ",\"done\":" + (s.done ? "true" : "false") +
        ",\"ok\":" + (s.ok ? "true" : "false") +
        ",\"opens\":" + (s.opens ? "true" : "false") +
        ",\"percent\":" + std::to_string(s.percent) +
        ",\"stage\":\"" + app_install_json_escape(s.stage) +
        "\",\"file\":\"" + app_install_json_escape(s.file) +
        "\",\"error\":\"" + app_install_json_escape(s.error) +
        "\",\"vm_name\":\"" + app_install_json_escape(s.vm_name) +
        "\",\"apps\":[";
    for (size_t i = 0; i < s.apps.size(); ++i) {
        if (i) o += ',';
        o += "{\"id\":\"" + app_install_json_escape(s.apps[i].first) +
             "\",\"name\":\"" +
             app_install_json_escape(s.apps[i].second) + "\"}";
    }
    o += "]}";
    return o;
}

// The Linux install/add-builtin start answer, verbatim.
inline std::string app_install_start_json(uint64_t job,
                                          const std::string& vm_name) {
    return "{\"ok\":true,\"job\":" + std::to_string(job) +
           ",\"vm_name\":\"" + app_install_json_escape(vm_name) +
           "\"}";
}

// The Linux empty-body answer, verbatim.
inline const char* app_install_path_required_json() {
    return "{\"ok\":false,\"error\":\"path is required\"}";
}

// The Linux install-job endpoints, verbatim: import
// is an alias of install, add-builtin is the same
// job with the builtin flag set.
inline bool app_install_endpoint(const std::string& path) {
    return path == "/api/apps/install" ||
           path == "/api/apps/import" ||
           path == "/api/apps/add-builtin";
}
inline bool app_install_endpoint_builtin(
    const std::string& path) {
    return path == "/api/apps/add-builtin";
}

// The Linux invalid-VM-name answer, verbatim; it is
// checked before the empty-body answer.
inline const char* app_install_invalid_vm_json() {
    return "{\"ok\":false,\"error\":\"invalid VM name\"}";
}

// The Linux install-job body reading, verbatim:
// the body is the path literally, and only a
// truly empty body is missing.
inline std::string app_install_body_path(
    const std::string& body) {
    return body;
}
inline bool app_install_body_missing(
    const std::string& body) {
    return app_install_body_path(body).empty();
}

// The Linux install job's shortcut decision,
// verbatim: install records the app only; the
// explicit per-app operation creates a shortcut.
inline bool app_install_creates_shortcut() {
    return false;
}

// The Windows add-builtin start outcome
// (parity item 212): the guest path is vetted
// before the busy state, so an invalid path is
// refused as invalid even while a job runs,
// and only a vetted path can be refused as
// busy.
enum class AppBuiltinStart {
    Started,
    InvalidPath,
    Busy,
};
inline AppBuiltinStart app_builtin_start_gate(
    bool guest_path_valid, bool busy) {
    if (!guest_path_valid)
        return AppBuiltinStart::InvalidPath;
    if (busy) return AppBuiltinStart::Busy;
    return AppBuiltinStart::Started;
}
struct AppBuiltinStartResult {
    AppBuiltinStart outcome = AppBuiltinStart::Busy;
    uint64_t job = 0;  // set only when Started
};
inline int app_builtin_start_http_code(
    AppBuiltinStart outcome) {
    switch (outcome) {
        case AppBuiltinStart::Started: return 200;
        case AppBuiltinStart::InvalidPath: return 400;
        case AppBuiltinStart::Busy: return 409;
    }
    return 409;
}
// The invalid-guest-path answer, in the shape
// of the other 400 answers ("invalid VM name").
inline const char* app_builtin_invalid_path_json() {
    return "{\"ok\":false,\"error\":"
           "\"invalid guest app path\"}";
}
// The busy answer, the previous Windows daemon
// wording verbatim.
inline const char* app_builtin_busy_json() {
    return "{\"ok\":false,\"error\":\"LSM is busy adding another app. Try again when it finishes.\"}";
}

// The stage while the installed apps are recorded
// in the library (icons included); no shortcut is
// being added, so the stage does not promise one.
inline const char* app_install_library_stage() {
    return "Adding to library";
}

// Parity item 272: opening the app after installing
// it is named when it fails. The Windows install job
// discarded launch_app()'s result (and its error), so
// an app that could not be opened -- the guest open
// command failed -- finished ok:true under the stage
// "<name> is installed" and the Manager toasted
// "<name> is installed and opening" over a window
// that never appeared. The install itself still
// succeeds (registration is its product, as with the
// item 269-271 icon warnings), but the failure is
// named in the job's error field, its final stage
// and the daemon log; the guest error text is not
// echoed (it can carry guest paths), only the app
// name. The Linux install job never opens the app
// itself (opens only tells the Manager the app is
// expected to open), so there is no Linux launch
// site to align; the decision and stage live here
// so both OSes pin them. Success stage bytes are
// unchanged.
inline std::string app_install_open_warning(
    const std::string& app_name, bool open_after,
    bool launched) {
    if (!open_after || launched) return {};
    const std::string name =
        app_name.empty() ? "app" : app_name;
    return "Couldn't open " + name +
           " after installing it; it is in your apps.";
}

inline std::string app_install_final_stage(
    const std::string& first_name, size_t app_count,
    bool builtin, bool open_failed) {
    std::string stage = app_count == 1
        ? (first_name + (builtin ? " is ready" : " is installed"))
        : (std::to_string(app_count) + " apps installed");
    if (open_failed)
        stage += app_count == 1
            ? ", but it couldn't be opened"
            : ", but " + first_name + " couldn't be opened";
    return stage;
}

// Parity item 275: preparing the guest installer
// workspace is named when it fails. The Windows install
// job discarded the guest mkdir (inbox + icons) result,
// so a guest where those folders could not be created
// failed later under a copy error that blamed the file
// being copied -- or, for a builtin app, finished with
// only the item 271 icon-fetch warning over an icons
// folder that never existed. The job now fails at the
// mkdir with this error; no guest path or guest error
// text is echoed. The Linux install job copies nothing
// into the guest, so there is no Linux mkdir site to
// align; the wording lives here so both OSes pin it.
// Success stage and bytes are unchanged.
inline const char* app_install_guest_workspace_error() {
    return "The installer workspace couldn't be prepared "
           "in the macOS runtime.";
}

// Parity item 276: the WindowStreamer first-connect
// guest workspace mkdir (icons + inbox, ahead of the
// lsm-trim copy that gates trim, prewarm, share mount
// and post-setup cleanup) discarded its result, and a
// failed trim-script copy skipped all of that work
// silently -- a guest whose cache folders could not be
// created, or whose trim script never arrived, looked
// exactly like a healthy first connect in every log.
// The streamer now logs this shared warning (empty
// when both steps landed) to window-stream.log; the
// flow itself is unchanged, so a failed mkdir still
// tries the copy and a failed copy still skips the
// gated work, only named. No guest path or guest
// error text is echoed. Linux has no WindowStreamer
// first-connect site to align; the wording lives here
// so both OSes pin it. Success behaviour and bytes
// are unchanged.
inline std::string guest_first_connect_warning(
    bool workspace_ok, bool trim_script_copied) {
    if (!workspace_ok && !trim_script_copied)
        return "Couldn't prepare the guest workspace "
               "folders or copy the runtime trim "
               "script into the macOS runtime; trim, "
               "app prewarm and share mount were "
               "skipped for this connection.";
    if (!workspace_ok)
        return "Couldn't prepare the guest workspace "
               "folders in the macOS runtime; app "
               "installs may fail until they can be "
               "created.";
    if (!trim_script_copied)
        return "Couldn't copy the runtime trim script "
               "into the macOS runtime; trim, app "
               "prewarm and share mount were skipped "
               "for this connection.";
    return "";
}

// Parity item 281: the first-connect runtime trim run
// (lsm-trim.sh over guest_exec) discarded its result
// except for gating post-setup cleanup: a nonzero exit
// (guest unreachable mid-run, timeout, script not
// runnable -- the script itself always exits 0) was
// silent, prewarm and share mount carried on, cleanup
// was skipped, and trim_report_ stored the output with
// no reader anywhere, so a trim that never applied
// looked exactly like a healthy first connect. The
// streamer now logs this shared warning (empty when
// the run landed) to window-stream.log; the flow is
// unchanged. No guest path or guest error text is
// echoed. Linux has no WindowStreamer trim site to
// align; the wording lives here so both OSes pin it.
// Success behaviour and bytes are unchanged.
inline std::string guest_trim_warning(bool ok) {
    if (ok) return "";
    return "Couldn't apply the runtime trim in the "
           "macOS runtime; background services and "
           "visual effects may stay on, and post-setup "
           "cleanup was skipped for this connection.";
}

// Parity item 278: files dropped onto a Mac app window
// (WindowStreamer::open_dropped_files) discarded every
// step's result -- the guest Downloads folder mkdir, the
// per-file copy (a failed file was a silent continue) and
// the final guest open -- so a drop that opened nothing,
// or only some of the files, looked exactly like a drop
// that never happened. The streamer now logs this shared
// warning (empty only when every dropped file was staged
// and opened) to window-stream.log; the flow itself is
// unchanged. No guest path, host path or guest error
// text is echoed, only counts. Linux has no
// WindowStreamer drop site to align; the wording lives
// here so both OSes pin it. Success behaviour and bytes
// are unchanged.
inline std::string dropped_files_warning(int total, int staged,
                                         bool workspace_ok,
                                         bool open_ok) {
    if (total <= 0) return "";
    if (staged >= total && workspace_ok && open_ok) return "";
    const std::string files =
        std::to_string(total) + (total == 1 ? " dropped file" : " dropped files");
    std::string warning;
    if (staged <= 0)
        warning = "Couldn't open any of the " + files +
                  " in the macOS runtime";
    else if (!open_ok)
        warning = "Couldn't open the " + files +
                  " in the macOS runtime";
    else if (staged >= total)
        warning = "Opened the " + files + " in the macOS runtime";
    else
        warning = "Opened " + std::to_string(staged) + " of the " +
                  files + " in the macOS runtime; the rest "
                  "couldn't be copied into it";
    if (!workspace_ok)
        warning += "; the dropped-files folder couldn't be "
                   "prepared there";
    else if (staged > 0 && staged < total && !open_ok)
        warning += "; only " + std::to_string(staged) +
                   " could be copied into it";
    return warning + ".";
}

// Parity item 278: the Windows-folders share mount
// (WindowStreamer::mount_share) discarded its guest
// mount/unmount result, and the follow-up link/sidebar
// step silently no-opped when the mount had failed, so
// a share that never mounted looked like a healthy one
// -- reveal_windows_drives even opened the empty mount
// folder and reported success (the fs/open 409 of item
// 224 never fired). mount_share now verifies the
// mounted/unmounted state in the guest, logs this shared
// warning (empty when the requested state was reached)
// to window-stream.log and returns the verdict, so the
// reveal answers RevealFailed instead of opening an
// empty folder. No guest path, share URL or guest error
// text is echoed. Linux mounts no WebDAV share into the
// guest this way; the wording lives here so both OSes
// pin it. Success behaviour and bytes are unchanged.
inline std::string share_mount_warning(bool on, bool ok) {
    if (ok) return "";
    if (on)
        return "Couldn't mount the Windows folders share "
               "in the macOS runtime; Windows files won't "
               "be visible there until it mounts.";
    return "Couldn't unmount the Windows folders share "
           "in the macOS runtime; it may still be visible "
           "there.";
}

// Parity item 282: the follow-up step after a
// successful share mount (WindowStreamer::mount_share:
// the Windows Desktop/Documents/Downloads home links,
// the one-shot Finder sidebar entries and the save
// dialog start folder) discarded its guest result --
// the command even ended in `true`, so a failed link,
// sidebar add or defaults write always reported
// success, and the .finder-sidebar done marker was
// touched regardless, so a sidebar setup that never
// landed was never retried. The guest command now
// verifies each link it makes, tracks every step's
// failure, writes the marker only when the sidebar
// step completed, and exits nonzero otherwise; the
// streamer logs this shared warning (empty when the
// step landed) to window-stream.log while the mount
// verdict itself stays successful. No guest path,
// host path, share URL or guest error text is
// echoed. Linux mounts no WebDAV share into the
// guest this way; the wording lives here so both
// OSes pin it. Success behaviour and bytes are
// unchanged.
inline std::string share_link_warning(bool ok) {
    if (ok) return "";
    return "Couldn't finish setting up the Windows "
           "folders links in the macOS runtime; the "
           "Windows Desktop, Documents and Downloads "
           "links or Finder sidebar entries may be "
           "missing there.";
}

// Parity item 283: the unhandled Setup Assistant step
// (WindowStreamer::setup_assistant_loop, after 20 s on
// an unrecognised screen) discarded its guest result --
// the command even ended in `true`, so a MiniBuddy
// relaunch flag that would not clear, or a leftover
// Setup Assistant that would not end, looked exactly
// like a handled one and was never retried (the step
// runs once per unhandled episode). The guest command
// now reads the flag back after deleting it (an absent
// flag is the cleared state, so the normal no-flag
// case stays silent), tracks a failed process lookup
// or SIGTERM, and reports the two failures as distinct
// exit-code bits; the streamer logs this shared
// warning (empty when both steps landed) to
// window-stream.log. No guest path or guest error
// text is echoed. Linux has no WindowStreamer
// setup-assistant site to align; the wording lives
// here so both OSes pin it. Success behaviour and
// bytes are unchanged.
inline std::string setup_assistant_dismiss_warning(
    bool launch_flag_cleared, bool assistant_ended) {
    if (launch_flag_cleared && assistant_ended)
        return "";
    if (!launch_flag_cleared && !assistant_ended)
        return "Couldn't clear the Setup Assistant "
               "relaunch flag or end the leftover "
               "Setup Assistant in the macOS "
               "runtime; it may stay on screen and "
               "show again at the next login.";
    if (!launch_flag_cleared)
        return "Couldn't clear the Setup Assistant "
               "relaunch flag in the macOS runtime; "
               "it may show again at the next login.";
    return "Couldn't end the leftover Setup "
           "Assistant in the macOS runtime; it may "
           "stay on screen until it is answered.";
}

// Parity item 279: the Windows clipboard push into the
// guest (WindowStreamer::set_guest_clipboard) discarded
// its guest pbcopy result, and the dedup record was set
// before the push, so a push that never landed was
// silent and the same text could never be retried --
// pasting in macOS kept using the previous clipboard
// with nothing in any log. The push now logs this
// shared warning (empty when it landed; the clipboard
// text itself is never echoed) to window-stream.log,
// and a failed push clears the dedup record when it is
// still the recorded text, so copying the same text
// again retries. Linux pushes no host clipboard into
// the guest this way; the wording lives here so both
// OSes pin it. Success behaviour and bytes are
// unchanged.
inline std::string guest_clipboard_push_warning(bool ok) {
    if (ok) return "";
    return "Couldn't copy the Windows clipboard into "
           "the macOS runtime; pasting there will use "
           "the previous clipboard.";
}

// A failed push may clear the dedup record only while
// the failed text is still the recorded one: a newer
// copy (either direction) recorded since must keep its
// dedup, and a landed push keeps it too.
inline bool guest_clipboard_push_clears_dedup(
    bool ok, bool still_recorded) {
    return !ok && still_recorded;
}

// Parity item 279: the recent-apps save
// (WindowStreamer::remember_recent) rewrote the per-VM
// list unchecked, truncating the old list first, so a
// failed or truncated write silently lost the recent
// list the next first-connect prewarms from. The save
// now closes and reads back, judged here against the
// exact bytes written, and a save that did not land is
// named in window-stream.log (no app id or path
// echoed). Linux keeps no such list; the verdict and
// wording live here so both OSes pin them. Success
// behaviour and bytes are unchanged.
inline bool recent_apps_save_persisted(
    bool stream_ok, const std::string& expected,
    const std::string& read_back, bool read_ok) {
    if (!stream_ok || !read_ok) return false;
    // The save writes in text mode (unchanged bytes), so
    // on Windows each "\n" lands as CRLF; judge the lines,
    // not the line-ending spelling.
    std::string lines;
    for (char c : read_back)
        if (c != '\r') lines += c;
    return lines == expected;
}

inline std::string recent_apps_save_warning(bool persisted) {
    if (persisted) return "";
    return "Couldn't save the recent-apps list for the "
           "macOS runtime; recently used apps may not "
           "be prewarmed at the next start.";
}

// Parity item 284: two WindowStreamer guest steps
// discarded their quick() results. Closing an app's
// last window quits it with a guest SIGTERM whose
// result was dropped, so an app that never got the
// signal stayed running windowless, invisible, and
// was never retried (the empty-since record is erased
// when the signal is sent). A click on a completely
// covered window is consumed and the app is raised
// with a guest open whose result was likewise
// dropped, so a raise that never landed ate the
// click silently. Both now name the failure in
// window-stream.log (app display name only; no
// guest/host path or guest error text). A SIGTERM
// that fails only because the app already exited is
// not a failure (the guest command re-checks the
// pid), and an app that answers SIGTERM with a save
// sheet still shows that sheet as before. Linux has
// no WindowStreamer window-close/covered-click site
// to align; the wording lives here so both OSes pin
// it. Success behaviour and bytes are unchanged.
inline std::string windowless_app_quit_warning(
    const std::string& app_name, bool quit_sent) {
    if (quit_sent) return {};
    const std::string name =
        app_name.empty() ? "app" : app_name;
    return "Couldn't quit " + name +
           " in the macOS runtime after its last "
           "window closed; it may still be running "
           "there with no window.";
}

inline std::string covered_window_raise_warning(
    const std::string& app_name, bool raised) {
    if (raised) return {};
    const std::string name =
        app_name.empty() ? "app" : app_name;
    return "Couldn't bring " + name +
           " to the front in the macOS runtime; "
           "the click that asked for it was held "
           "back, so click its window again.";
}

// Parity item 285: two more WindowStreamer host
// steps discarded their results. The taskbar
// identity/icon thread retried set_window_identity
// 20 times and dropped the final failure, and
// set_window_identity itself reported success when
// the property store or the icon load failed, so a
// window could keep a generic taskbar identity
// forever with nothing logged (the identity thread
// starts only on the first host sync). A window
// that left the guest list (or the menu bar strip
// being hidden) was erased from tracking whether
// or not destroy_window's PostMessage landed, so a
// failed post left a ghost host window that was
// never retried. The identity failure is now named
// when the window is still tracked (a window that
// closed meanwhile is not a failure), and a failed
// destroy keeps the tracking entry so the next
// window list / menu bar iteration retries it,
// named once per window. App display name only; no
// bundle id, icon path or host error text. Linux
// destroys synchronously (false there means the
// window is already gone) and has no WindowStreamer
// identity/destroy site to align; the wording
// lives here so both OSes pin it. Success
// behaviour and bytes are unchanged.
inline std::string window_identity_warning(
    const std::string& app_name, bool applied,
    bool still_tracked) {
    if (applied || !still_tracked) return {};
    const std::string name =
        app_name.empty() ? "app" : app_name;
    return "Couldn't set the Windows taskbar "
           "identity or icon for " + name +
           "; its window may group under a "
           "generic icon.";
}

inline std::string gone_window_destroy_warning(
    const std::string& app_name, bool destroyed,
    bool already_warned) {
    if (destroyed || already_warned) return {};
    const std::string name =
        app_name.empty() ? "app" : app_name;
    return "Couldn't close the Windows window "
           "for " + name + " after it closed in "
           "the macOS runtime; it may stay on "
           "screen while closing is retried.";
}

inline std::string menubar_destroy_warning(
    bool destroyed, bool already_warned) {
    if (destroyed || already_warned) return {};
    return "Couldn't hide the Windows menu bar "
           "strip; it may stay on screen while "
           "hiding is retried.";
}

// Parity item 286: the Windows guest bridge
// discarded destroy_window's result when the
// guest agent reported a window destroyed, and it
// keeps no tracking of its own, so a failed
// PostMessage left a ghost host window the agent
// never reports again. The bridge now keeps the
// failed destroy pending, retries it on later
// agent frames, and names it once per window in
// window-stream.log. The agent frame carries only
// the window id (the title may hold a document
// name), so no app or window name is echoed. A
// destroy that fails because the compositor is
// not running is not named: the pump thread's
// exit cleanup destroys every tracked window.
// Linux destroys synchronously (false there means
// already gone), so its bridge site needs no
// pending set. Success behaviour is unchanged.
inline std::string bridge_window_destroy_warning(
    bool destroyed, bool already_warned) {
    if (destroyed || already_warned) return {};
    return "Couldn't close a Windows window after "
           "it closed in the macOS runtime; it may "
           "stay on screen while closing is "
           "retried.";
}

// Parity item 287: the guest bridge also discarded
// create_or_update_window's and the clipboard
// bridge's results. A failed create (Windows
// PostMessage, Linux host-window creation) left
// the guest window missing with nothing logged;
// the agent's descriptor heartbeat (~2 s) retries
// it, so the failure is named once per window
// until a create lands. A failed guest->host
// clipboard copy left older text on the host
// clipboard, also silently; copies arrive only on
// change, so each failed copy is named (the text
// itself is never logged). The bridge's present
// and audio results stay best-effort on purpose:
// a present can fail because the create is still
// queued and the next frame retries, and an audio
// write fails on a full buffer (backpressure) or
// an uninitialised device, with the next chunk
// following. Success behaviour is unchanged.
inline std::string bridge_window_create_warning(
    bool created, bool already_warned) {
    if (created || already_warned) return {};
    return "Couldn't show a macOS runtime window "
           "on this PC; it may stay missing while "
           "showing it is retried.";
}

inline std::string bridge_clipboard_warning(
    bool applied) {
    if (applied) return {};
    return "Couldn't copy text from the macOS "
           "runtime to this PC's clipboard; "
           "pasting here may give older text.";
}

// Parity item 290: the Linux host-to-guest
// clipboard push discarded its bridge
// send_frame result, so a copy made while the
// guest agent was connected but the send
// failed never reached macOS and pasting
// there silently kept the previous clipboard
// (the Windows push names the same failure,
// item 279). A copy made while disconnected
// is the documented no-op (the runtime is not
// running) and stays silent. The clipboard
// text itself is never echoed. No retry: a
// partly-sent frame must not be resent, and
// copying again is the retry. Success
// behaviour is unchanged.
inline std::string host_clipboard_send_warning(
    bool sent, bool was_connected) {
    if (sent || !was_connected) return {};
    return "Couldn't copy this PC's clipboard "
           "into the macOS runtime; pasting "
           "there will use the previous "
           "clipboard.";
}

// Parity item 290: a key press or mouse
// button forwarded over the guest bridge
// discarded its send_frame result on both
// OSes, so input that failed while the agent
// was connected vanished silently (unlike
// move/scroll, a key/button is not superseded
// by the next event). The failure is named
// once per failure episode (a later
// successful send resets the naming); input
// while disconnected is the documented no-op
// and stays silent, and no key/button content
// is echoed. Success behaviour is unchanged.
inline std::string bridge_input_send_warning(
    bool sent, bool was_connected,
    bool already_warned) {
    if (sent || !was_connected || already_warned)
        return {};
    return "Couldn't send keyboard or mouse "
           "input to the macOS runtime; some "
           "input may have been lost.";
}

// Parity item 291: two more bridge sends
// discarded their result on both OSes. A
// discrete window action (minimize / maximize
// / restore / close, kinds 4-7) is not
// superseded by the next event, unlike move /
// resize / focus (kinds 1-3, still best-effort
// on purpose), so a connected failure left the
// window un-closed / un-minimized silently.
// Committed IME text (Linux on_input_text;
// Windows has no such callback and sends text
// as key events) likewise vanished silently,
// losing typed text. Both are named once per
// failure episode; disconnected stays the
// documented silent no-op and no action detail
// or text content is echoed. Success behaviour
// is unchanged.
inline std::string bridge_window_action_send_warning(
    bool sent, bool was_connected,
    bool already_warned, uint32_t action) {
    if (sent || !was_connected || already_warned ||
        action < 4 || action > 7)
        return {};
    return "Couldn't send a window action to "
           "the macOS runtime; the window may "
           "not have closed, minimized, "
           "maximized or restored.";
}

inline std::string bridge_input_text_send_warning(
    bool sent, bool was_connected,
    bool already_warned) {
    if (sent || !was_connected || already_warned)
        return {};
    return "Couldn't send typed text to the "
           "macOS runtime; some text may have "
           "been lost.";
}

// Parity item 292: the guest state-sync sends
// discarded their send_frame results. The
// rootless-visibility send (both OSes) tells
// the agent to start/stop rootless capture on
// a display-mode change; on Windows nothing
// re-sends it until the next mode apply, so a
// connected failure left the guest capturing
// behind the desktop (menus streamed only to
// be hidden) or not capturing in Window mode
// (stale windows) with nothing logged, behind
// a success answer. Linux re-sends it every
// idle tick, and likewise the guest-
// performance mode and capture density, so
// those heal on a later tick -- but a bridge
// that reports connected while every send
// fails stayed silent there too, and the
// capture-density dedup record was stored
// before the send, reading a failed density
// as already applied. All three are now
// named once per failure episode (a later
// successful send resets the naming),
// disconnected stays the documented silent
// no-op, and the density is recorded only
// when its send landed. Success behaviour
// and bytes are unchanged.
inline std::string rootless_visible_send_warning(
    bool sent, bool was_connected,
    bool already_warned, bool visible) {
    if (sent || !was_connected || already_warned)
        return {};
    return visible
        ? "Couldn't tell the macOS runtime to "
          "show its app windows; they may stay "
          "stale while this is retried."
        : "Couldn't tell the macOS runtime to "
          "stop showing its app windows; it "
          "may keep streaming them behind the "
          "desktop while this is retried.";
}

inline std::string guest_performance_send_warning(
    bool sent, bool was_connected,
    bool already_warned) {
    if (sent || !was_connected || already_warned)
        return {};
    return "Couldn't send the visual-effects "
           "setting to the macOS runtime; it "
           "may keep the previous setting while "
           "this is retried.";
}

inline std::string capture_density_send_warning(
    bool sent, bool was_connected,
    bool already_warned) {
    if (sent || !was_connected || already_warned)
        return {};
    return "Couldn't send the capture scale "
           "to the macOS runtime; its windows "
           "may stay blurry or oversized while "
           "this is retried.";
}

// The density dedup record may only advance
// when the send landed; a failed send keeps
// the previous record so the next apply
// retries instead of reading as applied.
inline double capture_density_recorded(
    bool sent, double attempted, double previous) {
    return sent ? attempted : previous;
}

// Parity item 288: the compositor's own control
// posts to its pump thread were discarded.
// set_windows_visible and set_ui_scale exchanged
// the new value in before posting, so a failed
// PostMessage (WM_LSM_SET_VISIBLE /
// WM_LSM_RESCALE) was never retried -- the same
// value read as already applied -- and rootless
// windows stayed visible in Desktop mode (or
// hidden in Window mode), or kept the old scale
// and input mapping, with nothing logged. The
// WM_DPICHANGED rescale post had the same shape.
// Both setters now report whether the post
// landed and keep it pending so the next call
// with the same value retries it; the daemon
// names a failure through the lines below. The
// pump quit posts (compositor and clipboard
// stop) were likewise discarded in front of an
// unconditional join(), so a failed post hung
// the daemon instead of stopping it; stop now
// retries the post (thread-message fallback)
// until it lands or the pump has exited. Linux
// applies visibility and scale synchronously,
// so its setters always report applied. The
// Manager WM_CLOSE post in the tray-quit path
// stays best-effort on purpose: a wait and a
// terminate fallback follow it. Success
// behaviour and bytes are unchanged.
inline std::string windows_visibility_warning(
    bool visible, bool applied) {
    if (applied) return {};
    return visible
        ? "Couldn't show the macOS runtime "
          "windows on this PC; they may stay "
          "hidden while showing them is "
          "retried."
        : "Couldn't hide the macOS runtime "
          "windows on this PC; they may stay "
          "on screen while hiding them is "
          "retried.";
}

inline std::string ui_scale_apply_warning(
    bool applied) {
    if (applied) return {};
    return "Couldn't apply the display scale "
           "to the macOS runtime windows on "
           "this PC; they may keep the "
           "previous size while applying it "
           "is retried.";
}

// Parity item 293: the remaining silent edges of
// the streamer drop / resize-drag / clipboard
// paths (items 278/279 named their main
// failures). A host copy over the shared-text
// limit was dropped by set_guest_clipboard
// before the item 279 push, and a guest copy
// at/over the watch script's limit was never
// sent to Windows, so pasting on the other
// side silently used the previous clipboard;
// the input-test text action likewise answered
// 200 for an oversized text that never reached
// the guest. A file drop onto a host window
// whose guest window had already vanished
// returned before the item 278 counts, and a
// resize drag whose start could not be matched
// to a resizable guest window never pressed
// the guest edge, so the whole drag silently
// changed nothing there. Oversized copies and
// an unmatched drag start are now named in
// window-stream.log (the clipboard text, file
// names and window title are never echoed),
// the drop reuses dropped_files_warning, and
// input-test answers 409 for oversized text.
// Audited and left best-effort on purpose:
// empty and disconnected clipboard copies
// (documented no-op), non-text guest copies
// (sharing is text-only), the top resize edge
// (the title bar; the compositor offers no
// resize band there), resize phases after a
// start that never matched, and the queued
// resize pointer/button delivery itself (the
// input thread retries the QMP
// input-send-event and logs a still-unacked
// delivery, item 291). Linux has no
// WindowStreamer drop/resize/clipboard-push
// site to align; the limit, verdicts and
// wording live here so both OSes pin them.
// Success behaviour and bytes are unchanged.
inline constexpr std::string::size_type
    kClipboardTextLimit = 1000000;

inline bool clipboard_text_too_large(
    std::string::size_type size) {
    return size > kClipboardTextLimit;
}

inline std::string clipboard_too_large_warning(
    bool to_guest, bool watching) {
    if (!watching) return {};
    return to_guest
        ? "Couldn't copy the Windows clipboard "
          "into the macOS runtime; the copied "
          "text is too large to share, so "
          "pasting there will use the previous "
          "clipboard."
        : "Couldn't copy the macOS clipboard "
          "to Windows; the copied text is too "
          "large to share, so pasting on "
          "Windows will use the previous "
          "clipboard.";
}

inline std::string resize_drag_start_warning(
    bool started) {
    if (started) return {};
    return "Couldn't start resizing a macOS "
           "runtime window; the drag won't "
           "change its size in the runtime.";
}

// Parity item 294: the daemon's auxiliary
// services failed at startup silently. The
// Windows clipboard monitor reported started
// unconditionally -- a failed window creation
// or clipboard-listener registration left
// host copies never reaching the runtime
// (items 279/290/293 name per-copy failures,
// but a monitor that never starts produces
// no copies to name) -- and both daemons
// discarded the monitor and audio-bridge
// start results. The Windows tray icon
// likewise discarded its window creation and
// Shell_NotifyIcon add (Explorer not ready at
// logon is the classic case; the
// TaskbarCreated re-add may still heal it),
// and the shutdown watcher's hidden window
// creation was discarded, so a failure left
// Windows shutdown unobserved and macOS to
// be killed mid-flight. Each failure is now
// named once in the daemon log; the Windows
// clipboard start reports honestly (an
// already-registered window class still
// counts as started). Audited and left
// best-effort on purpose: the unused
// SharedFolderManager registration (real
// shares load through load_shared_folders),
// the hide-runtime-windows WinEvent hook
// (a 400 ms poll thread covers it), non-text
// clipboard copies (sharing is text-only) and
// the tray icon image fallback. Success
// behaviour and bytes are unchanged.
inline std::string clipboard_monitor_start_warning(
    bool started) {
    if (started) return {};
    return "Couldn't start watching this PC's "
           "clipboard; copies made here won't "
           "reach the macOS runtime.";
}

// Parity item 298: a clipboard monitor that dies
// mid-run (Windows GetMessage error exit) is
// restarted throttled and named once per episode
// in the daemon log; before this it died silently
// and host copies never reached the runtime again
// until the daemon restarted.
inline std::string clipboard_monitor_died_warning() {
    return "The clipboard watcher on this PC "
           "stopped unexpectedly; restarting it, "
           "so copies made here may briefly not "
           "reach the macOS runtime.";
}

inline std::string audio_bridge_start_warning(
    bool started) {
    if (started) return {};
    return "Couldn't start the audio bridge "
           "on this PC; macOS sound may not "
           "play here.";
}

inline std::string tray_icon_warning(bool shown) {
    if (shown) return {};
    return "Couldn't show the LSM tray icon; "
           "the tray menu may not be "
           "available.";
}

inline std::string session_watcher_warning(
    bool watching) {
    if (watching) return {};
    return "Couldn't watch for Windows "
           "shutdown; macOS may not shut down "
           "cleanly when this PC shuts down "
           "or restarts.";
}

// Parity item 295: the covered-window raise
// (item 284) named every failure as a held-back
// click, but a scroll and a host focus change
// reach the same raise, so their failures were
// logged as a click the user never made. A
// completely covered window whose bundle id is
// unknown could not be raised at all: the
// click/scroll/focus was consumed silently on
// every attempt, and a host focus change for
// such a window never even tried the visible
// title-bar click that needs no bundle id (the
// host window read as focused while keystrokes
// went to the guest's frontmost app). The
// window list also kept the first owner/bundle
// it saw, so a bundle id reported later never
// replaced an empty one. The raise warning now
// names the input that asked (the click
// wording is item 284's verbatim), the
// unraisable case is named once per window per
// episode, and the audio bridge's remaining
// initialization leftovers are cleared so a
// failed start cannot read as a live device:
// Windows kept the enumerator/device/clients,
// COM reference and device name from a failed
// initialize (status kept naming the device)
// and claimed success when GetBufferSize
// failed (every write then found no room);
// Linux claimed success when the player could
// not even exec, and kept claiming it after
// the player died. Audited and left
// best-effort on purpose: a covered click or
// scroll inside the 300 ms raise throttle (a
// raise was just attempted; retrying the
// input is the recovery), the consumed input
// itself when the raise lands (the window
// coming to the front is the feedback), and
// per-chunk audio writes (item 287). App
// display name only; no bundle id, device
// name or error text echoed. Success
// behaviour and bytes are unchanged.
enum class CoveredWindowInput { Click, Scroll, Focus };

inline std::string covered_window_raise_warning(
    const std::string& app_name, bool raised,
    CoveredWindowInput input) {
    if (raised) return {};
    const std::string name =
        app_name.empty() ? "app" : app_name;
    if (input == CoveredWindowInput::Scroll)
        return "Couldn't bring " + name +
               " to the front in the macOS runtime; "
               "the scroll that asked for it was held "
               "back, so scroll its window again.";
    if (input == CoveredWindowInput::Focus)
        return "Couldn't bring " + name +
               " to the front in the macOS runtime; "
               "the focus change that asked for it "
               "was held back, so focus its window "
               "again.";
    return "Couldn't bring " + name +
           " to the front in the macOS runtime; "
           "the click that asked for it was held "
           "back, so click its window again.";
}

inline std::string covered_window_unraisable_warning(
    const std::string& app_name,
    CoveredWindowInput input, bool already_warned) {
    if (already_warned) return {};
    const std::string name =
        app_name.empty() ? "app" : app_name;
    const char* asked =
        input == CoveredWindowInput::Scroll
            ? "scroll"
            : input == CoveredWindowInput::Focus
                  ? "focus change"
                  : "click";
    return "Couldn't bring " + name +
           " to the front in the macOS runtime; "
           "its window is covered there and no "
           "raise could be sent for it, so the " +
           asked + " was held back.";
}

// Parity item 296: on_key checked only the host id
// base, never that the guest window still exists, so
// a key press on a host window whose guest window had
// vanished was queued to the guest's frontmost app --
// typing into a different app than the one focused on
// the host. The press is now held back and named once
// per episode; a release always goes through so a key
// held while its window vanished cannot stick in the
// guest. Mouse move over a vanished window stays
// best-effort (high-frequency, item 291) and the host
// focus check stays the OS's own key delivery.
inline std::string vanished_window_key_warning(
    bool pressed, bool already_warned) {
    if (!pressed || already_warned) return {};
    return "Couldn't send that keystroke to the "
           "macOS runtime; its window is no longer "
           "there, so the key was held back instead "
           "of going to another app.";
}

// Parity item 297: a click or scroll on a host
// window whose guest window had vanished fell
// through to the guest-agent bridge (the streamer
// returned false on the failed lookup, unlike
// on_key/on_window_action), which posted it at
// the window-local coordinates as absolute guest
// coordinates -- landing near the top-left of
// the guest screen, in whatever app is there.
// The press/scroll is now held back and named
// once per episode; a button release still goes
// through the streamer's own queue so a button
// held while its window vanished cannot stick,
// and non-streamer (bridge) windows keep the
// bridge path. Mouse move over a vanished
// window stays best-effort (item 296).
inline std::string vanished_window_pointer_warning(
    CoveredWindowInput input, bool already_warned) {
    if (already_warned ||
        input == CoveredWindowInput::Focus)
        return {};
    const char* what =
        input == CoveredWindowInput::Scroll
            ? "scroll"
            : "click";
    return std::string("Couldn't send that ") +
           what +
           " to the macOS runtime; its window is "
           "no longer there, so the " +
           what +
           " was held back instead of landing in "
           "another app.";
}

// Parity item 299: the Windows compositor
// reports pointer input in window-local points
// (the streamer adds the guest window origin
// itself), while the guest agent posts bridge
// input at absolute guest coordinates, as the
// Linux compositor already reports it. A bridge
// (non-streamer) window's click/scroll/move was
// therefore posted at its window-local point as
// an absolute guest point, landing near the
// top-left of the guest screen in another app
// unless the guest window sat at the origin.
// Translate by the tracked guest origin; with no
// tracked origin the point cannot be placed, so
// it is not delivered (a button release still
// passes at the local point, so a held button
// cannot stick -- the caller decides that).
struct BridgePointerPoint {
    bool deliver = false;
    int32_t x = 0;
    int32_t y = 0;
};

inline BridgePointerPoint bridge_pointer_guest_point(
    bool origin_known, int32_t origin_x, int32_t origin_y,
    int32_t local_x, int32_t local_y) {
    if (!origin_known) return {};
    return {true, origin_x + local_x, origin_y + local_y};
}

// Parity item 300: a key or mouse button held
// over the guest-agent bridge stuck in the
// guest when host focus/capture was lost
// (Alt-Tab, UAC, lock, capture stolen): the
// matching release was never delivered to the
// host window, and only the Windows streamer
// (QMP) path released its held input on focus
// loss -- the Linux on_focus_lost was empty
// and the Windows one released streamer input
// only. Both daemons now record every bridge
// press whose send landed and, on focus lost,
// send the matching releases (modifiers 0, so
// no modifier flag stays asserted) through
// the same named send as ordinary input
// (item 290). Only a landed press is recorded
// and only a landed release clears the record,
// so a failed release is retried at the next
// focus loss instead of sticking silently. A
// key is one entry per mac keycode -- the
// only identity the guest sees -- so host
// auto-repeat presses do not stack up
// releases; a button is one entry per button,
// kept at the last guest point it was seen
// (press, repeat press or move while held),
// so a held drag releases where the pointer
// was. Releasing something never pressed (or
// already released at an earlier focus loss)
// is a no-op. Success behaviour and bytes are
// otherwise unchanged.
struct HeldBridgeKey {
    uint64_t window_id = 0;
    uint32_t vk_code = 0;
    uint32_t mac_keycode = 0;
};
struct HeldBridgeButton {
    uint64_t window_id = 0;
    int32_t x = 0;
    int32_t y = 0;
    uint8_t button = 0;
    uint16_t clicks = 1;
};
struct HeldBridgeReleases {
    std::vector<HeldBridgeKey> keys;
    std::vector<HeldBridgeButton> buttons;
    bool empty() const {
        return keys.empty() && buttons.empty();
    }
};

class HeldBridgeInput {
  public:
    void note_key(uint64_t window_id, uint32_t vk_code,
                  uint32_t mac_keycode, bool pressed,
                  bool sent) {
        if (!sent) return;
        std::lock_guard<std::mutex> lk(mu_);
        if (pressed)
            keys_[mac_keycode] = {window_id, vk_code,
                                  mac_keycode};
        else
            keys_.erase(mac_keycode);
    }
    void note_button(uint64_t window_id, int32_t x,
                     int32_t y, uint8_t button,
                     uint16_t clicks, bool pressed,
                     bool sent) {
        if (!sent) return;
        std::lock_guard<std::mutex> lk(mu_);
        if (pressed)
            buttons_[button] = {window_id, x, y, button,
                                clicks};
        else
            buttons_.erase(button);
    }
    // A held button releases where the pointer
    // last was, not where it was pressed.
    void note_pointer_move(int32_t x, int32_t y) {
        std::lock_guard<std::mutex> lk(mu_);
        for (auto& [button, held] : buttons_) {
            (void)button;
            held.x = x;
            held.y = y;
        }
    }
    // Focus lost: everything still held is to be
    // released in the guest, and the record is
    // cleared so a second focus loss (or the
    // capture-changed echo of our own release)
    // sends nothing again.
    HeldBridgeReleases take_releases() {
        std::lock_guard<std::mutex> lk(mu_);
        HeldBridgeReleases out;
        for (const auto& [mac, key] : keys_) {
            (void)mac;
            out.keys.push_back(key);
        }
        for (const auto& [button, held] : buttons_) {
            (void)button;
            out.buttons.push_back(held);
        }
        keys_.clear();
        buttons_.clear();
        return out;
    }
    bool empty() const {
        std::lock_guard<std::mutex> lk(mu_);
        return keys_.empty() && buttons_.empty();
    }

  private:
    mutable std::mutex mu_;
    std::map<uint32_t, HeldBridgeKey> keys_;
    std::map<uint8_t, HeldBridgeButton> buttons_;
};

}  // namespace lsm::runtime
