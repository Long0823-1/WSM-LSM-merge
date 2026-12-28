#pragma once
// The guest assets a fresh install's offline payload carries, and
// which of them are required (parity item 235, fresh-install audit
// A2/A5/B-D3/D10). The table used to live inside
// prepare_fresh_install_payload with a `required` flag nothing read:
// every asset except lsm-offline-setup.sh was silently optional, so
// a payload missing the guest agent, the session-policy script or
// the ARM64 preparer still "succeeded" and the install only failed
// (or silently lost WindowMode/ARM apps) after macOS was installed.
// Required assets are now named here once, checked at setup
// preflight before any download, enforced when the payload is
// written, and carried by the legacy fixed-account payload too.
//
// Each entry lists the relative paths the asset is found under, in
// order: the installed share tree first (guest/, guest-agent/),
// then the source-checkout tree (lsm-guest/..., lsm-guest-agent/...,
// including prebuilt/ for the compiled agent/launcher). Resolution
// itself is guest_script_lookup's asset walk (ancestors included),
// shared with the guest-script search.
#include <string>
#include <vector>

namespace lsm::runtime {

struct FreshInstallAsset {
    const char* name;                 // payload file name
    std::vector<const char*> rels;    // candidate relative paths
    bool required;
};

inline const std::vector<FreshInstallAsset>& fresh_install_assets() {
    static const std::vector<FreshInstallAsset> assets = {
        {"lsm-offline-setup.sh",
         {"guest/lsm-offline-setup.sh",
          "lsm-guest/provision/lsm-offline-setup.sh"}, true},
        {"lsm-offline-repair.sh",
         {"guest/lsm-offline-repair.sh",
          "guest-agent/lsm-offline-repair.sh",
          "lsm-guest/provision/lsm-offline-repair.sh"}, false},
        {"lsm-session-policy.sh",
         {"guest/lsm-session-policy.sh",
          "guest-agent/lsm-session-policy.sh",
          "lsm-guest/agent/lsm-session-policy.sh"}, true},
        {"lsm-tcc-grant.sh",
         {"guest/lsm-tcc-grant.sh", "guest-agent/lsm-tcc-grant.sh",
          "lsm-guest/agent/lsm-tcc-grant.sh"}, true},
        {"Info.plist",
         {"guest-agent/Info.plist", "lsm-guest-agent/Info.plist"},
         true},
        {"lsm.png",
         {"guest-agent/lsm.png", "lsm-manager/lsm.png",
          "manager/lsm.png"}, true},
        {"lsm_guest_agent.m",
         {"guest-agent/lsm_guest_agent.m",
          "lsm-guest-agent/lsm_guest_agent.m"}, true},
        {"com.lsm.guestagent.plist",
         {"guest-agent/com.lsm.guestagent.plist",
          "lsm-guest-agent/com.lsm.guestagent.plist"}, true},
        {"install-in-guest-linux.sh",
         {"guest-agent/install-in-guest-linux.sh",
          "lsm-guest-agent/install-in-guest-linux.sh"}, true},
        {"lsm-guest-agent",
         {"guest-agent/lsm-guest-agent",
          "guest-agent/prebuilt/lsm-guest-agent",
          "lsm-guest-agent/prebuilt/lsm-guest-agent",
          "lsm-guest-agent/lsm-guest-agent"}, true},
        // Legacy agent flavor: only guests older than macOS 14 use
        // it; a Tahoe fresh install must not fail without it, but
        // it rides along whenever the payload carries it.
        {"lsm-guest-agent-legacy",
         {"guest-agent/lsm-guest-agent-legacy",
          "guest-agent/prebuilt/lsm-guest-agent-legacy",
          "lsm-guest-agent/prebuilt/lsm-guest-agent-legacy",
          "lsm-guest-agent/lsm-guest-agent-legacy"}, false},
        {"lsm-arm64-fixer.sh",
         {"guest/lsm-arm64-fixer.sh", "guest-agent/lsm-arm64-fixer.sh",
          "lsm-guest/arm64/lsm-arm64-fixer.sh"}, true},
        {"lsm-arm64-launcher",
         {"guest-agent/lsm-arm64-launcher",
          "guest-agent/prebuilt/lsm-arm64-launcher",
          "lsm-guest/arm64/prebuilt/lsm-arm64-launcher"}, true},
        {"lsm-arm64-preparer.py",
         {"guest/lsm-arm64-preparer.py",
          "guest-agent/lsm-arm64-preparer.py",
          "lsm-guest/arm64/lsm-arm64-preparer.py"}, true},
        {"lsm-arm64-watcher.py",
         {"guest/lsm-arm64-watcher.py",
          "guest-agent/lsm-arm64-watcher.py",
          "lsm-guest/arm64/lsm-arm64-watcher.py"}, true},
        {"lsm_arm64_common.py",
         {"guest/lsm_arm64_common.py",
          "guest-agent/lsm_arm64_common.py",
          "lsm-guest/arm64/lsm_arm64_common.py"}, true},
        {"install-arm64-preparer.sh",
         {"guest/install-arm64-preparer.sh",
          "guest-agent/install-arm64-preparer.sh",
          "lsm-guest/arm64/install-arm64-preparer.sh"}, true},
        // The hao-embed toolchain tarball (68 MB) is not in the git
        // repo (placement is an operator decision); when staged it
        // rides along, when absent ARM apps report it explicitly
        // instead of the whole install failing here.
        {"hao-embed-toolchain.tar.gz",
         {"guest-agent/hao-embed-toolchain.tar.gz",
          "guest-agent/prebuilt/hao-embed-toolchain.tar.gz",
          "lsm-guest/arm64/prebuilt/hao-embed-toolchain.tar.gz"},
         false},
    };
    return assets;
}

// Names of required assets for which `present(name)` is false, in
// table order. The preflight/payload error names them all at once
// instead of failing on the first missing file hours later.
template <typename Present>
inline std::vector<std::string> missing_required_fresh_assets(
        Present present) {
    std::vector<std::string> missing;
    for (const auto& a : fresh_install_assets())
        if (a.required && !present(a.name)) missing.emplace_back(a.name);
    return missing;
}

inline std::string join_asset_names(
        const std::vector<std::string>& names) {
    std::string out;
    for (const auto& n : names) {
        if (!out.empty()) out += ", ";
        out += n;
    }
    return out;
}

} // namespace lsm::runtime
