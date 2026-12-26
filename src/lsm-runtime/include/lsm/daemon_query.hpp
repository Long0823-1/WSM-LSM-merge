#pragma once
// Parity item 107: the daemon query
// string reader. On Linux a query
// value is percent-decoded only
// when both characters after '%'
// are hex digits ('+' reads as a
// space); anything else stays
// literal, and the key is matched
// literally, so '?name=%zz' names
// the VM "%zz" and '?%6eame=X'
// selects nothing. The Windows
// daemon decoded the key as well
// and fed the two characters after
// '%' to std::stoi unchecked:
// '%zz' threw out of the request
// handler and '%2G' silently read
// as byte 0x02, so the same
// request could kill the daemon or
// select a different VM, path or
// app than on Linux. Both daemons
// now read query strings here (the
// Linux reader, verbatim).
#include <cctype>
#include <string>

namespace lsm::runtime {

// The Linux reader, verbatim:
// '%XX' with two hex digits
// decodes, '+' is a space, every
// other byte (a truncated or
// non-hex '%' included) is kept
// as-is.
inline std::string daemon_url_decode(
    const std::string& s) {
    std::string o;
    for (size_t i = 0; i < s.size(); ++i) {
        if (s[i] == '%' && i + 2 < s.size() &&
            std::isxdigit(
                static_cast<unsigned char>(s[i + 1])) &&
            std::isxdigit(
                static_cast<unsigned char>(s[i + 2]))) {
            o += static_cast<char>(
                std::stoi(s.substr(i + 1, 2), nullptr, 16));
            i += 2;
        } else if (s[i] == '+') o += ' ';
        else o += s[i];
    }
    return o;
}

// The Linux reader, verbatim: the
// first '&'-separated part whose
// literal key (before '=') matches,
// value percent-decoded; a part
// without '=' never matches and a
// missing key reads as empty.
inline std::string daemon_query_get(
    const std::string& q, const std::string& key) {
    for (size_t s = 0; s <= q.size();) {
        auto e = q.find('&', s);
        std::string part = q.substr(
            s, e == std::string::npos
                   ? std::string::npos
                   : e - s);
        auto eq = part.find('=');
        if (eq != std::string::npos &&
            part.substr(0, eq) == key)
            return daemon_url_decode(part.substr(eq + 1));
        if (e == std::string::npos) break;
        s = e + 1;
    }
    return {};
}

}  // namespace lsm::runtime
