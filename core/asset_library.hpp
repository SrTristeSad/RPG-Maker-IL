#pragma once
#include "map_tilesets.hpp"
#include <cstddef>
#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

namespace il {
struct ProjectDocument;
constexpr std::size_t maxArtLibraries=64,maxArtAssets=4096,maxArtLicenseFile=64*1024,maxArtCreditBytes=256*1024;
struct ArtLicenseFile {
    std::string name,bytes;
    bool operator==(const ArtLicenseFile& other) const {return name==other.name&&bytes==other.bytes;}
};
struct ArtCredit {
    std::string id,name,author,license,sourceUrl,archiveHash;
    std::vector<ArtLicenseFile> documents;
    bool operator==(const ArtCredit& other) const {
        return id==other.id&&name==other.name&&author==other.author&&license==other.license&&
               sourceUrl==other.sourceUrl&&archiveHash==other.archiveHash&&documents==other.documents;
    }
};
enum class ArtType { Tileset,Character,Picture,Iconset,Windowskin,Enemy,Animation };
enum class ArtCollisionKind { Ground, Wall, Shallow, Deep, Waterfall, NoLanding };
struct ArtCollisionPreset { int index=0; ArtCollisionKind kind=ArtCollisionKind::Ground; };
struct ArtAsset {
    std::string path;
    ArtType type=ArtType::Picture;
    int width=0,height=0;
    std::size_t bytes=0;
    std::string slot;
    int columns=1,rows=1,frames=1,fps=10;
    std::vector<ArtCollisionPreset> collisionPresets;
};
struct ArtLibrary {
    std::filesystem::path root;
    ArtCredit credit;
    std::vector<ArtAsset> assets;
};
enum class ArtTarget { Tileset,Player,Actor,Picture,Iconset,Windowskin,Enemy,Animation };
void validateArtCredits(const std::vector<ArtCredit>& credits);
// B-E accepts any of slots 0–3; A1–A5 accept exactly their named slot.
std::vector<int> artTilesetDestinations(std::string_view slot);
TileId artPresetTileId(const ArtAsset&,int destination,int index);
void validateArtCollisionPresets(const ArtAsset&);
void validateArtAsset(const ArtAsset&,std::string_view png);
bool validArtPath(std::string_view path);
ArtLibrary loadArtLibrary(const std::filesystem::path& folder);
std::vector<ArtLibrary> discoverArtLibraries(const std::filesystem::path& folder);
std::string readArtAsset(const ArtLibrary&,const ArtAsset&);
// Transactional import. For Tileset destination is the existing slot index; for Actor it is an actor ID.
// Returns the imported slot/record ID (0 for the player); full image decoding is an editor responsibility.
int importArtAsset(ProjectDocument&,const ArtLibrary&,const ArtAsset&,std::string png,
                   ArtTarget,int destination=0,bool replace=false,TilesetId profile=defaultTilesetId,bool applyCollisionPresets=false);
}
