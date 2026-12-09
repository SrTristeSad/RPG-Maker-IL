#pragma once
#include <array>
#include <map>
#include <string>
#include <vector>
namespace il {
constexpr int maxPictureSlots=100;
constexpr std::size_t maxPictureAssets=128,maxPictureBytes=4*1024*1024,maxPictureAssetBytes=2*1024*1024;
struct PictureAsset {int id=0;std::string name,png;};
using PictureLibrary=std::vector<PictureAsset>;
const PictureAsset* findPicture(const PictureLibrary&,int id) noexcept;
void validatePictures(const PictureLibrary&);
enum class PictureOp { Show,Move,Rotate,Tint,Erase };
struct PictureCommand {
    int asset=0,x=0,y=0,scaleX=100,scaleY=100,opacity=255,origin=0,rotation=0,tint=0,duration=0,wait=0;
};
bool validPictureCommand(PictureOp,int slot,const PictureCommand&) noexcept;
using PictureTint=std::array<float,3>;
struct PictureVisual {
    int asset=0,origin=0;
    float x=0,y=0,scaleX=100,scaleY=100,opacity=255,angle=0;
    PictureTint tint{1,1,1};
};
class Pictures {
public:
    void apply(PictureOp op,int slot,const PictureCommand& command);
    void tick(int elapsedMs);
    void reset() noexcept {entries_.clear();}
    std::vector<std::pair<int,PictureVisual>> visible() const;
private:
    struct Entry {
        PictureVisual visual,from,to;
        int moveMs=0,moveDuration=0,tintMs=0,tintDuration=0;
        float speed=0;
    };
    std::map<int,Entry> entries_;
};
}
