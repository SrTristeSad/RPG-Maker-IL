#include "project_io.hpp"
#include "asset_library.hpp"
#include "autotile.hpp"
#include <QFile>
#include <QFileInfo>
#include <QCoreApplication>
#include <QImage>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTemporaryDir>
#include <QDir>
#include <iostream>
#include <set>
#include <stdexcept>
#define CHECK(e) do {if(!(e)){std::cerr<<"Failed at line "<<__LINE__<<'\n';return 1;}}while(false)

int main(int argc,char** argv) {
    QCoreApplication app(argc,argv);
    CHECK(argc==2);
    QFile fixture(QString::fromUtf8(argv[1]));
    CHECK(fixture.open(QIODevice::ReadOnly));
    const auto data=QJsonDocument::fromJson(fixture.readAll());
    CHECK(data.isObject());
    QTemporaryDir temp;
    CHECK(temp.isValid());
    const auto files=data.object();
    for(auto i=files.begin();i!=files.end();++i) {
        CHECK(!i.key().contains("..")&&!i.key().startsWith('/')&&!i.key().contains('\\'));
        const auto path=QDir(temp.path()).filePath(i.key());
        CHECK(QDir().mkpath(QFileInfo(path).absolutePath()));
        QFile f(path);
        CHECK(f.open(QIODevice::WriteOnly));
        const auto bytes=QByteArray::fromBase64(i.value().toString().toLatin1());
        CHECK(!bytes.isEmpty()&&f.write(bytes)==bytes.size());
    }
#ifdef _WIN32
    const std::filesystem::path folder(temp.path().toStdWString());
#else
    const std::filesystem::path folder(temp.path().toStdString());
#endif
    auto libs=il::discoverArtLibraries(folder);
    CHECK(libs.size()==3);
    il::ProjectDocument doc{il::Project{"Converted art",5,5},il::MapGrid(5,5)};
    int sheetCount=0,animationCount=0;
    for(const auto& lib:libs)for(const auto& asset:lib.assets) {
        auto bytes=il::readArtAsset(lib,asset);
        const auto image=QImage::fromData(reinterpret_cast<const uchar*>(bytes.data()),static_cast<int>(bytes.size()),"PNG");
        CHECK(!image.isNull()&&image.width()==asset.width&&image.height()==asset.height);
        if(asset.type==il::ArtType::Tileset) {
            const auto dest=il::artTilesetDestinations(asset.slot).front();
            il::importArtAsset(doc,lib,asset,std::move(bytes),il::ArtTarget::Tileset,dest,false,il::defaultTilesetId,true);
            ++sheetCount;
            CHECK(!asset.collisionPresets.empty());
            if(asset.slot=="A1") {
                // All three real frame images for each selected lake/fall exist
                // and change their pixel content, not only their coordinates.
                for(int k:{0,4,5,6,7,13}) {
                    const auto id=il::a1TileBase+k;
                    const auto a=il::a1SourceRects(id,255,0),b=il::a1SourceRects(id,255,1),c=il::a1SourceRects(id,255,2);
                    bool changes01=false,changes12=false;
                    for(int q=0;q<4;++q) {
                        auto part=[&](const il::PixelRect& r){return image.copy(r.x,r.y,r.width,r.height);};
                        changes01|=part(a[q])!=part(b[q]);changes12|=part(b[q])!=part(c[q]);
                    }
                    CHECK(changes01&&changes12);
                }
            } else {
                const int expected=asset.slot=="A2"?13:asset.slot=="A3"?4:8;
                const auto base=asset.slot=="A2"?il::a2TileBase:asset.slot=="A3"?il::a3TileBase:il::a4TileBase;
                const auto count=asset.slot=="A2"?il::a2TileCount:asset.slot=="A3"?il::a3TileCount:il::a4TileCount;
                int nonempty=0;
                for(int k=0;k<count;++k) {
                    auto r=il::autotileBlockBounds(base+k);
                    bool visible=false;
                    for(int y=r.y;y<r.y+r.height&&!visible;++y)for(int x=r.x;x<r.x+r.width;++x)
                        if(image.pixelColor(x,y).alpha()){visible=true;break;}
                    if(visible)++nonempty;
                }
                CHECK(nonempty==expected);
            }
        } else {
            CHECK(asset.type==il::ArtType::Animation);
            CHECK(asset.frames==asset.columns&&asset.rows==1);
            il::importArtAsset(doc,lib,asset,std::move(bytes),il::ArtTarget::Animation);
            ++animationCount;
        }
    }
    CHECK(sheetCount==4&&animationCount==5&&doc.artCredits.size()==3);
    CHECK(doc.properties.entries().size()==30);
    CHECK(il::navigationType(doc.properties.flags(il::a1TileBase))==il::Navigation::Shallow);
    CHECK(il::navigationType(doc.properties.flags(il::a1TileBase+5))==il::Navigation::Waterfall);
    CHECK(il::navigationType(doc.properties.flags(il::a2TileBase+10))==il::Navigation::Dry);
    CHECK(il::navigationType(doc.properties.flags(il::a2TileBase+12))==il::Navigation::Shallow);
    CHECK(doc.properties.flags(il::a2TileBase+8)==0);
    CHECK((doc.properties.flags(il::a3TileBase)&il::blockAll)==il::blockAll);
    CHECK((doc.properties.flags(il::a4TileBase+8)&il::blockAll)==il::blockAll);
    doc.map.setTile(0,0,0,il::a2TileBase);
    doc.map.setTile(1,0,0,il::a1TileBase);
    doc.map.setTile(2,0,0,il::a1TileBase+5);
    CHECK(il::tilePassable(doc.map,doc.properties,0,0,il::Direction::Right));
    CHECK(!il::canStep(doc.map,doc.properties,0,0,il::Direction::Right));
    CHECK(il::vehicleTerrain(il::VehicleKind::Boat,doc.map,doc.properties,{1,0}));
    CHECK(!il::vehicleTerrain(il::VehicleKind::Ship,doc.map,doc.properties,{2,0}));
    std::multiset<int> frameCounts;
    for(const auto& a:doc.database.animations)frameCounts.insert(a.frames);
    CHECK((frameCounts==std::multiset<int>{3,4,4,5,5}));
    auto reopened=il::decodeProject(il::encodeProject(doc));
    CHECK(reopened.artCredits==doc.artCredits&&reopened.sheets==doc.sheets&&reopened.database.animations.size()==5&&reopened.properties.entries()==doc.properties.entries());
    std::cout<<"Converted art PNGs, actual animation frames, import and license round-trip passed\n";
}
