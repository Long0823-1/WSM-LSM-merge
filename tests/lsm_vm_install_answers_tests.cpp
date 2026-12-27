// Parity item 126: the daemon
// VM install answers
// (POST /api/vm/install and
// POST /api/guest/offline-repair
// success) follow the Linux
// contract on both OSes, with
// the Linux escaping; each OS
// keeps its own install and
// repair mechanics, error
// answers and status codes.
// Parity item 154 adds the
// vm/install gate in front of
// the shared install check.
// Parity item 157 adds the
// offline-repair busy gate.
// Parity item 159 adds the
// setup/begin busy gate.
// Parity item 160 adds the
// provisioner busy gates
// (additional-install busy
// first, first-boot repair
// busy wording).
// Parity item 161 adds the
// additional-VM existing
// check (vm.toml or
// disk.qcow2).
// Parity item 162 adds the
// additional-VM refusal
// order (name, existing,
// license, account).
// Parity item 181 adds the
// offline-repair `user`
// field validation.
// Parity item 186 adds the
// setup/begin existing-disk
// gate.
#include "lsm/vm_install_answers.hpp"

#include <cassert>
#include <iostream>
#include <string>
#include <utility>

namespace {
using lsm::runtime::
    offline_repair_started_json;
using lsm::runtime::
    vm_install_json;
using lsm::runtime::
    daemon_license_accepted;
using lsm::runtime::
    vm_install_gate;
using lsm::runtime::
    offline_repair_gate;
using lsm::runtime::
    offline_repair_user_gate;
using lsm::runtime::
    setup_begin_gate;
using lsm::runtime::
    setup_begin_disk_gate;
using lsm::runtime::
    setup_repair_gate;
using lsm::runtime::
    additional_vm_exists_gate;
using lsm::runtime::
    additional_vm_begin_gate;
using lsm::runtime::
    vm_install_json_escape;

void expect(const std::string& got,
            const std::string& want,
            const char* what) {
    if (got != want) {
        std::cerr << what << ": got ["
                  << got << "] want ["
                  << want << "]\n";
        assert(false);
    }
}
}  // namespace

int main() {
    // The Linux escaping: quote,
    // backslash, newline and
    // carriage return escape; a
    // tab and another control
    // character stay raw.
    expect(vm_install_json_escape(
               "a\"b\\c\nd\re\tf\x01g"),
           "a\\\"b\\\\c\\nd\\re\tf\x01g",
           "escape");

    // Field order: ok, vm_name,
    // progress.
    expect(vm_install_json(
               "Tahoe\r\n\t\x01"
               "\"VM\\1\""),
           "{\"ok\":true,\"vm_name\":"
           "\"Tahoe\\r\\n\t\x01"
           "\\\"VM\\\\1\\\"\","
           "\"progress\":"
           "\"/api/setup/progress\"}",
           "vm install");

    expect(vm_install_json(""),
           "{\"ok\":true,\"vm_name\":\"\","
           "\"progress\":"
           "\"/api/setup/progress\"}",
           "vm install empty");

    // Field order: ok, repair,
    // progress.
    expect(offline_repair_started_json(),
           "{\"ok\":true,"
           "\"repair\":\"started\","
           "\"progress\":"
           "\"/api/setup/progress\"}",
           "offline repair started");

    // Parity item 135: both
    // license spellings count
    // (the Manager's JSON and
    // the key=value form), as a
    // substring match; spacing
    // variants and false do not.
    assert(daemon_license_accepted(
        "{\"os\":\"tahoe\","
        "\"license_accepted\":true}"));
    assert(daemon_license_accepted(
        "{\"os\":\"tahoe\"} "
        "license_accepted=true"));
    assert(daemon_license_accepted(
        "license_accepted=true\n"));
    assert(!daemon_license_accepted(
        "{\"license_accepted\":false}"));
    assert(!daemon_license_accepted(
        "license_accepted=false"));
    assert(!daemon_license_accepted(
        "{\"license_accepted\": true}"));
    assert(!daemon_license_accepted(
        "license_accepted = true"));
    assert(!daemon_license_accepted(""));


    // Parity item 154: the gate
    // refuses in the Linux order
    // -- setup running, then an
    // import/install running,
    // then an unusable storage
    // location -- with the Linux
    // wording, for every OS kind
    // alike; a planned kind is
    // refused only later, by the
    // shared install check.
    {
        const auto gate =
            vm_install_gate(true, true,
                            false, "nope");
        assert(!gate.proceed);
        expect(gate.error,
               "macOS setup is already "
               "running.",
               "gate setup busy");
    }
    {
        const auto gate =
            vm_install_gate(false, true,
                            false, "nope");
        assert(!gate.proceed);
        expect(gate.error,
               "An import or install is "
               "already running.",
               "gate import busy");
    }
    {
        const auto gate =
            vm_install_gate(false, false,
                            false, "nope");
        assert(!gate.proceed);
        expect(gate.error,
               "Storage location cannot "
               "be used: nope",
               "gate storage");
    }
    {
        const auto gate =
            vm_install_gate(false, false,
                            true, "ignored");
        assert(gate.proceed);
        expect(gate.error, "",
               "gate proceed");
    }

    // Parity item 157: the
    // offline-repair busy gate
    // refuses a setup/repair
    // already running in the
    // Linux provisioner's
    // wording verbatim (setup
    // wins when both run), and
    // the Windows-only import
    // refusal names the import;
    // nothing running proceeds.
    {
        const auto gate =
            offline_repair_gate(true,
                                true);
        assert(!gate.proceed);
        expect(gate.error,
               "macOS setup/repair is "
               "already running",
               "repair gate setup busy");
    }
    {
        const auto gate =
            offline_repair_gate(false,
                                true);
        assert(!gate.proceed);
        expect(gate.error,
               "An import is already "
               "running.",
               "repair gate import busy");
    }
    {
        const auto gate =
            offline_repair_gate(false,
                                false);
        assert(gate.proceed);
        expect(gate.error, "",
               "repair gate proceed");
    }

    // Parity item 181: the
    // offline-repair `user`
    // validation refuses a
    // non-empty user over 64
    // characters or carrying
    // a character outside
    // [A-Za-z0-9._-] in the
    // Linux provisioner's
    // wording verbatim; an
    // empty user and a
    // 64-character allowed
    // user proceed. The order
    // around it -- this gate
    // before the item 157
    // busy gate -- is pinned
    // by the contract test.
    for (const std::string& user :
         {std::string("bad user"),
          std::string("user@host"),
          std::string("user/name"),
          std::string(65, 'a')}) {
        const auto gate =
            offline_repair_user_gate(user);
        assert(!gate.proceed);
        expect(gate.error,
               "macOS user name "
               "contains unsupported "
               "characters.",
               "repair user gate refuse");
    }
    for (const std::string& user :
         {std::string(""),
          std::string("user.name-1_2"),
          std::string(64, 'a')}) {
        const auto gate =
            offline_repair_user_gate(user);
        assert(gate.proceed);
        expect(gate.error, "",
               "repair user gate proceed");
    }

    // Parity item 159: the
    // setup/begin busy gate
    // refuses a setup already
    // running in the Linux
    // provisioner's wording
    // verbatim (setup wins when
    // both run), and the
    // Windows-only import
    // refusal names the import;
    // nothing running proceeds.
    // The order around it --
    // parse, then license, then
    // this gate -- is pinned by
    // the contract test.
    {
        const auto gate =
            setup_begin_gate(true,
                             true);
        assert(!gate.proceed);
        expect(gate.error,
               "macOS setup is already "
               "running",
               "begin gate setup busy");
    }
    {
        const auto gate =
            setup_begin_gate(false,
                             true);
        assert(!gate.proceed);
        expect(gate.error,
               "An import is already "
               "running.",
               "begin gate import busy");
    }
    {
        const auto gate =
            setup_begin_gate(false,
                             false);
        assert(gate.proceed);
        expect(gate.error, "",
               "begin gate proceed");
    }

    // Parity item 186: the
    // existing-disk gate. Both
    // qcow2 images with no
    // fresh-install state, or
    // an origin other than
    // "fresh", refuse unmodified
    // in the Linux wording
    // verbatim; a fresh install
    // at phase "ready" answers
    // already-ready; a fresh
    // install short of ready
    // resumes, and a missing
    // image (either one) is no
    // existing disk at all. The
    // order around it --
    // license, account
    // validation, this gate,
    // then busy -- is pinned by
    // the contract test.
    for (const auto& state :
         {std::pair{false, ""},
          std::pair{true, "imported"}}) {
        const auto gate =
            setup_begin_disk_gate(
                true, true, state.first,
                state.second, "");
        assert(!gate.proceed);
        assert(!gate.already_ready);
        expect(gate.error,
               "A macOS disk already "
               "exists and is not a LSM "
               "fresh install. It was "
               "not modified; imported "
               "disks use the manual "
               "guest-session steps.",
               "disk gate imported");
    }
    {
        const auto gate =
            setup_begin_disk_gate(
                true, true, true,
                "fresh", "ready");
        assert(!gate.proceed);
        assert(gate.already_ready);
        expect(gate.error, "",
               "disk gate ready");
    }
    for (const auto& images :
         {std::pair{true, true},
          std::pair{true, false},
          std::pair{false, true},
          std::pair{false, false}}) {
        const auto gate =
            setup_begin_disk_gate(
                images.first,
                images.second, true,
                "fresh", "prepared");
        assert(gate.proceed);
        assert(!gate.already_ready);
        expect(gate.error, "",
               "disk gate resume");
    }
    {
        // No state but also no
        // opencore image: not an
        // existing disk, proceeds
        // like a new install.
        const auto gate =
            setup_begin_disk_gate(
                true, false, false,
                "", "");
        assert(gate.proceed);
        assert(!gate.already_ready);
    }

    // Parity item 160: the
    // first-boot repair busy
    // gate refuses a setup
    // already running in the
    // Linux provisioner's
    // wording verbatim ("setup
    // already running", no
    // period, no "macOS"
    // prefix); nothing running
    // proceeds. The order
    // around it -- additional-
    // install busy before the
    // license/validation/name/
    // existing checks, repair
    // busy before the Windows
    // SSH-tools prerequisite --
    // is pinned by the contract
    // test.
    {
        const auto gate =
            setup_repair_gate(true);
        assert(!gate.proceed);
        expect(gate.error,
               "setup already "
               "running",
               "repair gate busy");
    }
    {
        const auto gate =
            setup_repair_gate(false);
        assert(gate.proceed);
        expect(gate.error, "",
               "repair gate proceed");
    }

    // Parity item 161: the
    // additional-VM existing
    // check counts either
    // marker -- vm.toml alone,
    // a leftover disk.qcow2
    // alone, or both -- as an
    // existing VM, refused in
    // the Linux wording
    // verbatim; neither marker
    // (an empty leftover
    // folder) proceeds.
    for (const auto& markers :
         {std::pair{true, false},
          std::pair{false, true},
          std::pair{true, true}}) {
        const auto gate =
            additional_vm_exists_gate(
                "Tahoe-2", markers.first,
                markers.second);
        assert(!gate.proceed);
        expect(gate.error,
               "VM 'Tahoe-2' already "
               "exists and was not "
               "modified; choose "
               "another VM name.",
               "exists gate refusal");
    }
    {
        const auto gate =
            additional_vm_exists_gate(
                "Tahoe-2", false, false);
        assert(gate.proceed);
        expect(gate.error, "",
               "exists gate proceed");
    }

    // Parity item 162: the
    // additional-VM refusals
    // decide in the Linux
    // order -- name, then
    // existing VM, then the
    // unaccepted license, then
    // the account validation
    // error verbatim; all
    // satisfied proceeds.
    {
        const auto gate =
            additional_vm_begin_gate(
                "Tahoe-2", false, true,
                true, false,
                "account error");
        assert(!gate.proceed);
        expect(gate.error,
               "invalid VM name",
               "begin order name first");
    }
    {
        const auto gate =
            additional_vm_begin_gate(
                "Tahoe-2", true, false,
                true, false,
                "account error");
        assert(!gate.proceed);
        expect(gate.error,
               "VM 'Tahoe-2' already "
               "exists and was not "
               "modified; choose "
               "another VM name.",
               "begin order exists "
               "before license");
    }
    {
        const auto gate =
            additional_vm_begin_gate(
                "Tahoe-2", true, false,
                false, false,
                "account error");
        assert(!gate.proceed);
        expect(gate.error,
               "Apple's license must be "
               "accepted before macOS "
               "can be installed.",
               "begin order license "
               "before account");
    }
    {
        const auto gate =
            additional_vm_begin_gate(
                "Tahoe-2", true, false,
                false, true,
                "account error");
        assert(!gate.proceed);
        expect(gate.error,
               "account error",
               "begin order account "
               "last");
    }
    {
        const auto gate =
            additional_vm_begin_gate(
                "Tahoe-2", true, false,
                false, true, "");
        assert(gate.proceed);
        expect(gate.error, "",
               "begin order proceed");
    }

    std::cout
        << "lsm_vm_install_answers_tests ok\n";
    return 0;
}
