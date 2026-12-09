#include "pictures.hpp"
#include "tileset.hpp"
#include <algorithm>
#include <cmath>
#include <set>
#include <stdexcept>
namespace il {
namespace {
constexpr std::array<PictureTint,5> tones{{{1,1,1},{0.55f,0.65f,1},{1,0.65f,0.42f},{0.5f,0.5f,0.5f},{0.55f,1,0.65f}}};
bool range(int value,int min,int max){return value>=min && value<=max;}
float lerp(float a,float b,float t){return a+(b-a)*t;}
}
const PictureAsset* findPicture(const PictureLibrary& assets,int id) noexcept{
    for(const auto& asset:assets)if(asset.id==id)return &asset;
    return nullptr;
}
void validatePictures(const PictureLibrary& assets){
    if(assets.size()>maxPictureAssets)throw std::invalid_argument("Too many picture assets");
    std::set<int> ids;std::size_t bytes=0,pixels=0;
    for(const auto& a:assets){
        if(!range(a.id,1,999)||!ids.insert(a.id).second||a.name.empty()||a.name.size()>256||
           a.png.empty()||a.png.size()>maxPictureAssetBytes||a.png.size()>maxPictureBytes-bytes)
            throw std::invalid_argument("Invalid picture asset");
        const auto size=pngImageSize(a.png);
        if(size.width>2048||size.height>2048)throw std::invalid_argument("Picture exceeds 2048 pixels per side");
        pixels+=static_cast<std::size_t>(size.width)*size.height;
        if(pixels>16*1024*1024)throw std::invalid_argument("Picture library exceeds decoded pixel budget");
        bytes+=a.png.size();
    }
}
bool validPictureCommand(PictureOp op,int slot,const PictureCommand& c) noexcept{
    if(!range(slot,1,maxPictureSlots)||!range(static_cast<int>(op),0,4)||
       !range(c.asset,0,999)||!range(c.x,-4096,4096)||!range(c.y,-4096,4096)||
       !range(c.scaleX,0,500)||!range(c.scaleY,0,500)||!range(c.opacity,0,255)||
       !range(c.origin,0,1)||!range(c.rotation,-720,720)||!range(c.tint,0,4)||
       !range(c.duration,0,60000)||!range(c.wait,0,1))return false;
    return op!=PictureOp::Show || c.asset>0;
}
void Pictures::apply(PictureOp op,int slot,const PictureCommand& c){
    if(!validPictureCommand(op,slot,c))throw std::invalid_argument("Invalid picture command");
    if(op==PictureOp::Erase){entries_.erase(slot);return;}
    if(op==PictureOp::Show){
        Entry e;e.visual.asset=c.asset;e.visual.origin=c.origin;e.visual.x=static_cast<float>(c.x);e.visual.y=static_cast<float>(c.y);
        e.visual.scaleX=static_cast<float>(c.scaleX);e.visual.scaleY=static_cast<float>(c.scaleY);e.visual.opacity=static_cast<float>(c.opacity);
        e.from=e.to=e.visual;entries_[slot]=e;return;
    }
    auto it=entries_.find(slot);if(it==entries_.end())return;
    auto& e=it->second;
    if(op==PictureOp::Rotate){e.speed=static_cast<float>(c.rotation);return;}
    if(op==PictureOp::Move){
        e.from.x=e.visual.x;e.from.y=e.visual.y;e.from.scaleX=e.visual.scaleX;e.from.scaleY=e.visual.scaleY;e.from.opacity=e.visual.opacity;
        e.to.x=static_cast<float>(c.x);e.to.y=static_cast<float>(c.y);e.to.scaleX=static_cast<float>(c.scaleX);e.to.scaleY=static_cast<float>(c.scaleY);e.to.opacity=static_cast<float>(c.opacity);
        e.visual.origin=c.origin;e.moveMs=0;e.moveDuration=c.duration;
        if(!c.duration){e.visual.x=e.to.x;e.visual.y=e.to.y;e.visual.scaleX=e.to.scaleX;e.visual.scaleY=e.to.scaleY;e.visual.opacity=e.to.opacity;}
    }else if(op==PictureOp::Tint){
        e.from.tint=e.visual.tint;e.to.tint=tones[c.tint];e.tintMs=0;e.tintDuration=c.duration;
        if(!c.duration)e.visual.tint=e.to.tint;
    }
}
void Pictures::tick(int elapsedMs){
    const int ms=std::clamp(elapsedMs,0,1000);
    for(auto& [slot,e]:entries_){
        if(e.moveDuration>0 && e.moveMs<e.moveDuration){
            e.moveMs=std::min(e.moveDuration,e.moveMs+ms);const float t=static_cast<float>(e.moveMs)/e.moveDuration;
            e.visual.x=lerp(e.from.x,e.to.x,t);e.visual.y=lerp(e.from.y,e.to.y,t);
            e.visual.scaleX=lerp(e.from.scaleX,e.to.scaleX,t);e.visual.scaleY=lerp(e.from.scaleY,e.to.scaleY,t);e.visual.opacity=lerp(e.from.opacity,e.to.opacity,t);
        }
        if(e.tintDuration>0 && e.tintMs<e.tintDuration){
            e.tintMs=std::min(e.tintDuration,e.tintMs+ms);const float t=static_cast<float>(e.tintMs)/e.tintDuration;
            for(int i=0;i<3;++i)e.visual.tint[i]=lerp(e.from.tint[i],e.to.tint[i],t);
        }
        e.visual.angle=std::fmod(e.visual.angle+e.speed*ms/1000.f,360.f);
    }
}
std::vector<std::pair<int,PictureVisual>> Pictures::visible() const{
    std::vector<std::pair<int,PictureVisual>> result;result.reserve(entries_.size());
    for(const auto& [slot,e]:entries_)result.emplace_back(slot,e.visual);return result;
}
}
