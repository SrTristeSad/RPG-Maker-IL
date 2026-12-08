#include "tileset.hpp"
#include <cstdint>
#include <stdexcept>

namespace il {
SheetSize pngSheetSize(std::string_view png) {
    if (png.size()<33 || png.size()>maxTilesetBytes ||
        png.substr(0,8)!=std::string_view("\x89PNG\r\n\x1a\n",8) ||
        png.substr(12,4)!="IHDR")
        throw std::invalid_argument("Invalid PNG header");
    auto u32=[&](std::size_t offset) {
        std::uint32_t n=0;
        for (int i=0;i<4;++i) n=(n<<8)|static_cast<unsigned char>(png[offset+i]);
        return n;
    };
    const auto w=u32(16),h=u32(20);
    if (u32(8)!=13 || !w || !h || w>tilesetMaxSide || h>tilesetMaxSide ||
        w%tilesetTileSize || h%tilesetTileSize)
        throw std::invalid_argument("PNG dimensions must be multiples of 48, up to 768 x 768");
    return {static_cast<int>(w),static_cast<int>(h)};
}
void validateSheets(const TilesetSheets& sheets) {
    std::size_t total=0;
    for (const auto& sheet:sheets) {
        if (sheet.empty()) continue;
        if (sheet.size()>maxTilesetBytes-total)
            throw std::invalid_argument("Combined PNG size exceeds 2 MiB");
        pngSheetSize(sheet);
        total+=sheet.size();
    }
}
}
