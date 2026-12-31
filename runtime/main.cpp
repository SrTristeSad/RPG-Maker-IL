#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>
#include <SDL3_image/SDL_image.h>
#include <lua.hpp>
#include "project_io.hpp"
#include "game_export.hpp"
#include "autotile.hpp"
#include "map_edit.hpp"
#include "player.hpp"
#include "event_scheduler.hpp"
#include "lua_script.hpp"
#include "battle.hpp"
#include "save_game.hpp"
#include "audio_mixer.hpp"
#include "followers.hpp"
#include "dialogue_window.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <cctype>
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
using TexturePtr=std::unique_ptr<SDL_Texture,decltype(&SDL_DestroyTexture)>;
TexturePtr loadCharacter(SDL_Renderer* r,const std::string& png) {
    TexturePtr texture(nullptr,SDL_DestroyTexture);
    if(png.empty()) return texture;
    const auto expected=il::characterSheetSize(png);
    auto* io=SDL_IOFromConstMem(png.data(),png.size());
    if(!io) throw std::runtime_error(SDL_GetError());
    texture.reset(IMG_LoadTexture_IO(r,io,true));
    if(!texture) throw std::runtime_error(SDL_GetError());
    float w=0,h=0;require(SDL_GetTextureSize(texture.get(),&w,&h));
    if(w!=expected.width || h!=expected.height) throw std::runtime_error("Character PNG size mismatch");
    require(SDL_SetTextureScaleMode(texture.get(),SDL_SCALEMODE_NEAREST));
    require(SDL_SetTextureBlendMode(texture.get(),SDL_BLENDMODE_BLEND));
    return texture;
}
struct Textures {
    std::array<SDL_Texture*,9> values{};
    std::array<il::SheetSize,9> sizes{};
    ~Textures(){for(auto* texture:values) if(texture) SDL_DestroyTexture(texture);}
    void load(SDL_Renderer* r,const il::TilesetSheets& sheets) {
        Textures next;
        for(std::size_t i=0;i<sheets.size();++i) {
            if(sheets[i].empty()) continue;
            next.sizes[i]=il::pngSheetSize(sheets[i]);
            auto* io=SDL_IOFromConstMem(sheets[i].data(),sheets[i].size());
            if(!io) throw std::runtime_error(SDL_GetError());
            next.values[i]=IMG_LoadTexture_IO(r,io,true);
            if(!next.values[i]) throw std::runtime_error(SDL_GetError());
            float w=0,h=0;require(SDL_GetTextureSize(next.values[i],&w,&h));
            if(w!=next.sizes[i].width || h!=next.sizes[i].height) throw std::runtime_error("PNG size mismatch");
            require(SDL_SetTextureScaleMode(next.values[i],SDL_SCALEMODE_NEAREST));
            require(SDL_SetTextureBlendMode(next.values[i],SDL_BLENDMODE_BLEND));
        }
        values.swap(next.values);sizes.swap(next.sizes);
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
void drawScreenWeather(SDL_Renderer* r,const il::ScreenEffects& effects){
    const auto type=effects.weather();const int count=effects.weatherPower()*3;
    if(type==il::Weather::None || count==0)return;
    const bool snow=type==il::Weather::Snow,storm=type==il::Weather::Storm;
    const double time=effects.weatherTime();
    for(int i=0;i<count;++i){
        const float speed=snow?45.f+i%37:storm?430.f+i%90:300.f+i%70;
        const float y=static_cast<float>(std::fmod(i*73.91+time*speed,viewH+32.0))-16.f;
        const float x=static_cast<float>(std::fmod(i*139.73+time*(snow?18.0:storm?135.0:55.0),viewW+32.0))-16.f;
        if(snow)solid(r,{x+std::sin(static_cast<float>(time)*1.8f+i)*8,y,2.f+i%3,2.f+i%3},235,246,255,210);
        else {require(SDL_SetRenderDrawColor(r,174,210,255,storm?185:145));require(SDL_RenderLine(r,x,y,x+(storm?8.f:3.f),y+(storm?24.f:14.f)));}
    }
}
void screenColor(SDL_Renderer* r,const il::ScreenColor& c){
    if(c[3]<=0)return;
    const auto byte=[](float x){return static_cast<Uint8>(std::clamp(x,0.f,1.f)*255.f);};
    solid(r,{0,0,viewW,viewH},byte(c[0]),byte(c[1]),byte(c[2]),byte(c[3]));
}
void drawPictures(SDL_Renderer* r,const il::Pictures& pictures,const std::map<int,TexturePtr>& textures){
    for(const auto& [slot,p]:pictures.visible()){
        const auto it=textures.find(p.asset);if(it==textures.end()||p.opacity<=0||p.scaleX<=0||p.scaleY<=0)continue;
        auto* texture=it->second.get();float w=0,h=0;require(SDL_GetTextureSize(texture,&w,&h));
        w*=p.scaleX/100.f;h*=p.scaleY/100.f;
        SDL_FRect rect{p.x-(p.origin?w/2:0),p.y-(p.origin?h/2:0),w,h};
        SDL_FPoint center{p.origin?w/2:0,p.origin?h/2:0};
        require(SDL_SetTextureAlphaMod(texture,static_cast<Uint8>(std::clamp(p.opacity,0.f,255.f))));
        require(SDL_SetTextureColorMod(texture,static_cast<Uint8>(p.tint[0]*255),static_cast<Uint8>(p.tint[1]*255),static_cast<Uint8>(p.tint[2]*255)));
        require(SDL_RenderTextureRotated(r,texture,nullptr,&rect,p.angle,&center,SDL_FLIP_NONE));
        require(SDL_SetTextureAlphaMod(texture,255));require(SDL_SetTextureColorMod(texture,255,255,255));
    }
}
void drawMapVisuals(SDL_Renderer* r,const il::MapVisuals& visuals,const il::Database& db,
    const std::map<il::RecordId,TexturePtr>& animationTextures,const std::optional<il::Player>& player,il::SheetSize characterSize,
    const std::vector<il::MapEvent>& events,il::MapId mapId,const il::GameState& state,const il::NpcRoutes& routes,il::Camera camera){
    const auto position=[&](il::EventId id,bool above)->std::optional<SDL_FPoint>{
        if(!id){
            if(!player)return {};
            const float height=characterSize.height>0?characterSize.height/4.f:48.f;
            return SDL_FPoint{player->visualX()*48-camera.x+24,player->visualY()*48-camera.y-player->jumpHeight()+(above?48-height:24)};
        }
        const auto it=std::find_if(events.begin(),events.end(),[&](const auto& e){return e.id==id&&e.map==mapId&&il::eventVisible(e,state);});
        if(it==events.end())return {};
        const auto* page=il::activePage(*it,state);
        const float height=page&&!page->spritePng.empty()?il::characterSheetSize(page->spritePng).height/4.f:48.f;
        return SDL_FPoint{routes.visualX(*it)*48-camera.x+24,routes.visualY(*it)*48-camera.y-routes.jumpHeight(id)+(above?48-height:24)};
    };
    for(const auto& [id,effect]:visuals.animations()){
        const auto* a=il::findAnimation(db,static_cast<il::RecordId>(effect.id));
        const auto texture=animationTextures.find(static_cast<il::RecordId>(effect.id));
        const auto p=position(id,false);
        if(!a||texture==animationTextures.end()||!p)continue;
        const auto rect=il::animationFrame(*a,std::min(a->frames-1,effect.elapsed*a->fps/1000));
        texturePart(r,texture->second.get(),{rect.x,rect.y,rect.width,rect.height},{p->x-rect.width/2.f,p->y-rect.height/2.f,static_cast<float>(rect.width),static_cast<float>(rect.height)});
    }
    for(const auto& [id,effect]:visuals.balloons()){
        const auto p=position(id,true);if(!p)continue;
        const float y=p->y-33.f-std::sin(std::min(1.f,effect.elapsed/180.f)*3.14159f)*6.f;
        solid(r,{p->x-16,y,32,27},27,34,48,245);solid(r,{p->x-14,y+2,28,23},250,250,250);
        solid(r,{p->x-3,y+27,6,5},250,250,250);
        const char* labels[]={"!","?","~","<3","!!","'","...","Zz"};
        const auto label=labels[effect.id-1];
        require(SDL_SetRenderDrawColor(r,28,38,54,255));require(SDL_RenderDebugText(r,p->x-static_cast<float>(std::char_traits<char>::length(label))*4,y+9,label));
    }
}
void render(SDL_Renderer* r,const Textures& t,const il::MapGrid& map,const il::TileProperties& props,const std::optional<il::Player>& player,std::uint32_t tick,SDL_Texture* character,il::SheetSize characterSize,const std::vector<il::MapEvent>& events,il::MapId mapId,const il::EventSequence& sequence,const il::NpcRoutes& routes,const std::map<const il::EventPage*,TexturePtr>& npcTextures,const il::ScreenEffects& screen,const il::Pictures& pictures,const std::map<int,TexturePtr>& pictureTextures,const il::MapVisuals& visuals,const il::Database& db,const std::map<il::RecordId,TexturePtr>& mapAnimationTextures,const il::Followers& followers,const std::map<il::RecordId,TexturePtr>& actorMapTextures,const il::Vehicles& vehicles,const std::vector<il::VehicleDefinition>& vehicleDefs,const std::map<il::VehicleKind,TexturePtr>& vehicleTextures,il::DialogueWindow& dialogueWindow) {
    auto camera=player?il::followCamera(player->visualX(),player->visualY(),map.width(),map.height(),tileSize,viewW,viewH):il::Camera{0,0};
    camera=visuals.camera(camera,static_cast<float>(map.width()*tileSize-viewW),static_cast<float>(map.height()*tileSize-viewH));
    camera.x=std::floor(camera.x)-screen.shake();camera.y=std::floor(camera.y);
    require(SDL_SetRenderDrawColor(r,24,28,32,255));require(SDL_RenderClear(r));
    const int x0=std::max(0,static_cast<int>(camera.x)/48),y0=std::max(0,static_cast<int>(camera.y)/48);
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
        if(pass==0)for(const auto& e:events)if(e.map==mapId && il::eventVisible(e,sequence.state)){
            const float x=routes.visualX(e)*48-camera.x,y=routes.visualY(e)*48-camera.y-routes.jumpHeight(e.id);
            const auto dir=routes.facing(e.id);
            const auto* page=il::activePage(e,sequence.state);
            const auto texture=npcTextures.find(page);
            if(texture!=npcTextures.end()){
                const auto frame=il::characterFrame(il::characterSheetSize(page->spritePng),dir,routes.animationColumn(e.id));
                texturePart(r,texture->second.get(),{frame.x,frame.y,frame.width,frame.height},
                    {x+24-frame.width/2.0f,y+48-frame.height,static_cast<float>(frame.width),static_cast<float>(frame.height)});
            }else if(il::eventSolid(e,sequence.state)){
                solid(r,{x+12,y+16,24,28},80,145,180);solid(r,{x+15,y+3,18,18},220,184,145);
                if(dir!=il::Direction::Up)solid(r,{x+(dir==il::Direction::Left?17:dir==il::Direction::Right?28:22),y+10,3,3},40,40,40);
            }
        }
        if(pass==0){
            for(const auto& v:vehicles.state().positions){
                if(v.position.map!=mapId || vehicles.aboard()==v.kind)continue;
                const float x=v.position.cell.x*48-camera.x,y=v.position.cell.y*48-camera.y;
                const auto it=vehicleTextures.find(v.kind);
                const auto def=std::find_if(vehicleDefs.begin(),vehicleDefs.end(),[&](const auto& item){return item.kind==v.kind;});
                if(it!=vehicleTextures.end()&&def!=vehicleDefs.end()){
                    const auto frame=il::characterFrame(il::characterSheetSize(def->png),v.facing,1);
                    texturePart(r,it->second.get(),{frame.x,frame.y,frame.width,frame.height},{x+24-frame.width/2.f,y+48-frame.height,static_cast<float>(frame.width),static_cast<float>(frame.height)});
                }else{
                    solid(r,{x+3,y+25,42,17},v.kind==il::VehicleKind::Airship?157:115,76,45);
                    solid(r,{x+13,y+8,22,22},230,218,190);
                }
            }
        }
        if(pass==0 && followers.visible() && !vehicles.aboard()){
            // Draw the trailing party back-to-front; the leader is drawn afterward.
            const auto& members=followers.members();
            for(auto it=members.rbegin();it!=members.rend();++it){
                const auto& f=*it;
                if(player && f.x==player->visualX() && f.y==player->visualY())continue;
                const float x=f.x*48-camera.x,y=f.y*48-camera.y-f.jump;
                const auto texture=actorMapTextures.find(f.actor);
                const auto* actor=il::findActor(db,f.actor);
                if(texture!=actorMapTextures.end()&&actor){
                    const auto frame=il::characterFrame(il::characterSheetSize(actor->characterPng),f.facing,f.column);
                    texturePart(r,texture->second.get(),{frame.x,frame.y,frame.width,frame.height},{x+24-frame.width/2.f,y+48-frame.height,static_cast<float>(frame.width),static_cast<float>(frame.height)});
                }else{
                    const float swing=f.column==0?3.f:f.column==2?-3.f:0.f;
                    solid(r,{x+12,y+40,24,6},0,0,0,110);
                    solid(r,{x+14,y+28,8,16+swing},55,71,91);solid(r,{x+26,y+28,8,16-swing},55,71,91);
                    solid(r,{x+10,y+16,28,18},86,static_cast<Uint8>(125+f.actor%4*25),180);
                    solid(r,{x+14,y+2,20,18},237,195,155);
                }
            }
        }
        if(pass==0 && player){
            const float x=player->visualX()*48-camera.x,y=player->visualY()*48-camera.y-player->jumpHeight()-(vehicles.aboard()==il::VehicleKind::Airship?20.f:0.f);
            if(character) {
                const auto frame=il::characterFrame(characterSize,player->facing(),player->animationColumn());
                texturePart(r,character,{frame.x,frame.y,frame.width,frame.height},
                    {x+24-frame.width/2.0f,y+48-frame.height,static_cast<float>(frame.width),static_cast<float>(frame.height)});
            } else if(vehicles.aboard()){
                solid(r,{x+3,y+25,42,17},vehicles.aboard()==il::VehicleKind::Airship?157:115,76,45);
                solid(r,{x+13,y+8,22,22},230,218,190);
            } else {
            // Temporary character marker when no sheet is assigned.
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
    }
    screenColor(r,screen.tint());drawScreenWeather(r,screen);drawMapVisuals(r,visuals,db,mapAnimationTextures,player,characterSize,events,mapId,sequence.state,routes,camera);drawPictures(r,pictures,pictureTextures);
    dialogueWindow.sync(sequence,0);
    const auto portrait=pictureTextures.find(sequence.dialogue.portrait);
    dialogueWindow.draw(r,portrait==pictureTextures.end()?nullptr:portrait->second.get());
    dialogueWindow.drawInput(r);
    screenColor(r,screen.flash());screenColor(r,{0,0,0,screen.fade()});
    require(SDL_RenderPresent(r));
}
// Diagnostic battle view. Full battle UI is a later stage.
struct BattleAnimation {
    const il::AnimationRecord* definition=nullptr;
    TexturePtr texture{nullptr,SDL_DestroyTexture};
    Uint64 start=0;
    std::vector<SDL_FPoint> targets;
    bool active(Uint64 now) const {return definition && now-start<static_cast<Uint64>(il::animationDurationMs(*definition));}
    void clear(){definition=nullptr;texture.reset();targets.clear();}
    void begin(SDL_Renderer* r,const il::AnimationRecord& a,Uint64 now,std::vector<SDL_FPoint> positions){
        clear();if(positions.empty())return;
        auto* io=SDL_IOFromConstMem(a.png.data(),a.png.size());if(!io)throw std::runtime_error(SDL_GetError());
        texture.reset(IMG_LoadTexture_IO(r,io,true));if(!texture)throw std::runtime_error(SDL_GetError());
        require(SDL_SetTextureScaleMode(texture.get(),SDL_SCALEMODE_NEAREST));
        require(SDL_SetTextureBlendMode(texture.get(),SDL_BLENDMODE_BLEND));
        definition=&a;start=now;targets=std::move(positions);
    }
    void draw(SDL_Renderer* r,Uint64 now) const{
        if(!active(now))return;
        const int frame=static_cast<int>((now-start)*definition->fps/1000);
        const auto rect=il::animationFrame(*definition,std::min(frame,definition->frames-1));
        for(const auto& p:targets)texturePart(r,texture.get(),{rect.x,rect.y,rect.width,rect.height},
            {p.x-rect.width/2.f,p.y-rect.height/2.f,static_cast<float>(rect.width),static_cast<float>(rect.height)});
    }
};
struct ShopMenu {bool selling=false;std::size_t selection=0;int quantity=1;std::string notice;};
std::vector<il::ShopGood> shopEntries(const il::ShopRequest& request,const ShopMenu& menu,const il::Party& party,const il::Database& db){
    if(!menu.selling)return request.goods;
    std::vector<il::ShopGood> entries;for(const auto& [key,count]:party.inventory)if(il::maxSell(db,party,key.first,key.second)>0)entries.push_back({key.first,key.second,-1});return entries;
}
void renderShop(SDL_Renderer* r,const il::ShopRequest& request,const ShopMenu& menu,const il::Party& party,const il::Database& db){
    require(SDL_SetRenderDrawColor(r,25,34,50,255));require(SDL_RenderClear(r));
    auto line=[&](float x,float y,std::string s){if(s.size()>94)s.resize(94);require(SDL_SetRenderDrawColor(r,245,245,245,255));require(SDL_RenderDebugText(r,x,y,s.c_str()));};
    line(24,20,"Shop / "+std::string(menu.selling?"Sell":"Buy")+" | "+il::term(db,il::Term::Gold)+": "+std::to_string(party.gold));
    line(24,45,request.purchaseOnly?"Purchase only":"B: Buy | S: Sell");
    const auto entries=shopEntries(request,menu,party,db);
    const auto selected=entries.empty()?0:std::min(menu.selection,entries.size()-1);const auto first=selected>=15?selected-14:0;
    for(std::size_t i=first;i<entries.size()&&i<first+15;++i){const auto& g=entries[i];const auto price=menu.selling?il::merchandisePrice(db,g.kind,g.id).value_or(0)/2:il::purchasePrice(db,g).value_or(0);
        line(24,82+(i-first)*23,std::string(i==selected?"> ":"  ")+il::merchandiseName(db,g.kind,g.id)+" | "+std::to_string(price)+" | Owned "+std::to_string(party.count(g.kind,g.id)));}
    if(entries.empty())line(24,82,"(No merchandise)");
    if(!entries.empty()){const auto& g=entries[selected];const int maximum=menu.selling?il::maxSell(db,party,g.kind,g.id):il::maxBuy(db,party,g);
        const int price=menu.selling?il::merchandisePrice(db,g.kind,g.id).value_or(0)/2:il::purchasePrice(db,g).value_or(0);
        line(24,462,"Quantity: "+std::to_string(menu.quantity)+" / "+std::to_string(maximum)+" | Total: "+std::to_string(static_cast<long long>(menu.quantity)*price));}
    line(24,510,menu.notice);line(24,viewH-32,"Up/Down: select | Left/Right: quantity | Enter: trade | Esc: close");require(SDL_RenderPresent(r));
}
enum class Screen { Title, Continue, Options, Play, GameOver, ReturnTitle };
struct FrontMenu {
    Screen screen=Screen::Title;
    Screen optionsReturn=Screen::Title;
    int selected=0;
    bool fullscreen=false;
    std::array<int,4> audioVolumes{100,100,100,100};
    std::string notice;
    void show(Screen next){screen=next;selected=0;notice.clear();}
};
void frontLine(SDL_Renderer* r,float x,float y,const std::string& text){
    std::string ascii;for(unsigned char ch:text){if((ch&0xc0)==0x80)continue;ascii+=ch>=32 && ch<127?static_cast<char>(ch):'?';}
    if(ascii.size()>94)ascii.resize(94);
    require(SDL_SetRenderDrawColor(r,245,245,245,255));require(SDL_RenderDebugText(r,x,y,ascii.c_str()));
}
void renderFront(SDL_Renderer* r,const FrontMenu& menu,const il::ProjectDocument& doc,const std::array<bool,3>& available){
    require(SDL_SetRenderDrawColor(r,22,32,48,255));require(SDL_RenderClear(r));
    solid(r,{0,0,viewW,194},32,48,70);
    solid(r,{0,194,viewW,3},96,120,150);
    const auto title=menu.screen==Screen::GameOver?std::string("GAME OVER"):doc.project.title;
    const auto titleWidth=std::min<std::size_t>(title.size(),90)*8.0f;
    frontLine(r,(viewW-titleWidth)/2,94,title);
    std::vector<std::string> labels;
    switch(menu.screen){
        case Screen::Title:labels={"New Game","Continue","Options","Quit"};break;
        case Screen::Continue:
            for(std::size_t i=0;i<available.size();++i)labels.push_back("Slot "+std::to_string(i+1)+(available[i]?" - Saved game":" - Empty"));
            labels.push_back("Back");break;
        case Screen::Options:labels={std::string("Fullscreen: ")+(menu.fullscreen?"ON":"OFF"),
            std::string("Enemy HP bars: ")+(doc.database.system.showEnemyHP?"ON":"OFF")};
            for(int i=0;i<4;++i)labels.push_back(std::string(std::array<const char*,4>{"BGM","BGS","ME","SE"}[i])+" Volume: "+std::to_string(menu.audioVolumes[i])+"%");
            labels.push_back("Back");break;
        case Screen::GameOver:labels={"Return to Title","Quit"};break;
        case Screen::ReturnTitle:labels={"Cancel","Return to Title (unsaved progress will be lost)"};break;
        default:break;
    }
    const float width=480,x=(viewW-width)/2.f;
    for(std::size_t i=0;i<labels.size();++i){
        const float y=234+i*50.f;
        const bool active=static_cast<int>(i)==menu.selected;
        solid(r,{x,y,width,42},active?66:35,active?89:47,active?117:65);
        frontLine(r,x+18,y+17,(active?"> ":"  ")+labels[i]);
    }
    frontLine(r,24,viewH-64,menu.notice);
    frontLine(r,24,viewH-30,"Up / Down: Select   Enter: Confirm   Esc: Back");
    require(SDL_RenderPresent(r));
}
enum class FieldMode { Status, Item, Skill, Equip, Formation, Save, Load };
struct FieldMenu {
    bool open=false;
    FieldMode mode=FieldMode::Status;
    std::size_t actor=0,selection=0;
    int slot=0;
    std::string notice;
    bool confirm=false;
};
struct FieldEntry {il::RecordId id;std::string name;};
std::vector<FieldEntry> fieldOptions(const FieldMenu& menu,const il::Party& party,const il::Database& db){
    std::vector<FieldEntry> list;
    if(menu.mode==FieldMode::Item){
        for(const auto& item:db.items)if(party.count(il::DropKind::Item,item.id)>0)
            list.push_back({item.id,item.name+" x"+std::to_string(party.count(il::DropKind::Item,item.id))});
    }else if(menu.mode==FieldMode::Skill && menu.actor<party.actors.size()){
        const auto& a=party.actors[menu.actor];
        for(auto id:il::learnedSkills(db,a.battler.id,a.level))if(const auto* s=il::findSkill(db,id);
            s && (s->effect==il::SkillEffect::RecoverHP || s->effect==il::SkillEffect::RecoverMP) &&
            s->scope!=il::SkillScope::OneEnemy && s->scope!=il::SkillScope::AllEnemies)
            list.push_back({id,s->name+" "+il::term(db,il::Term::MP)+" "+std::to_string(s->mpCost)});
    }else if(menu.mode==FieldMode::Equip && menu.actor<party.actors.size()){
        list.push_back({0,"(Unequip)"});
        if(menu.slot==0){for(const auto& w:db.weapons)if(party.count(il::DropKind::Weapon,w.id)>0)list.push_back({w.id,w.name});}
        else for(const auto& a:db.armors)if(static_cast<int>(a.slot)==menu.slot-1 && party.count(il::DropKind::Armor,a.id)>0)list.push_back({a.id,a.name});
    }
    return list;
}
void renderField(SDL_Renderer* r,const FieldMenu& menu,const il::Party& party,const il::Database& db){
    require(SDL_SetRenderDrawColor(r,25,34,50,255));require(SDL_RenderClear(r));
    auto line=[&](float x,float y,const std::string& s){
        std::string ascii;for(unsigned char ch:s){if((ch&0xc0)==0x80)continue;ascii+=ch>=32 && ch<127?static_cast<char>(ch):'?';}
        if(ascii.size()>94)ascii.resize(94);
        require(SDL_SetRenderDrawColor(r,245,245,245,255));require(SDL_RenderDebugText(r,x,y,ascii.c_str()));
    };
    const char* names[]={"Status","Items","Skills","Equipment","Formation","Save","Load"};
    line(24,20,std::string("Party / ")+names[static_cast<int>(menu.mode)]+" | "+il::term(db,il::Term::Gold)+": "+std::to_string(party.gold));
    line(24,42,"F1 Status | F2 Items | F3 Skills | F4 Equip | F5 Formation | F6 Save | F7 Load");
    solid(r,{12,68,viewW-24,115},15,22,34);
    for(std::size_t i=0;i<party.actors.size();++i){
        const auto& a=party.actors[i];const auto& b=a.battler;
        line(24,82+i*22,std::string(i==menu.actor?"> ":"  ")+std::to_string(i+1)+". "+b.name+" Lv"+std::to_string(a.level)+
            " HP "+std::to_string(b.hp)+"/"+std::to_string(b.parameters[0])+" MP "+std::to_string(b.mp)+"/"+std::to_string(b.parameters[1])+" EXP "+std::to_string(a.exp));
    }
    if(menu.mode==FieldMode::Save || menu.mode==FieldMode::Load){
        for(int i=0;i<3;++i)line(24,210+i*28,std::string(menu.selection==static_cast<std::size_t>(i)?"> ":"  ")+"Slot "+std::to_string(i+1));
        line(24,318,"Up/Down: select slot | Enter: confirm");
    }else if(menu.actor<party.actors.size()){
        const auto& a=party.actors[menu.actor];
        if(menu.mode==FieldMode::Status){
            const auto p=il::effectiveParameters(db,a.battler);
            const char* labels[]={"Max HP","Max MP","Attack","Defense","M.Attack","M.Defense","Agility","Luck"};
            for(int i=0;i<8;++i)line(24,206+i*22,std::string(labels[i])+": "+std::to_string(p[i]));
            line(24,406,"Active states:");
            std::size_t row=0;for(const auto& state:a.battler.states){if(row>=6)break;if(const auto* s=il::findState(db,state.first))line(32,426+row++*18,s->name+" ("+std::to_string(state.second)+")");}
        }else if(menu.mode==FieldMode::Formation)line(24,210,"Select actor with 1-4; Left/Right moves that actor.");
        else{
            float start=208;
            if(menu.mode==FieldMode::Equip){
                const char* slots[]={"Weapon","Shield","Head","Body","Accessory"};
                for(int i=0;i<5;++i){
                    std::string label="(None)";
                    if(i==0){if(const auto* w=il::findWeapon(db,a.weaponId))label=w->name;}
                    else if(const auto* armor=il::findArmor(db,a.armorIds[i-1]))label=armor->name;
                    line(24,200+i*18,std::string(i==menu.slot?"> ":"  ")+slots[i]+": "+label);
                }
                start=306;
                line(24,294,"Left/Right: slot | Enter: equip / remove");
            }else line(24,200,menu.mode==FieldMode::Item?"Enter: use on selected actor":"Enter: use skill on selected caster");
            const auto entries=fieldOptions(menu,party,db);
            const auto selected=entries.empty()?0:std::min(menu.selection,entries.size()-1);
            const std::size_t first=selected>=9?selected-8:0;
            for(std::size_t i=first;i<entries.size() && i<first+9;++i)
                line(32,start+(i-first)*20,std::string(i==selected?"> ":"  ")+entries[i].name);
            if(entries.empty())line(32,start,"(None)");
        }
    }else line(24,208,"No party members.");
    line(24,viewH-64,menu.notice);
    line(24,viewH-32,"1-4: actor | Up/Down: list | F9: Title | F10: Options | Tab/Esc: close");
    require(SDL_RenderPresent(r));
}
struct BattleGraphics {
    TexturePtr background{nullptr,SDL_DestroyTexture};
    std::map<il::RecordId,TexturePtr> actors,enemies;
    struct Motion {int kind;Uint64 start;};
    std::map<il::RecordId,Motion> motions;
    static constexpr Uint64 motionDuration=360;
    void play(il::RecordId id,int kind,Uint64 now){if(actors.count(id))motions[id]={kind,now};}
    bool active(Uint64 now)const{
        return std::any_of(motions.begin(),motions.end(),[&](const auto& entry){return now-entry.second.start<motionDuration;});
    }
    void clearMotions(){motions.clear();}
    static TexturePtr load(SDL_Renderer* r,const std::string& png){
        TexturePtr texture(nullptr,SDL_DestroyTexture);if(png.empty())return texture;
        const auto expected=il::pngImageSize(png);
        auto* io=SDL_IOFromConstMem(png.data(),png.size());if(!io)throw std::runtime_error(SDL_GetError());
        texture.reset(IMG_LoadTexture_IO(r,io,true));if(!texture)throw std::runtime_error(SDL_GetError());
        float w=0,h=0;require(SDL_GetTextureSize(texture.get(),&w,&h));
        if(w!=expected.width||h!=expected.height)throw std::runtime_error("Battle PNG size mismatch");
        require(SDL_SetTextureScaleMode(texture.get(),SDL_SCALEMODE_NEAREST));require(SDL_SetTextureBlendMode(texture.get(),SDL_BLENDMODE_BLEND));return texture;
    }
    void init(SDL_Renderer* r,const il::Database& db){
        background=load(r,db.system.battlebackPng);
        for(const auto& a:db.actors)if(!a.battleSpritePng.empty())actors.emplace(a.id,load(r,a.battleSpritePng));
        for(const auto& e:db.enemies)if(!e.battleSpritePng.empty())enemies.emplace(e.id,load(r,e.battleSpritePng));
    }
};
SDL_FPoint enemyBattlePosition(const il::Database& db,const il::TroopMember& m){
    const float x=static_cast<float>(std::clamp(m.x,48,viewW-120));
    return {db.system.sideView?48.f+(x-48.f)*0.63f:x,static_cast<float>(std::clamp(m.y,72,viewH-220))};
}
SDL_FPoint actorBattlePosition(const il::Database& db,std::size_t i){
    return db.system.sideView?SDL_FPoint{630.f+static_cast<float>(i%2)*64.f,245.f+static_cast<float>(i)*48.f}:SDL_FPoint{160.f+static_cast<float>(i)*160.f,viewH-205.f};
}
struct BattlePopups {
    struct Entry {SDL_FPoint position;int amount;Uint64 start;};
    const il::Battle* battle=nullptr;
    std::vector<int> previousEnemy,previousActor;
    std::vector<Entry> entries;
    void clear(){battle=nullptr;previousEnemy.clear();previousActor.clear();entries.clear();}
    void update(const il::Battle& current,const il::Party& party,const il::Database& db,Uint64 now){
        if(battle!=&current){clear();battle=&current;}
        auto sample=[&](std::vector<int>& previous,std::size_t size,auto hp,auto position){
            if(previous.size()!=size){previous.resize(size);for(std::size_t i=0;i<size;++i)previous[i]=hp(i);return;}
            for(std::size_t i=0;i<size;++i){const int delta=hp(i)-previous[i];if(delta)entries.push_back({position(i),delta,now});previous[i]=hp(i);}
        };
        sample(previousEnemy,current.enemies().size(),[&](std::size_t i){return current.enemies()[i].hp;},[&](std::size_t i){return enemyBattlePosition(db,current.members()[i]);});
        sample(previousActor,party.actors.size(),[&](std::size_t i){return party.actors[i].battler.hp;},[&](std::size_t i){return actorBattlePosition(db,i);});
        entries.erase(std::remove_if(entries.begin(),entries.end(),[&](const Entry& e){return now-e.start>=850;}),entries.end());
        if(entries.size()>64)entries.erase(entries.begin(),entries.end()-64);
    }
    void draw(SDL_Renderer* r,Uint64 now)const{
        for(const auto& e:entries){
            const float y=e.position.y-58.f-static_cast<float>(now-e.start)*0.045f;
            const std::string text=(e.amount>0?"+":"")+std::to_string(e.amount);
            require(SDL_SetRenderDrawColor(r,e.amount>0?105:255,e.amount>0?240:110,100,255));
            require(SDL_RenderDebugText(r,e.position.x-text.size()*4.f,y,text.c_str()));
        }
    }
};
enum class BattleMenu { Attack, Skill, Item };
std::vector<il::RecordId> battleOptions(BattleMenu menu,const il::Database& db,const il::Party& party,std::size_t actor){
    std::vector<il::RecordId> ids;
    if(menu==BattleMenu::Skill && actor<party.actors.size())ids=il::learnedSkills(db,party.actors[actor].battler.id,party.actors[actor].level);
    if(menu==BattleMenu::Item)for(const auto& item:db.items)if(party.count(il::DropKind::Item,item.id)>0)ids.push_back(item.id);
    return ids;
}
void renderBattle(SDL_Renderer* r,const il::Battle& battle,const il::Party& party,const il::Database& db,BattleMenu menu=BattleMenu::Attack,std::size_t selected=0,const BattleAnimation* animation=nullptr,Uint64 now=0,const BattleGraphics* graphics=nullptr,BattlePopups* popups=nullptr){
    require(SDL_SetRenderDrawColor(r,29,36,52,255));require(SDL_RenderClear(r));
    if(graphics && graphics->background){SDL_FRect dst{0,0,viewW,viewH-150};require(SDL_RenderTexture(r,graphics->background.get(),nullptr,&dst));}
    if(popups)popups->update(battle,party,db,now);
    require(SDL_SetRenderDrawColor(r,245,245,245,255));
    require(SDL_RenderDebugText(r,24,18,("Battle / "+il::term(db,il::Term::Round)+" "+std::to_string(battle.round())+" | "+il::term(db,il::Term::Gold)+": "+std::to_string(party.gold)).c_str()));
    for(std::size_t i=0;i<battle.enemies().size();++i){
        const auto& e=battle.enemies()[i];const auto& m=battle.members()[i];
        if(!e.alive())continue;
        const auto position=enemyBattlePosition(db,m);const float x=position.x,y=position.y;
        SDL_Texture* sprite=nullptr;if(graphics){auto it=graphics->enemies.find(e.id);if(it!=graphics->enemies.end())sprite=it->second.get();}
        if(sprite){float w=0,h=0;require(SDL_GetTextureSize(sprite,&w,&h));const float scale=std::min({1.f,220.f/w,230.f/h});w*=scale;h*=scale;
            SDL_FRect dst{x-w/2,y-h,w,h};require(SDL_RenderTexture(r,sprite,nullptr,&dst));}
        else solid(r,{x-24,y-50,48,42},105,155,110);
        if(db.system.showEnemyHP){solid(r,{x-30,y,60,5},70,70,70);
            solid(r,{x-30,y,60.0f*e.hp/e.parameters[0],5},90,200,100); }
        require(SDL_SetRenderDrawColor(r,245,245,245,255));
        require(SDL_RenderDebugText(r,x-30,y+8,("["+std::to_string(i+1)+"] "+e.name.substr(0,18)).c_str()));
    }
    if(db.system.sideView)for(std::size_t i=0;i<party.actors.size();++i){
        const auto& actor=party.actors[i].battler;const auto pos=actorBattlePosition(db,i);
        const auto* def=il::findActor(db,actor.id);
        SDL_Texture* texture=nullptr;if(graphics){auto it=graphics->actors.find(actor.id);if(it!=graphics->actors.end())texture=it->second.get();}
        if(texture && def){
            int motion=!actor.alive()?17:battle.result()==il::BattleResult::Victory?13:actor.guarding?3:actor.hp*4<actor.parameters[0]?14:1;
            const int tick=static_cast<int>((now/150)%4);int frame=tick==3?1:tick;
            if(actor.alive()&&graphics){
                const auto it=graphics->motions.find(actor.id);
                if(it!=graphics->motions.end()&&now-it->second.start<BattleGraphics::motionDuration){
                    motion=it->second.kind;frame=std::min(2,static_cast<int>((now-it->second.start)/120));
                }
            }
            const auto src=il::sideViewFrame(def->battleSpritePng,motion,actor.alive()?frame:1);
            const float scale=std::min(2.f,108.f/std::max(src.width,src.height));const float w=src.width*scale,h=src.height*scale;
            texturePart(r,texture,{src.x,src.y,src.width,src.height},{pos.x-w/2,pos.y-h,w,h});
        }else solid(r,{pos.x-15,pos.y-42,30,42},actor.alive()?85:80,actor.alive()?130:80,actor.alive()?220:80);
        if(i==battle.actorTurn())solid(r,{pos.x-22,pos.y+2,44,3},240,210,90);
    }
    solid(r,{12,viewH-160,viewW-24,148},15,22,34);
    require(SDL_SetRenderDrawColor(r,245,245,245,255));
    for(std::size_t i=0;i<party.actors.size();++i){
        const auto& a=party.actors[i];
        std::string line=(i==battle.actorTurn()?"> ":"  ")+a.battler.name.substr(0,18)+" "+il::term(db,il::Term::Level)+std::to_string(a.level)+" "+il::term(db,il::Term::HP)+" "+std::to_string(a.battler.hp)+"/"+std::to_string(a.battler.parameters[0])+" "+il::term(db,il::Term::MP)+" "+std::to_string(a.battler.mp);
        require(SDL_RenderDebugText(r,24,viewH-148+static_cast<float>(i)*18,line.c_str()));
    }
    require(SDL_RenderDebugText(r,24,viewH-60,battle.log().substr(0,94).c_str()));
    if(battle.result()==il::BattleResult::Ongoing){
        const auto ids=battleOptions(menu,db,party,battle.actorTurn());
        std::string mode=il::term(db,il::Term::Attack);
        if(menu==BattleMenu::Skill || menu==BattleMenu::Item){
            mode=il::term(db,menu==BattleMenu::Skill?il::Term::Skill:il::Term::Item)+": ";
            if(ids.empty())mode+=il::term(db,il::Term::None);
            else{
                const auto id=ids[std::min(selected,ids.size()-1)];
                if(menu==BattleMenu::Skill){
                    const auto* skill=il::findSkill(db,id);
                    mode+=skill->name.substr(0,30)+" "+il::term(db,il::Term::MP)+" "+std::to_string(skill->mpCost);
                }else{
                    mode+=il::findItem(db,id)->name.substr(0,30)+" x"+std::to_string(party.count(il::DropKind::Item,id));
                }
            }
        }
        require(SDL_RenderDebugText(r,24,viewH-45,mode.c_str()));
        require(SDL_RenderDebugText(r,24,viewH-27,("A/S/I: "+il::term(db,il::Term::Attack)+"/"+il::term(db,il::Term::Skill)+"/"+il::term(db,il::Term::Item)+" | Up/Down: Select | 1-8: Target | G: "+il::term(db,il::Term::Guard)+(battle.canEscape()?" | F: Escape":"")).c_str()));
    }else require(SDL_RenderDebugText(r,24,viewH-30,"Enter: Return to map"));
    if(animation)animation->draw(r,now);
    if(popups)popups->draw(r,now);
    require(SDL_RenderPresent(r));
}
il::ProjectDocument sampleProject(){
    il::ProjectDocument d{il::Project{"Runtime test",24,18},il::MapGrid(24,18)};
    for(int y=0;y<18;++y)for(int x=0;x<24;++x)d.map.setTile(x,y,0,1);
    for(int y=3;y<12;++y)d.map.setTile(7,y,2,1025);
    d.properties.set(1025,il::blockAll);
    constexpr unsigned char png[]={137,80,78,71,13,10,26,10,0,0,0,13,73,72,68,82,0,0,0,48,0,0,0,48,1,0,0,0,0,127,121,196,42,0,0,1,91,73,68,65,84,120,1,1,80,1,175,254,0,170,170,170,170,170,170,0,170,170,170,170,170,170,0,170,170,170,170,170,170,0,170,170,170,170,170,170,0,85,85,85,85,85,85,0,85,85,85,85,85,85,0,85,85,85,85,85,85,0,85,85,85,85,85,85,0,170,170,170,170,170,170,0,170,170,170,170,170,170,0,170,170,170,170,170,170,0,170,170,170,170,170,170,0,85,85,85,85,85,85,0,85,85,85,85,85,85,0,85,85,85,85,85,85,0,85,85,85,85,85,85,0,170,170,170,170,170,170,0,170,170,170,170,170,170,0,170,170,170,170,170,170,0,170,170,170,170,170,170,0,85,85,85,85,85,85,0,85,85,85,85,85,85,0,85,85,85,85,85,85,0,85,85,85,85,85,85,0,170,170,170,170,170,170,0,170,170,170,170,170,170,0,170,170,170,170,170,170,0,170,170,170,170,170,170,0,85,85,85,85,85,85,0,85,85,85,85,85,85,0,85,85,85,85,85,85,0,85,85,85,85,85,85,0,170,170,170,170,170,170,0,170,170,170,170,170,170,0,170,170,170,170,170,170,0,170,170,170,170,170,170,0,85,85,85,85,85,85,0,85,85,85,85,85,85,0,85,85,85,85,85,85,0,85,85,85,85,85,85,0,170,170,170,170,170,170,0,170,170,170,170,170,170,0,170,170,170,170,170,170,0,170,170,170,170,170,170,0,85,85,85,85,85,85,0,85,85,85,85,85,85,0,85,85,85,85,85,85,0,85,85,85,85,85,85,197,208,143,113,178,136,47,60,0,0,0,0,73,69,78,68,174,66,96,130};
    d.sheets[0]=std::string(reinterpret_cast<const char*>(png),sizeof(png));
    d.map.setTile(1,0,2,il::importedTileBase);
    constexpr unsigned char character[]={137,80,78,71,13,10,26,10,0,0,0,13,73,72,68,82,0,0,0,24,0,0,0,32,1,0,0,0,0,32,37,133,149,0,0,0,139,73,68,65,84,120,1,1,128,0,127,255,0,170,170,170,0,170,170,170,0,170,170,170,0,170,170,170,0,85,85,85,0,85,85,85,0,85,85,85,0,85,85,85,0,170,170,170,0,170,170,170,0,170,170,170,0,170,170,170,0,85,85,85,0,85,85,85,0,85,85,85,0,85,85,85,0,170,170,170,0,170,170,170,0,170,170,170,0,170,170,170,0,85,85,85,0,85,85,85,0,85,85,85,0,85,85,85,0,170,170,170,0,170,170,170,0,170,170,170,0,170,170,170,0,85,85,85,0,85,85,85,0,85,85,85,0,85,85,85,116,180,47,209,171,101,191,235,0,0,0,0,73,69,78,68,174,66,96,130};
    d.characterPng=std::string(reinterpret_cast<const char*>(character),sizeof(character));
    d.playerStart=il::PlayerStart{il::initialMapId,{0,0}};
    d.events.push_back({1,1,{2,0},"Guide",il::EventTrigger::Action,true,"Welcome!",{}});
    d.maps.push_back({2,1,"Interior",il::MapGrid(5,5)});
    for(int y=0;y<5;++y)for(int x=0;x<5;++x)d.maps.back().grid.setTile(x,y,0,1);
    d.nextMapId=3;
    const auto interior=il::createTilesetProfile(d,"Interior");
    il::tilesetSheets(d,interior)[1]=d.sheets[0];
    d.maps.back().grid.setTile(0,0,2,1025);
    il::assignMapTileset(d,2,interior);
    d.events.push_back({2,1,{1,1},"Door",il::EventTrigger::Touch,false,"",il::PlayerStart{2,{0,0}}});
    il::EventPage guide=il::legacyPage(d.events[0]);
    guide.commands.push_back({il::CommandKind::Switch,"",{},1,1});
    il::EventPage second;second.switchId=1;second.commands.push_back({il::CommandKind::Text,"Welcome again!"});
    guide.spritePng=d.characterPng;second.spritePng=d.characterPng;
    d.events[0].pages={guide,second};
    d.events[0].message.clear();
    d.database.classes.push_back({1,"Warrior"});
    d.database.actors.push_back({1,"Hero","","",1,1,99});
    il::EnemyRecord slime;slime.id=1;slime.name="Slime";slime.parameters[0]=10;slime.gold=5;slime.exp=10;
    d.database.enemies.push_back(slime);d.database.troops.push_back({1,"Slime",{{1,408,250,false}}});
    return d;
}
}
int main(int argc,char** argv){
    try{
        if(!testLua())return 1;
        if(argc>1 && (std::string_view(argv[1])=="--self-test" || std::string_view(argv[1])=="--smoke-test") && !il::testLuaScripts())return 1;
        if(argc>1 && std::string_view(argv[1])=="--self-test") return 0;
        const bool sampleSmoke=argc>1 && std::string_view(argv[1])=="--smoke-test";
        const bool projectSmoke=argc>1 && std::string_view(argv[1])=="--smoke-project";
        const bool exportSmoke=argc>1 && std::string_view(argv[1])=="--smoke-export";
        if(projectSmoke && argc!=3)throw std::invalid_argument("--smoke-project requires a project path");
        if(exportSmoke && argc!=2)throw std::invalid_argument("--smoke-export accepts no project path");
        const bool smoke=sampleSmoke||projectSmoke||exportSmoke;
        std::filesystem::path projectPath;
        bool bundled=false;
        if(argc==1 || exportSmoke){
            const char* base=SDL_GetBasePath();
            if(!base)throw std::runtime_error("Cannot locate the game executable directory");
            const auto folder=std::filesystem::u8path(base);
            const auto candidate=folder/il::exportedProject;
            // The marker prevents damaged exported games from silently
            // falling back to the built-in diagnostic map.
            auto executable=std::filesystem::u8path(argv[0]).filename().u8string();
            std::transform(executable.begin(),executable.end(),executable.begin(),[](unsigned char c){return static_cast<char>(std::tolower(c));});
            bundled=exportSmoke||executable=="game.exe"||std::filesystem::exists(candidate)||
                    std::filesystem::exists(folder/il::exportedTemplateMarker);
            if(bundled)projectPath=candidate;
        }else if(!sampleSmoke){
            projectPath=std::filesystem::absolute(std::filesystem::u8path(argv[projectSmoke?2:1]));
        }
        const bool hasProject=!projectPath.empty();
        auto document=hasProject?il::loadProject(projectPath):sampleProject();
        il::MapId mapId=document.playerStart?document.playerStart->map:il::initialMapId;
        if(!smoke && argc>2){
            std::size_t consumed=0;
            const auto raw=std::stoul(argv[2],&consumed);
            if(consumed!=std::string_view(argv[2]).size() || raw>il::maxMapId || !raw)throw std::invalid_argument("Invalid map ID");
            mapId=static_cast<il::MapId>(raw);
        }
        const auto findMap=[&](il::MapId id)->const il::MapGrid*{
        if(id==il::initialMapId)return &document.map;
        {
            const auto it=std::find_if(document.maps.begin(),document.maps.end(),[&](const auto& m){return m.id==id;});
            if(it==document.maps.end())throw std::invalid_argument("Unknown map ID");
            return &it->grid;
        }};
        const il::MapGrid* map=findMap(mapId);
        if(smoke){SDL_SetHint(SDL_HINT_VIDEO_DRIVER,"dummy");SDL_SetHint(SDL_HINT_RENDER_DRIVER,"software");}
        require(SDL_Init(SDL_INIT_VIDEO));SDLSession session;
        il::AudioMixer audio(document.audio,!smoke);
        SDL_Window* rawWindow=nullptr;SDL_Renderer* rawRenderer=nullptr;
        const bool created=SDL_CreateWindowAndRenderer(document.project.title.c_str(),viewW,viewH,smoke?SDL_WINDOW_HIDDEN:0,&rawWindow,&rawRenderer);
        std::unique_ptr<SDL_Window,decltype(&SDL_DestroyWindow)> window(rawWindow,SDL_DestroyWindow);
        std::unique_ptr<SDL_Renderer,decltype(&SDL_DestroyRenderer)> renderer(rawRenderer,SDL_DestroyRenderer);
        require(created);
        require(SDL_SetRenderDrawBlendMode(renderer.get(),SDL_BLENDMODE_BLEND));
        require(SDL_SetRenderLogicalPresentation(renderer.get(),viewW,viewH,SDL_LOGICAL_PRESENTATION_LETTERBOX));
        Textures textures;
        auto activeTileset=il::mapTilesetId(document,mapId);
        textures.load(renderer.get(),il::tilesetSheets(document,activeTileset));
        const auto loadMapTextures=[&](il::MapId id){
            const auto next=il::mapTilesetId(document,id);
            if(next!=activeTileset){textures.load(renderer.get(),il::tilesetSheets(document,next));activeTileset=next;}
        };
        auto character=loadCharacter(renderer.get(),document.characterPng);
        const auto characterSize=document.characterPng.empty()?il::SheetSize{}:il::characterSheetSize(document.characterPng);
        std::map<const il::EventPage*,TexturePtr> npcTextures;
        for(const auto& event:document.events)for(const auto& page:event.pages)
            if(!page.spritePng.empty())npcTextures.emplace(&page,loadCharacter(renderer.get(),page.spritePng));
        std::optional<il::Player> player;
        if(document.playerStart && document.playerStart->map==mapId) {
            const auto cell=document.playerStart->cell;
            bool passable=false;
            for(auto dir:{il::Direction::Down,il::Direction::Left,il::Direction::Right,il::Direction::Up})
                if(il::tilePassable(*map,il::mapProperties(document,mapId),cell.x,cell.y,dir))passable=true;
            if(!passable)throw std::runtime_error("Configured player start is blocked");
            player.emplace(cell);
        } else if(auto spawn=il::findSpawn(*map,il::mapProperties(document,mapId)))player.emplace(*spawn);
        const auto originalMap=mapId;
        const auto originalPlayer=player;
        std::map<il::EventId,il::Cell> originalEventPositions;
        for(const auto& e:document.events)originalEventPositions.emplace(e.id,e.cell);
        il::EventSequence sequence(nullptr,&document.commonEvents,il::runLuaScript);
        il::ParallelEvents parallel(sequence.state,&document.commonEvents);
        il::NpcRoutes routes;
        if(sampleSmoke){
            if(!player || !player->step(*map,il::mapProperties(document,mapId),il::Direction::Right))return 5;
            player->update(1.0f);
            if(player->cell().x!=1 || player->moving())return 6;
            const auto* guide=il::actionEvent(document.events,mapId,player->cell(),player->facing(),sequence.state);
            if(!guide || !il::eventBlocks(document.events,mapId,{2,0},sequence.state))return 7;
            sequence.begin(*guide);
            if(sequence.message!="Welcome!")return 8;
        }
        il::Vehicles vehicles(document.vehicles);
        const auto transfer=[&](il::PlayerStart target){
            // Do not detach the player from a mounted vessel or corrupt saves.
            if(vehicles.aboard()){sequence.message="Disembark before changing maps.";return;}
            const auto* destination=findMap(target.map);
            bool passable=false;
            for(auto dir:{il::Direction::Down,il::Direction::Left,il::Direction::Right,il::Direction::Up})
                if(il::tilePassable(*destination,il::mapProperties(document,target.map),target.cell.x,target.cell.y,dir))passable=true;
            if(!passable || il::eventBlocks(document.events,target.map,target.cell,sequence.state)||vehicles.occupied(target.map,target.cell,false)){
                sequence.message="Transfer destination is blocked.";return;
            }
            loadMapTextures(target.map);
            mapId=target.map;map=destination;player.emplace(target.cell);
        };
        if(sampleSmoke){
            sequence.dismissMessage();
            if(!sequence.state.switches[1])return 11;
            const auto* door=il::eventAt(document.events,mapId,{1,1});
            if(!door)return 9;
            sequence.begin(*door);
            if(auto target=sequence.takeTransfer())transfer(*target);
            if(mapId!=2 || !player || player->cell().x!=0)return 10;
            if(activeTileset!=il::mapTilesetId(document,2)||textures.values[0]!=nullptr||!textures.values[1])return 14;
            sequence.message="Welcome!";
        }
        const auto startingActors=il::initialParty(document);
        auto party=il::createParty(document.database,startingActors);
        party.changeGold(document.database.system.startingGold);
        sequence.dataReader=[&](const il::GameDataQuery& query){return il::readPartyData(document.database,party,query);};
        parallel.dataReader=sequence.dataReader;
        sequence.rewardHandler=[&](const il::EventCommand& command){
            switch(command.kind){
                case il::CommandKind::ChangePartyMember:return party.changeMember(document.database,static_cast<il::RecordId>(command.index),command.value!=0);
                case il::CommandKind::ChangeHP:return party.changeHp(static_cast<il::RecordId>(command.index),command.value,command.extra!=0);
                case il::CommandKind::ChangeMP:return party.changeMp(static_cast<il::RecordId>(command.index),command.value);
                case il::CommandKind::RecoverAll:return party.recoverAll(static_cast<il::RecordId>(command.index));
                case il::CommandKind::ChangeState:return party.changeState(document.database,static_cast<il::RecordId>(command.index),command.value);
                case il::CommandKind::ChangeEquipment:return party.changeEquipment(document.database,static_cast<il::RecordId>(command.index),command.extra,static_cast<il::RecordId>(command.value));
                case il::CommandKind::ChangeGold:party.changeGold(command.value);return true;
                case il::CommandKind::ChangeExp:party.gainExperience(document.database,command.value);return true;
                case il::CommandKind::ChangeItem:case il::CommandKind::ChangeWeapon:case il::CommandKind::ChangeArmor:{
                    const auto id=static_cast<il::RecordId>(command.index);
                    const auto kind=command.kind==il::CommandKind::ChangeItem?il::DropKind::Item:command.kind==il::CommandKind::ChangeWeapon?il::DropKind::Weapon:il::DropKind::Armor;
                    if(!il::merchandisePrice(document.database,kind,id))return false;
                    const int old=party.count(kind,id);
                    return party.changeItem(kind,id,std::clamp(old+command.value,0,il::maxInventoryCount)-old);
                }
                default:return false;
            }
        };
        il::Encounters encounterClock(smoke?1u:std::random_device{}());
        std::optional<il::RecordId> pendingEncounter;
        std::optional<il::Battle> battle;
        bool eventBattle=false,randomBattle=false;
        BattleAnimation battleAnimation;
        BattleGraphics battleGraphics;battleGraphics.init(renderer.get(),document.database);BattlePopups battlePopups;
        BattleMenu battleMenu=BattleMenu::Attack;std::size_t selection=0;
        std::uint32_t battleSeed=1;
        if(sampleSmoke){
            battle.emplace(document.database,party,1);
            renderBattle(renderer.get(),*battle,party,document.database,BattleMenu::Attack,0,nullptr,SDL_GetTicks(),&battleGraphics,&battlePopups);
            if(!battle->act(il::BattleAction::Attack,0) || battle->result()!=il::BattleResult::Victory || party.gold!=5)return 12;
            battle.reset();battlePopups.clear();battleGraphics.clearMotions();
        }
        FieldMenu field;ShopMenu shop;bool shopOpen=false;
        const auto savePath=[&](std::size_t slot){
            if(!hasProject)throw std::logic_error("No project file for save slots");
            if(bundled)return il::exportedSavePath(projectPath.parent_path(),slot);
            auto path=projectPath;path+=std::filesystem::path(".save"+std::to_string(slot+1)+".json");return path;
        };
        std::map<il::VehicleKind,TexturePtr> vehicleTextures;
        for(const auto& v:document.vehicles)if(!v.png.empty())vehicleTextures.emplace(v.kind,loadCharacter(renderer.get(),v.png));
        il::Followers followers;followers.setVisible(document.database.system.showFollowers);
        std::map<il::RecordId,TexturePtr> actorMapTextures;
        for(const auto& a:document.database.actors)if(!a.characterPng.empty())actorMapTextures.emplace(a.id,loadCharacter(renderer.get(),a.characterPng));
        const auto partyOrder=[&]{
            std::vector<il::RecordId> ids;for(const auto& actor:party.actors)ids.push_back(actor.battler.id);return ids;
        };
        sequence.followerHandler=[&](const il::EventCommand& c){
            if(c.kind==il::CommandKind::ChangeFollowers)followers.setVisible(c.value!=0);
            else if(player)followers.gather(*player,partyOrder());
        };
        il::DialogueWindow dialogueWindow(document.database.system,document.pictures);
        sequence.nameHandler=[&](int id,const std::string& name){
            auto* actor=party.findMember(static_cast<il::RecordId>(id));if(!actor)return false;actor->battler.name=name;return true;
        };
        sequence.itemSelectionHandler=[&](int id){return il::findItem(document.database,static_cast<il::RecordId>(id))&&party.count(il::DropKind::Item,static_cast<il::RecordId>(id))>0;};
        il::ScreenEffects screenEffects;
        il::MapVisuals mapVisuals;std::map<il::RecordId,TexturePtr> mapAnimationTextures;
        il::Pictures pictures;std::map<int,TexturePtr> pictureTextures;
        for(const auto& p:document.pictures)pictureTextures.emplace(p.id,BattleGraphics::load(renderer.get(),p.png));
        sequence.pictureHandler=[&](const il::EventCommand& c){pictures.apply(static_cast<il::PictureOp>(static_cast<int>(c.kind)-static_cast<int>(il::CommandKind::ShowPicture)),c.index,c.picture);};
        sequence.screenHandler=[&](const il::EventCommand& c){screenEffects.start(static_cast<il::ScreenEffect>(static_cast<int>(c.kind)-static_cast<int>(il::CommandKind::FadeOut)),c.index,c.value);};
        sequence.mapVisualHandler=[&](const il::EventCommand& c,il::EventId current){
            if(c.kind==il::CommandKind::ScrollMap||c.kind==il::CommandKind::ReturnCamera){
                const auto follow=player?il::followCamera(player->visualX(),player->visualY(),map->width(),map->height(),tileSize,viewW,viewH):il::Camera{};
                const float maxX=static_cast<float>(map->width()*tileSize-viewW),maxY=static_cast<float>(map->height()*tileSize-viewH);
                if(c.kind==il::CommandKind::ScrollMap){
                    const float distance=static_cast<float>(c.value*tileSize);
                    mapVisuals.scroll(follow,maxX,maxY,c.index==1?-distance:c.index==2?distance:0,c.index==0?distance:c.index==3?-distance:0,c.effectMs);
                }else mapVisuals.returnToPlayer(follow,maxX,maxY,c.effectMs);
                return c.effectMs;
            }
            const auto id=(c.extra&2)?current:static_cast<il::EventId>(c.index);
            if(!id&&!player)return -1;
            if(id&&std::none_of(document.events.begin(),document.events.end(),[&](const auto& e){return e.id==id&&e.map==mapId&&il::eventVisible(e,sequence.state);}))return -1;
            if(c.kind==il::CommandKind::ShowBalloon){mapVisuals.showBalloon(id,c.value,c.effectMs);return c.effectMs;}
            const auto* a=il::findAnimation(document.database,static_cast<il::RecordId>(c.value));
            if(!a)return -1;
            try{
                // Keep only textures used by active map animations, then load the requested asset.
                for(auto it=mapAnimationTextures.begin();it!=mapAnimationTextures.end();){
                    const bool used=std::any_of(mapVisuals.animations().begin(),mapVisuals.animations().end(),[&](const auto& item){return item.second.id==static_cast<int>(it->first);});
                    if(!used)it=mapAnimationTextures.erase(it);else ++it;
                }
                if(!mapAnimationTextures.count(a->id))mapAnimationTextures.emplace(a->id,BattleGraphics::load(renderer.get(),a->png));
                const int duration=il::animationDurationMs(*a);mapVisuals.showAnimation(id,c.value,duration);return duration;
            }catch(const std::exception& error){std::cerr<<error.what()<<'\n';return -1;}
        };
        FrontMenu front;
        int fieldMusic=document.audio.sceneMusic[1],fieldMusicVolume=100,fieldAmbient=0,fieldAmbientVolume=100;
        int audioScene=-1;
        sequence.audioHandler=[&](const il::EventCommand& c){
            const auto channel=static_cast<il::AudioChannel>(static_cast<int>(c.kind)-static_cast<int>(il::CommandKind::PlayBGM));
            if(channel==il::AudioChannel::BGM){fieldMusic=c.index;fieldMusicVolume=c.value;}
            if(channel==il::AudioChannel::BGS){fieldAmbient=c.index;fieldAmbientVolume=c.value;}
            audio.play(channel,c.index,c.value);
        };
        // F12 editor launch supplies a map ID and bypasses the title for fast testing.
        if(smoke || !hasProject || (!bundled && argc>2))front.show(Screen::Play);
        auto loadSlot=[&](std::size_t slot){
            auto loaded=il::readSave(savePath(slot),document);
            const auto* destination=findMap(loaded.position.map);
            loadMapTextures(loaded.position.map);
            for(auto& e:document.events)e.cell=loaded.eventPositions.at(e.id);
            sequence.reset();party=std::move(loaded.party);sequence.state=std::move(loaded.state);vehicles.restore(std::move(loaded.vehicles));
            mapId=loaded.position.map;map=destination;player.emplace(loaded.position.cell);player->face(loaded.facing);
            parallel.reset();routes.reset();encounterClock.reset();pendingEncounter.reset();
            battle.reset();battlePopups.clear();battleGraphics.clearMotions();battleAnimation.clear();eventBattle=false;randomBattle=false;shopOpen=false;shop=ShopMenu{};
            fieldMusic=document.audio.sceneMusic[1];fieldMusicVolume=100;fieldAmbient=0;fieldAmbientVolume=100;audioScene=-1;audio.stopAll();screenEffects.reset();pictures.reset();mapVisuals.reset();mapAnimationTextures.clear();followers.reset();followers.setVisible(document.database.system.showFollowers);
        };
        auto newGame=[&]{
            battle.reset();battlePopups.clear();battleGraphics.clearMotions();battleAnimation.clear();eventBattle=false;randomBattle=false;
            shopOpen=false;shop=ShopMenu{};field=FieldMenu{};
            for(auto& e:document.events)e.cell=originalEventPositions.at(e.id);
            sequence.reset();parallel.reset();routes.reset();encounterClock.reset();pendingEncounter.reset();
            loadMapTextures(originalMap);
            mapId=originalMap;map=findMap(mapId);player=originalPlayer;
            party=il::createParty(document.database,startingActors);party.changeGold(document.database.system.startingGold);
            fieldMusic=document.audio.sceneMusic[1];fieldMusicVolume=100;fieldAmbient=0;fieldAmbientVolume=100;audioScene=-1;audio.stopAll();screenEffects.reset();pictures.reset();mapVisuals.reset();mapAnimationTextures.clear();followers.reset();followers.setVisible(document.database.system.showFollowers);
            vehicles.reset();front.show(Screen::Play);
        };
        const auto renderMap=[&](std::uint32_t tick){
            dialogueWindow.syncInput(window.get(),sequence,party,document.database);
            if(player)followers.update(*player,partyOrder());else followers.reset();
            SDL_Texture* leaderTexture=character.get();auto leaderSize=characterSize;
            if(!party.actors.empty()){
                const auto id=party.actors.front().battler.id;const auto it=actorMapTextures.find(id);
                if(it!=actorMapTextures.end()){leaderTexture=it->second.get();leaderSize=il::characterSheetSize(il::findActor(document.database,id)->characterPng);}
            }
            if(vehicles.aboard()){
                leaderTexture=nullptr;leaderSize={};
                const auto it=vehicleTextures.find(*vehicles.aboard());
                const auto def=std::find_if(document.vehicles.begin(),document.vehicles.end(),[&](const auto& v){return v.kind==*vehicles.aboard();});
                if(it!=vehicleTextures.end()&&def!=document.vehicles.end()){leaderTexture=it->second.get();leaderSize=il::characterSheetSize(def->png);}
            }
            render(renderer.get(),textures,*map,il::mapProperties(document,mapId),player,tick,leaderTexture,leaderSize,document.events,mapId,sequence,routes,npcTextures,screenEffects,pictures,pictureTextures,mapVisuals,document.database,mapAnimationTextures,followers,actorMapTextures,vehicles,document.vehicles,vehicleTextures,dialogueWindow);
        };
        const auto slotsAvailable=[&]{
            std::array<bool,3> slots{};
            if(hasProject && !smoke)for(std::size_t i=0;i<slots.size();++i){
                std::error_code error;slots[i]=std::filesystem::is_regular_file(savePath(i),error);
            }
            return slots;
        };
        if(projectSmoke||exportSmoke){
            if(exportSmoke&&(!hasProject||!bundled||savePath(0)!=projectPath.parent_path()/"saves"/"slot1.json"||
                             !std::filesystem::is_directory(savePath(0).parent_path())))
                throw std::runtime_error("Export is missing its save directory");
            front.show(Screen::Title);renderFront(renderer.get(),front,document,{});
            newGame();
            for(const auto& info:il::mapInfos(document)){
                loadMapTextures(info.id);mapId=info.id;map=findMap(info.id);
                const auto spawn=il::findSpawn(*map,il::mapProperties(document,mapId));
                if(!spawn)throw std::runtime_error("Example map has no passable spawn");
                player.emplace(*spawn);followers.reset();renderMap(0);renderMap(1);
            }
            if(!party.actors.empty()&&!document.database.troops.empty()){
                battle.emplace(document.database,party,document.database.troops.front().id);
                renderBattle(renderer.get(),*battle,party,document.database,BattleMenu::Attack,0,nullptr,SDL_GetTicks(),&battleGraphics,&battlePopups);
            }
            return 0;
        }
        if(sampleSmoke){
            front.show(Screen::Title);renderFront(renderer.get(),front,document,{});
            front.show(Screen::Continue);renderFront(renderer.get(),front,document,{});
            front.show(Screen::Options);renderFront(renderer.get(),front,document,{});
            front.show(Screen::GameOver);renderFront(renderer.get(),front,document,{});
            newGame();
            if(mapId!=originalMap || !player || player->cell().x!=0 || sequence.state.switches[1] || party.gold!=document.database.system.startingGold||!textures.values[0]||textures.values[1])return 13;
            screenEffects.start(il::ScreenEffect::Weather,1,25);screenEffects.start(il::ScreenEffect::Tint,1,0);
            screenEffects.start(il::ScreenEffect::Flash,0,200);screenEffects.tick(100);
            pictureTextures.emplace(999,BattleGraphics::load(renderer.get(),document.characterPng));
            mapVisuals.showBalloon(0,1,800);mapVisuals.tick(100);
            il::PictureCommand p;p.asset=999;p.x=100;p.y=100;p.opacity=200;pictures.apply(il::PictureOp::Show,1,p);
            sequence.message="Ol\xC3\xA1! A\xC3\xA7\xC3\xA3o e di\xC3\xA1logo.";sequence.dialogue.speaker="Guide";sequence.dialogue.speed=0;
            renderMap(0);sequence.dismissMessage();
            screenEffects.reset();pictures.reset();mapVisuals.reset();mapAnimationTextures.clear();followers.reset();followers.setVisible(document.database.system.showFollowers);
        }
        bool running=true;
        auto last=SDL_GetTicks();
        do{
            dialogueWindow.syncInput(window.get(),sequence,party,document.database);
            const bool hadInput=front.screen==Screen::Play&&sequence.inputRequest.has_value();
            SDL_Event event;bool action=false;int choice=-1;bool battleTest=false,guard=false,flee=false;int menuMode=-1,menuMove=0,fieldMode=-1,fieldMove=0;bool toggleField=false,escape=false,shopBuy=false,shopSell=false,returnTitle=false,showOptions=false;
            while(SDL_PollEvent(&event)){
                if(event.type==SDL_EVENT_QUIT)running=false;
                if(hadInput){dialogueWindow.inputEvent(event,sequence);continue;}
                if(event.type==SDL_EVENT_KEY_DOWN && !event.key.repeat && event.key.key==SDLK_ESCAPE)escape=true;
                if(event.type==SDL_EVENT_KEY_DOWN && !event.key.repeat){
                    switch(event.key.key){
                        case SDLK_1:choice=0;break;case SDLK_2:choice=1;break;
                        case SDLK_3:choice=2;break;case SDLK_4:choice=3;break;case SDLK_5:choice=4;break;case SDLK_6:choice=5;break;
                        case SDLK_7:choice=6;break;case SDLK_8:choice=7;break;case SDLK_F8:battleTest=!bundled;break;case SDLK_G:guard=true;break;case SDLK_F:flee=true;break;case SDLK_A:menuMode=0;break;case SDLK_S:menuMode=1;shopSell=true;break;case SDLK_B:shopBuy=true;break;case SDLK_I:menuMode=2;break;
                        case SDLK_UP:menuMove=-1;break;case SDLK_DOWN:menuMove=1;break;
                        case SDLK_LEFT:fieldMove=-1;break;case SDLK_RIGHT:fieldMove=1;break;
                        case SDLK_TAB:toggleField=true;break;
                        case SDLK_F9:returnTitle=true;break;case SDLK_F10:showOptions=true;break;
                        case SDLK_F1:fieldMode=0;break;case SDLK_F2:fieldMode=1;break;case SDLK_F3:fieldMode=2;break;case SDLK_F4:fieldMode=3;break;case SDLK_F5:fieldMode=4;break;case SDLK_F6:fieldMode=5;break;case SDLK_F7:fieldMode=6;break;
                        default:break;
                    }
                }
                if(event.type==SDL_EVENT_KEY_DOWN && !event.key.repeat && (event.key.key==SDLK_RETURN || event.key.key==SDLK_SPACE || event.key.key==SDLK_Z))action=true;
            }
            const auto now=SDL_GetTicks();
            const auto elapsed=static_cast<int>(std::min<Uint64>(now-last,100));
            const int desiredScene=front.screen==Screen::GameOver?3:
                (front.screen==Screen::Play || front.screen==Screen::ReturnTitle ||
                (front.screen==Screen::Options && front.optionsReturn==Screen::Play))?(battle?2:1):0;
            if(audioScene!=desiredScene){
                audioScene=desiredScene;
                audio.play(il::AudioChannel::ME,0);audio.play(il::AudioChannel::SE,0);
                audio.play(il::AudioChannel::BGM,desiredScene==1?fieldMusic:document.audio.sceneMusic[desiredScene],desiredScene==1?fieldMusicVolume:100);
                audio.play(il::AudioChannel::BGS,desiredScene==1?fieldAmbient:0,fieldAmbientVolume);
            }
            audio.update();
            if(!running)break;
            if(hadInput){renderMap(static_cast<std::uint32_t>(now/250));last=now;if(!smoke)SDL_Delay(16);continue;}
            if(front.screen!=Screen::Play){
                const auto available=slotsAvailable();
                int maxSelection=0;
                switch(front.screen){
                    case Screen::Title:case Screen::Continue:maxSelection=3;break;
                    case Screen::Options:maxSelection=6;break;
                    case Screen::GameOver:case Screen::ReturnTitle:maxSelection=1;break;
                    default:break;
                }
                if(menuMove){front.selected=std::clamp(front.selected+menuMove,0,maxSelection);front.notice.clear();}
                if(front.screen==Screen::Options && front.selected>=2 && front.selected<=5 && fieldMove){
                    const auto i=front.selected-2;front.audioVolumes[i]=std::clamp(front.audioVolumes[i]+fieldMove*10,0,100);audio.setVolume(static_cast<il::AudioChannel>(i),front.audioVolumes[i]);
                }
                if(escape){
                    if(front.screen==Screen::Title)running=false;
                    else if(front.screen==Screen::Options)front.show(front.optionsReturn);
                    else if(front.screen==Screen::ReturnTitle)front.show(Screen::Play);
                    else front.show(Screen::Title);
                }else if(action){
                    const int selected=front.selected;
                    switch(front.screen){
                        case Screen::Title:
                            if(selected==0)newGame();
                            else if(selected==1)front.show(Screen::Continue);
                            else if(selected==2){front.optionsReturn=Screen::Title;front.show(Screen::Options);}
                            else running=false;
                            break;
                        case Screen::Continue:
                            if(selected==3)front.show(Screen::Title);
                            else if(!available[selected])front.notice="This slot is empty.";
                            else try{loadSlot(static_cast<std::size_t>(selected));field=FieldMenu{};front.show(Screen::Play);}
                                 catch(const std::exception& error){front.notice=error.what();}
                            break;
                        case Screen::Options:
                            if(selected==0){
                                if(SDL_SetWindowFullscreen(window.get(),!front.fullscreen))front.fullscreen=!front.fullscreen;
                                else front.notice=SDL_GetError();
                            }else if(selected==1)document.database.system.showEnemyHP=!document.database.system.showEnemyHP;
                            else if(selected>=2 && selected<=5){const auto i=selected-2;front.audioVolumes[i]=(front.audioVolumes[i]+10)%110;audio.setVolume(static_cast<il::AudioChannel>(i),front.audioVolumes[i]);}
                            else front.show(front.optionsReturn);
                            break;
                        case Screen::GameOver:if(selected==0)front.show(Screen::Title);else running=false;break;
                        case Screen::ReturnTitle:if(selected==0)front.show(Screen::Play);else{field=FieldMenu{};front.show(Screen::Title);}break;
                        default:break;
                    }
                }
                if(running && front.screen!=Screen::Play)renderFront(renderer.get(),front,document,available);
                last=now;if(!smoke)SDL_Delay(16);continue;
            }
            if(escape && !field.open && !sequence.shopRequest){
                if(!battle && !sequence.active() && player && !player->moving() && !pendingEncounter){field.open=true;escape=false;}
                else if(!battle && !sequence.active() && !player)front.show(Screen::Title);
            }
            if(front.screen!=Screen::Play){last=now;continue;}
            if(!battle && sequence.shopRequest){
                if(!shopOpen){shop=ShopMenu{};shopOpen=true;}
                if(escape){shopOpen=false;sequence.finishShop();last=now;continue;}
                const auto& request=*sequence.shopRequest;
                if(shopBuy || (shopSell && !request.purchaseOnly)){shop.selling=shopSell&&!shopBuy;shop.selection=0;shop.quantity=1;shop.notice.clear();}
                auto entries=shopEntries(request,shop,party,document.database);
                if(!entries.empty()){
                    const auto next=static_cast<std::size_t>(std::clamp(static_cast<int>(shop.selection)+menuMove,0,static_cast<int>(entries.size()-1)));
                    if(next!=shop.selection){shop.selection=next;shop.quantity=1;shop.notice.clear();}
                    const auto& good=entries[shop.selection];
                    const auto maximum=shop.selling?il::maxSell(document.database,party,good.kind,good.id):il::maxBuy(document.database,party,good);
                    shop.quantity=std::clamp(shop.quantity+fieldMove,1,std::max(1,maximum));
                    if(action){
                        const bool ok=shop.selling?il::sellGoods(document.database,party,good.kind,good.id,shop.quantity):il::buyGoods(document.database,party,good,shop.quantity);
                        shop.notice=ok?"Transaction completed.":"Transaction unavailable.";shop.quantity=1;
                    }
                }else{shop.selection=0;shop.quantity=1;}
                renderShop(renderer.get(),request,shop,party,document.database);last=now;if(!smoke)SDL_Delay(16);continue;
            }
            shopOpen=false;
            if(field.open && (escape || toggleField)){field.open=false;field.confirm=false;last=now;continue;}
            if(toggleField && !battle && !sequence.active() && !pendingEncounter && player && !player->moving()){field.open=true;field.notice.clear();}
            if(field.open){
                field.actor=party.actors.empty()?0:std::min(field.actor,party.actors.size()-1);
                if(returnTitle){front.show(Screen::ReturnTitle);last=now;continue;}
                if(showOptions){front.optionsReturn=Screen::Play;front.show(Screen::Options);last=now;continue;}
                if(fieldMode>=0){field.mode=static_cast<FieldMode>(fieldMode);field.selection=0;field.notice.clear();field.confirm=false;}
                if(field.mode==FieldMode::Save || field.mode==FieldMode::Load){
                    if(menuMove){field.selection=static_cast<std::size_t>(std::clamp(static_cast<int>(field.selection)+menuMove,0,2));field.confirm=false;field.notice.clear();}
                    if(action){
                        if(!hasProject || smoke)field.notice="Save slots require a project file.";
                        else if(!field.confirm){field.confirm=true;field.notice=field.mode==FieldMode::Save?"Enter again to save / overwrite.":"Enter again to replace current progress.";}
                        else{
                            field.confirm=false;
                            try{
                                const auto path=savePath(field.selection);
                                if(field.mode==FieldMode::Save){
                                    if(bundled)std::filesystem::create_directories(path.parent_path());
                                    il::writeSave(path,document,il::captureGame(document,*player,mapId,party,sequence.state,&vehicles.state()));
                                    field.notice="Game saved.";
                                }else{
                                    loadSlot(field.selection);
                                    field.actor=0;field.notice="Game loaded.";
                                }
                            }catch(const std::exception& error){field.notice=error.what();}
                        }
                    }
                    renderField(renderer.get(),field,party,document.database);last=now;if(!smoke)SDL_Delay(16);continue;
                }
                if(choice>=0 && static_cast<std::size_t>(choice)<party.actors.size()){
                    field.actor=static_cast<std::size_t>(choice);field.selection=0;field.notice.clear();
                }
                if(fieldMove && field.mode==FieldMode::Equip){field.slot=std::clamp(field.slot+fieldMove,0,4);field.selection=0;}
                if(fieldMove && field.mode==FieldMode::Formation && !party.actors.empty()){
                    const auto to=static_cast<std::size_t>(std::clamp(static_cast<int>(field.actor)+fieldMove,0,static_cast<int>(party.actors.size()-1)));
                    if(party.moveActor(field.actor,to))field.actor=to;
                }
                const auto entries=fieldOptions(field,party,document.database);
                if(!entries.empty()){
                    field.selection=static_cast<std::size_t>(std::clamp(static_cast<int>(field.selection)+menuMove,0,static_cast<int>(entries.size()-1)));
                    if(action){
                        const auto id=entries[field.selection].id;bool ok=false;
                        if(field.mode==FieldMode::Item)ok=party.useItem(document.database,id,field.actor);
                        else if(field.mode==FieldMode::Skill)ok=party.useSkill(document.database,field.actor,id,field.actor);
                        else if(field.mode==FieldMode::Equip)ok=party.equip(document.database,field.actor,field.slot,id);
                        field.notice=ok?"Done.":"Action unavailable.";
                    }
                }else field.selection=0;
                renderField(renderer.get(),field,party,document.database);
                last=now;if(!smoke)SDL_Delay(16);continue;
            }
            if(battleTest && !battle && !sequence.active() && player && !player->moving()){
                if(!party.actors.empty() && !document.database.troops.empty()){
                    try{battle.emplace(document.database,party,document.database.troops.front().id,battleSeed++,true);eventBattle=false;battleMenu=BattleMenu::Attack;selection=0;}
                    catch(const std::invalid_argument& error){sequence.message=error.what();}
                }else sequence.message="Battle test requires actors and troops in the database.";
            }
            if(!battle && sequence.battleRequest){
                try{
                    battle.emplace(document.database,party,static_cast<il::RecordId>(sequence.battleRequest->troopId),battleSeed++,sequence.battleRequest->allowEscape);
                    eventBattle=true;randomBattle=false;battleMenu=BattleMenu::Attack;selection=0;
                }catch(const std::invalid_argument& error){
                    sequence.finishBattle(0);
                    if(sequence.message.empty())sequence.message=error.what();
                }
            }
            if(!battle && pendingEncounter && !sequence.active()){
                const auto id=*pendingEncounter;pendingEncounter.reset();
                if(std::any_of(party.actors.begin(),party.actors.end(),[](const auto& a){return a.battler.alive();})){
                    try{battle.emplace(document.database,party,id,battleSeed++,true);eventBattle=false;randomBattle=true;battleMenu=BattleMenu::Attack;selection=0;}
                    catch(const std::invalid_argument& error){sequence.message=error.what();}
                }
            }
            if(battle){
                if(battleAnimation.active(now)||battleGraphics.active(now)){
                    renderBattle(renderer.get(),*battle,party,document.database,battleMenu,selection,&battleAnimation,now,&battleGraphics,&battlePopups);
                    last=now;if(!smoke)SDL_Delay(16);continue;
                }
                battleAnimation.clear();
                if(battle->result()!=il::BattleResult::Ongoing){
                    if(action){
                        const auto result=battle->result();
                        battle.reset();battlePopups.clear();battleGraphics.clearMotions();
                        if(eventBattle)sequence.finishBattle(result==il::BattleResult::Victory?1:result==il::BattleResult::Escaped?3:2);
                        else if(result==il::BattleResult::Defeat && randomBattle)front.show(Screen::GameOver);
                        else if(result==il::BattleResult::Defeat){party=il::createParty(document.database,startingActors);party.changeGold(document.database.system.startingGold);}
                        eventBattle=false;randomBattle=false;
                    }
                }else{
                    if(menuMode>=0){battleMenu=static_cast<BattleMenu>(menuMode);selection=0;}
                    const auto options=battleOptions(battleMenu,document.database,party,battle->actorTurn());
                    if(!options.empty()){
                        selection=std::min(selection,options.size()-1);
                        if(menuMove<0 && selection>0)--selection;
                        if(menuMove>0 && selection+1<options.size())++selection;
                    }
                    bool acted=false;
                    const auto acting=battle->actorTurn();
                    const auto actingId=acting<party.actors.size()?party.actors[acting].battler.id:0;
                    std::vector<int> previousHP;for(const auto& a:party.actors)previousHP.push_back(a.battler.hp);
                    int motion=guard?3:battleMenu==BattleMenu::Attack?7:battleMenu==BattleMenu::Skill?9:11;
                    if(flee)acted=battle->escape();
                    else if(guard)acted=battle->act(il::BattleAction::Guard);
                    else if(choice>=0){
                        const auto target=static_cast<std::size_t>(choice);
                        if(battleMenu==BattleMenu::Attack)acted=battle->act(il::BattleAction::Attack,target);
                        else if(!options.empty()){
                            const auto* skill=battleMenu==BattleMenu::Skill?il::findSkill(document.database,options[selection]):nullptr;
                            const auto* animation=skill?il::findAnimation(document.database,skill->animationId):nullptr;
                            if(skill&&skill->effect==il::SkillEffect::MagicDamage)motion=10;
                            std::vector<SDL_FPoint> positions;
                            if(animation){
                                auto enemyPosition=[&](std::size_t i){
                                    auto p=enemyBattlePosition(document.database,battle->members()[i]);p.y-=26.f;positions.push_back(p);};
                                auto allyPosition=[&](std::size_t i){auto p=actorBattlePosition(document.database,i);if(document.database.system.sideView)p.y-=26.f;positions.push_back(p);};
                                if(skill->scope==il::SkillScope::OneEnemy && target<battle->enemies().size())enemyPosition(target);
                                else if(skill->scope==il::SkillScope::AllEnemies){for(std::size_t i=0;i<battle->enemies().size();++i)if(battle->enemies()[i].alive())enemyPosition(i);}
                                else if(skill->scope==il::SkillScope::User)allyPosition(battle->actorTurn());
                                else if(skill->scope==il::SkillScope::OneAlly && target<party.actors.size())allyPosition(target);
                                else if(skill->scope==il::SkillScope::AllAllies){for(std::size_t i=0;i<party.actors.size();++i)if(party.actors[i].battler.alive()!=(skill->effect==il::SkillEffect::Revive))allyPosition(i);}
                            }
                            acted=battle->act(battleMenu==BattleMenu::Skill?il::BattleAction::Skill:il::BattleAction::Item,target,options[selection]);
                            if(acted && animation)battleAnimation.begin(renderer.get(),*animation,now,std::move(positions));
                        }
                    }else if(action)battle->advanceRestrictedRound();
                    if(document.database.system.sideView){
                        for(std::size_t i=0;i<party.actors.size()&&i<previousHP.size();++i)
                            if(party.actors[i].battler.hp<previousHP[i])battleGraphics.play(party.actors[i].battler.id,4,now);
                        if(acted){
                            if(flee){if(battle->result()==il::BattleResult::Escaped)for(const auto& a:party.actors)if(a.battler.alive())battleGraphics.play(a.battler.id,12,now);}
                            else if(actingId)battleGraphics.play(actingId,motion,now);
                        }
                    }
                    if(acted){battleMenu=BattleMenu::Attack;selection=0;}
                }
                if(battle)renderBattle(renderer.get(),*battle,party,document.database,battleMenu,selection,&battleAnimation,now,&battleGraphics,&battlePopups);
                last=now;
                if(!smoke)SDL_Delay(16);
                continue;
            }
            screenEffects.tick(elapsed);pictures.tick(elapsed);mapVisuals.tick(elapsed);
            parallel.tick(document.events,mapId,elapsed);
            routes.tick(document.events,mapId,*map,il::mapProperties(document,mapId),sequence.state,
                        player?std::optional<il::Cell>{player->cell()}:std::nullopt,elapsed,sequence.active() || (player && player->moving()));
            if(player){
                const bool wasMoving=player->moving();
                player->update(std::min(0.1f,static_cast<float>(now-last)/1000.f));
                if(wasMoving && !player->moving() && !sequence.moveRoute && !vehicles.aboard()){
                    if(const auto* e=il::eventAt(document.events,mapId,player->cell());e && il::eventTriggered(*e,sequence.state,il::EventTrigger::Touch))sequence.begin(*e);
                    if(document.database.system.encountersEnabled && !sequence.active() && !party.actors.empty())pendingEncounter=encounterClock.step(document.encounters,mapId,map->region(player->cell().x,player->cell().y));
                }
                const bool routeWasActive=sequence.moveRoute.has_value();
                if(sequence.moveRoute){
                    const auto result=il::advanceForcedRoute(*sequence.moveRoute,*player,routes,document.events,mapId,*map,il::mapProperties(document,mapId),sequence.state,elapsed);
                    if(result!=il::RouteResult::Running)sequence.finishMoveRoute(result==il::RouteResult::Complete);
                }
                if(!routeWasActive)sequence.tick(elapsed);
                if(routeWasActive){action=false;choice=-1;}
                bool autorunStarted=false;
                if(!sequence.active() && !player->moving() && !vehicles.aboard()){
                    for(const auto& e:document.events)if(e.map==mapId && il::eventTriggered(e,sequence.state,il::EventTrigger::Autorun)){
                        sequence.begin(e);autorunStarted=true;break;
                    }
                }
                const bool busy=sequence.active() || autorunStarted || routeWasActive;
                if(autorunStarted){action=false;choice=-1;}
                if(choice>=0 && !sequence.choices.empty())sequence.choose(static_cast<std::size_t>(choice));
                dialogueWindow.sync(sequence,elapsed);
                if(choice<0 && action && !sequence.message.empty()){if(!dialogueWindow.confirm())sequence.dismissMessage();}
                else if(action && !busy && !player->moving()){
                    const auto result=vehicles.toggle(*player,mapId,*map,il::mapProperties(document,mapId),document.events,sequence.state);
                    if(result==il::Boarding::Changed){followers.gather(*player,partyOrder());pendingEncounter.reset();encounterClock.reset();}
                    else if(result==il::Boarding::Blocked)sequence.message="Cannot board or land here.";
                    else if(!vehicles.aboard())if(const auto* e=il::actionEvent(document.events,mapId,player->cell(),player->facing(),sequence.state))sequence.begin(*e);
                }
                if(auto target=sequence.takeTransfer()){transfer(*target);encounterClock.reset();pendingEncounter.reset();mapVisuals.reset();mapAnimationTextures.clear();followers.reset();if(player)followers.gather(*player,partyOrder());}
                if(!busy && !action && !sequence.active() && !pendingEncounter && !player->moving()){
                    const auto* keys=SDL_GetKeyboardState(nullptr);
                    std::optional<il::Direction> dir;
                    if(keys[SDL_SCANCODE_DOWN]||keys[SDL_SCANCODE_S])dir=il::Direction::Down;
                    else if(keys[SDL_SCANCODE_LEFT]||keys[SDL_SCANCODE_A])dir=il::Direction::Left;
                    else if(keys[SDL_SCANCODE_RIGHT]||keys[SDL_SCANCODE_D])dir=il::Direction::Right;
                    else if(keys[SDL_SCANCODE_UP]||keys[SDL_SCANCODE_W])dir=il::Direction::Up;
                    if(dir){
                        player->face(*dir);
                        const auto next=il::adjacentCell(player->cell(),*dir);
                        if(vehicles.aboard()){
                            if(*vehicles.aboard()==il::VehicleKind::Airship||!routes.occupiesPrevious(document.events,mapId,next,sequence.state))vehicles.step(*player,mapId,*map,il::mapProperties(document,mapId),*dir,document.events,sequence.state);
                        }else if(vehicles.occupied(mapId,next,false)){}
                        else if(il::eventBlocks(document.events,mapId,next,sequence.state)){
                            if(const auto* e=il::eventAt(document.events,mapId,next);e && il::eventTriggered(*e,sequence.state,il::EventTrigger::Touch))sequence.begin(*e);
                        }else if(!routes.occupiesPrevious(document.events,mapId,next,sequence.state))player->step(*map,il::mapProperties(document,mapId),*dir);
                    }
                }
            }
            last=now;
            renderMap(static_cast<std::uint32_t>(now/250));
            if(!smoke)SDL_Delay(16);
        }while(running && !smoke);
        return 0;
    }catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 2;}
}

