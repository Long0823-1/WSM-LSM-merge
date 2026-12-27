#pragma once
// Parity item 126: the daemon
// VM install answers
// (the success answer of
// POST /api/vm/install and
// POST /api/guest/offline-repair).
// On Linux the install answer
// carries ok, vm_name and
// progress="/api/setup/progress",
// with the Linux escaping
// (quote, backslash, newline
// and carriage return; a tab
// or another control character
// stays raw), and the offline
// repair answer carries ok,
// repair="started" and the
// same progress. The Windows
// daemon answered the same
// fields in the same order but
// escaped its vm_name its own
// way (a carriage return or a
// control character dropped,
// a tab escaped), so a VM name
// carrying one did not read
// back the same on Windows,
// and built the repair answer
// as a literal string. Both
// daemons now build the
// answers here (the Linux
// bytes verbatim); each keeps
// its own install and repair
// mechanics, error answers
// and status codes.
#include <string>

namespace lsm::runtime {

// The Linux daemon's esc(),
// verbatim.
inline std::string
vm_install_json_escape(
    const std::string& s) {
    std::string o;
    for (char c : s) {
        if (c == '"' || c == '\\')
            o += '\\';
        if (c == '\n') o += "\\n";
        else if (c == '\r') o += "\\r";
        else o += c;
    }
    return o;
}

// POST /api/vm/install success,
// in the Linux field order.
inline std::string vm_install_json(
    const std::string& vm_name) {
    return "{\"ok\":true,\"vm_name\":\"" +
           vm_install_json_escape(vm_name) +
           "\",\"progress\":"
           "\"/api/setup/progress\"}";
}

// POST /api/guest/offline-repair
// success, in the Linux field
// order.
inline std::string
offline_repair_started_json() {
    return "{\"ok\":true,"
           "\"repair\":\"started\","
           "\"progress\":"
           "\"/api/setup/progress\"}";
}

// Parity item 135: whether an
// install/setup request body
// accepts Apple's license. On
// Linux both spellings count
// everywhere the flag is read
// (POST /api/vm/install for
// Tahoe and GoldenGate, and
// POST /api/setup/begin with
// its /api/provision/start
// alias): the Manager's JSON
// "\"license_accepted\":true"
// and the key=value form
// "license_accepted=true" a
// script posts. The Windows
// daemon read both on
// setup/begin but only the
// JSON spelling on
// vm/install, so the same
// install body was accepted
// on Linux and refused for an
// unaccepted license on
// Windows. Both daemons now
// read the flag here (the
// Linux rule verbatim -- a
// substring match, so spacing
// variants such as
// "\"license_accepted\": true"
// or "license_accepted = true"
// still do not count); each
// keeps its own install and
// setup mechanics, error
// answers and status codes.
inline bool daemon_license_accepted(
    const std::string& body) {
    return body.find(
               "\"license_accepted\":true") !=
               std::string::npos ||
           body.find(
               "license_accepted=true") !=
               std::string::npos;
}

// Parity item 154: the gate
// in front of POST
// /api/vm/install. On Linux
// the OS is parsed first and
// then the request is refused
// in this order, for every OS
// kind alike: setup already
// running, then an import or
// install already running,
// then a storage location that
// cannot be used; only after
// that does the shared install
// check refuse a planned
// (legacy) kind, a bad or
// taken VM name, or too little
// free space. The Windows
// daemon refused a legacy kind
// first, with its own wording
// (no version, "by WSM", no
// trailing period), combined
// the Tahoe setup/import busy
// refusal into one wording,
// and ignored a failed storage
// inspection on the Tahoe path
// (the check then ran on a
// zero free-space figure), so
// the same install request was
// refused for a different
// reason, in different words,
// on Windows. Both daemons now
// decide the gate here (the
// Linux order and wording
// verbatim; each caller still
// inspects storage only when
// nothing is running, as
// Linux did, and a planned kind
// reaches the shared install
// check on both OSes); each
// keeps its own install
// mechanics, error answers and
// status codes.
struct VmInstallGate {
    bool proceed = true;
    std::string error;
};

inline VmInstallGate vm_install_gate(
    bool setup_busy,
    bool import_running,
    bool storage_ok,
    const std::string& storage_error) {
    if (setup_busy)
        return {false,
                "macOS setup is already "
                "running."};
    if (import_running)
        return {false,
                "An import or install is "
                "already running."};
    if (!storage_ok)
        return {false,
                "Storage location cannot "
                "be used: " +
                    storage_error};
    return {};
}

// Parity item 157: the busy
// refusal in front of POST
// /api/guest/offline-repair.
// On Linux the daemon has no
// busy pre-check: the request
// reaches the provisioner,
// which refuses a setup or
// repair already running with
// "macOS setup/repair is
// already running" (no
// trailing period), and an
// import running on its own
// does not stop the repair
// from starting. The Windows
// daemon additionally refuses
// while an import runs -- a
// safety-side gate this item
// keeps, not loosens -- but
// answered both cases with one
// combined wording ("macOS
// setup or an import is
// already running."), so a
// setup-busy refusal read
// differently on Windows and
// neither case said which job
// was running. Both OSes now
// decide the wording here:
// setup/repair busy keeps the
// Linux wording verbatim (the
// Linux provisioner answers
// through this gate), and the
// Windows-only import refusal
// names the import with the
// wording both daemons already
// use for a running import.
// Each OS keeps its own repair
// mechanics, error answers
// and status codes (400 here
// on both).
struct OfflineRepairGate {
    bool proceed = true;
    std::string error;
};

inline OfflineRepairGate
offline_repair_gate(
    bool setup_busy,
    bool import_running) {
    if (setup_busy)
        return {false,
                "macOS setup/repair is "
                "already running"};
    if (import_running)
        return {false,
                "An import is already "
                "running."};
    return {};
}

// Parity item 181: the
// `user` field validation in
// front of POST
// /api/guest/offline-repair.
// On Linux the provisioner
// validates the hint before
// the busy refusal: a
// non-empty user over 64
// characters or carrying a
// character outside
// [A-Za-z0-9._-] is refused
// 400 as "macOS user name
// contains unsupported
// characters."; an empty
// user (absent, or a
// non-string value reading
// empty) proceeds and is
// detected later. The
// Windows daemon never read
// the body, so the same
// request started the repair
// (or hit the busy refusal)
// instead of the validation
// refusal. Both OSes now
// decide the validation here
// (the Linux rule and
// wording verbatim; the
// Linux provisioner answers
// through this gate, before
// its busy refusal as
// before); Windows reads
// `user` with the shared
// Linux JSON reader (item
// 106) and evaluates this
// gate before the item 157
// busy gate, keeping the
// Windows-only import
// refusal. Consuming the
// hint in the Windows
// repair itself is a
// separate design; each OS
// keeps its own repair
// mechanics, error answers
// and status codes (400 here
// on both).
inline OfflineRepairGate
offline_repair_user_gate(
    const std::string& user) {
    if (!user.empty() &&
        (user.size() > 64 ||
         user.find_first_not_of(
             "abcdefghijklmnopqrstuvwxyz"
             "ABCDEFGHIJKLMNOPQRSTUVWXYZ"
             "0123456789._-") !=
             std::string::npos))
        return {false,
                "macOS user name "
                "contains unsupported "
                "characters."};
    return {};
}

// Parity item 159: the busy
// refusal in front of POST
// /api/setup/begin (and its
// /api/provision/start alias).
// On Linux the request is
// parsed first -- the account
// and locale settings, then
// the csr options -- and only
// then does the provisioner
// refuse, in its own order:
// the unaccepted license,
// then a setup already
// running as "macOS setup is
// already running" (no
// trailing period); an import
// running on its own does not
// stop setup from starting.
// The Windows daemon refused
// a running import before any
// parsing, so the same
// malformed setup request was
// refused for a different
// reason on Windows, and its
// provisioner answered a
// setup already running as
// "Setup is already
// running.". Both OSes now
// decide the wording here:
// setup busy keeps the Linux
// wording verbatim (both
// provisioners answer through
// this gate), and the
// Windows-only import refusal
// -- a safety-side gate this
// item keeps, not loosens --
// names the import with the
// wording both daemons
// already use for a running
// import, evaluated only
// after the request parses
// and the license is
// accepted, as the Linux
// order puts those first.
// Each OS keeps its own setup
// mechanics, error answers
// and status codes (400 here
// on both).
struct SetupBeginGate {
    bool proceed = true;
    std::string error;
};

inline SetupBeginGate
setup_begin_gate(
    bool setup_busy,
    bool import_running) {
    if (setup_busy)
        return {false,
                "macOS setup is already "
                "running"};
    if (import_running)
        return {false,
                "An import is already "
                "running."};
    return {};
}

// Parity item 186: the
// existing-disk gate inside
// setup/begin with account
// settings. On Linux, after
// the license and the account
// validation and before the
// busy refusal, a served VM
// whose disk.qcow2 and
// opencore.qcow2 both exist
// but which is not a fresh
// install (no fresh-install
// state, or an origin other
// than "fresh" -- an imported
// disk) is refused unmodified
// in the wording below, and a
// fresh install already at
// phase "ready" answers
// ready without starting a
// job; a fresh install short
// of ready resumes. The
// Windows provisioner had no
// such gate: the same request
// on an imported disk started
// a setup job and rewrote the
// state to origin "fresh",
// and a ready fresh install
// was set up again. Both
// provisioners now decide
// here (the Linux rule and
// wording verbatim); the
// legacy fixed-account begin
// (no account settings) and
// the additional-VM existing
// check keep their own gates.
struct SetupBeginDiskGate {
    bool proceed = true;
    bool already_ready = false;
    std::string error;
};

inline SetupBeginDiskGate
setup_begin_disk_gate(
    bool disk_exists,
    bool opencore_exists,
    bool have_state,
    const std::string& origin,
    const std::string& phase) {
    const bool disk =
        disk_exists && opencore_exists;
    if (disk &&
        (!have_state || origin != "fresh"))
        return {false, false,
                "A macOS disk already "
                "exists and is not a LSM "
                "fresh install. It was "
                "not modified; imported "
                "disks use the manual "
                "guest-session steps."};
    if (disk && have_state &&
        phase == "ready")
        return {false, true, ""};
    return {};
}

// Parity item 160: the busy
// refusals inside the
// provisioner itself. For an
// additional-VM install the
// Linux provisioner refuses a
// setup already running
// before anything else --
// before the unaccepted
// license, the account
// validation, the VM name and
// the existing-VM check --
// with the setup_begin_gate
// wording above; the Windows
// provisioner checked the
// license, the account fields,
// the name and the existing
// VM first, so a request that
// raced a running setup (the
// daemon gate had already
// passed) was refused for a
// different reason on
// Windows. For first-boot
// repair the Linux
// provisioner answers a setup
// already running as "setup
// already running" (no
// trailing period, and no
// "macOS" prefix, unlike the
// begin gate); the Windows
// provisioner checked its
// SSH-tools prerequisite
// first and answered "Setup
// is already running.". Both
// OSes now decide the repair
// wording here (the Linux
// provisioner answers through
// this gate), Windows refuses
// additional-install busy
// first through
// setup_begin_gate, and the
// Windows SSH-tools
// prerequisite -- kept, not
// loosened -- is evaluated
// only once the repair has
// claimed the running slot,
// releasing it again when the
// tools are missing. Each OS
// keeps its own repair
// mechanics (the Linux
// fresh-install state check,
// the Windows first-boot
// repair), error answers and
// status codes (400 here on
// both).
struct SetupRepairGate {
    bool proceed = true;
    std::string error;
};

inline SetupRepairGate
setup_repair_gate(bool setup_busy) {
    if (setup_busy)
        return {false,
                "setup already "
                "running"};
    return {};
}

// Parity item 161: the
// existing-VM check inside
// the additional-VM install
// (begin_additional). On
// Linux the target folder
// counts as an existing VM
// when either marker is
// present -- vm.toml or
// disk.qcow2 -- so a folder
// left behind with only the
// disk (vm.toml removed, an
// interrupted cleanup) is
// still refused and the disk
// is not modified. The
// Windows provisioner
// checked vm.toml only, so
// that same leftover folder
// passed its second gate
// (the daemon's name check
// normally refuses the
// folder first; this gate is
// what stands when the
// folder appears after that
// check or the listing
// fails) and setup proceeded
// onto the existing disk.
// Both provisioners now
// decide here (the Linux
// rule and wording verbatim);
// an empty leftover folder
// with neither marker still
// proceeds on both OSes, as
// on Linux, and each OS
// keeps its own install
// mechanics, error answers
// and status codes (400 here
// on both).
struct AdditionalVmExistsGate {
    bool proceed = true;
    std::string error;
};

inline AdditionalVmExistsGate
additional_vm_exists_gate(
    const std::string& vm_name,
    bool vm_toml_exists,
    bool disk_exists) {
    if (vm_toml_exists || disk_exists)
        return {false,
                "VM '" + vm_name +
                    "' already exists and "
                    "was not modified; "
                    "choose another VM "
                    "name."};
    return {};
}

// Parity item 162: the order
// of the refusals inside the
// additional-VM install
// (begin_additional), after
// the busy refusal of item
// 160. On Linux the VM name
// and the existing-VM check
// (item 161) refuse before
// the unaccepted license and
// the account validation,
// which begin() evaluates
// only once the provisioner
// points at the new VM; the
// Windows provisioner
// checked the license and
// the account fields first,
// so a request whose target
// folder appeared after the
// daemon's name check (or
// whose name the daemon let
// through) was refused for
// a different reason on
// Windows when the license
// was also unaccepted or
// the account fields also
// invalid. Both provisioners
// now decide the order here
// (the Linux order and
// wording verbatim; the
// account validation error
// passes through unchanged).
// Each OS keeps its own
// name rule (the Windows
// charset/length rule is
// stricter and stays, not
// loosened), its own
// account requirement (the
// Windows legacy
// fixed-account install
// still passes no settings
// error), install mechanics,
// error answers and status
// codes (400 here on both).
// On Linux the license and
// settings inputs are the
// begin() step that follows
// this gate in the same
// order, so begin_additional
// passes them as satisfied
// here and begin() refuses
// them next, unchanged.
struct AdditionalVmBeginGate {
    bool proceed = true;
    std::string error;
};

inline AdditionalVmBeginGate
additional_vm_begin_gate(
    const std::string& vm_name,
    bool name_valid,
    bool vm_toml_exists,
    bool disk_exists,
    bool license_accepted,
    const std::string& settings_error) {
    if (!name_valid)
        return {false, "invalid VM name"};
    const auto exists =
        additional_vm_exists_gate(
            vm_name, vm_toml_exists,
            disk_exists);
    if (!exists.proceed)
        return {false, exists.error};
    if (!license_accepted)
        return {false,
                "Apple's license must be "
                "accepted before macOS "
                "can be installed."};
    if (!settings_error.empty())
        return {false, settings_error};
    return {};
}

}  // namespace lsm::runtime
