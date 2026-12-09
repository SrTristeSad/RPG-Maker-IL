#pragma once
#include <QColor>
#include <QImage>
#include <string>
#include <optional>
#include <vector>
#include <array>
#include <QByteArray>
#include <QString>
class QWidget;
namespace il::character {
// Each part may supply independently aligned walking, battle and portrait artwork.
enum class PartView { Walk, Battle, Portrait };
struct CustomPart {
    QString name;
    std::array<QByteArray,3> png;
    bool behind=false,visible=true;
    int opacity=100;
};
constexpr int maxCustomParts=8;
constexpr qsizetype maxCustomPartBytes=384*1024;
struct Design {
    int body=0,hair=0,outfit=0,accessory=0;
    int face=0,eyeStyle=0,mouth=0;
    QColor skin{0xe1,0xae,0x84},hairColor{0x49,0x2d,0x27},eyes{0x3b,0x68,0x85},clothes{0x3d,0x77,0x9d};
    std::vector<CustomPart> parts;
};
constexpr int frameWidth=32,frameHeight=48,battleFrameSize=64;
enum class Expression { Neutral, Happy, Angry, Sad, Surprised };
QImage renderSheet(const Design&);
QImage renderBattleSheet(const Design&);
std::string encodeBattleSheet(const Design&);
QImage renderPortrait(const Design&,Expression=Expression::Neutral);
std::string encodePortrait(const Design&,Expression=Expression::Neutral);
std::string encodeSheet(const Design&);
std::optional<Design> readDesign(const std::string& png);
// Changes the destination only if accepted; imported artwork is never decoded as a design.
bool edit(QWidget* parent,std::string& png,std::string* battlePng=nullptr);
bool smokeTest();
}
