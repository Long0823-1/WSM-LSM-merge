// Parity item 104: the update status
// answer. Linux answers
// current/latest/available/checking/
// installing/automatic/winget, then
// platform, then error, then
// checked_at; the Windows updater
// omitted platform, put checked_at
// before error, and dropped control
// characters instead of escaping a
// newline. The shared answer is
// pinned here.
#include "lsm/update_status_answers.hpp"

#include <cassert>
#include <iostream>

int main() {
    using namespace lsm::runtime;

    // The Linux answer, byte for byte
    // (installing/winget hardcoded
    // false there).
    assert(update_status_json(
               "0.2.4", "0.3.0", true, false,
               false, true, false, "linux",
               "", 1766793600) ==
           "{\"current\":\"0.2.4\","
           "\"latest\":\"0.3.0\","
           "\"available\":true,"
           "\"checking\":false,"
           "\"installing\":false,"
           "\"automatic\":true,"
           "\"winget\":false,"
           "\"platform\":\"linux\","
           "\"error\":\"\","
           "\"checked_at\":1766793600}");

    // Windows keeps its real
    // installing/winget values and
    // answers platform:"windows", in
    // the same field order.
    assert(update_status_json(
               "0.2.4", "", false, true,
               true, false, true, "windows",
               "check failed", 0) ==
           "{\"current\":\"0.2.4\","
           "\"latest\":\"\","
           "\"available\":false,"
           "\"checking\":true,"
           "\"installing\":true,"
           "\"automatic\":false,"
           "\"winget\":true,"
           "\"platform\":\"windows\","
           "\"error\":\"check failed\","
           "\"checked_at\":0}");

    // Linux escaping verbatim: quote
    // and backslash escaped, newline
    // becomes \n (the Windows updater
    // used to drop it).
    assert(update_status_escape(
               "a\"b\\c\nd") ==
           "a\\\"b\\\\c\\nd");
    assert(update_status_json(
               "1", "2", false, false,
               false, false, false,
               "windows", "x\ny\"z", 7)
               .find("\"error\":"
                     "\"x\\ny\\\"z\"") !=
           std::string::npos);

    std::cout << "update status answers ok\n";
    return 0;
}
