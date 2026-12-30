#pragma once
// Parity item 314: the Windows
// WebDAV GET/HEAD Range reader
// computed the body length as
// to - from + 1 in uint64_t with
// from taken verbatim from the
// header. A range starting past
// the end of the file (or ending
// before it starts) therefore
// answered 200 with a wrapped,
// near-2^64 Content-Length: a
// HEAD client waited for a body
// that could never arrive and the
// keep-alive connection desynced,
// and a GET broke the connection
// after the headers. Non-numeric
// bounds also read as 0 through
// strtoull, so "bytes=abc-def"
// answered a 206 for byte 0.
// Linux ignores Range entirely
// (a plain 200), which HTTP
// allows; Windows advertises
// Accept-Ranges, so it now
// decides here: a syntactically
// valid range is served (206,
// clamped to the file), a valid
// range that cannot overlap the
// file is 416, and anything else
// is ignored like on Linux (200,
// whole file). Valid ranges keep
// their exact previous bytes.
#include <cstdint>
#include <string>

namespace lsm::runtime {

struct WebDavRange {
    enum class Kind { Full, Partial, Unsatisfiable };
    Kind kind = Kind::Full;
    uint64_t from = 0;    // Partial: first byte
    uint64_t to = 0;      // Partial: last byte, inclusive
    uint64_t length = 0;  // bytes the body carries
};

namespace detail {
// Digits only, saturating instead
// of wrapping on overflow; false
// for anything else (empty
// included).
inline bool webdav_range_number(const std::string& s,
                                uint64_t& out) {
    if (s.empty()) return false;
    uint64_t v = 0;
    for (char c : s) {
        if (c < '0' || c > '9') return false;
        const uint64_t d = static_cast<uint64_t>(c - '0');
        v = v > (UINT64_MAX - d) / 10 ? UINT64_MAX
                                      : v * 10 + d;
    }
    out = v;
    return true;
}

inline std::string webdav_range_trim(const std::string& s) {
    const size_t b = s.find_first_not_of(" \t");
    if (b == std::string::npos) return {};
    const size_t e = s.find_last_not_of(" \t");
    return s.substr(b, e - b + 1);
}
}  // namespace detail

inline WebDavRange parse_webdav_range(const std::string& header,
                                      uint64_t size) {
    WebDavRange r;
    r.length = size;
    if (header.rfind("bytes=", 0) != 0) return r;
    const std::string spec =
        detail::webdav_range_trim(header.substr(6));
    const size_t dash = spec.find('-');
    if (dash == std::string::npos ||
        spec.find('-', dash + 1) != std::string::npos)
        return r;
    const std::string a =
        detail::webdav_range_trim(spec.substr(0, dash));
    const std::string b =
        detail::webdav_range_trim(spec.substr(dash + 1));
    if (a.empty() && b.empty()) return r;
    uint64_t av = 0, bv = 0;
    if ((!a.empty() && !detail::webdav_range_number(a, av)) ||
        (!b.empty() && !detail::webdav_range_number(b, bv)))
        return r;
    if (a.empty()) {
        // Suffix range: the last bv
        // bytes; zero of them, or any
        // of an empty file, cannot be
        // satisfied.
        if (bv == 0 || size == 0) {
            r.kind = WebDavRange::Kind::Unsatisfiable;
            r.length = 0;
            return r;
        }
        r.kind = WebDavRange::Kind::Partial;
        r.from = bv >= size ? 0 : size - bv;
        r.to = size - 1;
        r.length = r.to - r.from + 1;
        return r;
    }
    // A last byte before the first
    // makes the range invalid, not
    // unsatisfiable: ignore it.
    if (!b.empty() && bv < av) return r;
    if (size == 0 || av >= size) {
        r.kind = WebDavRange::Kind::Unsatisfiable;
        r.length = 0;
        return r;
    }
    r.kind = WebDavRange::Kind::Partial;
    r.from = av;
    r.to = b.empty() || bv >= size ? size - 1 : bv;
    r.length = r.to - r.from + 1;
    return r;
}

}  // namespace lsm::runtime
