// Parity item 261: the app library save
// verdict and the real AppRegistry::save
// chain (parent blocked by a file,
// previous library survives a failure,
// read-back identical on success).
#include "lsm/app_library_save_answers.hpp"
#include "lsm/app_registry.hpp"

#include <cassert>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <random>
#include <sstream>
#include <string>

int main() {
    using namespace lsm::runtime;
    namespace fs = std::filesystem;

    assert(app_library_save_persisted(true, true, true, true));
    assert(!app_library_save_persisted(false, true, true, true));
    assert(!app_library_save_persisted(true, false, true, true));
    assert(!app_library_save_persisted(true, true, false, true));
    assert(!app_library_save_persisted(true, true, true, false));
    assert(app_library_save_error() ==
           "could not save app registry");

    std::random_device rd;
    const fs::path dir = fs::temp_directory_path() /
        ("lsm-app-library-save-test-" + std::to_string(rd()));
    fs::create_directories(dir);

    // Success: nested parent created, file
    // read back identical, no temp left.
    const fs::path db = dir / "config" / "apps" / "Tahoe.json";
    AppRegistry reg(db.string());
    AppBundleInfo app;
    app.id = "com.example.app";
    app.name = "Example";
    reg.upsert(app);
    assert(reg.save());
    assert(!fs::exists(db.string() + ".tmp"));
    {
        std::ifstream f(db, std::ios::binary);
        std::ostringstream back;
        back << f.rdbuf();
        assert(back.str() == reg.to_json());
    }
    AppRegistry reopened(db.string());
    assert(reopened.load());
    assert(reopened.list().size() == 1);

    // Parent blocked by a plain file: the
    // save answers false instead of
    // throwing out of the caller.
    const fs::path blocker = dir / "blocker";
    { std::ofstream f(blocker); f << "x"; }
    AppRegistry blocked((blocker / "apps.json").string());
    blocked.upsert(app);
    assert(!blocked.save());

    // A failed save leaves the previous
    // library untouched: make the temp
    // path a directory so the write
    // cannot land.
    fs::create_directories(db.string() + ".tmp");
    AppBundleInfo other;
    other.id = "com.example.other";
    other.name = "Other";
    reg.upsert(other);
    assert(!reg.save());
    AppRegistry after(db.string());
    assert(after.load());
    assert(after.list().size() == 1);
    assert(after.list()[0].id == "com.example.app");
    fs::remove_all(db.string() + ".tmp");

    // And the save recovers once the
    // obstruction is gone.
    assert(reg.save());
    AppRegistry final_reg(db.string());
    assert(final_reg.load());
    assert(final_reg.list().size() == 2);

    fs::remove_all(dir);
    std::cout << "lsm_app_library_save_answers_tests ok\n";
    return 0;
}
