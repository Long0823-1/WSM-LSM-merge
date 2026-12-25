#pragma once
#include <string>
#include <vector>

namespace lsm::runtime {

// Windows shortcut identity for a Mac app, shared so both OS test
// suites pin the exact file name / launcher arguments / taskbar id.
// Linux names its per-VM .desktop file lsm-<vm>-<bundle>.desktop
// (shell_integration_linux.cpp); Windows keeps the human app name
// and scopes it with the VM: "Safari (Tahoe).lnk". An empty VM
// name is the pre-per-VM legacy form ("Safari.lnk", launcher arg
// is just the bundle id) so existing shortcuts keep working.
inline std::string shortcut_safe_name(const std::string& name) {
    std::string out;
    for (unsigned char c : name) {
        if (c < 32 || c == '<' || c == '>' || c == ':' || c == '"' ||
            c == '/' || c == '\\' || c == '|' || c == '?' || c == '*')
            out += ' ';
        else
            out += static_cast<char>(c);
    }
    while (!out.empty() && (out.back() == ' ' || out.back() == '.'))
        out.pop_back();
    return out.empty() ? "Mac app" : out;
}

inline std::string shortcut_file_name(const std::string& app_name,
                                      const std::string& vm_name,
                                      unsigned int variant) {
    std::string name = shortcut_safe_name(app_name);
    if (!vm_name.empty())
        name += " (" + shortcut_safe_name(vm_name) + ")";
    if (variant == 1) name += " (macOS)";
    else if (variant > 1) name += " (macOS " + std::to_string(variant) + ")";
    return name + ".lnk";
}

inline std::string shortcut_launcher_args(const std::string& bundle_id,
                                          const std::string& vm_name) {
    auto quoted = [](const std::string& s) {
        std::string out = "\"";
        for (char c : s) if (c != '"') out += c;
        return out + "\"";
    };
    if (vm_name.empty()) return quoted(bundle_id);
    return quoted("--vm") + " " + quoted(vm_name) + " " + quoted(bundle_id);
}

inline std::string shortcut_aumid(const std::string& bundle_id,
                                  const std::string& vm_name) {
    auto clean = [](const std::string& s) {
        std::string out;
        for (unsigned char c : s) {
            const bool ok = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
                            (c >= '0' && c <= '9') || c == '.' || c == '_' || c == '-';
            out += ok ? static_cast<char>(c) : '-';
        }
        return out;
    };
    if (vm_name.empty()) return "LSM.App." + clean(bundle_id);
    return "LSM.App." + clean(vm_name) + "." + clean(bundle_id);
}

// Windows Manager desktop shortcut (`lsm desktop-shortcut`), the
// same "WSM" name the installer's Desktop shortcut uses. Variant
// numbering mirrors Linux's manager shortcut: a foreign file with
// the plain name is never overwritten, the next name is numbered
// from 2 ("WSM (2).lnk", like "Linux Subsystem for macOS (2)").
inline std::string manager_shortcut_file_name(unsigned int variant) {
    if (variant == 0) return "WSM.lnk";
    return "WSM (" + std::to_string(variant + 1) + ").lnk";
}

// Same comment text as the installer's WSM shortcut.
inline std::string manager_shortcut_description() {
    return "WSM (Windows Subsystem for macOS) Manager";
}

struct ShortcutLaunchTarget {
    std::string vm_name;   // empty: legacy shortcut, current VM
    std::string bundle_id;
    bool valid = false;
};

// lsmlaunch.exe argument form: [<bundle-id>] (legacy) or
// [--vm <vm> <bundle-id>] (per-VM shortcut).
inline ShortcutLaunchTarget shortcut_parse_launch_args(
        const std::vector<std::string>& args) {
    ShortcutLaunchTarget out;
    if (args.size() == 1 && !args[0].empty() && args[0] != "--vm") {
        out.bundle_id = args[0];
        out.valid = true;
    } else if (args.size() == 3 && args[0] == "--vm" &&
               !args[1].empty() && !args[2].empty()) {
        out.vm_name = args[1];
        out.bundle_id = args[2];
        out.valid = true;
    }
    return out;
}

} // namespace lsm::runtime
