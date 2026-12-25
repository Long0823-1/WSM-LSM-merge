// Parity item 57: Windows .dmg/.pkg/.app associations must target
// the lsmlaunch.exe sibling of the running executable (the only
// binary handling --install), never a build-tree lsm.exe under
// the data root. These pin the shared arithmetic both OSes
// compile; the contract test pins the wiring.
#include "lsm/shell_association_target.hpp"

#include <cassert>
#include <iostream>

int main() {
    using namespace lsm::runtime;

    // Installed payload: bin\lsm.exe / bin\lsmd.exe -> bin\lsmlaunch.exe.
    assert(shell_association_launcher_path(
               "C:\\Users\\u\\AppData\\Local\\Programs\\WSM\\bin\\lsm.exe") ==
           "C:\\Users\\u\\AppData\\Local\\Programs\\WSM\\bin\\lsmlaunch.exe");
    assert(shell_association_launcher_path(
               "C:\\Program Files\\WSM\\bin\\lsmd.exe") ==
           "C:\\Program Files\\WSM\\bin\\lsmlaunch.exe");
    // Build tree layout keeps working.
    assert(shell_association_launcher_path(
               "C:\\src\\WSM\\build\\windows\\bin\\Release\\lsm.exe") ==
           "C:\\src\\WSM\\build\\windows\\bin\\Release\\lsmlaunch.exe");
    // Forward-slash spelling is preserved.
    assert(shell_association_launcher_path("C:/WSM/bin/lsm.exe") ==
           "C:/WSM/bin/lsmlaunch.exe");
    // Bare name / empty: no directory to derive from.
    assert(shell_association_launcher_path("lsm.exe") == "lsmlaunch.exe");
    assert(shell_association_launcher_path("").empty());

    std::cout << "shell association target tests passed\n";
    return 0;
}
