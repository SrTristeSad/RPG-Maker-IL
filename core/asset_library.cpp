#include "asset_library.hpp"
#include "project_io.hpp"
#include "autotile.hpp"
#include <algorithm>
#include <cctype>
#include <set>
#include <stdexcept>
#include <utility>

namespace il {
namespace {
bool bounded(const std::string& s,std::size_t limit,bool empty=false) {
    return (empty||!s.empty())&&s.size()<=limit&&s.find('\0')==std::string::npos;
}
bool hashValid(const std::string& s) {
    return s.size()==64&&std::all_of(s.begin(),s.end(),[](unsigned char c){return (c>='0'&&c<='9')||(c>='a'&&c<='f');});
}
bool safeComponent(std::string_view s) {
    return !s.empty()&&s!="."&&s!=".."&&s.back()!=' '&&s.back()!='.'&&
        s.find_first_of("\\:<>\"|?*")==std::string_view::npos&&
        std::none_of(s.begin(),s.end(),[](unsigned char c){return c<32||c==127;});
}
std::string assetName(const ArtAsset& a) {
    const auto pos=a.path.find_last_of('/');
    return a.path.substr(pos+1,a.path.size()-pos-5);
}
template<class Records> int nextId(const Records& records) {
    for(int id=1;id<=999;++id)
        if(std::none_of(records.begin(),records.end(),[&](const auto& r){return r.id==static_cast<decltype(r.id)>(id);}))return id;
    throw std::invalid_argument("No free resource IDs");
}
void addCredit(std::vector<ArtCredit>& credits,const ArtCredit& credit) {
    const auto old=std::find_if(credits.begin(),credits.end(),[&](const auto& c){return c.id==credit.id&&c.archiveHash==credit.archiveHash;});
    if(old==credits.end())credits.push_back(credit);
    else if(!(*old==credit))throw std::invalid_argument("Library credit or license differs from the saved copy");
    validateArtCredits(credits);
}
}
bool validArtPath(std::string_view path) {
    if(path.size()>512||path.size()<8||path.substr(0,3)!="IL/"||path.substr(path.size()-4)!=".png")return false;
    for(std::size_t start=0;start<path.size();) {
        auto end=path.find('/',start);if(end==std::string_view::npos)end=path.size();
        if(!safeComponent(path.substr(start,end-start)))return false;
        start=end+1;
    }
    return true;
}
void validateArtCredits(const std::vector<ArtCredit>& credits) {
    if(credits.size()>maxArtLibraries)throw std::invalid_argument("Too many art libraries");
    std::size_t total=0;
    std::set<std::pair<std::string,std::string>> ids;
    for(const auto& c:credits) {
        if(!bounded(c.id,128)||!safeComponent(c.id)||c.id.find('/')!=std::string::npos||
           !bounded(c.name,256)||!bounded(c.author,256)||!bounded(c.license,128)||
           !bounded(c.sourceUrl,1024,true)||!hashValid(c.archiveHash)||
           c.documents.empty()||c.documents.size()>16||!ids.emplace(c.id,c.archiveHash).second)
            throw std::invalid_argument("Invalid or duplicate art credit");
        std::set<std::string> names;
        for(const auto& f:c.documents) {
            if(!bounded(f.name,128)||!safeComponent(f.name)||f.name.find('/')!=std::string::npos||
               f.bytes.empty()||f.bytes.size()>maxArtLicenseFile||!names.insert(f.name).second)
                throw std::invalid_argument("Invalid art license document");
            if(f.bytes.size()>maxArtCreditBytes-total)throw std::invalid_argument("Art license budget exceeded");
            total+=f.bytes.size();
        }
    }
}
std::vector<int> artTilesetDestinations(std::string_view slot) {
    if(slot=="B-E")return {0,1,2,3};
    if(slot=="A1")return {static_cast<int>(a1SheetSlot)};
    if(slot=="A2")return {static_cast<int>(a2SheetSlot)};
    if(slot=="A3")return {static_cast<int>(a3SheetSlot)};
    if(slot=="A4")return {static_cast<int>(a4SheetSlot)};
    if(slot=="A5")return {static_cast<int>(a5SheetSlot)};
    throw std::invalid_argument("Unsupported art tileset slot");
}
TileId artPresetTileId(const ArtAsset& a,int destination,int index) {
    const auto slots=artTilesetDestinations(a.slot);
    if(a.type!=ArtType::Tileset||std::find(slots.begin(),slots.end(),destination)==slots.end()||index<0)
        throw std::invalid_argument("Invalid collision preset destination");
    TileId base=0;int count=0;
    switch(destination) {
    case a1SheetSlot:base=a1TileBase;count=a1TileCount;break;
    case a2SheetSlot:base=a2TileBase;count=a2TileCount;break;
    case a3SheetSlot:base=a3TileBase;count=a3TileCount;break;
    case a4SheetSlot:base=a4TileBase;count=a4TileCount;break;
    case a5SheetSlot:base=a5TileBase;count=a5TileCount;break;
    default:
        if(destination<0||destination>3||index>=256||index%16>=a.width/48||index/16>=a.height/48)
            throw std::invalid_argument("Collision preset outside static tileset");
        base=importedTileBase+destination*importedTilesPerSheet;count=256;
    }
    if(index>=count)throw std::invalid_argument("Collision preset outside tileset");
    return base+static_cast<TileId>(index);
}
void validateArtCollisionPresets(const ArtAsset& a) {
    if(a.collisionPresets.empty())return;
    if(a.type!=ArtType::Tileset||a.collisionPresets.size()>256)
        throw std::invalid_argument("Invalid collision preset count or asset type");
    const auto dest=artTilesetDestinations(a.slot).front();
    std::set<int> seen;
    for(const auto& p:a.collisionPresets) {
        artPresetTileId(a,dest,p.index);
        if(!seen.insert(p.index).second||p.kind<ArtCollisionKind::Ground||p.kind>ArtCollisionKind::NoLanding)
            throw std::invalid_argument("Invalid or duplicate collision preset");
    }
}
namespace {
TileFlags applyPreset(TileFlags existing,ArtCollisionKind kind) {
    // Collision/navigation only. Other attributes and arbitrary terrain tags
    // are preserved; star is cleared because a preset is a physical surface.
    auto flags=static_cast<TileFlags>(existing&~(blockAll|navigationMask|aboveCharacter));
    Navigation n=Navigation::Dry;
    switch(kind) {
    case ArtCollisionKind::Ground:break;
    case ArtCollisionKind::Wall:flags|=blockAll;break;
    case ArtCollisionKind::Shallow:n=Navigation::Shallow;flags|=blockAll;break;
    case ArtCollisionKind::Deep:n=Navigation::Deep;flags|=blockAll;break;
    case ArtCollisionKind::Waterfall:n=Navigation::Waterfall;flags|=blockAll;break;
    case ArtCollisionKind::NoLanding:n=Navigation::NoLanding;break;
    }
    return static_cast<TileFlags>(flags|navigationFlags(n));
}
}
void validateArtAsset(const ArtAsset& a,std::string_view png) {
    validateArtCollisionPresets(a);
    if(!validArtPath(a.path)||png.size()!=a.bytes)throw std::invalid_argument("Invalid art path or file size");
    const auto size=pngImageSize(png);
    if(size.width!=a.width||size.height!=a.height)throw std::invalid_argument("Art dimensions differ from the manifest");
    switch(a.type) {
    case ArtType::Tileset: {
        TilesetSheets slots{};
        slots[artTilesetDestinations(a.slot).front()]=png;
        validateSheets(slots);break;
    }
    case ArtType::Character: characterSheetSize(png);break;
    case ArtType::Picture: case ArtType::Enemy:break;
    case ArtType::Iconset:
        if(size.width!=512||size.height%32)throw std::invalid_argument("Invalid iconset grid");
        break;
    case ArtType::Windowskin:
        if(size.width!=192||size.height!=192)throw std::invalid_argument("Invalid windowskin");
        break;
    case ArtType::Animation: {
        AnimationRecord record;record.png=png;record.columns=a.columns;record.rows=a.rows;
        record.frames=a.frames;record.fps=a.fps;animationFrame(record,0);break;
    }
    default: throw std::invalid_argument("Unknown art type");
    }
}
int importArtAsset(ProjectDocument& doc,const ArtLibrary& library,const ArtAsset& a,std::string png,
                   ArtTarget target,int destination,bool replace,TilesetId profile,bool applyCollisionPresets) {
    validateArtAsset(a,png);
    // Stage changes and credits together; no partial import on failed limits or replacement refusal.
    auto next=doc;
    addCredit(next.artCredits,library.credit);
    const auto name=assetName(a);
    int result=0;
    switch(target) {
    case ArtTarget::Tileset: {
        if(a.type!=ArtType::Tileset)throw std::invalid_argument("Choose a tileset asset");
        const auto destinations=artTilesetDestinations(a.slot);
        if(std::find(destinations.begin(),destinations.end(),destination)==destinations.end())
            throw std::invalid_argument("Choose a compatible tileset slot");
        auto& sheets=tilesetSheets(next,profile);
        if(!sheets[destination].empty()&&!replace)throw std::invalid_argument("Tileset replacement was not confirmed");
        if(applyCollisionPresets) {
            auto& properties=tilesetProperties(next,profile);
            for(const auto& p:a.collisionPresets) {
                const auto id=artPresetTileId(a,destination,p.index);
                properties.set(id,applyPreset(properties.flags(id),p.kind));
            }
        }
        sheets[destination]=std::move(png);result=destination;break;
    }
    case ArtTarget::Player:
        if(a.type!=ArtType::Character)throw std::invalid_argument("Choose a character sheet");
        if(!next.characterPng.empty()&&!replace)throw std::invalid_argument("Player replacement was not confirmed");
        next.characterPng=std::move(png);break;
    case ArtTarget::Actor: {
        if(a.type!=ArtType::Character)throw std::invalid_argument("Choose a character sheet");
        auto actor=std::find_if(next.database.actors.begin(),next.database.actors.end(),[&](const auto& r){return destination>0&&r.id==static_cast<RecordId>(destination);});
        if(actor==next.database.actors.end())throw std::invalid_argument("Choose an existing actor");
        if(!actor->characterPng.empty()&&!replace)throw std::invalid_argument("Actor replacement was not confirmed");
        actor->characterPng=std::move(png);result=destination;break;
    }
    case ArtTarget::Picture: case ArtTarget::Iconset: case ArtTarget::Windowskin:
        if((target==ArtTarget::Iconset&&a.type!=ArtType::Iconset)||(target==ArtTarget::Windowskin&&a.type!=ArtType::Windowskin)||
           (target==ArtTarget::Picture&&a.type!=ArtType::Picture&&a.type!=ArtType::Iconset&&a.type!=ArtType::Windowskin))
            throw std::invalid_argument("Incompatible picture type");
        result=nextId(next.pictures);
        next.pictures.push_back({result,name,std::move(png)});
        if(target==ArtTarget::Iconset)next.database.system.iconset=result;
        if(target==ArtTarget::Windowskin)next.database.system.windowskin=result;
        break;
    case ArtTarget::Enemy: {
        if(a.type!=ArtType::Enemy)throw std::invalid_argument("Choose a static enemy image");
        EnemyRecord record;result=nextId(next.database.enemies);record.id=result;record.name=name;
        record.battleSpritePng=std::move(png);next.database.enemies.push_back(std::move(record));break;
    }
    case ArtTarget::Animation: {
        if(a.type!=ArtType::Animation)throw std::invalid_argument("Choose an animation sheet");
        AnimationRecord record;result=nextId(next.database.animations);record.id=result;record.name=name;record.png=std::move(png);
        record.columns=a.columns;record.rows=a.rows;record.frames=a.frames;record.fps=a.fps;
        next.database.animations.push_back(std::move(record));break;
    }
    default:throw std::invalid_argument("Unknown art destination");
    }
    validateMapTilesets(next);validateDatabase(next.database);validatePictures(next.pictures);
    doc=std::move(next);
    return result;
}
}
