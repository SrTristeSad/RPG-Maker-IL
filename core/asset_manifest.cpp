#include "asset_library.hpp"
#include "tileset.hpp"
#include <nlohmann/json.hpp>
#include <algorithm>
#include <cstdint>
#include <fstream>
#include <set>
#include <stdexcept>

namespace il {
namespace fs=std::filesystem;
namespace {
using Json=nlohmann::json;
std::string boundedRead(const fs::path& path,std::size_t limit) {
    if(!fs::is_regular_file(path))throw std::invalid_argument("Expected a regular library file");
    const auto length=fs::file_size(path);
    if(!length||length>limit)throw std::invalid_argument("Library file exceeds size limit or is empty");
    std::ifstream file(path,std::ios::binary);
    std::string bytes(static_cast<std::size_t>(length),'\0');
    if(!file.read(bytes.data(),static_cast<std::streamsize>(bytes.size()))||file.peek()!=std::char_traits<char>::eof())
        throw std::invalid_argument("Cannot read complete library file");
    return bytes;
}
fs::path within(const fs::path& root,const fs::path& path) {
    const auto base=fs::canonical(root),resolved=fs::canonical(path);
    auto a=base.begin(),b=resolved.begin();
    for(;a!=base.end();++a,++b)if(b==resolved.end()||*a!=*b)throw std::invalid_argument("Library file escapes its folder");
    if(b==resolved.end())throw std::invalid_argument("Expected a file inside library");
    return resolved;
}
int number(const Json& value,int lo,int hi) {
    if(!value.is_number_integer())throw std::invalid_argument("Expected manifest integer");
    if(value.is_number_unsigned()) {
        auto n=value.get<std::uint64_t>();if(n<static_cast<unsigned>(lo)||n>static_cast<unsigned>(hi))throw std::invalid_argument("Manifest integer out of range");
        return static_cast<int>(n);
    }
    auto n=value.get<std::int64_t>();if(n<lo||n>hi)throw std::invalid_argument("Manifest integer out of range");
    return static_cast<int>(n);
}
ArtCollisionKind collisionKind(const std::string& value) {
    if(value=="ground")return ArtCollisionKind::Ground;
    if(value=="wall")return ArtCollisionKind::Wall;
    if(value=="shallow")return ArtCollisionKind::Shallow;
    if(value=="deep")return ArtCollisionKind::Deep;
    if(value=="waterfall")return ArtCollisionKind::Waterfall;
    if(value=="no_landing")return ArtCollisionKind::NoLanding;
    throw std::invalid_argument("Unsupported collision preset");
}
ArtType type(const std::string& value) {
    if(value=="tileset")return ArtType::Tileset;
    if(value=="character")return ArtType::Character;
    if(value=="picture")return ArtType::Picture;
    if(value=="iconset")return ArtType::Iconset;
    if(value=="windowskin")return ArtType::Windowskin;
    if(value=="enemy_static")return ArtType::Enemy;
    if(value=="animation")return ArtType::Animation;
    throw std::invalid_argument("Unsupported manifest asset type");
}
}
ArtLibrary loadArtLibrary(const fs::path& folder) {
    ArtLibrary library;library.root=fs::canonical(folder);
    const auto bytes=boundedRead(within(library.root,library.root/"manifest.json"),8*1024*1024);
    const auto depth=[](int d,Json::parse_event_t,Json&){if(d>16)throw std::invalid_argument("Manifest nesting too deep");return true;};
    const auto json=Json::parse(bytes,depth);
    auto& c=library.credit;
    c.id=json.at("library_id").get<std::string>();c.name=json.at("name").get<std::string>();
    c.author=json.at("author").get<std::string>();c.license=json.at("license").get<std::string>();
    c.archiveHash=json.at("original_archive_sha256").get<std::string>();
    if(json.contains("source_url")&&!json.at("source_url").is_null())c.sourceUrl=json.at("source_url").get<std::string>();
    const auto licenseFolder=within(library.root,library.root/"licencas");
    for(const auto& entry:fs::directory_iterator(licenseFolder)) {
        if(!entry.is_regular_file())continue;
        if(c.documents.size()>=16)throw std::invalid_argument("Too many license documents");
        c.documents.push_back({entry.path().filename().u8string(),boundedRead(within(library.root,entry.path()),maxArtLicenseFile)});
    }
    std::sort(c.documents.begin(),c.documents.end(),[](const auto& a,const auto& b){return a.name<b.name;});
    validateArtCredits({c});
    const auto& records=json.at("assets");
    if(!records.is_array()||records.empty()||records.size()>maxArtAssets)throw std::invalid_argument("Invalid manifest asset count");
    std::set<std::string> paths;
    for(const auto& r:records) {
        ArtAsset a;
        a.path=r.at("path").get<std::string>();a.type=type(r.at("type").get<std::string>());
        if(!validArtPath(a.path)||!paths.insert(a.path).second)throw std::invalid_argument("Invalid or duplicate asset path");
        a.width=number(r.at("width"),1,768);a.height=number(r.at("height"),1,768);
        a.bytes=static_cast<std::size_t>(number(r.at("bytes"),1,static_cast<int>(maxTilesetBytes)));
        if(a.type==ArtType::Tileset) {
            a.slot=r.at("slot").get<std::string>();
            artTilesetDestinations(a.slot);
        }
        if(r.contains("collision_presets")) {
            const auto& presets=r.at("collision_presets");
            if(a.type!=ArtType::Tileset||!presets.is_array()||presets.size()>256)
                throw std::invalid_argument("Invalid collision presets");
            for(const auto& p:presets)
                a.collisionPresets.push_back({number(p.at("index"),0,255),collisionKind(p.at("kind").get<std::string>())});
            validateArtCollisionPresets(a);
        }
        if(a.type==ArtType::Animation) {
            a.columns=number(r.at("columns"),1,16);a.rows=number(r.at("rows"),1,16);
            a.frames=number(r.at("frames"),1,a.columns*a.rows);
            if(r.contains("fps_suggested"))a.fps=number(r.at("fps_suggested"),1,60);
        }
        library.assets.push_back(std::move(a));
    }
    return library;
}
std::vector<ArtLibrary> discoverArtLibraries(const fs::path& folder) {
    const auto root=fs::canonical(folder);
    if(fs::is_regular_file(root/"manifest.json"))return {loadArtLibrary(root)};
    std::vector<fs::path> folders;
    for(const auto& entry:fs::directory_iterator(root)) {
        if(entry.is_directory()&&fs::is_regular_file(entry.path()/"manifest.json")) {
            if(folders.size()>=maxArtLibraries)throw std::invalid_argument("Too many art libraries");
            folders.push_back(within(root,entry.path()));
        }
    }
    std::sort(folders.begin(),folders.end());
    std::vector<ArtLibrary> result;
    std::set<std::pair<std::string,std::string>> ids;
    std::size_t total=0;
    for(const auto& f:folders) {
        auto lib=loadArtLibrary(f);
        if(!ids.emplace(lib.credit.id,lib.credit.archiveHash).second)throw std::invalid_argument("Duplicate art library");
        total+=lib.assets.size();if(total>maxArtAssets*4)throw std::invalid_argument("Too many catalog assets");
        result.push_back(std::move(lib));
    }
    if(result.empty())throw std::invalid_argument("No manifest.json found. Extract the art ZIP and select its folder.");
    return result;
}
std::string readArtAsset(const ArtLibrary& lib,const ArtAsset& a) {
    if(!validArtPath(a.path)||!a.bytes||a.bytes>maxTilesetBytes)throw std::invalid_argument("Invalid asset path or size");
    const auto file=within(lib.root,lib.root/fs::u8path(a.path));
    auto bytes=boundedRead(file,maxTilesetBytes);
    validateArtAsset(a,bytes);
    return bytes;
}
}
