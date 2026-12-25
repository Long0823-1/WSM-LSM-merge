#pragma once
// Small helpers shared by setup_options_linux.cpp (storage root,
// Linux-only) and setup_options_sip.cpp (temporary-CSR SIP state,
// both platforms). Moved verbatim from setup_options_linux.cpp.
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <string>

namespace lsm::runtime::setup_detail {

inline std::string json_escape(const std::string& s) {
  std::string out;
  for (unsigned char c : s) {
    switch (c) {
      case '"': out += "\\\""; break;
      case '\\': out += "\\\\"; break;
      case '\n': out += "\\n"; break;
      case '\r': out += "\\r"; break;
      case '\t': out += "\\t"; break;
      default:
        if (c < 0x20) {
          char buf[8];
          std::snprintf(buf, sizeof(buf), "\\u%04x", c);
          out += buf;
        } else {
          out += static_cast<char>(c);
        }
    }
  }
  return out;
}
inline std::string json_str(const std::string& s) {
  return "\"" + json_escape(s) + "\"";
}
inline const char* json_bool(bool b) { return b ? "true" : "false"; }

inline bool expand_home(const std::string& path, std::string& out,
                        std::string& error) {
  if (path.empty()) {
    error = "storage path is empty";
    return false;
  }
  for (unsigned char c : path)
    if (c < 0x20 || c == 0x7F) {
      error = "storage path must not contain control characters";
      return false;
    }
  if (path == "~" || path.rfind("~/", 0) == 0) {
    const char* home = std::getenv("HOME");
#ifdef _WIN32
    if (!home || !*home) home = std::getenv("USERPROFILE");
#endif
    if (!home || !*home) {
      error = "cannot expand '~': HOME is not set";
      return false;
    }
    out = std::string(home) + path.substr(1);
    return true;
  }
  if (path[0] == '~') {
    error = "only '~' and '~/...' home expansion is supported";
    return false;
  }
  out = path;
  return true;
}

inline bool same_path(const std::string& a, const std::string& b) {
  if (a == b) return true;
  std::error_code ec;
  return std::filesystem::weakly_canonical(std::filesystem::path(a), ec) ==
         std::filesystem::weakly_canonical(std::filesystem::path(b), ec);
}

}  // namespace lsm::runtime::setup_detail
