#pragma once
#include <string>
namespace il {
struct Project {
    std::string title;
    int width = 17;
    int height = 13;
    int tileSize = 48;
    int schemaVersion = 1;
};
std::string validate(const Project& project);
}
