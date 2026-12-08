#include "project.hpp"
#include <algorithm>
namespace il {
std::string validate(const Project& p) {
    if (p.title.empty() || std::all_of(p.title.begin(), p.title.end(),
        [](char c){ return c == ' ' || c == '\t' || c == '\n' || c == '\r'; }))
        return "Project title is required.";
    if (p.width < 1 || p.height < 1 || p.width > 256 || p.height > 256)
        return "Map dimensions must be between 1 and 256.";
    if (p.tileSize != 48) return "Only 48-pixel tiles are supported in this prototype.";
    if (p.schemaVersion != 1) return "Unsupported project schema.";
    return {};
}
}
