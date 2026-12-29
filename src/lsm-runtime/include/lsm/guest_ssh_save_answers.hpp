#pragma once
// Parity item 266: the per-VM guest SSH
// config save (guest-ssh-<vm>.conf, the
// route later apps-sync, streamer and
// password-change SSH lookups read)
// returned the stream state before close
// and never read the file back, and the
// provisioners discarded even that
// result at every finishing site
// (Windows record_setup_result, repair
// finish and GoldenGate finish; the
// Linux finishing sites likewise). A
// full disk or a locked destination
// therefore still finished setup as
// ready, and the next Refresh apps fell
// back to the environment route or a
// stale legacy guest-ssh.conf another
// VM had left -- or found no route at
// all -- with no trace of why. The save
// now counts only when the stream is
// good after close and the file parses
// back to the vm/target/key/user just
// written; a save that did not land
// also leaves the legacy file alone
// instead of retiring it over a record
// that never landed. The finishing
// flows keep their answers and log the
// shared line naming the VM. The Linux
// fresh-install writer already checked
// the result and now gets the verified
// answer too.
#include <string>

namespace lsm::runtime {

inline bool guest_ssh_config_save_landed(
    bool stream_good_after_close,
    bool readback_matches) {
    return stream_good_after_close &&
           readback_matches;
}

// Empty when it persisted, so callers
// log only failures. Names the VM
// only, never the target or key path.
inline std::string
guest_ssh_config_persist_log(
    const std::string& vm_name,
    bool persisted) {
    if (persisted) return "";
    return "could not persist the guest "
           "SSH config for VM " +
           vm_name +
           "; later apps sync may fall "
           "back to another SSH route";
}

} // namespace lsm::runtime
