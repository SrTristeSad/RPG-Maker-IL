#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>
#include <SDL3_image/SDL_image.h>
#include <lua.hpp>
#include "project_io.hpp"
#include "autotile.hpp"
#include "map_edit.hpp"
#include "player.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <iostream>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>

namespace {
constexpr int viewW=816,viewH=624,tileSize=48;
bool testLua() {
    std::unique_ptr<lua_State,decltype(&lua_close)> vm(luaL_newstate(),lua_close);
    return vm && luaL_dostring(vm.get(),"return 6 * 7")==LUA_OK &&
           lua_isinteger(vm.get(),-1) && lua_tointeger(vm.get(),-1)==42;
}
struct SDLSession {~SDLSession(){SDL_Quit();}};
void require(bool ok) {if(!ok) throw std::runtime_error(SDL_GetError());}
struct Textures {
    std::array<SDL_Texture*,9> values{};
    std::array<il::SheetSize,9> sizes{};
    ~Textures(){for(auto* texture:values) if(texture) SDL_DestroyTexture(texture);}
    void load(SDL_Renderer* r,const il::TilesetSheets& sheets) {
        for(std::size_t i=0;i<sheets.size();++i) {
            if(sheets[i].empty()) continue;
            sizes[i]=il::pngSheetSize(sheets[i]);
            auto* io=SDL_IOFromConstMem(sheets[i].data(),sheets[i].size());
            if(!io) throw std::runtime_error(SDL_GetError());
            values[i]=IMG_LoadTexture_IO(r,io,true);
            if(!values[i]) throw std::runtime_error(SDL_GetError());
            float w=0,h=0;require(SDL_GetTextureSize(values[i],&w,&h));
            if(w!=sizes[i].width || h!=sizes[i].height) throw std::runtime_error("PNG size mismatch");
            require(SDL_SetTextureScaleMode(values[i],SDL_SCALEMODE_NEAREST));
            require(SDL_SetTextureBlendMode(values[i],SDL_BLENDMODE_BLEND));
        }
    }
};
void solid(SDL_Renderer* r,SDL_FRect dest,Uint8 red,Uint8 green,Uint8 blue,Uint8 alpha=255){
    require(SDL_SetRenderDrawColor(r,red,green,blue,alpha));
    require(SDL_RenderFillRect(r,&dest));
}
void texturePart(SDL_Renderer* r,SDL_Texture* texture,const il::PixelRect& src,const SDL_FRect& dst) {
    SDL_FRect source{static_cast<float>(src.x),static_cast<float>(src.y),static_cast<float>(src.width),static_cast<float>(src.height)};
    require(SDL_RenderTexture(r,texture,&source,&dst));
}
bool drawAuto(SDL_Renderer* r,const Textures& t,il::TileId id,std::uint8_t mask,std::uint32_t tick,SDL_FRect dest) {
    const auto slot=il::isA1Tile(id)?il::a1SheetSlot:il::isA2Tile(id)?il::a2SheetSlot:il::isA3Tile(id)?il::a3SheetSlot:il::a4SheetSlot;
    auto* texture=t.values[slot];
    if(!texture) return false;
    const auto q=il::isA1Tile(id)?il::a1SourceRects(id,mask,tick):il::isA2Tile(id)?il::a2SourceRects(id,mask):il::isA3Tile(id)?il::a3SourceRects(id,mask):il::a4SourceRects(id,mask);
    for(int i=0;i<4;++i) texturePart(r,texture,q[i],{dest.x+(i%2)*24,dest.y+(i/2)*24,24,24});
    return true;
}
void drawTile(SDL_Renderer* r,const Textures& t,const il::MapGrid& map,int x,int y,int z,std::uint32_t tick,SDL_FRect dest) {
    const auto id=map.tile(x,y,z);
    if(!id) return;
    if(il::isAutotile(id)){
        if(il::isA1Tile(id) && id>il::a1TileBase && id<il::a1TileBase+4)
            drawAuto(r,t,il::a1TileBase,255,tick,dest);
        if(drawAuto(r,t,id,il::floorMask(map,x,y,z),tick,dest)) return;
    }
    int slot=-1,sx=0,sy=0;
    if(il::isA5Tile(id)){slot=static_cast<int>(il::a5SheetSlot);const int k=id-il::a5TileBase;sx=(k%8)*48;sy=(k/8)*48;}
    else if(id>=il::importedTileBase && id<il::importedTileBase+4*il::importedTilesPerSheet){
        const auto offset=id-il::importedTileBase;slot=static_cast<int>(offset/il::importedTilesPerSheet);
        const auto k=offset%il::importedTilesPerSheet;sx=(k%16)*48;sy=(k/16)*48;
    }
    if(slot>=0 && t.values[slot] && sx+48<=t.sizes[slot].width && sy+48<=t.sizes[slot].height){
        texturePart(r,t.values[slot],{sx,sy,48,48},dest);return;
    }
    // Diagnostic color for unavailable graphics; no proprietary assets.
    solid(r,dest,static_cast<Uint8>(70+(id*47u)%130),static_cast<Uint8>(70+(id*79u)%130),static_cast<Uint8>(70+(id*23u)%130));
}
void render(SDL_Renderer* r,const Textures& t,const il::MapGrid& map,const il::TileProperties& props,const std::optional<il::Player>& player,std::uint32_t tick) {
    auto camera=player?il::followCamera(player->visualX(),player->visualY(),map.width(),map.height(),tileSize,viewW,viewH):il::Camera{0,0};
    camera.x=std::floor(camera.x);camera.y=std::floor(camera.y);
    require(SDL_SetRenderDrawColor(r,24,28,32,255));require(SDL_RenderClear(r));
    const int x0=static_cast<int>(camera.x)/48,y0=static_cast<int>(camera.y)/48;
    const int x1=std::min(map.width()-1,static_cast<int>(camera.x+viewW)/48);
    const int y1=std::min(map.height()-1,static_cast<int>(camera.y+viewH)/48);
    for(int pass=0;pass<2;++pass) {
        for(int y=y0;y<=y1;++y)for(int x=x0;x<=x1;++x){
            SDL_FRect dest{x*48-camera.x,y*48-camera.y,48,48};
            for(int z=0;z<il::MapGrid::layerCount;++z){
                const auto id=map.tile(x,y,z);
                if(id && ((props.flags(id)&il::aboveCharacter)!=0)==(pass==1)) drawTile(r,t,map,x,y,z,tick,dest);
                if(pass==0 && z==1){
                    const auto mask=il::effectiveShadow(map,x,y);
                    for(int q=0;q<4;++q)if(mask&(1u<<q))solid(r,{dest.x+(q%2)*24,dest.y+(q/2)*24,24,24},0,0,0,96);
                }
            }
        }
        if(pass==0 && player){
            const float x=player->visualX()*48-camera.x,y=player->visualY()*48-camera.y;
            // Temporary character marker, with direction and walking animation.
            const float swing=player->moving()?std::sin(player->visualX()*12+player->visualY()*12)*4:0;
            solid(r,{x+12,y+40,24,6},0,0,0,110);
            solid(r,{x+14,y+28,8,16+swing},55,71,91);
            solid(r,{x+26,y+28,8,16-swing},55,71,91);
            solid(r,{x+10,y+16,28,18},230,184,78);
            solid(r,{x+14,y+2,20,18},237,195,155);
            const auto d=player->facing();
            if(d!=il::Direction::Up) solid(r,{x+(d==il::Direction::Left?16:d==il::Direction::Right?29:20),y+9,4,4},45,38,34);
        }
    }
    require(SDL_RenderPresent(r));
}
il::ProjectDocument sampleProject(){
    il::ProjectDocument d{il::Project{"Runtime test",24,18},il::MapGrid(24,18)};
    for(int y=0;y<18;++y)for(int x=0;x<24;++x)d.map.setTile(x,y,0,1);
    for(int y=3;y<12;++y)d.map.setTile(7,y,2,1025);
    d.properties.set(1025,il::blockAll);
    constexpr unsigned char png[]={137,80,78,71,13,10,26,10,0,0,0,13,73,72,68,82,0,0,0,48,0,0,0,48,8,6,0,0,0,87,2,249,135,0,0,0,100,73,68,65,84,120,156,237,207,49,13,0,32,0,192,48,116,226,0,107,152,4,17,28,13,201,142,253,221,152,123,157,159,27,26,208,128,6,52,160,1,13,104,64,3,26,208,128,6,52,160,1,13,104,64,3,26,208,128,6,52,160,1,13,104,64,3,26,208,128,6,52,160,1,13,104,64,3,26,208,128,6,52,160,1,13,104,64,3,26,208,128,6,52,160,1,13,104,64,3,26,208,128,6,52,160,1,13,104,192,107,23,209,222,205,60,132,44,164,102,0,0,0,0,73,69,78,68,174,66,96,130};
    d.sheets[0]=std::string(reinterpret_cast<const char*>(png),sizeof(png));
    d.map.setTile(1,0,2,il::importedTileBase);
    return d;
}
}
int main(int argc,char** argv){
    try{
        if(!testLua())return 1;
        if(argc>1 && std::string_view(argv[1])=="--self-test") return 0;
        const bool smoke=argc>1 && std::string_view(argv[1])=="--smoke-test";
        auto document=smoke || argc==1?sampleProject():il::loadProject(std::filesystem::u8path(argv[1]));
        il::MapId mapId=il::initialMapId;
        if(!smoke && argc>2){
            std::size_t consumed=0;
            const auto raw=std::stoul(argv[2],&consumed);
            if(consumed!=std::string_view(argv[2]).size() || raw>il::maxMapId || !raw)throw std::invalid_argument("Invalid map ID");
            mapId=static_cast<il::MapId>(raw);
        }
        const il::MapGrid* map=&document.map;
        if(mapId!=il::initialMapId){
            const auto it=std::find_if(document.maps.begin(),document.maps.end(),[&](const auto& m){return m.id==mapId;});
            if(it==document.maps.end())throw std::invalid_argument("Unknown map ID");
            map=&it->grid;
        }
        if(smoke){SDL_SetHint(SDL_HINT_VIDEO_DRIVER,"dummy");SDL_SetHint(SDL_HINT_RENDER_DRIVER,"software");}
        require(SDL_Init(SDL_INIT_VIDEO));SDLSession session;
        SDL_Window* rawWindow=nullptr;SDL_Renderer* rawRenderer=nullptr;
        const bool created=SDL_CreateWindowAndRenderer(document.project.title.c_str(),viewW,viewH,smoke?SDL_WINDOW_HIDDEN:0,&rawWindow,&rawRenderer);
        std::unique_ptr<SDL_Window,decltype(&SDL_DestroyWindow)> window(rawWindow,SDL_DestroyWindow);
        std::unique_ptr<SDL_Renderer,decltype(&SDL_DestroyRenderer)> renderer(rawRenderer,SDL_DestroyRenderer);
        require(created);
        require(SDL_SetRenderDrawBlendMode(renderer.get(),SDL_BLENDMODE_BLEND));
        Textures textures;textures.load(renderer.get(),document.sheets);
        std::optional<il::Player> player;
        if(auto spawn=il::findSpawn(*map,document.properties))player.emplace(*spawn);
        if(smoke){
            if(!player || !player->step(*map,document.properties,il::Direction::Right))return 5;
            player->update(1.0f);
            if(player->cell().x!=1 || player->moving())return 6;
        }
        bool running=true;
        auto last=SDL_GetTicks();
        do{
            SDL_Event event;
            while(SDL_PollEvent(&event)){
                if(event.type==SDL_EVENT_QUIT || (event.type==SDL_EVENT_KEY_DOWN && event.key.key==SDLK_ESCAPE))running=false;
            }
            const auto now=SDL_GetTicks();
            if(player){
                player->update(std::min(0.1f,static_cast<float>(now-last)/1000.f));
                const auto* keys=SDL_GetKeyboardState(nullptr);
                if(keys[SDL_SCANCODE_DOWN]||keys[SDL_SCANCODE_S])player->step(*map,document.properties,il::Direction::Down);
                else if(keys[SDL_SCANCODE_LEFT]||keys[SDL_SCANCODE_A])player->step(*map,document.properties,il::Direction::Left);
                else if(keys[SDL_SCANCODE_RIGHT]||keys[SDL_SCANCODE_D])player->step(*map,document.properties,il::Direction::Right);
                else if(keys[SDL_SCANCODE_UP]||keys[SDL_SCANCODE_W])player->step(*map,document.properties,il::Direction::Up);
            }
            last=now;
            render(renderer.get(),textures,*map,document.properties,player,static_cast<std::uint32_t>(now/250));
            if(!smoke)SDL_Delay(16);
        }while(running && !smoke);
        return 0;
    }catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 2;}
}
