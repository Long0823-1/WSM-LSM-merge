#pragma once
// Parity item 134: the daemon
// key=value request bodies.
// On Linux the bodies are read
// literally: a line is split at
// its first '=', the key and
// value keep their spaces and
// tabs, a line without '=' is
// ignored, and a repeated key
// takes the last value. The
// routes read through the
// daemon's parse_kv (VM
// settings/action/delete/
// agent-iso/select) also drop
// one trailing carriage return
// per line; the SMBIOS apply
// and disk import/resize
// routes read the line as-is,
// carriage return included.
// The Windows daemon trimmed
// every line, key and value,
// so the same body ("action =
// start", "action=start ",
// "confirm_name= Tahoe ") was
// accepted there and refused
// (or read as another VM) on
// Linux. Both daemons now read
// the bodies here, the Linux
// readers verbatim; each keeps
// its own handlers, answers
// and status codes.
#include <map>
#include <sstream>
#include <string>

namespace lsm::runtime {

// The Linux parse_kv reader,
// verbatim: one trailing
// carriage return per line is
// dropped, nothing is trimmed.
inline std::map<std::string, std::string>
daemon_parse_kv(const std::string& body) {
    std::map<std::string, std::string> kv;
    std::istringstream is(body);
    std::string line;
    while (std::getline(is, line)) {
        if (!line.empty() && line.back() == '\r')
            line.pop_back();
        auto eq = line.find('=');
        if (eq != std::string::npos)
            kv[line.substr(0, eq)] =
                line.substr(eq + 1);
    }
    return kv;
}

// The Linux inline reader of
// the SMBIOS apply and disk
// import/resize routes,
// verbatim: the line is read
// as-is, carriage return
// included, nothing trimmed.
inline std::map<std::string, std::string>
daemon_parse_kv_raw(const std::string& body) {
    std::map<std::string, std::string> kv;
    std::istringstream is(body);
    std::string line;
    while (std::getline(is, line)) {
        auto eq = line.find('=');
        if (eq != std::string::npos)
            kv[line.substr(0, eq)] =
                line.substr(eq + 1);
    }
    return kv;
}

// Parity item 144: the integer
// values of a key=value body
// (the VM settings cpus /
// memory_mib / hdd_gib) are
// read with the Linux
// parse_ll, verbatim:
// std::stoll must consume the
// whole value. Leading
// whitespace and a sign are
// part of that reading, but
// a trailing space or tab
// ("cpus=4 ") is not an
// integer and an overflowing
// value fails instead of
// saturating. The Windows
// daemon trimmed the value
// first and used strtoll, so
// the same body was accepted
// there and refused with
// the 400 integer error on
// Linux (and an overflowing
// value took the range error
// instead). Both daemons now
// read the integers here;
// each keeps its own
// handlers, answers, range
// checks and status codes.
inline bool daemon_parse_ll(
    const std::string& s, long long& out) {
    try {
        size_t used = 0;
        out = std::stoll(s, &used);
        return used == s.size();
    } catch (...) {
        return false;
    }
}

}  // namespace lsm::runtime
