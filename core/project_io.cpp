#include "project_io.hpp"
#include <nlohmann/json.hpp>
#include <array>
#include <cstdint>
#include <fstream>
#include <limits>
#include <random>
#include <stdexcept>
#include <system_error>
#include <utility>

namespace il {
namespace {
using Json = nlohmann::json;
constexpr std::size_t maxBytes = 8 * 1024 * 1024;
constexpr std::size_t maxTitleBytes = 4096;

std::uint64_t integer(const Json& value, std::uint64_t max) {
    if (!value.is_number_integer())
        throw std::invalid_argument("Expected integer");
    if (!value.is_number_unsigned() && value.get<std::int64_t>() < 0)
        throw std::invalid_argument("Negative integer");
    const auto result = value.get<std::uint64_t>();
    if (result > max) throw std::invalid_argument("Integer outside supported range");
    return result;
}

std::string toHex(std::string_view bytes) {
    constexpr char digits[]="0123456789abcdef";
    std::string result;
    result.reserve(bytes.size()*2);
    for (unsigned char b:bytes) { result+=digits[b>>4]; result+=digits[b&15]; }
    return result;
}
std::string fromHex(std::string_view hex) {
    if (hex.size()%2 || hex.size()>maxTilesetBytes*2)
        throw std::invalid_argument("Invalid encoded PNG size");
    auto digit=[](char c)->unsigned {
        if (c>='0' && c<='9') return c-'0';
        if (c>='a' && c<='f') return c-'a'+10;
        throw std::invalid_argument("Invalid PNG encoding");
    };
    std::string bytes;
    bytes.reserve(hex.size()/2);
    for (std::size_t i=0;i<hex.size();i+=2)
        bytes+=static_cast<char>((digit(hex[i])<<4)|digit(hex[i+1]));
    return bytes;
}

void validateDocument(const ProjectDocument& d) {
    validateSheets(d.sheets);
    const auto error = validate(d.project);
    if (!error.empty()) throw std::invalid_argument(error);
    if (d.project.title.size() > maxTitleBytes)
        throw std::invalid_argument("Project title is too long");
    if (d.project.width != d.map.width() || d.project.height != d.map.height())
        throw std::invalid_argument("Project and map dimensions do not match");
}

struct TempDirectory {
    std::filesystem::path path;
    ~TempDirectory() {
        if (!path.empty()) {
            std::error_code ec;
            std::filesystem::remove_all(path, ec);
        }
    }
    TempDirectory(const TempDirectory&) = delete;
    TempDirectory& operator=(const TempDirectory&) = delete;
    explicit TempDirectory(const std::filesystem::path& parent) {
        std::random_device random;
        for (int attempt = 0; attempt < 32; ++attempt) {
            auto candidate = parent / (".il-save-" + std::to_string(random()) + "-" + std::to_string(random()));
            std::error_code ec;
            if (std::filesystem::create_directory(candidate, ec)) {
                path = std::move(candidate);
                return;
            }
            if (ec && ec != std::errc::file_exists)
                throw std::filesystem::filesystem_error("Cannot create temporary directory",candidate,ec);
        }
        throw std::runtime_error("Cannot allocate unique temporary directory");
    }
};
}

std::string encodeProject(const ProjectDocument& d) {
    validateDocument(d);
    Json layers = Json::array();
    for (int z = 0; z < MapGrid::layerCount; ++z) {
        Json tiles = Json::array();
        for (int y = 0; y < d.map.height(); ++y)
            for (int x = 0; x < d.map.width(); ++x)
                tiles.push_back(d.map.tile(x,y,z));
        layers.push_back(std::move(tiles));
    }
    Json root = {
        {"format","rpg-maker-il"},
        {"version",d.project.schemaVersion},
        {"title",d.project.title},
        {"width",d.project.width},
        {"height",d.project.height},
        {"tileSize",d.project.tileSize},
        {"layers",std::move(layers)}
    };
    Json regions=Json::array(),shadows=Json::array();
    for (int y=0;y<d.map.height();++y) for (int x=0;x<d.map.width();++x) {
        regions.push_back(d.map.region(x,y));
        shadows.push_back(d.map.shadowOverride(x,y));
    }
    root["regions"]=std::move(regions);
    root["shadows"]=std::move(shadows);
    Json sheets=Json::array();
    for (std::size_t i=0;i<a2SheetSlot;++i) sheets.push_back(toHex(d.sheets[i]));
    if (!d.sheets[a2SheetSlot].empty()) root["a2Tileset"]=toHex(d.sheets[a2SheetSlot]);
    if (!d.sheets[a1SheetSlot].empty()) root["a1Tileset"]=toHex(d.sheets[a1SheetSlot]);
    if (!d.sheets[a3SheetSlot].empty()) root["a3Tileset"]=toHex(d.sheets[a3SheetSlot]);
    if (!d.sheets[a4SheetSlot].empty()) root["a4Tileset"]=toHex(d.sheets[a4SheetSlot]);
    if (!d.sheets[a5SheetSlot].empty()) root["a5Tileset"]=toHex(d.sheets[a5SheetSlot]);
    root["tilesets"]=std::move(sheets);
    Json properties=Json::array();
    for(const auto& entry:d.properties.entries())
        properties.push_back(Json::array({entry.first,entry.second}));
    root["tileProperties"]=std::move(properties);
    auto result = root.dump();
    if (result.size() > maxBytes) throw std::invalid_argument("Project document is too large");
    return result;
}

ProjectDocument decodeProject(std::string_view text) {
    if (text.size() > maxBytes) throw std::invalid_argument("Project document is too large");
    const auto depthLimit = [](int depth, Json::parse_event_t, Json&) {
        if (depth > 12) throw std::invalid_argument("Project nesting is too deep");
        return true;
    };
    const auto root = Json::parse(text.begin(),text.end(),depthLimit);
    if (!root.is_object() || root.at("format") != "rpg-maker-il")
        throw std::invalid_argument("Unknown project format");
    Project p;
    p.schemaVersion = static_cast<int>(integer(root.at("version"),1));
    p.title = root.at("title").get<std::string>();
    p.width = static_cast<int>(integer(root.at("width"),MapGrid::maxDimension));
    p.height = static_cast<int>(integer(root.at("height"),MapGrid::maxDimension));
    p.tileSize = static_cast<int>(integer(root.at("tileSize"),48));
    const auto error = validate(p);
    if (!error.empty() || p.title.size() > maxTitleBytes)
        throw std::invalid_argument(error.empty() ? "Project title is too long" : error);
    MapGrid map(p.width,p.height);
    const auto& layers = root.at("layers");
    if (!layers.is_array() || layers.size() != MapGrid::layerCount)
        throw std::invalid_argument("Expected four tile layers");
    const auto count = static_cast<std::size_t>(p.width) * p.height;
    for (int z = 0; z < MapGrid::layerCount; ++z) {
        const auto& layer = layers.at(z);
        if (!layer.is_array() || layer.size() != count)
            throw std::invalid_argument("Invalid layer length");
        for (std::size_t i = 0; i < count; ++i) {
            const auto id = integer(layer.at(i),std::numeric_limits<TileId>::max());
            map.setTile(static_cast<int>(i % p.width),static_cast<int>(i / p.width),z,static_cast<TileId>(id));
        }
    }
    const auto readChannel=[&](const char* key,int channel,TileId max) {
        if (!root.contains(key)) return;
        const auto& values=root.at(key);
        if (!values.is_array() || values.size()!=count)
            throw std::invalid_argument("Invalid map metadata length");
        for (std::size_t i=0;i<count;++i)
            map.setChannel(static_cast<int>(i%p.width),static_cast<int>(i/p.width),channel,
                           static_cast<TileId>(integer(values.at(i),max)));
    };
    readChannel("regions",MapGrid::regionChannel,255);
    readChannel("shadows",MapGrid::shadowChannel,MapGrid::autoShadow);
    TilesetSheets sheets{};
    if (root.contains("tilesets")) {
        const auto& encoded=root.at("tilesets");
        if (!encoded.is_array() || encoded.size()!=a2SheetSlot)
            throw std::invalid_argument("Expected four tileset slots");
        for (std::size_t i=0;i<a2SheetSlot;++i)
            sheets[i]=fromHex(encoded.at(i).get_ref<const std::string&>());
    }
    if (root.contains("a2Tileset")) sheets[a2SheetSlot]=fromHex(root.at("a2Tileset").get_ref<const std::string&>());
    if (root.contains("a1Tileset")) sheets[a1SheetSlot]=fromHex(root.at("a1Tileset").get_ref<const std::string&>());
    if (root.contains("a3Tileset")) sheets[a3SheetSlot]=fromHex(root.at("a3Tileset").get_ref<const std::string&>());
    if (root.contains("a4Tileset")) sheets[a4SheetSlot]=fromHex(root.at("a4Tileset").get_ref<const std::string&>());
    if (root.contains("a5Tileset")) sheets[a5SheetSlot]=fromHex(root.at("a5Tileset").get_ref<const std::string&>());
    validateSheets(sheets);
    TileProperties properties;
    if (root.contains("tileProperties")) {
        const auto& records=root.at("tileProperties");
        if (!records.is_array() || records.size()>maxTileProperties)
            throw std::invalid_argument("Invalid tile properties list");
        std::map<TileId,bool> seen;
        for(const auto& entry:records) {
            if(!entry.is_array() || entry.size()!=2)
                throw std::invalid_argument("Invalid tile property record");
            const auto id=static_cast<TileId>(integer(entry.at(0),std::numeric_limits<TileId>::max()));
            const auto flags=static_cast<TileFlags>(integer(entry.at(1),std::numeric_limits<TileFlags>::max()));
            if(!seen.emplace(id,true).second) throw std::invalid_argument("Duplicate tile property");
            properties.set(id,flags);
        }
    }
    return {std::move(p),std::move(map),std::move(sheets),std::move(properties)};
}

ProjectDocument loadProject(const std::filesystem::path& path) {
    std::ifstream input(path,std::ios::binary);
    if (!input) throw std::runtime_error("Cannot open project");
    std::string data;
    std::array<char,8192> buffer{};
    while (input) {
        input.read(buffer.data(),static_cast<std::streamsize>(buffer.size()));
        const auto count = static_cast<std::size_t>(input.gcount());
        if (count > maxBytes - data.size())
            throw std::invalid_argument("Project document is too large");
        data.append(buffer.data(),count);
    }
    if (input.bad() || !input.eof()) throw std::runtime_error("Cannot read project");
    return decodeProject(data);
}

void saveProject(const std::filesystem::path& path,const ProjectDocument& document) {
    const auto text = encodeProject(document);
    if (path.filename().empty()) throw std::invalid_argument("Missing project file name");
    const auto absolute = std::filesystem::absolute(path);
    TempDirectory temp(absolute.parent_path());
    const auto temporary = temp.path / "project.tmp";
    {
        std::ofstream output(temporary,std::ios::binary | std::ios::trunc);
        if (!output) throw std::runtime_error("Cannot open temporary project");
        output.write(text.data(),static_cast<std::streamsize>(text.size()));
        output.close();
        if (!output) throw std::runtime_error("Cannot write project");
    }
    // std::filesystem::rename replaces an existing regular file on supported systems.
    // If replacement fails, the old project is not explicitly deleted.
    std::filesystem::rename(temporary,absolute);
}
}
