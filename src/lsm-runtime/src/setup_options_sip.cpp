// Temporary-CSR / post-install SIP state layer, shared by Linux and
// Windows: csr profile parsing, the per-VM state file under
// runtime/config/sip/, and apply/queue/restore against
// opencore.qcow2 (via smbios.cpp, compiled on both platforms; needs
// qemu-img; ESP FAT access is native). Extracted verbatim from
// setup_options_linux.cpp so `lsm vm sip apply|restore` has identical
// semantics and output on both platforms; the storage-root half of
// setup_options stays Linux-only in setup_options_linux.cpp.
#include "lsm/setup_options.hpp"

#include "lsm/smbios.hpp"
#include "setup_options_internal.hpp"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <map>
#include <sstream>
#ifndef _WIN32
#include <sys/stat.h>
#endif
#include <vector>

namespace fs = std::filesystem;
namespace lsm::runtime {
using setup_detail::expand_home;
using setup_detail::json_bool;
using setup_detail::json_str;
using setup_detail::same_path;
namespace {

// ---- small JSON object reader ---------------------------------------------
// The setup body mixes these keys with fresh-install fields, so parse the
// top-level object properly and ignore unknown keys, but never guess at
// the type of a known one.

struct JsonValue {
  char kind = 0;  // s=string b=bool n=number o=object a=array u=null
  std::string str;
  bool boolean = false;
};

struct JsonReader {
  const std::string& s;
  size_t p = 0;
  explicit JsonReader(const std::string& body) : s(body) {}
  void ws() {
    while (p < s.size() && std::isspace(static_cast<unsigned char>(s[p]))) ++p;
  }
  bool take(char c) {
    ws();
    if (p < s.size() && s[p] == c) { ++p; return true; }
    return false;
  }
  bool literal(const char* word) {
    size_t n = std::strlen(word);
    if (s.compare(p, n, word) != 0) return false;
    p += n;
    return true;
  }
  static void utf8(std::string& out, uint32_t cp) {
    if (cp < 0x80) {
      out += static_cast<char>(cp);
    } else if (cp < 0x800) {
      out += static_cast<char>(0xC0 | (cp >> 6));
      out += static_cast<char>(0x80 | (cp & 0x3F));
    } else if (cp < 0x10000) {
      out += static_cast<char>(0xE0 | (cp >> 12));
      out += static_cast<char>(0x80 | ((cp >> 6) & 0x3F));
      out += static_cast<char>(0x80 | (cp & 0x3F));
    } else {
      out += static_cast<char>(0xF0 | (cp >> 18));
      out += static_cast<char>(0x80 | ((cp >> 12) & 0x3F));
      out += static_cast<char>(0x80 | ((cp >> 6) & 0x3F));
      out += static_cast<char>(0x80 | (cp & 0x3F));
    }
  }
  bool hex4(uint32_t& cp) {
    if (p + 4 > s.size()) return false;
    cp = 0;
    for (int i = 0; i < 4; ++i) {
      char h = s[p++];
      cp <<= 4;
      if (h >= '0' && h <= '9') cp += static_cast<uint32_t>(h - '0');
      else if (h >= 'a' && h <= 'f') cp += static_cast<uint32_t>(h - 'a' + 10);
      else if (h >= 'A' && h <= 'F') cp += static_cast<uint32_t>(h - 'A' + 10);
      else return false;
    }
    return true;
  }
  bool string(std::string& out) {
    ws();
    if (p >= s.size() || s[p] != '"') return false;
    ++p;
    out.clear();
    for (; p < s.size(); ++p) {
      unsigned char c = static_cast<unsigned char>(s[p]);
      if (c == '"') { ++p; return true; }
      if (c < 0x20) return false;
      if (c != '\\') { out += static_cast<char>(c); continue; }
      if (++p >= s.size()) return false;
      switch (s[p]) {
        case '"': out += '"'; break;
        case '\\': out += '\\'; break;
        case '/': out += '/'; break;
        case 'b': out += '\b'; break;
        case 'f': out += '\f'; break;
        case 'n': out += '\n'; break;
        case 'r': out += '\r'; break;
        case 't': out += '\t'; break;
        case 'u': {
          ++p;
          uint32_t cp = 0;
          if (!hex4(cp)) return false;
          --p;  // loop step moves past the last hex digit
          if (cp >= 0xD800 && cp <= 0xDBFF && p + 2 < s.size() &&
              s[p + 1] == '\\' && s[p + 2] == 'u') {
            size_t save = p;
            p += 3;
            uint32_t low = 0;
            if (hex4(low) && low >= 0xDC00 && low <= 0xDFFF) {
              cp = 0x10000 + ((cp - 0xD800) << 10) + (low - 0xDC00);
              --p;
            } else {
              p = save;
            }
          }
          utf8(out, cp);
          break;
        }
        default: return false;
      }
    }
    return false;
  }
  bool value(JsonValue& out, int depth = 0) {
    if (depth > 32) return false;
    ws();
    if (p >= s.size()) return false;
    char c = s[p];
    if (c == '"') {
      out.kind = 's';
      return string(out.str);
    }
    if (c == '{' || c == '[') {
      out.kind = c == '{' ? 'o' : 'a';
      char close = c == '{' ? '}' : ']';
      ++p;
      if (take(close)) return true;
      for (;;) {
        if (c == '{') {
          std::string key;
          if (!string(key) || !take(':')) return false;
        }
        JsonValue nested;
        if (!value(nested, depth + 1)) return false;
        if (take(',')) continue;
        return take(close);
      }
    }
    if (literal("true")) { out.kind = 'b'; out.boolean = true; return true; }
    if (literal("false")) { out.kind = 'b'; out.boolean = false; return true; }
    if (literal("null")) { out.kind = 'u'; return true; }
    size_t begin = p;
    while (p < s.size() &&
           (std::isdigit(static_cast<unsigned char>(s[p])) ||
            std::strchr("-+.eE", s[p])))
      ++p;
    if (p == begin) return false;
    out.kind = 'n';
    out.str = s.substr(begin, p - begin);
    return true;
  }
};

bool parse_json_object(const std::string& body,
                       std::map<std::string, JsonValue>& fields,
                       std::string& error) {
  JsonReader r(body);
  r.ws();
  if (r.p >= body.size()) return true;  // empty body == all defaults
  if (!r.take('{')) {
    error = "setup options must be a JSON object";
    return false;
  }
  if (!r.take('}')) {
    for (;;) {
      std::string key;
      if (!r.string(key) || !r.take(':')) {
        error = "malformed JSON in setup options";
        return false;
      }
      JsonValue v;
      if (!r.value(v)) {
        error = "malformed JSON value for '" + key + "'";
        return false;
      }
      if (!fields.emplace(key, v).second) {
        error = "duplicate key '" + key + "' in setup options";
        return false;
      }
      if (r.take(',')) continue;
      if (r.take('}')) break;
      error = "malformed JSON in setup options";
      return false;
    }
  }
  r.ws();
  if (r.p != body.size()) {
    error = "trailing data after setup options JSON";
    return false;
  }
  return true;
}

std::string hex32(uint32_t v) {
  char buf[16];
  std::snprintf(buf, sizeof(buf), "0x%X", v);
  return buf;
}

struct CsrProfileInfo {
  const char* name;
  uint32_t value;
  const char* description;
  const char* danger;
};
const CsrProfileInfo kCsrProfiles[] = {
    {"sip", 0x0,
     "System Integrity Protection fully enabled (macOS default).",
     "none"},
    {"minimal", 0x2,
     "Only CSR_ALLOW_UNRESTRICTED_FS: unrestricted filesystem access, "
     "everything else stays protected.",
     "low"},
    {"oclp", 0xFFF,
     "All SIP protections disabled (OpenCore Legacy Patcher style). "
     "Required by some root patches, but removes macOS tamper "
     "protection entirely.",
     "high"},
    {"custom", 0,
     "A csr-active-config value you specify yourself. Make sure you "
     "know what each bit disables.",
     "high"},
};
const CsrProfileInfo* find_profile(const std::string& name) {
  for (auto& p : kCsrProfiles)
    if (name == p.name) return &p;
  return nullptr;
}

bool parse_custom_csr(const JsonValue& v, uint32_t& out, std::string& error) {
  if (v.kind == 'n') {
    // JSON integer only: no sign, fraction or exponent.
    uint64_t value = 0;
    if (v.str.empty()) goto invalid;
    for (char c : v.str) {
      if (!std::isdigit(static_cast<unsigned char>(c))) goto invalid;
      value = value * 10 + static_cast<uint64_t>(c - '0');
      if (value > 0xFFFFFFFFull) goto invalid;
    }
    out = static_cast<uint32_t>(value);
    return true;
  }
  if (v.kind == 's') {
    std::string s = v.str;
    size_t b = s.find_first_not_of(" \t");
    size_t e = s.find_last_not_of(" \t");
    if (b == std::string::npos) goto invalid;
    s = s.substr(b, e - b + 1);
    if (s.size() < 3 || s.size() > 10 || s[0] != '0' ||
        (s[1] != 'x' && s[1] != 'X'))
      goto invalid;
    uint32_t value = 0;
    for (size_t i = 2; i < s.size(); ++i) {
      char c = s[i];
      value <<= 4;
      if (c >= '0' && c <= '9') value |= static_cast<uint32_t>(c - '0');
      else if (c >= 'a' && c <= 'f') value |= static_cast<uint32_t>(c - 'a' + 10);
      else if (c >= 'A' && c <= 'F') value |= static_cast<uint32_t>(c - 'A' + 10);
      else goto invalid;
    }
    out = value;
    return true;
  }
invalid:
  error = "csr_custom must be a \"0x...\" hex string (1-8 digits) or an "
          "integer between 0 and 4294967295";
  return false;
}

bool valid_setup_boot_args(const std::string& args, std::string& error) {
  if (args.size() > 512) {
    error = "boot_args is too long (max 512 characters)";
    return false;
  }
  for (unsigned char c : args)
    if (c < 0x20 || c == 0x7F) {
      error = "boot_args must not contain control characters or newlines";
      return false;
    }
  return true;
}

// ---- storage helpers --------------------------------------------------------

fs::path temporary_csr_state_path(const std::string& root) {
  std::string expanded, ignored;
  if (!expand_home(root, expanded, ignored)) expanded = root;
  return fs::path(expanded) / "runtime" / "config" / "temporary-csr.conf";
}

bool safe_state_name(const std::string& name) {
  if (name.empty() || name.size() > 63) return false;
  for (unsigned char c : name)
    if (!std::isalnum(c) && c != '.' && c != '-' && c != '_') return false;
  return name != "." && name != "..";
}

fs::path sip_state_path(const std::string& root, const std::string& vm_name) {
  std::string expanded, ignored;
  if (!expand_home(root, expanded, ignored)) expanded = root;
  return fs::path(expanded) / "runtime" / "config" / "sip" /
         (vm_name + ".conf");
}


}  // namespace

bool parse_csr_options_json(const std::string& body, CsrOptions& out,
                            std::string& error) {
  std::map<std::string, JsonValue> fields;
  if (!parse_json_object(body, fields, error)) return false;
  CsrOptions options;
  auto field = [&fields](const char* key) -> const JsonValue* {
    auto it = fields.find(key);
    return it == fields.end() ? nullptr : &it->second;
  };
  if (const JsonValue* v = field("csr_profile")) {
    if (v->kind != 's' || !find_profile(v->str)) {
      error = "csr_profile must be one of: sip, minimal, oclp, custom";
      return false;
    }
    options.profile = v->str;
    // Parity item 239: naming a
    // profile is an explicit choice
    // and applies always (see
    // CsrOptions::explicit_choice).
    options.explicit_choice = true;
  }
  bool have_custom = false;
  uint32_t custom_value = 0;
  if (const JsonValue* v = field("csr_custom")) {
    // An empty string is how an untouched custom field arrives; it only
    // counts as a value when the custom profile actually needs one.
    if (!(v->kind == 's' && v->str.empty())) {
      if (!parse_custom_csr(*v, custom_value, error)) return false;
      have_custom = true;
    }
  }
  if (options.profile == "custom") {
    if (!have_custom) {
      error = "csr_profile \"custom\" requires csr_custom";
      return false;
    }
    options.value = custom_value;
  } else {
    options.value = find_profile(options.profile)->value;
  }
  if (const JsonValue* v = field("csr_temporary")) {
    if (v->kind != 'b') {
      error = "csr_temporary must be a boolean";
      return false;
    }
    options.temporary = v->boolean;
  }
  if (const JsonValue* v = field("boot_args")) {
    if (v->kind != 's') {
      error = "boot_args must be a string";
      return false;
    }
    options.boot_args = v->str;
  }
  if (!valid_setup_boot_args(options.boot_args, error)) return false;
  if (const JsonValue* v = field("boot_args_set")) {
    if (v->kind != 'b') {
      error = "boot_args_set must be a boolean";
      return false;
    }
    options.boot_args_set = v->boolean;
  }
  if (const JsonValue* v = field("boot_args_confirmed")) {
    if (v->kind != 'b') {
      error = "boot_args_confirmed must be a boolean";
      return false;
    }
    options.boot_args_confirmed = v->boolean;
  }
  // Confirmation is enforced when applying, where the current value is
  // known: re-applying the boot-args already in OpenCore is not a change
  // and must not demand confirmation.
  out = options;
  error.clear();
  return true;
}

std::string csr_options_json(const CsrOptions& options) {
  const CsrProfileInfo* profile = find_profile(options.profile);
  std::string out = "{\"csr_profile\":" + json_str(options.profile) +
                    ",\"csr_value\":" + std::to_string(options.value) +
                    ",\"csr_value_hex\":" + json_str(hex32(options.value)) +
                    ",\"csr_temporary\":" + json_bool(options.temporary) +
                    ",\"boot_args\":" + json_str(options.boot_args) +
                    ",\"boot_args_set\":" + json_bool(options.boot_args_set) +
                    ",\"boot_args_confirmed\":" +
                    json_bool(options.boot_args_confirmed) +
                    ",\"description\":" +
                    json_str(profile ? profile->description : "") +
                    ",\"danger\":" +
                    json_str(profile ? profile->danger : "high") +
                    ",\"profiles\":[";
  bool first = true;
  for (auto& p : kCsrProfiles) {
    if (!first) out += ",";
    first = false;
    uint32_t value = std::string(p.name) == "custom" &&
                             options.profile == "custom"
                         ? options.value
                         : p.value;
    out += "{\"profile\":" + json_str(p.name) +
           ",\"value\":" + std::to_string(value) +
           ",\"value_hex\":" + json_str(hex32(value)) +
           ",\"description\":" + json_str(p.description) +
           ",\"danger\":" + json_str(p.danger) + "}";
  }
  return out + "]}";
}

bool save_temporary_csr_state(const std::string& root,
                              const TemporaryCsrState& state,
                              std::string& error) {
  if (!safe_state_name(state.vm_name)) {
    error = "invalid VM name for SIP state: " + state.vm_name;
    return false;
  }
  for (const std::string* field :
       {&state.vm_name, &state.opencore_qcow2, &state.original_boot_args,
        &state.applied_boot_args, &state.backup_path,
        &state.pending_profile, &state.pending_boot_args}) {
    for (unsigned char c : *field)
      if (c < 0x20 || c == 0x7F) {
        error = "temporary CSR state must not contain control characters";
        return false;
      }
  }
  fs::path path = sip_state_path(root, state.vm_name);
  std::error_code ec;
  fs::create_directories(path.parent_path(), ec);
  if (!fs::is_directory(path.parent_path(), ec)) {
    error = "could not create " + path.parent_path().string();
    return false;
  }
  std::ostringstream body;
  body << "vm_name=" << state.vm_name << "\n"
       << "opencore_qcow2=" << state.opencore_qcow2 << "\n"
       << "original_csr=" << state.original_csr << "\n"
       << "original_present=" << (state.original_present ? 1 : 0) << "\n"
       << "applied_csr=" << state.applied_csr << "\n"
       << "original_boot_args=" << state.original_boot_args << "\n"
       << "applied_boot_args=" << state.applied_boot_args << "\n"
       << "temporary=" << (state.temporary ? 1 : 0) << "\n"
       << "boot_seen=" << (state.boot_seen ? 1 : 0) << "\n"
       << "backup_path=" << state.backup_path << "\n"
       << "pending_apply=" << (state.pending_apply ? 1 : 0) << "\n"
       << "pending_profile=" << state.pending_profile << "\n"
       << "pending_csr=" << state.pending_csr << "\n"
       << "pending_boot_args=" << state.pending_boot_args << "\n"
       << "pending_boot_args_set=" << (state.pending_boot_args_set ? 1 : 0)
       << "\n"
       << "pending_temporary=" << (state.pending_temporary ? 1 : 0) << "\n"
       << "pending_restore=" << (state.pending_restore ? 1 : 0) << "\n";
  fs::path tmp = path.string() + ".tmp";
  {
    std::ofstream f(tmp, std::ios::binary | std::ios::trunc);
    if (!f) {
      error = "could not write " + tmp.string();
      return false;
    }
    f << body.str();
    f.close();
    if (!f) {
      error = "could not write " + tmp.string();
      return false;
    }
  }
#ifndef _WIN32
  ::chmod(tmp.c_str(), 0600);
#endif
#ifdef _WIN32
  // std::filesystem::rename does not replace an existing file on
  // Windows (it does on POSIX); drop the old state file first.
  { std::error_code rec; fs::remove(path, rec); }
#endif
  fs::rename(tmp, path, ec);
  if (!ec) {
    // Migration: the per-VM file supersedes a legacy single state file
    // naming the same VM.
    TemporaryCsrState legacy;
    fs::path legacy_path = temporary_csr_state_path(root);
    std::ifstream lf(legacy_path, std::ios::binary);
    std::string lline;
    while (std::getline(lf, lline))
      if (lline.rfind("vm_name=", 0) == 0 &&
          lline.substr(8) == state.vm_name) {
        std::error_code lec;
        fs::remove(legacy_path, lec);
        break;
      }
  }
  if (ec) {
    std::error_code ec2;
    fs::remove(tmp, ec2);
    error = "could not save temporary CSR state: " + ec.message();
    return false;
  }
  error.clear();
  return true;
}

namespace {
bool load_csr_state_file(const fs::path& path, TemporaryCsrState& state) {
  std::ifstream f(path, std::ios::binary);
  if (!f) return false;
  TemporaryCsrState loaded;
  std::string line;
  auto parse_u32 = [](const std::string& v, uint32_t& out) {
    if (v.empty()) return false;
    uint64_t value = 0;
    for (char c : v) {
      if (!std::isdigit(static_cast<unsigned char>(c))) return false;
      value = value * 10 + static_cast<uint64_t>(c - '0');
      if (value > 0xFFFFFFFFull) return false;
    }
    out = static_cast<uint32_t>(value);
    return true;
  };
  while (std::getline(f, line)) {
    if (!line.empty() && line.back() == '\r') line.pop_back();
    size_t eq = line.find('=');
    if (eq == std::string::npos) continue;
    std::string key = line.substr(0, eq);
    std::string value = line.substr(eq + 1);
    if (key == "vm_name") loaded.vm_name = value;
    else if (key == "opencore_qcow2") loaded.opencore_qcow2 = value;
    else if (key == "original_csr") {
      if (!parse_u32(value, loaded.original_csr)) return false;
    } else if (key == "original_present") loaded.original_present = value == "1";
    else if (key == "applied_csr") {
      if (!parse_u32(value, loaded.applied_csr)) return false;
    } else if (key == "original_boot_args") loaded.original_boot_args = value;
    else if (key == "applied_boot_args") loaded.applied_boot_args = value;
    else if (key == "temporary") loaded.temporary = value == "1";
    else if (key == "boot_seen") loaded.boot_seen = value == "1";
    else if (key == "backup_path") loaded.backup_path = value;
    else if (key == "pending_apply") loaded.pending_apply = value == "1";
    else if (key == "pending_profile") loaded.pending_profile = value;
    else if (key == "pending_csr") {
      if (!parse_u32(value, loaded.pending_csr)) return false;
    } else if (key == "pending_boot_args") loaded.pending_boot_args = value;
    else if (key == "pending_boot_args_set")
      loaded.pending_boot_args_set = value == "1";
    else if (key == "pending_temporary")
      loaded.pending_temporary = value == "1";
    else if (key == "pending_restore") loaded.pending_restore = value == "1";
  }
  if (loaded.opencore_qcow2.empty()) return false;
  state = loaded;
  return true;
}
}  // namespace

bool load_temporary_csr_state(const std::string& root,
                              TemporaryCsrState& state) {
  if (load_csr_state_file(temporary_csr_state_path(root), state))
    return true;
  // Per-VM state (post-install SIP settings): root-level callers from the
  // install/import flow still find the recorded state.
  std::error_code ec;
  fs::path dir = fs::path(root) / "runtime" / "config" / "sip";
  for (const auto& entry : fs::directory_iterator(dir, ec)) {
    if (entry.path().extension() == ".conf" &&
        load_csr_state_file(entry.path(), state))
      return true;
  }
  return false;
}

bool load_temporary_csr_state(const std::string& root,
                              const std::string& vm_name,
                              TemporaryCsrState& state) {
  if (!safe_state_name(vm_name)) return false;
  if (load_csr_state_file(sip_state_path(root, vm_name), state))
    return state.vm_name == vm_name;
  TemporaryCsrState legacy;
  if (load_csr_state_file(temporary_csr_state_path(root), legacy) &&
      legacy.vm_name == vm_name) {
    state = legacy;
    return true;
  }
  return false;
}

void clear_temporary_csr_state(const std::string& root) {
  std::error_code ec;
  fs::remove(temporary_csr_state_path(root), ec);
}

void clear_temporary_csr_state(const std::string& root,
                               const std::string& vm_name) {
  if (!safe_state_name(vm_name)) return;
  std::error_code ec;
  fs::remove(sip_state_path(root, vm_name), ec);
  TemporaryCsrState legacy;
  if (load_csr_state_file(temporary_csr_state_path(root), legacy) &&
      legacy.vm_name == vm_name)
    fs::remove(temporary_csr_state_path(root), ec);
}

namespace {
// Whole-image backup beside opencore.qcow2, taken before any SIP edit
// so the pre-change image can always be recovered manually.
bool backup_opencore_image(const std::string& opencore_qcow2,
                           std::string& backup_path, std::string& error) {
  std::string base = opencore_qcow2 + ".bak-sip-" +
                     std::to_string(static_cast<long long>(std::time(nullptr)));
  backup_path = base;
  for (int i = 1; fs::exists(backup_path); ++i)
    backup_path = base + "-" + std::to_string(i);
  std::error_code ec;
  fs::copy_file(opencore_qcow2, backup_path, fs::copy_options::none, ec);
  if (ec) {
    error = "could not back up " + opencore_qcow2 + ": " + ec.message();
    return false;
  }
  return true;
}

bool read_current_csr(const std::string& opencore_qcow2, uint32_t& csr,
                      bool& present, std::string& boot_args,
                      std::string& error) {
  if (!opencore_read_csr_qcow2(opencore_qcow2, csr, present, error))
    return false;
  bool boot_present = false;
  return opencore_read_boot_args_qcow2(opencore_qcow2, boot_args,
                                       boot_present, error);
}

// Fill next.original_* from an existing temporary state for the same
// image (resume / changing the applied value mid-temporary), else from
// the values currently in the image.
void seed_originals(const std::string& root, const std::string& vm_name,
                    const std::string& opencore_qcow2, uint32_t current_csr,
                    bool current_present,
                    const std::string& current_boot_args,
                    TemporaryCsrState& next) {
  TemporaryCsrState existing;
  if (load_temporary_csr_state(root, vm_name, existing) &&
      same_path(existing.opencore_qcow2, opencore_qcow2) &&
      (existing.temporary || existing.pending_apply ||
       existing.pending_restore)) {
    next.original_csr = existing.original_csr;
    next.original_present = existing.original_present;
    next.original_boot_args = existing.original_boot_args;
    next.boot_seen = existing.boot_seen;
    next.backup_path = existing.backup_path;
  } else {
    next.original_csr = current_csr;
    next.original_present = current_present;
    next.original_boot_args = current_boot_args;
  }
}
}  // namespace

namespace {
std::string boot_args_display(const std::string& value) {
  return value.empty() ? "(empty)" : "\"" + value + "\"";
}
bool boot_args_change_confirmed(const CsrOptions& options,
                                const std::string& current,
                                const std::string& target,
                                std::string& error) {
  if (current == target || options.boot_args_confirmed) return true;
  error = "Boot arguments would change from " + boot_args_display(current) +
          " to " + boot_args_display(target) +
          ". Tick the boot-arguments confirmation box to apply this change, "
          "or restore the current value.";
  return false;
}
}  // namespace

bool apply_temporary_csr(const std::string& root, const std::string& vm_name,
                         const std::string& opencore_qcow2,
                         const CsrOptions& options, TemporaryCsrState& state,
                         std::string& error) {
  if (!valid_setup_boot_args(options.boot_args, error)) return false;
  uint32_t current_csr = 0;
  bool current_present = false;
  std::string current_boot_args;
  if (!read_current_csr(opencore_qcow2, current_csr, current_present,
                        current_boot_args, error))
    return false;
  const bool set_boot_args = options.boot_args_set || !options.boot_args.empty();
  const std::string target_boot_args =
      set_boot_args ? options.boot_args : current_boot_args;
  if (!boot_args_change_confirmed(options, current_boot_args,
                                  target_boot_args, error))
    return false;

  TemporaryCsrState next;
  next.vm_name = vm_name;
  next.opencore_qcow2 = opencore_qcow2;
  next.applied_csr = options.value;
  next.applied_boot_args = target_boot_args;
  next.temporary = options.temporary;
  seed_originals(root, vm_name, opencore_qcow2, current_csr, current_present,
                 current_boot_args, next);
  {  // A queued change applied at stop has not booted yet.
    TemporaryCsrState existing;
    if (load_temporary_csr_state(root, vm_name, existing) &&
        existing.pending_apply)
      next.boot_seen = false;
  }
  const bool csr_changes = !current_present || current_csr != options.value;
  const bool boot_changes = current_boot_args != target_boot_args;
  // Back up the whole image before touching it; persist state first so
  // restore works even if applying fails halfway.
  if (csr_changes || boot_changes) {
    if (!backup_opencore_image(opencore_qcow2, next.backup_path, error))
      return false;
  }
  if (!save_temporary_csr_state(root, next, error)) return false;
  state = next;

  std::string backup;
  if (csr_changes) {
    if (!opencore_set_csr_qcow2(opencore_qcow2, options.value, backup,
                                error))
      return false;
  }
  if (boot_changes) {
    if (!opencore_set_boot_args_qcow2(opencore_qcow2, target_boot_args,
                                      backup, error))
      return false;
  }
  // Read back: the values in the image must now match the request.
  uint32_t back_csr = 0;
  bool back_present = false;
  std::string back_boot_args;
  if (!read_current_csr(opencore_qcow2, back_csr, back_present,
                        back_boot_args, error))
    return false;
  if (!back_present || back_csr != options.value ||
      back_boot_args != target_boot_args) {
    error = "SIP change did not verify on read-back; backup kept at " +
            next.backup_path;
    return false;
  }
  error.clear();
  return true;
}

bool queue_temporary_csr(const std::string& root, const std::string& vm_name,
                         const std::string& opencore_qcow2,
                         const CsrOptions& options, TemporaryCsrState& state,
                         std::string& error) {
  if (!valid_setup_boot_args(options.boot_args, error)) return false;
  uint32_t current_csr = 0;
  bool current_present = false;
  std::string current_boot_args;
  if (!read_current_csr(opencore_qcow2, current_csr, current_present,
                        current_boot_args, error))
    return false;
  const bool set_boot_args = options.boot_args_set || !options.boot_args.empty();
  const std::string target_boot_args =
      set_boot_args ? options.boot_args : current_boot_args;
  if (!boot_args_change_confirmed(options, current_boot_args,
                                  target_boot_args, error))
    return false;
  TemporaryCsrState next;
  next.vm_name = vm_name;
  next.opencore_qcow2 = opencore_qcow2;
  // Until the queued change is applied, the applied values are whatever
  // the image currently holds (or the earlier temporary values).
  next.applied_csr = current_csr;
  next.applied_boot_args = current_boot_args;
  next.temporary = options.temporary;
  seed_originals(root, vm_name, opencore_qcow2, current_csr, current_present,
                 current_boot_args, next);
  next.pending_apply = true;
  next.pending_restore = false;
  next.pending_profile = options.profile;
  next.pending_csr = options.value;
  next.pending_boot_args = options.boot_args;
  next.pending_boot_args_set = options.boot_args_set;
  next.pending_temporary = options.temporary;
  if (!save_temporary_csr_state(root, next, error)) return false;
  state = next;
  error.clear();
  return true;
}

bool queue_csr_restore(const std::string& root, const std::string& vm_name,
                       const std::string& opencore_qcow2,
                       TemporaryCsrState& state, std::string& error) {
  TemporaryCsrState existing;
  if (!load_temporary_csr_state(root, vm_name, existing) ||
      !same_path(existing.opencore_qcow2, opencore_qcow2)) {
    // No recorded originals: restoring means SIP fully on, boot-args
    // left as they are. Record that as the target.
    uint32_t current_csr = 0;
    bool current_present = false;
    std::string current_boot_args;
    if (!read_current_csr(opencore_qcow2, current_csr, current_present,
                          current_boot_args, error))
      return false;
    existing = TemporaryCsrState{};
    existing.vm_name = vm_name;
    existing.opencore_qcow2 = opencore_qcow2;
    existing.original_csr = 0;
    existing.original_present = true;
    existing.original_boot_args = current_boot_args;
    existing.applied_csr = current_csr;
    existing.applied_boot_args = current_boot_args;
    existing.temporary = true;
  }
  existing.pending_restore = true;
  existing.pending_apply = false;
  if (!save_temporary_csr_state(root, existing, error)) return false;
  state = existing;
  error.clear();
  return true;
}

namespace {
bool restore_csr_impl(const std::string& root, const std::string& vm_name,
                      std::string& error, bool& restored, bool force) {
  restored = false;
  TemporaryCsrState state;
  if (!load_temporary_csr_state(root, vm_name, state)) {
    error.clear();
    return true;  // nothing recorded: nothing to restore
  }
  if (!force && !state.temporary && !state.pending_restore) {
    clear_temporary_csr_state(root, vm_name);
    error.clear();
    return true;
  }
  uint32_t current_csr = 0;
  bool current_present = false;
  std::string current_boot_args;
  if (!read_current_csr(state.opencore_qcow2, current_csr, current_present,
                        current_boot_args, error))
    return false;
  const bool csr_changes =
      !current_present || current_csr != state.original_csr;
  const bool boot_changes = current_boot_args != state.original_boot_args;
  if (csr_changes || boot_changes) {
    std::string backup;
    if (!backup_opencore_image(state.opencore_qcow2, backup, error))
      return false;
    state.backup_path = backup;
    save_temporary_csr_state(root, state, error);
    error.clear();
  }
  std::string backup;
  // An originally-absent csr key is restored as an explicit 0 (SIP on);
  // there is no key-removal edit, and the effect is identical.
  if (csr_changes) {
    if (!opencore_set_csr_qcow2(state.opencore_qcow2, state.original_csr,
                                backup, error))
      return false;
  }
  if (boot_changes) {
    if (!opencore_set_boot_args_qcow2(state.opencore_qcow2,
                                      state.original_boot_args, backup,
                                      error))
      return false;
  }
  uint32_t back_csr = 0;
  bool back_present = false;
  std::string back_boot_args;
  if (!read_current_csr(state.opencore_qcow2, back_csr, back_present,
                        back_boot_args, error))
    return false;
  if (!back_present || back_csr != state.original_csr ||
      back_boot_args != state.original_boot_args) {
    error = "SIP restore did not verify on read-back; backup kept at " +
            state.backup_path;
    return false;
  }
  clear_temporary_csr_state(root, vm_name);
  restored = true;
  error.clear();
  return true;
}
}  // namespace

bool restore_temporary_csr(const std::string& root,
                           const std::string& vm_name, std::string& error,
                           bool& restored) {
  return restore_csr_impl(root, vm_name, error, restored, false);
}

bool restore_recorded_csr(const std::string& root,
                          const std::string& vm_name, std::string& error,
                          bool& restored) {
  return restore_csr_impl(root, vm_name, error, restored, true);
}

bool restore_temporary_csr(const std::string& root, std::string& error,
                           bool& restored) {
  TemporaryCsrState state;
  if (!load_temporary_csr_state(root, state)) {
    restored = false;
    error.clear();
    return true;
  }
  return restore_temporary_csr(root, state.vm_name, error, restored);
}

bool apply_pending_csr(const std::string& root, const std::string& vm_name,
                       std::string& error, bool& applied) {
  applied = false;
  TemporaryCsrState state;
  if (!load_temporary_csr_state(root, vm_name, state)) {
    error.clear();
    return true;
  }
  if (state.pending_restore) {
    bool restored = false;
    if (!restore_temporary_csr(root, vm_name, error, restored))
      return false;
    applied = true;
    return true;
  }
  if (!state.pending_apply) {
    error.clear();
    return true;
  }
  CsrOptions options;
  options.profile = state.pending_profile.empty() ? "custom"
                                                  : state.pending_profile;
  options.value = state.pending_csr;
  options.temporary = state.pending_temporary;
  options.boot_args = state.pending_boot_args;
  options.boot_args_set = state.pending_boot_args_set;
  options.boot_args_confirmed = true;  // confirmed when queued
  TemporaryCsrState done;
  if (!apply_temporary_csr(root, vm_name, state.opencore_qcow2, options,
                           done, error))
    return false;
  applied = true;
  return true;
}


}  // namespace lsm::runtime
