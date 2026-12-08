#include "project.hpp"
#include <iostream>
int main() {
    il::Project p{"Test"};
    if (!il::validate(p).empty()) return 1;
    p.title = " ";
    if (il::validate(p).empty()) return 2;
    p.title = "Test"; p.width = 0;
    if (il::validate(p).empty()) return 3;
    p.width = 17; p.schemaVersion = 2;
    if (il::validate(p).empty()) return 4;
    p.schemaVersion = 1; p.tileSize = 32;
    if (il::validate(p).empty()) return 5;
    std::cout << "Project validation passed\n";
    return 0;
}
