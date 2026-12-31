#include "asset_library.hpp"
#include "autotile.hpp"
#include "project_io.hpp"
#include <filesystem>
#include <fstream>
#include <iostream>
#include <random>
#include <stdexcept>
#include <tuple>

#define CHECK(expr) do {if(!(expr)){std::cerr<<"Failed at line "<<__LINE__<<'\n';return 1;}}while(false)
template<class F> bool rejects(F f){try{f();}catch(const std::exception&){return true;}return false;}
std::string header(int width,int height) {
    std::string data("\x89PNG\r\n\x1a\n",8);
    data.append("\0\0\0\x0d" "IHDR",8);
    for(int n:{width,height})for(int shift:{24,16,8,0})data.push_back(static_cast<char>(n>>shift));
    data.resize(33,'\0');return data;
}
il::ArtAsset asset(il::ArtType t,int w,int h,std::string name="test") {
    return {"IL/"+name+".png",t,w,h,33};
}
struct Temp {
    std::filesystem::path path;
    ~Temp(){std::error_code e;std::filesystem::remove_all(path,e);}
};
int main() {
    il::ProjectDocument doc{il::Project{"Library test",2,2},il::MapGrid(2,2)};
    il::ArtLibrary lib;
    lib.credit={"test-pack","Test art","Test author","CC0-1.0","https://example.com",std::string(64,'a'),{{"LICENSE.txt","original\r\n"}}};
    auto a=asset(il::ArtType::Tileset,768,768,"tiles");a.slot="B-E";
    CHECK(il::importArtAsset(doc,lib,a,header(768,768),il::ArtTarget::Tileset,0)==0);
    CHECK(doc.sheets[0]==header(768,768)&&doc.artCredits.size()==1);
    CHECK(rejects([&]{il::importArtAsset(doc,lib,a,header(768,768),il::ArtTarget::Tileset,0);}));
    CHECK(rejects([&]{il::importArtAsset(doc,lib,a,header(768,768),il::ArtTarget::Tileset,8);}));
    auto different=lib;different.credit.documents[0].bytes="modified";
    CHECK(rejects([&]{il::importArtAsset(doc,different,a,header(768,768),il::ArtTarget::Tileset,1);}));
    CHECK(doc.sheets[1].empty()&&doc.artCredits.size()==1);
    a=asset(il::ArtType::Tileset,384,768,"floor");a.slot="A5";
    CHECK(il::importArtAsset(doc,lib,a,header(384,768),il::ArtTarget::Tileset,il::a5SheetSlot)==il::a5SheetSlot);
    // Autotile sheets use their exact format, never B-E or a different A slot.
    for(const auto& spec:std::vector<std::tuple<std::string,int,int>>{
            {"A1",il::a1SheetSlot,576},{"A2",il::a2SheetSlot,576},
            {"A3",il::a3SheetSlot,384},{"A4",il::a4SheetSlot,720}}) {
        auto [slot,index,height]=spec;
        auto tile=asset(il::ArtType::Tileset,768,height,slot);tile.slot=slot;
        CHECK(il::artTilesetDestinations(slot)==std::vector<int>{index});
        CHECK(rejects([&]{il::importArtAsset(doc,lib,tile,header(768,height),il::ArtTarget::Tileset,0,true);}));
        auto invalid=tile;invalid.height=48;
        CHECK(rejects([&]{il::validateArtAsset(invalid,header(768,48));}));
        CHECK(il::importArtAsset(doc,lib,tile,header(768,height),il::ArtTarget::Tileset,index)==index);
        CHECK(doc.sheets[index]==header(768,height));
        CHECK(rejects([&]{il::importArtAsset(doc,lib,tile,header(768,height),il::ArtTarget::Tileset,index);}));
    }
    CHECK(rejects([&]{il::artTilesetDestinations("A6");}));
    auto water=asset(il::ArtType::Tileset,768,576,"water");water.slot="A1";
    water.collisionPresets={{0,il::ArtCollisionKind::Shallow},{5,il::ArtCollisionKind::Waterfall},{6,il::ArtCollisionKind::Deep}};
    doc.properties.set(il::a1TileBase,il::damageFlag|il::blockUp|0x7000);
    CHECK(il::importArtAsset(doc,lib,water,header(768,576),il::ArtTarget::Tileset,il::a1SheetSlot,true)==il::a1SheetSlot);
    CHECK(doc.properties.flags(il::a1TileBase)==(il::damageFlag|il::blockUp|0x7000));
    const auto profile=il::createTilesetProfile(doc,"Navigation");
    CHECK(il::importArtAsset(doc,lib,water,header(768,576),il::ArtTarget::Tileset,il::a1SheetSlot,false,profile,true)==il::a1SheetSlot);
    CHECK(il::navigationType(il::tilesetProperties(doc,profile).flags(il::a1TileBase))==il::Navigation::Shallow);
    CHECK(il::navigationType(il::tilesetProperties(doc,profile).flags(il::a1TileBase+5))==il::Navigation::Waterfall);
    CHECK(il::tilesetProperties(doc,profile).flags(il::a1TileBase+6)&il::blockAll);
    CHECK(doc.properties.flags(il::a1TileBase)==(il::damageFlag|il::blockUp|0x7000));
    CHECK(il::importArtAsset(doc,lib,water,header(768,576),il::ArtTarget::Tileset,il::a1SheetSlot,true,il::defaultTilesetId,true)==il::a1SheetSlot);
    CHECK(doc.properties.flags(il::a1TileBase)==(il::damageFlag|il::blockAll|0x7000|il::navigationFlags(il::Navigation::Shallow)));
    auto malformed=water;malformed.collisionPresets.push_back({0,il::ArtCollisionKind::Wall});
    CHECK(rejects([&]{il::validateArtCollisionPresets(malformed);}));
    malformed=water;malformed.collisionPresets[0].index=16;
    CHECK(rejects([&]{il::validateArtCollisionPresets(malformed);}));
    auto stat=asset(il::ArtType::Tileset,96,96,"static");stat.slot="B-E";
    CHECK(il::artPresetTileId(stat,2,17)==il::importedTileBase+2*il::importedTilesPerSheet+17);
    CHECK(rejects([&]{il::artPresetTileId(stat,2,2);}));

    a=asset(il::ArtType::Character,144,192,"hero");
    CHECK(il::importArtAsset(doc,lib,a,header(144,192),il::ArtTarget::Player)==0);
    CHECK(rejects([&]{il::importArtAsset(doc,lib,a,header(144,192),il::ArtTarget::Actor,42);}));
    CHECK(rejects([&]{il::importArtAsset(doc,lib,a,header(144,192),il::ArtTarget::Picture);}));
    a=asset(il::ArtType::Picture,114,114,"face");
    CHECK(il::importArtAsset(doc,lib,a,header(114,114),il::ArtTarget::Picture)==1);
    a=asset(il::ArtType::Iconset,512,96,"icons");
    CHECK(il::importArtAsset(doc,lib,a,header(512,96),il::ArtTarget::Iconset)==2&&doc.database.system.iconset==2);
    a=asset(il::ArtType::Windowskin,192,192,"skin");
    CHECK(il::importArtAsset(doc,lib,a,header(192,192),il::ArtTarget::Windowskin)==3&&doc.database.system.windowskin==3);
    a=asset(il::ArtType::Enemy,48,48,"monster");
    CHECK(il::importArtAsset(doc,lib,a,header(48,48),il::ArtTarget::Enemy)==1);
    a=asset(il::ArtType::Animation,192,48,"effect");a.columns=4;a.frames=4;
    CHECK(il::importArtAsset(doc,lib,a,header(192,48),il::ArtTarget::Animation)==1);
    CHECK(doc.artCredits.size()==1&&doc.database.animations[0].frames==4);
    CHECK(rejects([&]{il::importArtAsset(doc,lib,a,header(48,48),il::ArtTarget::Animation);}));
    CHECK(doc.database.animations.size()==1);
    CHECK(!il::validArtPath("IL/../outside.png")&&!il::validArtPath("IL/C:/file.png")&&!il::validArtPath("IL\\file.png"));
    CHECK(il::validArtPath("IL/subfolder/good.png"));
    auto reopened=il::decodeProject(il::encodeProject(doc));
    CHECK(reopened.artCredits==doc.artCredits&&reopened.pictures.size()==3&&reopened.characterPng==doc.characterPng);
    CHECK(reopened.properties.entries()==doc.properties.entries()&&il::tilesetProperties(reopened,profile).entries()==il::tilesetProperties(doc,profile).entries());
    CHECK(reopened.sheets[il::a1SheetSlot]==header(768,576)&&reopened.sheets[il::a4SheetSlot]==header(768,720));
    CHECK(reopened.database.system.iconset==2&&reopened.sheets[il::a5SheetSlot]==header(384,768));
    CHECK(rejects([&]{auto bad=doc;bad.artCredits.push_back(lib.credit);il::encodeProject(bad);}));
    // Synthetic on-disk manifest matching the delivered library format.
    namespace fs=std::filesystem;
    Temp tmp{fs::temp_directory_path()/("il-art-test-"+std::to_string(std::random_device{}()))};
    auto folder=tmp.path/"test-pack";
    fs::create_directories(folder/"IL");fs::create_directories(folder/"licencas");
    std::ofstream(folder/"licencas"/"LICENSE.txt",std::ios::binary)<<"original\r\n";
    std::ofstream(folder/"IL"/"face.png",std::ios::binary)<<header(114,114);
    auto write=[&](const std::string& path){
        std::ofstream manifest(folder/"manifest.json",std::ios::binary);
        manifest<<"{\"library_id\":\"test-pack\",\"name\":\"Test art\",\"author\":\"Test author\",\"license\":\"CC0-1.0\",\"source_url\":null,\"original_archive_sha256\":\""<<std::string(64,'a')<<"\",\"assets\":[{\"type\":\"picture\",\"path\":\""<<path<<"\",\"width\":114,\"height\":114,\"bytes\":33}]}";
    };
    write("IL/face.png");
    auto libraries=il::discoverArtLibraries(tmp.path);
    CHECK(libraries.size()==1&&libraries[0].assets.size()==1&&libraries[0].credit.documents[0].bytes=="original\r\n");
    CHECK(il::readArtAsset(libraries[0],libraries[0].assets[0])==header(114,114));
    CHECK(il::discoverArtLibraries(folder).size()==1);
    std::ofstream(folder/"IL"/"face.png",std::ios::binary|std::ios::app)<<"x";
    CHECK(rejects([&]{il::readArtAsset(libraries[0],libraries[0].assets[0]);}));
    write("IL/../face.png");CHECK(rejects([&]{il::loadArtLibrary(folder);}));
    for(const auto& spec:std::vector<std::pair<std::string,int>>{{"A1",576},{"A2",576},{"A3",384},{"A4",720}}) {
        std::ofstream(folder/"IL"/"ground.png",std::ios::binary)<<header(768,spec.second);
        {
            std::ofstream manifest(folder/"manifest.json",std::ios::binary);
            manifest<<"{\"library_id\":\"test-pack\",\"name\":\"Test art\",\"author\":\"Test author\",\"license\":\"CC0-1.0\",\"original_archive_sha256\":\""<<std::string(64,'a')<<"\",\"assets\":[{\"type\":\"tileset\",\"slot\":\""<<spec.first<<"\",\"path\":\"IL/ground.png\",\"width\":768,\"height\":"<<spec.second<<",\"bytes\":33}]}";
        }
        const auto loaded=il::loadArtLibrary(folder);
        CHECK(loaded.assets[0].slot==spec.first);
        CHECK(il::readArtAsset(loaded,loaded.assets[0])==header(768,spec.second));
    }
    const auto writePresets=[&](std::string_view presets){
        std::ofstream manifest(folder/"manifest.json",std::ios::binary);
        manifest<<"{\"library_id\":\"test-pack\",\"name\":\"Test art\",\"author\":\"Test author\",\"license\":\"CC0-1.0\",\"original_archive_sha256\":\""<<std::string(64,'a')<<"\",\"assets\":[{\"type\":\"tileset\",\"slot\":\"A1\",\"path\":\"IL/ground.png\",\"width\":768,\"height\":576,\"bytes\":33,\"collision_presets\":"<<presets<<"}]}";
    };
    writePresets(R"([{"index":0,"kind":"shallow"},{"index":5,"kind":"waterfall"}])");
    CHECK(il::loadArtLibrary(folder).assets[0].collisionPresets.size()==2);
    for(const auto* invalid:{R"([{"index":16,"kind":"ground"}])",R"([{"index":0,"kind":"unknown"}])",R"([{"index":0,"kind":"wall"},{"index":0,"kind":"ground"}])",R"({"index":0,"kind":"ground"})"})
    {writePresets(invalid);CHECK(rejects([&]{il::loadArtLibrary(folder);}));}
    std::cout<<"Art library tests passed\n";
}
