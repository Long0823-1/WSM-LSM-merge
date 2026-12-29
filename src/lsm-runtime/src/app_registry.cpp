#include "lsm/paths.hpp"
#include "lsm/app_registry.hpp"
#include "lsm/app_icon_convert.hpp"
#include "lsm/internal_save_answers.hpp"
#include "lsm/app_library_save_answers.hpp"
#include "lsm/app_staging_answers.hpp"
#include "lsm/app_extract_answers.hpp"
#include "lsm/guest_ssh_save_answers.hpp"

#ifdef _WIN32
#include <windows.h>
#else
#include <sys/wait.h>
#include <unistd.h>
#endif

#include <algorithm>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <sstream>

namespace lsm::runtime {

namespace {

uint32_t bswap32(uint32_t v) noexcept {
    return ((v & 0x000000FFu) << 24) |
           ((v & 0x0000FF00u) << 8)  |
           ((v & 0x00FF0000u) >> 8)  |
           ((v & 0xFF000000u) >> 24);
}

std::string json_escape(const std::string& s) {
    std::string out;
    out.reserve(s.size() + 8);
    for (char c : s) {
        switch (c) {
            case '"': out += "\\\""; break;
            case '\\': out += "\\\\"; break;
            case '\n': out += "\\n"; break;
            case '\r': out += "\\r"; break;
            case '\t': out += "\\t"; break;
            default: out.push_back(c); break;
        }
    }
    return out;
}

// Lightweight XML Info.plist <key>K</key><string>V</string> extractor
std::string extract_plist_string(const std::string& xml, const std::string& key) {
    std::string needle = "<key>" + key + "</key>";
    auto pos = xml.find(needle);
    if (pos == std::string::npos) return {};
    auto s_open = xml.find("<string>", pos + needle.size());
    if (s_open == std::string::npos) return {};
    auto s_close = xml.find("</string>", s_open + 8);
    if (s_close == std::string::npos) return {};
    return xml.substr(s_open + 8, s_close - (s_open + 8));
}

} // namespace

BinaryArch inspect_macho_architecture(const std::string& file_path) {
    std::ifstream f(file_path, std::ios::binary);
    if (!f) return BinaryArch::Unknown;

    uint32_t magic = 0;
    f.read(reinterpret_cast<char*>(&magic), sizeof(magic));
    if (!f) return BinaryArch::Unknown;

    constexpr uint32_t CPU_TYPE_X86_64 = 0x01000007u;
    constexpr uint32_t CPU_TYPE_ARM64  = 0x0100000Cu;

    // MH_MAGIC_64 (little-endian on x86_64/arm64)
    if (magic == 0xFEEDFACFu) {
        uint32_t cputype = 0;
        f.read(reinterpret_cast<char*>(&cputype), sizeof(cputype));
        if (cputype == CPU_TYPE_X86_64) return BinaryArch::X86_64;
        if (cputype == CPU_TYPE_ARM64)  return BinaryArch::Arm64;
        return BinaryArch::Unknown;
    }

    // FAT_MAGIC / FAT_CIGAM (Universal binary)
    if (magic == 0xCAFEBABEu || magic == 0xBEBAFECA) {
        bool swap = (magic == 0xBEBAFECA);
        uint32_t nfat = 0;
        f.read(reinterpret_cast<char*>(&nfat), sizeof(nfat));
        if (swap) nfat = bswap32(nfat);
        if (nfat > 16) return BinaryArch::Unknown;

        bool has_x64 = false;
        bool has_arm64 = false;
        for (uint32_t i = 0; i < nfat; ++i) {
            uint32_t arch_hdr[5] = {};
            f.read(reinterpret_cast<char*>(arch_hdr), sizeof(arch_hdr));
            if (!f) break;
            uint32_t cputype = swap ? bswap32(arch_hdr[0]) : arch_hdr[0];
            if (cputype == CPU_TYPE_X86_64) has_x64 = true;
            if (cputype == CPU_TYPE_ARM64)  has_arm64 = true;
        }
        if (has_x64 && has_arm64) return BinaryArch::Universal;
        if (has_x64) return BinaryArch::X86_64;
        if (has_arm64) return BinaryArch::Arm64;
    }
    return BinaryArch::Unknown;
}

std::string arch_to_string(BinaryArch a) {
    switch (a) {
        case BinaryArch::X86_64:    return "x86_64";
        case BinaryArch::Arm64:     return "arm64";
        case BinaryArch::Universal: return "universal (x86_64+arm64)";
        default:                    return "unknown";
    }
}

bool inspect_macos_app(const std::string& path, AppBundleInfo& out, std::string& err) {
    namespace fs = std::filesystem;
    if (!fs::exists(path)) {
        err = "Path does not exist: " + path;
        return false;
    }

    out = AppBundleInfo{};
    out.bundle_path = fs::weakly_canonical(path).string();

    if (fs::is_directory(path)) {
        fs::path plist = fs::path(path) / "Contents" / "Info.plist";
        if (!fs::exists(plist)) {
            err = "Not a valid .app bundle (missing Contents/Info.plist)";
            return false;
        }
        std::ifstream pf(plist, std::ios::binary);
        std::ostringstream ss;
        ss << pf.rdbuf();
        std::string xml = ss.str();

        out.id = extract_plist_string(xml, "CFBundleIdentifier");
        out.name = extract_plist_string(xml, "CFBundleDisplayName");
        if (out.name.empty()) out.name = extract_plist_string(xml, "CFBundleName");
        if (out.name.empty()) out.name = fs::path(path).stem().string();
        if (out.id.empty()) out.id = "local.lsm." + out.name;

        out.version = extract_plist_string(xml, "CFBundleShortVersionString");
        out.min_macos = extract_plist_string(xml, "LSMinimumSystemVersion");

        std::string exec_name = extract_plist_string(xml, "CFBundleExecutable");
        if (!exec_name.empty()) {
            fs::path exec_p = fs::path(path) / "Contents" / "MacOS" / exec_name;
            out.executable_path = exec_p.string();
            out.arch = inspect_macho_architecture(out.executable_path);
        }

        // Fallback for binary Info.plist (bplist00, used by Safari & Apple system apps):
        // scan Contents/MacOS/* directly for the primary Mach-O executable and Contents/Resources/*.icns for icon
        if (out.executable_path.empty() || out.arch == BinaryArch::Unknown) {
            std::error_code ec;
            fs::path macos_dir = fs::path(path) / "Contents" / "MacOS";
            if (fs::is_directory(macos_dir, ec)) {
                for (const auto& entry : fs::directory_iterator(macos_dir, ec)) {
                    if (!entry.is_regular_file(ec)) continue;
                    BinaryArch a = inspect_macho_architecture(entry.path().string());
                    if (a != BinaryArch::Unknown) {
                        out.executable_path = entry.path().string();
                        out.arch = a;
                        break;
                    }
                }
            }
        }

        fs::path res_dir = fs::path(path) / "Contents" / "Resources";
        std::string icon_name = extract_plist_string(xml, "CFBundleIconFile");
        if (!icon_name.empty()) {
            fs::path icon_p = res_dir / icon_name;
            if (!fs::exists(icon_p) && icon_name.find('.') == std::string::npos)
                icon_p = res_dir / (icon_name + ".icns");
            if (fs::exists(icon_p)) {
                out.icon_path = icon_p.string();
                out.icon_source = "CFBundleIconFile";
            }
        }
        if (out.icon_path.empty()) {
            std::string named_icon = extract_plist_string(xml, "CFBundleIconName");
            fs::path assets = res_dir / "Assets.car";
            if (!named_icon.empty() && fs::exists(assets)) {
                out.icon_path = assets.string();
                out.icon_source = "CFBundleIconName";
            }
        }
        if (out.icon_path.empty()) {
            std::error_code ec;
            if (fs::is_directory(res_dir, ec)) {
                for (const auto& entry : fs::directory_iterator(res_dir, ec)) {
                    if (!entry.is_regular_file(ec)) continue;
                    std::string ext = entry.path().extension().string();
                    if (ext == ".icns" || ext == ".png") {
                        out.icon_path = entry.path().string();
                        out.icon_source = ext == ".icns" ? "icns" : "png";
                        break;
                    }
                }
                if (out.icon_path.empty() && fs::exists(res_dir / "Assets.car")) {
                    out.icon_path = (res_dir / "Assets.car").string();
                    out.icon_source = "Assets.car";
                }
            }
        }
    } else {
        out.name = fs::path(path).filename().string();
        out.id = "local.macho." + out.name;
        out.executable_path = out.bundle_path;
        out.arch = inspect_macho_architecture(out.executable_path);
        if (out.arch == BinaryArch::Unknown) {
            err = "File is not a recognized Mach-O executable or .app bundle.";
            return false;
        }
    }

    out.requires_arm64_translation = (out.arch == BinaryArch::Arm64);
    return true;
}

AppRegistry::AppRegistry(std::string storage_file) : storage_file_(std::move(storage_file)) {}

bool AppRegistry::load() {
    apps_.clear();
    std::ifstream f(storage_file_);
    if (!f) return true;
    // Simple line-oriented reload for our structured JSON entries
    std::string line;
    AppBundleInfo cur{};
    bool in_obj = false;
    auto extract_val = [](const std::string& l) -> std::string {
        auto colon = l.find(':');
        if (colon == std::string::npos) return {};
        auto q1 = l.find('"', colon + 1);
        if (q1 == std::string::npos) return {};
        std::string value;
        for (size_t i = q1 + 1; i < l.size(); ++i) {
            char c = l[i];
            if (c == '"') return value;
            if (c == '\\' && i + 1 < l.size()) {
                c = l[++i];
                if (c == 'n') c = '\n';
                else if (c == 'r') c = '\r';
                else if (c == 't') c = '\t';
            }
            value += c;
        }
        return {};
    };
    while (std::getline(f, line)) {
        const auto start = line.find_first_not_of(" \t\r\n");
        if (start != std::string::npos && line[start] == '{') { cur = AppBundleInfo{}; in_obj = true; }
        else if (start != std::string::npos && line[start] == '}' && in_obj) {
            if (!cur.id.empty()) apps_.push_back(cur);
            in_obj = false;
        } else if (in_obj) {
            if (line.find("\"id\"") != std::string::npos) cur.id = extract_val(line);
            else if (line.find("\"name\"") != std::string::npos) cur.name = extract_val(line);
            else if (line.find("\"version\"") != std::string::npos) cur.version = extract_val(line);
            else if (line.find("\"min_macos\"") != std::string::npos) cur.min_macos = extract_val(line);
            else if (line.find("\"bundle_path\"") != std::string::npos) cur.bundle_path = extract_val(line);
            else if (line.find("\"executable_path\"") != std::string::npos) cur.executable_path = extract_val(line);
            else if (line.find("\"icon_path\"") != std::string::npos) cur.icon_path = extract_val(line);
            else if (line.find("\"icon_source\"") != std::string::npos) cur.icon_source = extract_val(line);
            else if (line.find("\"source\"") != std::string::npos) cur.source = extract_val(line);
            else if (line.find("\"last_synced_at\"") != std::string::npos) cur.last_synced_at = extract_val(line);
            else if (line.find("\"arch\"") != std::string::npos) {
                std::string a = extract_val(line);
                if (a == "x86_64") cur.arch = BinaryArch::X86_64;
                else if (a == "arm64") cur.arch = BinaryArch::Arm64;
                else if (a.find("universal") != std::string::npos) cur.arch = BinaryArch::Universal;
                cur.requires_arm64_translation = (cur.arch == BinaryArch::Arm64);
            }
        }
    }
    return true;
}

bool AppRegistry::save() const {
    // Parity item 261: persisted means the
    // whole chain landed -- parent folder
    // ready (non-throwing), temp stream
    // good after close, rename over the
    // library, read-back identical. The
    // previous library survives a failed
    // save instead of being truncated
    // behind a true return.
    namespace fs = std::filesystem;
    std::error_code ec;
    const fs::path file(storage_file_);
    const fs::path parent = file.parent_path();
    if (!parent.empty()) fs::create_directories(parent, ec);
    const bool parent_ready =
        parent.empty() || fs::is_directory(parent, ec);
    const std::string json = to_json();
    const fs::path tmp = file.string() + ".tmp";
    bool stream_good = false;
    if (parent_ready) {
        std::ofstream f(tmp, std::ios::binary | std::ios::trunc);
        if (f) {
            f << json;
            f.flush();
            f.close();
            stream_good = static_cast<bool>(f);
        }
    }
    bool renamed = false;
    if (stream_good) {
        ec.clear();
        fs::rename(tmp, file, ec);
        if (ec) {  // rename-over-existing is not portable; retry once
            ec.clear();
            fs::remove(file, ec);
            ec.clear();
            fs::rename(tmp, file, ec);
        }
        renamed = !ec;
    }
    bool readback_matches = false;
    if (renamed) {
        std::ifstream f(file, std::ios::binary);
        std::ostringstream back;
        back << f.rdbuf();
        readback_matches = static_cast<bool>(f) &&
            internal_save_readback_matches(json, back.str());
    }
    if (!renamed) fs::remove(tmp, ec);
    return app_library_save_persisted(
        parent_ready, stream_good, renamed, readback_matches);
}

bool AppRegistry::register_app(const std::string& raw_path, AppBundleInfo& out, std::string& err) {
    namespace fs = std::filesystem;
    // Trim whitespace and optional surrounding quotes from pasted Windows Explorer paths
    std::string path = raw_path;
    while (!path.empty() && (path.front() == ' ' || path.front() == '"' || path.front() == '\r' || path.front() == '\n')) path.erase(path.begin());
    while (!path.empty() && (path.back() == ' ' || path.back() == '"' || path.back() == '\r' || path.back() == '\n')) path.pop_back();

    if (!fs::exists(path)) {
        err = "File or directory does not exist: " + path;
        return false;
    }

    std::string target_path = path;

    auto run_7z = [](const std::string& archive, const fs::path& out_dir) -> int {
        std::error_code ec;
        fs::create_directories(out_dir, ec);
#ifdef _WIN32
        std::string cmd = "\"C:\\Program Files\\7-Zip\\7z.exe\" x -y -o\"" + out_dir.string() + "\" \"" + archive + "\"";
        STARTUPINFOA si{}; si.cb = sizeof(si); PROCESS_INFORMATION pi{};
        if (!CreateProcessA("C:\\Program Files\\7-Zip\\7z.exe", cmd.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr, nullptr, &si, &pi)) return 99;
        WaitForSingleObject(pi.hProcess, 120000); DWORD exit_code = 0; GetExitCodeProcess(pi.hProcess, &exit_code);
        CloseHandle(pi.hThread); CloseHandle(pi.hProcess); return static_cast<int>(exit_code);
#else
        const char* tools[] = {"7z", "7zz", "bsdtar"};
        for (const char* tool : tools) {
            pid_t pid = ::fork(); if (pid < 0) return 99;
            if (pid == 0) {
                std::string out = "-o" + out_dir.string();
                if (std::string(tool) == "bsdtar") {
                    char* argv[] = {const_cast<char*>(tool), const_cast<char*>("-xf"), const_cast<char*>(archive.c_str()), const_cast<char*>("-C"), const_cast<char*>(out_dir.c_str()), nullptr};
                    ::execvp(argv[0], argv);
                } else {
                    char* argv[] = {const_cast<char*>(tool), const_cast<char*>("x"), const_cast<char*>("-y"), const_cast<char*>(out.c_str()), const_cast<char*>(archive.c_str()), nullptr};
                    ::execvp(argv[0], argv);
                }
                _exit(127);
            }
            int st = 0; ::waitpid(pid, &st, 0);
            int rc = WIFEXITED(st) ? WEXITSTATUS(st) : 1;
            if (rc != 127) return rc;
        }
        return 99;
#endif
    };

    // Finds a genuine top-level .app bundle (valid Info.plist + MacOS executable, ignoring nested Frameworks/*.app helpers and __MACOSX)
    auto find_best_app_bundle = [](const fs::path& root, std::string& found_path) -> bool {
        std::error_code ec;
        size_t best_depth = 9999;
        bool found = false;
        for (const auto& entry : fs::recursive_directory_iterator(root, fs::directory_options::skip_permission_denied, ec)) {
            if (!entry.is_directory(ec)) continue;
            if (entry.path().extension() != ".app") continue;
            std::string s = entry.path().string();
            if (s.find("__MACOSX") != std::string::npos) continue;
            if (s.find("/Contents/Frameworks/") != std::string::npos) continue;
            if (s.find("/Contents/Library/") != std::string::npos) continue;
            if (!fs::exists(entry.path() / "Contents" / "Info.plist", ec)) continue;
            if (!fs::exists(entry.path() / "Contents" / "MacOS", ec)) continue;

            // Prefer shallowest genuine .app bundle
            size_t depth = std::distance(entry.path().begin(), entry.path().end());
            if (depth < best_depth) {
                best_depth = depth;
                found_path = s;
                found = true;
            }
        }
        return found;
    };

    // Content-based + extension-based detection of extractable containers
    auto is_nested_container = [](const fs::path& p) -> bool {
        std::string name = p.filename().string();
        std::string ext = p.extension().string();
        std::transform(ext.begin(), ext.end(), ext.begin(),
                       [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
        if (name == "Payload" || name == "Payload~") return true;
        if (ext == ".apfs" || ext == ".hfs" || ext == ".hfsx" || ext == ".dmg" ||
            ext == ".pkg" || ext == ".mpkg" || ext == ".xar" || ext == ".cpio" ||
            ext == ".zip" || ext == ".tar" || ext == ".gz" || ext == ".tgz" ||
            ext == ".xz" || ext == ".bz2" || ext == ".img" || ext == ".iso") {
            return true;
        }
        // Sniff magic bytes for extensionless containers (e.g. XAR, GZIP, ZIP, APFS/HFS)
        std::ifstream f(p, std::ios::binary);
        if (!f) return false;
        uint8_t mag[8] = {};
        f.read(reinterpret_cast<char*>(mag), sizeof(mag));
        if (f.gcount() >= 4) {
            if (std::memcmp(mag, "xar!", 4) == 0) return true;
            if (mag[0] == 0x1F && mag[1] == 0x8B) return true; // gzip
            if (mag[0] == 'P' && mag[1] == 'K' && mag[2] == 0x03 && mag[3] == 0x04) return true; // zip
            if (std::memcmp(mag, "070701", 6) == 0 || std::memcmp(mag, "070707", 6) == 0) return true; // cpio
        }
        return false;
    };

    if (fs::is_regular_file(path)) {
        // Also stage original package into W:\Applications (F:\LSM\fs\Applications) for native guest-side installation.
        // Parity item 262: the staging result
        // decides, instead of being discarded
        // behind a registered answer (and a
        // "staged original" claim) when the
        // copy never landed.
        const fs::path staging_dir =
            fs::path(lsm::core::resolve_lsm_root()) / "fs" / "Applications";
        const fs::path staged = staging_dir / fs::path(path).filename();
        std::error_code copy_ec;
        fs::create_directories(staging_dir, copy_ec);
        copy_ec.clear();
        const bool staging_dir_ready = fs::is_directory(staging_dir, copy_ec);
        copy_ec.clear();
        const bool already_staged = staging_dir_ready &&
            fs::exists(staged, copy_ec) && !copy_ec &&
            fs::equivalent(path, staged, copy_ec) && !copy_ec;
        bool copy_reported = false;
        if (staging_dir_ready && !already_staged) {
            copy_ec.clear();
            copy_reported = fs::copy_file(
                path, staged,
                fs::copy_options::overwrite_existing, copy_ec) && !copy_ec;
        }
        std::error_code staged_ec, source_ec;
        const bool dest_size_matches =
            fs::is_regular_file(staged, staged_ec) && !staged_ec &&
            fs::file_size(staged, staged_ec) ==
                fs::file_size(path, source_ec) &&
            !staged_ec && !source_ec;
        if (!app_staging_copy_landed(staging_dir_ready, already_staged,
                                     copy_reported, dest_size_matches)) {
            // A partial copy must not stay
            // behind looking staged; an intact
            // previous copy (size still
            // matching) and a same-named folder
            // are left alone.
            std::error_code rm_ec;
            if (staging_dir_ready && !already_staged &&
                !dest_size_matches &&
                fs::is_regular_file(staged, rm_ec))
                fs::remove(staged, rm_ec);
            err = app_staging_copy_error(fs::path(path).filename().string());
            return false;
        }

        if (is_nested_container(path)) {
            std::string stem = fs::path(path).stem().string();
            fs::path extract_dir = fs::path(lsm::core::resolve_lsm_root() + "/runtime/apps/extracted") / stem;
            std::error_code ec;
            fs::remove_all(extract_dir, ec);

            // A stage folder that is missing
            // or unreadable counts as empty:
            // the extraction produced nothing
            // the search could use.
            auto extract_dir_empty = [](const fs::path& dir) {
                std::error_code dir_ec;
                if (!fs::is_directory(dir, dir_ec)) return true;
                dir_ec.clear();
                const bool empty = fs::is_empty(dir, dir_ec);
                return dir_ec || empty;
            };

            // Stage 0: outer container (.dmg, .pkg, .zip, .tar.gz, etc.)
            // Note: 7-Zip returns code 2 if macOS symlinks inside APFS/HFS cannot be created without Developer Mode,
            // even though all regular files and Info.plist/Mach-O binaries extracted cleanly.
            int rc = run_7z(path, extract_dir);
            if (app_extract_failed(rc, extract_dir_empty(extract_dir))) {
                err = app_extract_error(rc);
                return false;
            }

            bool found_app = find_best_app_bundle(extract_dir, target_path);

            // Parity item 265: the first
            // nested extraction failure is
            // remembered instead of discarded.
            // It does not stop the search (a
            // junk container must not veto a
            // good one), but a search that
            // finds no .app reports it by name
            // instead of the no-app error.
            std::string nested_extract_error;

            // Multi-stage recursive unpacking (handles UDIF DMG -> 4.apfs / HFS+ -> .app,
            // DMG -> .pkg -> Payload -> gzip -> cpio -> .app, and .tar.gz -> .tar -> .app)
            std::vector<fs::path> processed;
            for (int depth = 0; depth < 4 && !found_app; ++depth) {
                std::vector<fs::path> next_containers;
                for (const auto& entry : fs::recursive_directory_iterator(extract_dir, fs::directory_options::skip_permission_denied, ec)) {
                    if (!entry.is_regular_file(ec)) continue;
                    if (std::find(processed.begin(), processed.end(), entry.path()) != processed.end()) continue;
                    if (is_nested_container(entry.path())) {
                        next_containers.push_back(entry.path());
                    }
                }
                if (next_containers.empty()) break;

                for (size_t i = 0; i < next_containers.size() && !found_app; ++i) {
                    processed.push_back(next_containers[i]);
                    fs::path stage_dir = extract_dir / ("_stage_" + std::to_string(depth) + "_" + std::to_string(i));
                    const int stage_rc = run_7z(next_containers[i].string(), stage_dir);
                    if (nested_extract_error.empty() &&
                        app_extract_failed(stage_rc,
                                           extract_dir_empty(stage_dir))) {
                        nested_extract_error = app_extract_nested_error(
                            next_containers[i].filename().string(), stage_rc);
                    }
                    if (find_best_app_bundle(stage_dir, target_path)) {
                        found_app = true;
                        break;
                    }
                }
            }

            if (!found_app) {
                err = nested_extract_error.empty()
                          ? app_staging_no_app_error()
                          : nested_extract_error;
                return false;
            }
        }
    }

    if (!inspect_macos_app(target_path, out, err)) return false;
    if (out.source.empty()) out.source = "local";
    apps_.erase(std::remove_if(apps_.begin(), apps_.end(),
                               [&](const AppBundleInfo& a) { return a.id == out.id; }),
                apps_.end());
    apps_.push_back(out);
    return save();
}

bool AppRegistry::remove_app(const std::string& id) {
    auto prev = apps_.size();
    apps_.erase(std::remove_if(apps_.begin(), apps_.end(),
                               [&](const AppBundleInfo& a) { return a.id == id; }),
                apps_.end());
    if (apps_.size() == prev) return false;
    return save();
}

std::vector<AppBundleInfo> AppRegistry::list() const { return apps_; }

bool AppRegistry::find(const std::string& id, AppBundleInfo& out) const {
    for (const auto& a : apps_) {
        if (a.id == id) { out = a; return true; }
    }
    return false;
}

std::string AppRegistry::to_json() const {
    std::ostringstream oss;
    oss << "[\n";
    for (size_t i = 0; i < apps_.size(); ++i) {
        const auto& a = apps_[i];
        oss << "  {\n"
            << "    \"id\": \"" << json_escape(a.id) << "\",\n"
            << "    \"name\": \"" << json_escape(a.name) << "\",\n"
            << "    \"version\": \"" << json_escape(a.version) << "\",\n"
            << "    \"min_macos\": \"" << json_escape(a.min_macos) << "\",\n"
            << "    \"bundle_path\": \"" << json_escape(a.bundle_path) << "\",\n"
            << "    \"executable_path\": \"" << json_escape(a.executable_path) << "\",\n"
            << "    \"icon_path\": \"" << json_escape(a.icon_path) << "\",\n"
            << "    \"icon_source\": \"" << json_escape(a.icon_source) << "\",\n"
            // Parity item 272: has_icon means a usable
            // icon file, not an empty cache file.
            << "    \"has_icon\": " << (app_icon_cache_usable(a.icon_path) ? "true" : "false") << ",\n"
            << "    \"icon_url\": \"/api/apps/icon?id=" << json_escape(a.id) << "\",\n"
            << "    \"source\": \"" << json_escape(a.source) << "\",\n"
            << "    \"last_synced_at\": \"" << json_escape(a.last_synced_at) << "\",\n"
            << "    \"arch\": \"" << arch_to_string(a.arch) << "\",\n"
            << "    \"requires_arm64_translation\": " << (a.requires_arm64_translation ? "true" : "false") << "\n"
            << "  }" << (i + 1 < apps_.size() ? "," : "") << "\n";
    }
    oss << "]\n";
    return oss.str();
}

} // namespace lsm::runtime

namespace lsm::runtime {

void AppRegistry::upsert(const AppBundleInfo& info) {
    for (auto& a : apps_) {
        if (a.id == info.id) {
            AppBundleInfo merged = info;
            if (merged.icon_path.empty()) {
                merged.icon_path = a.icon_path;
                merged.icon_source = a.icon_source;
            }
            if (merged.last_synced_at.empty()) merged.last_synced_at = a.last_synced_at;
            if (merged.source.empty()) merged.source = a.source;
            a = merged;
            return;
        }
    }
    apps_.push_back(info);
}

std::string AppRegistry::icon_cache_dir() const {
    namespace fs = std::filesystem;
    fs::path file(storage_file_);
    fs::path parent = file.parent_path();
    // Per-VM library config/apps/<vm>.json -> config/apps/<vm>/icons.
    if (parent.filename() == "apps" && parent.parent_path().filename() == "config")
        return (parent / file.stem() / "icons").string();
    if (parent.filename() == "config") parent = parent.parent_path();
    return (parent / "apps" / "icons").string();
}

std::string app_registry_path(const std::string& root, const std::string& vm_name) {
    namespace fs = std::filesystem;
    return (fs::path(root) / "runtime" / "config" / "apps" / (vm_name + ".json")).string();
}

std::string legacy_app_registry_owner(const std::string& root) {
    namespace fs = std::filesystem;
    std::ifstream f(fs::path(root) / "runtime" / "config" / "apps" / ".legacy-owner");
    std::string owner;
    std::getline(f, owner);
    while (!owner.empty() && (owner.back() == '\r' || owner.back() == '\n' || owner.back() == ' '))
        owner.pop_back();
    return owner;
}

bool migrate_legacy_app_registry(const std::string& root, const std::string& owner_vm) {
    namespace fs = std::filesystem;
    if (owner_vm.empty()) return false;
    fs::path legacy = fs::path(root) / "runtime" / "config" / "apps.json";
    std::error_code ec;
    if (!fs::is_regular_file(legacy, ec)) return true;
    std::string recorded = legacy_app_registry_owner(root);
    if (!recorded.empty() && recorded != owner_vm) return true;  // already assigned
    fs::path dest(app_registry_path(root, owner_vm));
    if (!fs::exists(dest, ec)) {
        AppRegistry old(legacy.string());
        old.load();
        AppRegistry mine(dest.string());
        fs::create_directories(mine.icon_cache_dir(), ec);
        for (auto app : old.list()) {
            if (!app.icon_path.empty() && fs::is_regular_file(app.icon_path, ec)) {
                fs::path icon = fs::path(mine.icon_cache_dir()) / (app.id + ".png");
                fs::copy_file(app.icon_path, icon, fs::copy_options::overwrite_existing, ec);
                if (!ec) app.icon_path = icon.string();
                ec.clear();
            }
            mine.upsert(app);
        }
        if (!mine.save()) return false;
    }
    fs::create_directories(dest.parent_path(), ec);
    {
        std::ofstream marker(dest.parent_path() / ".legacy-owner", std::ios::trunc);
        marker << owner_vm << "\n";
        marker.close();
    }
    // Parity item 255: persisted means read back after close;
    // the pre-close stream state cannot see a failed flush,
    // and a claim that never landed let a VM served later
    // claim the legacy app library too. Every caller
    // discards this result, so the failure logs here.
    const bool persisted = internal_save_readback_matches(
        owner_vm, legacy_app_registry_owner(root));
    const std::string log = legacy_owner_claim_log(
        "app library", owner_vm, persisted);
    if (!log.empty()) std::cerr << "[lsm] " << log << "\n";
    return persisted;
}

namespace {

bool parse_guest_ssh_file(const std::filesystem::path& file, GuestSshConfig& out) {
    std::ifstream f(file);
    if (!f) return false;
    out = GuestSshConfig{};
    std::string line;
    while (std::getline(f, line)) {
        while (!line.empty() && (line.back() == '\r' || line.back() == '\n'))
            line.pop_back();
        auto eq = line.find('=');
        if (eq == std::string::npos) continue;
        std::string k = line.substr(0, eq), v = line.substr(eq + 1);
        if (k == "vm") out.vm = v;
        else if (k == "target") out.target = v;
        else if (k == "key") out.key = v;
        else if (k == "user") out.user = v;
    }
    return !out.target.empty();
}

std::filesystem::path guest_ssh_dir(const std::string& root) {
    return std::filesystem::path(root) / "runtime" / "config";
}

bool valid_guest_ssh_vm_name(const std::string& vm_name) {
    return !vm_name.empty() && vm_name.find('/') == std::string::npos &&
           vm_name.find('\\') == std::string::npos && vm_name != "." &&
           vm_name != "..";
}

} // namespace

bool load_guest_ssh_config(const std::string& root, const std::string& vm_name,
                           GuestSshConfig& out) {
    namespace fs = std::filesystem;
    if (!valid_guest_ssh_vm_name(vm_name)) return false;
    GuestSshConfig cfg;
    // The per-VM filename scopes the file; a vm= field, when present,
    // must still agree (guards against a copied/renamed remnant).
    if (parse_guest_ssh_file(guest_ssh_dir(root) / ("guest-ssh-" + vm_name + ".conf"), cfg) &&
        (cfg.vm.empty() || cfg.vm == vm_name)) {
        cfg.vm = vm_name;
        out = cfg;
        return true;
    }
    // Legacy unscoped file: only an explicit vm= match is proof of
    // ownership. No vm= (or another VM's name, e.g. a deleted
    // GoldenGate) means the settings are not this VM's.
    if (parse_guest_ssh_file(guest_ssh_dir(root) / "guest-ssh.conf", cfg) &&
        cfg.vm == vm_name) {
        out = cfg;
        return true;
    }
    return false;
}

bool save_guest_ssh_config(const std::string& root, const std::string& vm_name,
                           const std::string& target, const std::string& key,
                           const std::string& user) {
    namespace fs = std::filesystem;
    if (!valid_guest_ssh_vm_name(vm_name) || target.empty()) return false;
    fs::path dir = guest_ssh_dir(root);
    std::error_code ec;
    fs::create_directories(dir, ec);
    if (ec) return false;
    fs::path file = dir / ("guest-ssh-" + vm_name + ".conf");
    bool stream_good = false;
    {
        std::ofstream f(file, std::ios::trunc);
        if (!f) return false;
        f << "vm=" << vm_name << "\n"
          << "target=" << target << "\n"
          << "key=" << key << "\n"
          << "user=" << user << "\n";
        f.close();
        stream_good = static_cast<bool>(f);
    }
    // Parity item 266: persisted means the
    // file parses back to what was just
    // written (shared
    // guest_ssh_config_save_landed); the
    // stream state before close cannot see
    // a failed flush. A save that did not
    // land returns false before the legacy
    // file below is retired over it.
    GuestSshConfig back;
    const bool readback_matches =
        parse_guest_ssh_file(file, back) &&
        back.vm == vm_name && back.target == target &&
        back.key == key && back.user == user;
    if (!guest_ssh_config_save_landed(stream_good,
                                      readback_matches))
        return false;
    fs::permissions(file, fs::perms::owner_read | fs::perms::owner_write,
                    fs::perm_options::replace, ec);
    // Retire the legacy file: a scoped copy for this VM is redundant,
    // and an unscoped/other-VM remnant must not be picked up by an
    // older binary that still reads guest-ssh.conf unconditionally.
    fs::path legacy = dir / "guest-ssh.conf";
    if (fs::is_regular_file(legacy, ec)) {
        GuestSshConfig old;
        parse_guest_ssh_file(legacy, old);
        if (old.vm == vm_name) {
            fs::remove(legacy, ec);
        } else {
            fs::path quarantine = dir / "guest-ssh.conf.unscoped.bak";
            for (int i = 1; fs::exists(quarantine, ec); ++i)
                quarantine = dir / ("guest-ssh.conf.unscoped.bak." + std::to_string(i));
            fs::rename(legacy, quarantine, ec);
            if (!ec)
                fs::permissions(quarantine,
                                fs::perms::owner_read | fs::perms::owner_write,
                                fs::perm_options::replace, ec);
        }
    }
    return true;
}

bool remove_guest_ssh_config(const std::string& root, const std::string& vm_name) {
    namespace fs = std::filesystem;
    if (!valid_guest_ssh_vm_name(vm_name)) return false;
    std::error_code ec;
    bool removed = fs::remove(guest_ssh_dir(root) / ("guest-ssh-" + vm_name + ".conf"), ec);
    fs::path legacy = guest_ssh_dir(root) / "guest-ssh.conf";
    GuestSshConfig cfg;
    if (parse_guest_ssh_file(legacy, cfg) && cfg.vm == vm_name)
        removed = fs::remove(legacy, ec) || removed;
    return removed;
}

} // namespace lsm::runtime
