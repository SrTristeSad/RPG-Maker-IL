#include "tileset.hpp"
#include <cstdint>
#include <stdexcept>

namespace il {
SheetSize pngImageSize(std::string_view png) {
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
    if (u32(8)!=13 || !w || !h || w>tilesetMaxSide || h>tilesetMaxSide)
        throw std::invalid_argument("PNG dimensions must be within 768 x 768");
    return {static_cast<int>(w),static_cast<int>(h)};
}
SheetSize pngSheetSize(std::string_view png) {
    const auto size=pngImageSize(png);
    if(size.width%tilesetTileSize || size.height%tilesetTileSize)
        throw std::invalid_argument("PNG dimensions must be multiples of 48");
    return size;
}
void validateSheets(const TilesetSheets& sheets) {
    std::size_t total=0;
    for (std::size_t i=0;i<sheets.size();++i) {
        const auto& sheet=sheets[i];
        if (sheet.empty()) continue;
        if (sheet.size()>maxTilesetBytes-total)
            throw std::invalid_argument("Combined PNG size exceeds 2 MiB");
        const auto size=pngSheetSize(sheet);
        if ((i==a2SheetSlot || i==a1SheetSlot) && (size.width!=768 || size.height!=576))
            throw std::invalid_argument("A1/A2 PNG must be 768 x 576 pixels");
        if (i==a3SheetSlot && (size.width!=768 || size.height!=384))
            throw std::invalid_argument("A3 PNG must be 768 x 384 pixels");
        if (i==a4SheetSlot && (size.width!=768 || size.height!=720))
            throw std::invalid_argument("A4 PNG must be 768 x 720 pixels");
        if (i==a5SheetSlot && (size.width!=384 || size.height!=768))
            throw std::invalid_argument("A5 PNG must be 384 x 768 pixels");
        total+=sheet.size();
    }
}
}
