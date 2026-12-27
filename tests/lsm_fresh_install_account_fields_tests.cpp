// Parity item 205: present-but-empty
// account/locale fields in a setup/install
// body count as chosen account settings
// (the Linux daemon always parses, so they
// are the validation 400), while a body
// with no account fields keeps the
// fixed-account install (item 13). The
// Windows daemon read the fields by
// non-empty value, so an all-empty form
// started the fixed `lsm` account install
// instead of being refused.
#include "lsm/fresh_install_account_fields.hpp"

#include <cassert>
#include <iostream>
#include <string>

int main() {
    using lsm::runtime::
        daemon_json_field_present;
    using lsm::runtime::
        fresh_install_account_fields_present;

    // No account fields: the fixed-account
    // install stays (item 13).
    assert(!fresh_install_account_fields_present(
        ""));
    assert(!fresh_install_account_fields_present(
        "{\"license_accepted\":true}"));
    assert(!fresh_install_account_fields_present(
        "{\"license_accepted\":true,"
        "\"os\":\"tahoe\",\"vm_name\":\"vm2\","
        "\"csr_profile\":\"sip\"}"));
    // A key with no colon after it is not a
    // field.
    assert(!fresh_install_account_fields_present(
        "{\"username\"}"));
    assert(!daemon_json_field_present(
        "{\"username\"}", "username"));

    // Present-but-empty counts, for every
    // one of the seven fields: the body
    // then parses and refuses as on Linux
    // instead of installing the fixed
    // account.
    for (const char* key :
         {"username", "password", "display_name",
          "language", "region", "keyboard",
          "timezone"}) {
        const std::string body =
            "{\"license_accepted\":true,\"" +
            std::string(key) + "\":\"\"}";
        assert(fresh_install_account_fields_present(
            body));
        assert(daemon_json_field_present(body, key));
    }
    assert(fresh_install_account_fields_present(
        "{\"license_accepted\":true,"
        "\"username\":\"\",\"password\":\"\"}"));

    // A non-string value is present too; the
    // parser reads it as absent and the
    // validation refuses, as on Linux.
    assert(fresh_install_account_fields_present(
        "{\"username\":123}"));
    assert(fresh_install_account_fields_present(
        "{\"language\":null}"));
    assert(fresh_install_account_fields_present(
        "{\"timezone\":true}"));

    // Whitespace around the colon, and a
    // real chosen account, count as before.
    assert(fresh_install_account_fields_present(
        "{ \"username\" : \"alice\" ,"
        " \"password\" : \"secret\" }"));
    assert(daemon_json_field_present(
        "{\"path\":\"/tmp/x\"}", "path"));
    assert(!daemon_json_field_present(
        "{\"path\":\"/tmp/x\"}", "username"));

    std::cout << "fresh install account fields "
                 "tests passed\n";
    return 0;
}
