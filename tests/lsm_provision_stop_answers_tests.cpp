// Parity item 213: the provision-stop
// answer. POST /api/provision/stop
// cancelled only the legacy job yet
// answered 200 {"ok":true} even while
// a real setup/import/app-install it
// cannot stop was running.
#include "lsm/provision_stop_answers.hpp"

#include <cassert>
#include <iostream>
#include <string>

int main() {
    using namespace lsm::runtime;

    // Nothing running: the idempotent
    // 200, no cancel needed -- the
    // requested state already holds.
    auto decision = provision_stop_decision(
        false, false, false, false);
    assert(!decision.cancel_legacy);
    assert(decision.code == 200);
    assert(decision.error.empty());

    // Only the legacy job: cancel it
    // and keep the success answer.
    decision = provision_stop_decision(
        true, false, false, false);
    assert(decision.cancel_legacy);
    assert(decision.code == 200);
    assert(decision.error.empty());

    // Real work without a legacy job:
    // nothing to cancel, and the 409
    // names what keeps running.
    decision = provision_stop_decision(
        false, true, false, false);
    assert(!decision.cancel_legacy);
    assert(decision.code ==
           kProvisionStopRefusalHttpCode);
    assert(decision.error ==
           kProvisionStopSetupError);
    decision = provision_stop_decision(
        false, false, true, false);
    assert(decision.code == 409);
    assert(decision.error ==
           kProvisionStopImportError);
    decision = provision_stop_decision(
        false, false, false, true);
    assert(decision.code == 409);
    assert(decision.error ==
           kProvisionStopAppInstallError);

    // Legacy job and real work: the
    // legacy job is still cancelled,
    // but the answer names the real
    // work that was not stopped
    // instead of claiming success.
    decision = provision_stop_decision(
        true, true, true, true);
    assert(decision.cancel_legacy);
    assert(decision.code == 409);
    assert(decision.error ==
           kProvisionStopSetupError);

    // Naming order is setup, import,
    // app installation (the item
    // 206/209 busy-gate order).
    decision = provision_stop_decision(
        false, false, true, true);
    assert(decision.error ==
           kProvisionStopImportError);
    decision = provision_stop_decision(
        true, false, false, true);
    assert(decision.cancel_legacy);
    assert(decision.error ==
           kProvisionStopAppInstallError);

    // The wording says this route
    // cannot stop the work, which the
    // existing busy refusals do not.
    for (const char* error :
         {kProvisionStopSetupError,
          kProvisionStopImportError,
          kProvisionStopAppInstallError}) {
        assert(std::string(error).find(
                   "cannot be stopped from "
                   "here") !=
               std::string::npos);
    }
    assert(std::string(
               kProvisionStopCancelError)
               .find("could not stop") !=
           std::string::npos);

    std::cout
        << "provision stop answers ok\n";
    return 0;
}
