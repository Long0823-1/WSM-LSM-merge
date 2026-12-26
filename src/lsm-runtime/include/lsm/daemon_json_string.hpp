#pragma once
// Parity item 106: the daemon JSON
// string-field reader. On Linux
// every endpoint that reads a string
// field from a JSON request body
// (storage path, VM name, account
// fields, SIP apply_when, stream
// input text, ...) decodes the JSON
// escapes: \n, \t and \r become the
// control characters and \uXXXX
// becomes UTF-8, so a script that
// sends ASCII-escaped JSON (Python
// json.dumps by default) names the
// same folder or VM as the Manager's
// raw UTF-8. A non-string value
// reads as empty. The Windows
// daemon had its own reader that
// copied the character after a
// backslash verbatim (\n read as
// "n", \u30c7 as "u30c7") and, for
// a non-string value, skipped ahead
// to the next string in the body
// and returned that instead, so the
// same request could validate a
// different folder, select a
// different VM or read a password
// field as present on Windows.
// Both daemons now read string
// fields here (the Linux reader,
// verbatim, quirks included: an
// invalid \u escape emits nothing
// and skips four characters, and a
// surrogate pair is encoded as two
// three-byte sequences).
#include <string>

namespace lsm::runtime {

// The Linux reader, verbatim: the
// first `"key"` in the body, the
// colon after it, whitespace, then
// a string literal; anything else
// (no key, no colon, a non-string
// value) reads as empty. An
// unterminated string returns what
// was accumulated.
inline std::string daemon_json_string(
    const std::string& body,
    const std::string& key) {
    std::string pat = "\"" + key + "\"";
    size_t p = body.find(pat);
    if (p == std::string::npos) return {};
    p = body.find(':', p + pat.size());
    if (p == std::string::npos) return {};
    ++p;
    while (p < body.size() &&
           (body[p] == ' ' || body[p] == '\t' ||
            body[p] == '\n' || body[p] == '\r'))
        ++p;
    if (p >= body.size() || body[p] != '"') return {};
    std::string o;
    for (++p; p < body.size(); ++p) {
        char c = body[p];
        if (c == '"') return o;
        if (c == '\\' && p + 1 < body.size()) {
            char n = body[++p];
            if (n == 'n') o += '\n';
            else if (n == 't') o += '\t';
            else if (n == 'r') o += '\r';
            else if (n == 'u' && p + 4 < body.size()) {
                unsigned cp = 0;
                bool ok = true;
                for (int i = 1; i <= 4; ++i) {
                    char h = body[p + i];
                    cp <<= 4;
                    if (h >= '0' && h <= '9') cp += h - '0';
                    else if (h >= 'a' && h <= 'f')
                        cp += h - 'a' + 10;
                    else if (h >= 'A' && h <= 'F')
                        cp += h - 'A' + 10;
                    else ok = false;
                }
                p += 4;
                if (ok) {
                    if (cp < 0x80)
                        o += static_cast<char>(cp);
                    else if (cp < 0x800) {
                        o += static_cast<char>(0xC0 | (cp >> 6));
                        o += static_cast<char>(0x80 | (cp & 63));
                    } else {
                        o += static_cast<char>(0xE0 | (cp >> 12));
                        o += static_cast<char>(
                            0x80 | ((cp >> 6) & 63));
                        o += static_cast<char>(0x80 | (cp & 63));
                    }
                }
            } else o += n;
        } else o += c;
    }
    return o;
}

}  // namespace lsm::runtime
