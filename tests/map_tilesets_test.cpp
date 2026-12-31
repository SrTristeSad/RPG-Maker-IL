#include "project_io.hpp"
#include "asset_library.hpp"
#include <iostream>
#include <stdexcept>

#define CHECK(e) do{if(!(e)){std::cerr<<"Failed at "<<__LINE__<<'\n';return 1;}}while(false)
template<class F> bool rejects(F f){try{f();}catch(const std::exception&){return true;}return false;}
std::string header(int width,int height) {
    std::string data("\x89PNG\r\n\x1a\n",8);data.append("\0\0\0\x0d" "IHDR",8);
    for(int value:{width,height})for(int shift:{24,16,8,0})data.push_back(static_cast<char>(value>>shift));
    data.resize(33,'\0');return data;
}
int main(){
    using namespace il;
    ProjectDocument d{Project{"Tileset profiles",2,2},MapGrid(2,2)};
    d.maps.push_back({2,1,"Dungeon",MapGrid(2,2)});d.maps.push_back({3,1,"Town",MapGrid(2,2)});d.nextMapId=4;
    d.map.setTile(0,0,1,1025);d.maps[0].grid.setTile(0,0,1,1025);d.maps[1].grid.setTile(0,0,1,1025);
    d.sheets[0]=header(48,48);d.properties.set(1025,blockAll);
    const auto dungeon=createTilesetProfile(d,"Dungeon",true);
    CHECK(tilesetSheets(d,dungeon)[0]==d.sheets[0]&&tilesetProperties(d,dungeon).flags(1025)==blockAll);
    const auto town=createTilesetProfile(d,"Town");
    CHECK(tilesetSheets(d,town)[0].empty());
    tilesetSheets(d,dungeon)[0]=header(96,48);
    tilesetProperties(d,dungeon).set(1025,damageFlag);
    assignMapTileset(d,2,dungeon);assignMapTileset(d,3,town);
    CHECK(mapTilesetId(d,1)==0&&mapTilesetId(d,2)==dungeon&&mapTilesetId(d,3)==town);
    CHECK(!tilePassable(d.map,mapProperties(d,1),0,0,Direction::Down));
    CHECK(tilePassable(d.maps[0].grid,mapProperties(d,2),0,0,Direction::Down));
    CHECK(hasTileAttribute(d.maps[0].grid,mapProperties(d,2),0,0,damageFlag));
    CHECK(mapSheets(d,1)[0]==header(48,48)&&mapSheets(d,2)[0]==header(96,48));
    CHECK(rejects([&]{removeTilesetProfile(d,dungeon);}));
    CHECK(rejects([&]{assignMapTileset(d,99,dungeon);}));
    CHECK(rejects([&]{assignMapTileset(d,2,999);}));
    CHECK(rejects([&]{removeTilesetProfile(d,0);}));
    renameTilesetProfile(d,town,"Village");CHECK(tilesetName(d,town)=="Village");
    assignMapTileset(d,3,0);removeTilesetProfile(d,town);
    CHECK(d.tilesetProfiles.size()==1&&mapTilesetId(d,3)==0);
    ArtLibrary library;
    library.credit={"test","Test art","Author","CC0-1.0","",std::string(64,'a'),{{"LICENSE.txt","license"}}};
    ArtAsset tile{"IL/example.png",ArtType::Tileset,768,768,33,"B-E"};
    CHECK(importArtAsset(d,library,tile,header(768,768),ArtTarget::Tileset,0,true,dungeon)==0);
    CHECK(mapSheets(d,2)[0]==header(768,768)&&mapSheets(d,1)[0]==header(48,48)&&d.artCredits.size()==1);
    validateMapTilesets(d);
    auto bad=d;bad.mapTilesets[999]=dungeon;CHECK(rejects([&]{validateMapTilesets(bad);}));
    bad=d;bad.mapTilesets[2]=999;CHECK(rejects([&]{validateMapTilesets(bad);}));
    bad=d;bad.tilesetProfiles.push_back(bad.tilesetProfiles[0]);CHECK(rejects([&]{validateMapTilesets(bad);}));
    bad=d;tilesetSheets(bad,dungeon)[a5SheetSlot]=header(48,48);CHECK(rejects([&]{validateMapTilesets(bad);}));
    ProjectDocument budget{Project{"Budget",1,1},MapGrid(1,1)};
    auto big=header(48,48);big.resize(maxTilesetBytes,'x');budget.sheets[0]=big;
    for(int i=0;i<3;++i)createTilesetProfile(budget,"Copy",true);
    CHECK(rejects([&]{createTilesetProfile(budget,"Over budget",true);}));
    CHECK(budget.tilesetProfiles.size()==3);
    auto reopened=decodeProject(encodeProject(d));
    CHECK(reopened.mapTilesets==d.mapTilesets&&mapSheets(reopened,2)[0]==mapSheets(d,2)[0]);
    CHECK(mapProperties(reopened,2).flags(1025)==damageFlag&&mapProperties(reopened,1).flags(1025)==blockAll);
    CHECK(reopened.artCredits==d.artCredits);
    ProjectDocument legacy{Project{"Legacy",1,1},MapGrid(1,1)};
    auto old=decodeProject(encodeProject(legacy));
    CHECK(old.tilesetProfiles.empty()&&old.mapTilesets.empty()&&mapTilesetId(old,1)==0);
    std::string invalid=encodeProject(legacy);invalid.pop_back();invalid+=",\"mapTilesets\":[[1,1],[1,1]]}";
    CHECK(rejects([&]{decodeProject(invalid);}));
    std::cout<<"Map tileset tests passed\n";
}
