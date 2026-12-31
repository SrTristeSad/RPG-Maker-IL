#include "project_io.hpp"
#include <nlohmann/json.hpp>
#include <array>
#include <cstdint>
#include <fstream>
#include <limits>
#include <random>
#include <stdexcept>
#include <system_error>
#include <utility>

namespace il {
namespace {
using Json = nlohmann::json;
constexpr std::size_t maxBytes = 24 * 1024 * 1024;
constexpr std::size_t maxTitleBytes = 4096;

std::uint64_t integer(const Json& value, std::uint64_t max) {
    if (!value.is_number_integer())
        throw std::invalid_argument("Expected integer");
    if (!value.is_number_unsigned() && value.get<std::int64_t>() < 0)
        throw std::invalid_argument("Negative integer");
    const auto result = value.get<std::uint64_t>();
    if (result > max) throw std::invalid_argument("Integer outside supported range");
    return result;
}

std::string toHex(std::string_view bytes) {
    constexpr char digits[]="0123456789abcdef";
    std::string result;
    result.reserve(bytes.size()*2);
    for (unsigned char b:bytes) { result+=digits[b>>4]; result+=digits[b&15]; }
    return result;
}
std::string fromHex(std::string_view hex,std::size_t limit=maxTilesetBytes) {
    if (hex.size()%2 || hex.size()>limit*2)
        throw std::invalid_argument("Invalid encoded PNG size");
    auto digit=[](char c)->unsigned {
        if (c>='0' && c<='9') return c-'0';
        if (c>='a' && c<='f') return c-'a'+10;
        throw std::invalid_argument("Invalid PNG encoding");
    };
    std::string bytes;
    bytes.reserve(hex.size()/2);
    for (std::size_t i=0;i<hex.size();i+=2)
        bytes+=static_cast<char>((digit(hex[i])<<4)|digit(hex[i+1]));
    return bytes;
}

void validateDocument(const ProjectDocument& d) {
    validateArtCredits(d.artCredits);
    validateMapTilesets(d);
    const auto infos=mapInfos(d);
    validateMapCatalog(infos,d.nextMapId);
    validateEvents(d.events,infos,d.commonEvents);
    validateDatabase(d.database);
    validateRpgReferences(d);
    if(d.playerStart) {
        const auto& start=*d.playerStart;
        bool valid=false;
        for(const auto& map:infos)
            if(map.id==start.map && start.cell.x>=0 && start.cell.y>=0 &&
                start.cell.x<map.width && start.cell.y<map.height) valid=true;
        if(!valid) throw std::invalid_argument("Invalid player start");
    }
    if(!d.characterPng.empty()) characterSheetSize(d.characterPng);
    const auto error = validate(d.project);
    if (!error.empty()) throw std::invalid_argument(error);
    if (d.project.title.size() > maxTitleBytes)
        throw std::invalid_argument("Project title is too long");
    if (d.project.width != d.map.width() || d.project.height != d.map.height())
        throw std::invalid_argument("Project and map dimensions do not match");
}

Json encodeMap(const MapGrid& map) {
    Json layers=Json::array();
    for(int z=0;z<MapGrid::layerCount;++z) {
        Json tiles=Json::array();
        for(int y=0;y<map.height();++y) for(int x=0;x<map.width();++x)
            tiles.push_back(map.tile(x,y,z));
        layers.push_back(std::move(tiles));
    }
    Json regions=Json::array(),shadows=Json::array();
    for(int y=0;y<map.height();++y) for(int x=0;x<map.width();++x) {
        regions.push_back(map.region(x,y));shadows.push_back(map.shadowOverride(x,y));
    }
    return Json{{"width",map.width()},{"height",map.height()},{"layers",std::move(layers)},
                {"regions",std::move(regions)},{"shadows",std::move(shadows)}};
}
MapGrid decodeMap(const Json& root,int width,int height) {
    MapGrid map(width,height);
    const auto& layers=root.at("layers");
    const auto count=static_cast<std::size_t>(width)*height;
    if(!layers.is_array() || layers.size()!=MapGrid::layerCount)
        throw std::invalid_argument("Expected four tile layers");
    for(int z=0;z<MapGrid::layerCount;++z) {
        const auto& layer=layers.at(z);
        if(!layer.is_array() || layer.size()!=count) throw std::invalid_argument("Invalid layer length");
        for(std::size_t i=0;i<count;++i)
            map.setTile(static_cast<int>(i%width),static_cast<int>(i/width),z,
                        static_cast<TileId>(integer(layer.at(i),std::numeric_limits<TileId>::max())));
    }
    const auto readChannel=[&](const char* key,int channel,TileId max) {
        if(!root.contains(key)) return;
        const auto& values=root.at(key);
        if(!values.is_array() || values.size()!=count) throw std::invalid_argument("Invalid map metadata length");
        for(std::size_t i=0;i<count;++i)
            map.setChannel(static_cast<int>(i%width),static_cast<int>(i/width),channel,
                           static_cast<TileId>(integer(values.at(i),max)));
    };
    readChannel("regions",MapGrid::regionChannel,255);
    readChannel("shadows",MapGrid::shadowChannel,MapGrid::autoShadow);
    return map;
}
struct TempDirectory {
    std::filesystem::path path;
    ~TempDirectory() {
        if (!path.empty()) {
            std::error_code ec;
            std::filesystem::remove_all(path, ec);
        }
    }
    TempDirectory(const TempDirectory&) = delete;
    TempDirectory& operator=(const TempDirectory&) = delete;
    explicit TempDirectory(const std::filesystem::path& parent) {
        std::random_device random;
        for (int attempt = 0; attempt < 32; ++attempt) {
            auto candidate = parent / (".il-save-" + std::to_string(random()) + "-" + std::to_string(random()));
            std::error_code ec;
            if (std::filesystem::create_directory(candidate, ec)) {
                path = std::move(candidate);
                return;
            }
            if (ec && ec != std::errc::file_exists)
                throw std::filesystem::filesystem_error("Cannot create temporary directory",candidate,ec);
        }
        throw std::runtime_error("Cannot allocate unique temporary directory");
    }
};
}

std::vector<MapInfo> mapInfos(const ProjectDocument& d) {
    std::vector<MapInfo> result{{initialMapId,0,d.initialMapName,d.map.width(),d.map.height()}};
    for(const auto& m:d.maps) result.push_back({m.id,m.parent,m.name,m.grid.width(),m.grid.height()});
    return result;
}

std::string encodeProject(const ProjectDocument& d) {
    validateDocument(d);
    Json root=encodeMap(d.map);
    root["format"]="rpg-maker-il";
    root["version"]=d.project.schemaVersion;
    root["title"]=d.project.title;
    root["tileSize"]=d.project.tileSize;
    root["initialMapName"]=d.initialMapName;
    root["nextMapId"]=d.nextMapId;
    Json maps=Json::array();
    for(const auto& map:d.maps) {
        auto record=encodeMap(map.grid);
        record["id"]=map.id;record["parent"]=map.parent;record["name"]=map.name;
        maps.push_back(std::move(record));
    }
    root["maps"]=std::move(maps);
    Json sheets=Json::array();
    for (std::size_t i=0;i<a2SheetSlot;++i) sheets.push_back(toHex(d.sheets[i]));
    if (!d.sheets[a2SheetSlot].empty()) root["a2Tileset"]=toHex(d.sheets[a2SheetSlot]);
    if (!d.sheets[a1SheetSlot].empty()) root["a1Tileset"]=toHex(d.sheets[a1SheetSlot]);
    if (!d.sheets[a3SheetSlot].empty()) root["a3Tileset"]=toHex(d.sheets[a3SheetSlot]);
    if (!d.sheets[a4SheetSlot].empty()) root["a4Tileset"]=toHex(d.sheets[a4SheetSlot]);
    if (!d.sheets[a5SheetSlot].empty()) root["a5Tileset"]=toHex(d.sheets[a5SheetSlot]);
    root["tilesets"]=std::move(sheets);
    Json properties=Json::array();
    for(const auto& entry:d.properties.entries())
        properties.push_back(Json::array({entry.first,entry.second}));
    root["tileProperties"]=std::move(properties);
    if(!d.tilesetProfiles.empty()){
        Json profiles=Json::array();
        for(const auto& p:d.tilesetProfiles){
            Json images=Json::array(),flags=Json::array();
            for(const auto& png:p.sheets)images.push_back(toHex(png));
            for(const auto& entry:p.properties.entries())flags.push_back(Json::array({entry.first,entry.second}));
            profiles.push_back(Json{{"id",p.id},{"name",p.name},{"sheets",std::move(images)},{"properties",std::move(flags)}});
        }
        root["tilesetProfiles"]=std::move(profiles);
    }
    if(!d.mapTilesets.empty()){
        Json assignments=Json::array();
        for(const auto& [map,id]:d.mapTilesets)assignments.push_back(Json::array({map,id}));
        root["mapTilesets"]=std::move(assignments);
    }
    if(d.playerStart) root["playerStart"]=Json::array({d.playerStart->map,d.playerStart->cell.x,d.playerStart->cell.y});
    if(!d.characterPng.empty()) root["characterPng"]=toHex(d.characterPng);
    Json events=Json::array();
    for(const auto& e:d.events){
        Json record={{"id",e.id},{"map",e.map},{"x",e.cell.x},{"y",e.cell.y},{"name",e.name},
                     {"trigger",static_cast<int>(e.trigger)},{"solid",e.solid},{"message",e.message}};
        if(e.transfer)record["transfer"]=Json::array({e.transfer->map,e.transfer->cell.x,e.transfer->cell.y});
        if(!e.pages.empty()){
            Json pages=Json::array();
            for(const auto& page:e.pages){
                Json commands=Json::array();
                for(const auto& command:page.commands){
                    Json item={{"kind",static_cast<int>(command.kind)},{"text",command.text},{"index",command.index},{"value",command.value}};
                    if(command.extra)item["extra"]=command.extra;
                    if(command.kind==CommandKind::IfGameData||command.kind==CommandKind::ReadGameData){
                        const auto& q=command.gameData;
                        item["gameData"]=Json::array({static_cast<int>(q.kind),q.id,q.detail,q.includeEquipped});
                    }
                    if(command.kind==CommandKind::ControlVariables||command.kind==CommandKind::IfCompare||command.kind==CommandKind::IfGameData){
                        const auto& v=command.variable;
                        item["variable"]=Json::array({v.operation,static_cast<int>(v.source),v.operand,v.upper,v.last});
                    }
                    if(command.kind==CommandKind::Text){const auto& o=command.dialogue;item["dialogue"]=Json{{"speaker",o.speaker},{"portrait",o.portrait},{"position",o.position},{"background",o.background},{"speed",o.speed},{"color",o.color}};}
                    if(command.kind==CommandKind::SetMoveRoute)item["routeMotionMs"]=command.routeMotionMs;
                    if(command.kind>=CommandKind::ScrollMap && command.kind<=CommandKind::ShowAnimation)item["effectMs"]=command.effectMs;
                    if(command.kind>=CommandKind::ShowPicture && command.kind<=CommandKind::ErasePicture){
                        const auto& p=command.picture;
                        item["picture"]=Json::array({p.asset,p.x,p.y,p.scaleX,p.scaleY,p.opacity,p.origin,p.rotation,p.tint,p.duration,p.wait});
                    }
                    if(command.target)item["target"]=Json::array({command.target->map,command.target->cell.x,command.target->cell.y});
                    if(!command.goods.empty()){Json goods=Json::array();for(const auto& g:command.goods)goods.push_back(Json::array({static_cast<int>(g.kind),g.id,g.price}));item["goods"]=std::move(goods);}
                    commands.push_back(std::move(item));
                }
                pages.push_back(Json{{"trigger",static_cast<int>(page.trigger)},{"solid",page.solid},{"switch",page.switchId},
                    {"variable",page.variableId},{"minimum",page.variableMin},{"selfSwitch",page.selfSwitch},{"route",page.route},{"routeInterval",page.routeInterval},{"repeatRoute",page.repeatRoute},{"skipBlocked",page.skipBlocked},{"movement",static_cast<int>(page.movement)},{"commands",std::move(commands)}});
                if(!page.spritePng.empty())pages.back()["spritePng"]=toHex(page.spritePng);
            }
            record["pages"]=std::move(pages);
        }
        events.push_back(std::move(record));
    }
    root["events"]=std::move(events);
    Json common=Json::array();
    for(const auto& e:d.commonEvents){
        Json commands=Json::array();
        for(const auto& command:e.commands){
            Json item={{"kind",static_cast<int>(command.kind)},{"text",command.text},{"index",command.index},{"value",command.value}};
                    if(command.extra)item["extra"]=command.extra;
                    if(command.kind==CommandKind::IfGameData||command.kind==CommandKind::ReadGameData){
                        const auto& q=command.gameData;
                        item["gameData"]=Json::array({static_cast<int>(q.kind),q.id,q.detail,q.includeEquipped});
                    }
                    if(command.kind==CommandKind::ControlVariables||command.kind==CommandKind::IfCompare||command.kind==CommandKind::IfGameData){
                        const auto& v=command.variable;
                        item["variable"]=Json::array({v.operation,static_cast<int>(v.source),v.operand,v.upper,v.last});
                    }
                    if(command.kind==CommandKind::Text){const auto& o=command.dialogue;item["dialogue"]=Json{{"speaker",o.speaker},{"portrait",o.portrait},{"position",o.position},{"background",o.background},{"speed",o.speed},{"color",o.color}};}
                    if(command.kind==CommandKind::SetMoveRoute)item["routeMotionMs"]=command.routeMotionMs;
                    if(command.kind>=CommandKind::ScrollMap && command.kind<=CommandKind::ShowAnimation)item["effectMs"]=command.effectMs;
                    if(command.kind>=CommandKind::ShowPicture && command.kind<=CommandKind::ErasePicture){
                        const auto& p=command.picture;
                        item["picture"]=Json::array({p.asset,p.x,p.y,p.scaleX,p.scaleY,p.opacity,p.origin,p.rotation,p.tint,p.duration,p.wait});
                    }
            if(command.target)item["target"]=Json::array({command.target->map,command.target->cell.x,command.target->cell.y});
                    if(!command.goods.empty()){Json goods=Json::array();for(const auto& g:command.goods)goods.push_back(Json::array({static_cast<int>(g.kind),g.id,g.price}));item["goods"]=std::move(goods);}
            commands.push_back(std::move(item));
        }
        common.push_back(Json{{"id",e.id},{"name",e.name},{"commands",std::move(commands)}});
    }
    root["commonEvents"]=std::move(common);
    const auto encodeCombat=[](const CombatTraits& c){
        Json rates=Json::array();for(const auto& rate:c.elements)rates.push_back(Json::array({rate.elementId,rate.percent}));
        return Json{{"hit",c.hit},{"evasion",c.evasion},{"critical",c.critical},{"elements",std::move(rates)}};
    };
    const auto encodeDamage=[](const DamageSettings& d){
        return Json{{"attackPercent",d.attackPercent},{"defensePercent",d.defensePercent},{"variance",d.variance},{"success",d.success},
            {"critical",d.critical},{"stateId",d.stateId},{"stateChance",d.stateChance},{"repeats",d.repeats},{"removeStateId",d.removeStateId}};
    };
    Json actors=Json::array(),classes=Json::array(),items=Json::array();
    for(const auto& a:d.database.actors)actors.push_back(Json{{"id",a.id},{"name",a.name},{"nickname",a.nickname},
        {"profile",a.profile},{"classId",a.classId},{"initialLevel",a.initialLevel},{"maxLevel",a.maxLevel},{"weaponId",a.weaponId},{"armorIds",a.armorIds},{"battleSpritePng",toHex(a.battleSpritePng)},{"characterPng",toHex(a.characterPng)}});
    for(const auto& c:d.database.classes){
        Json row={{"id",c.id},{"name",c.name},{"base",c.base},{"growth",c.growth},{"combat",encodeCombat(c.combat)}};
        if(c.learnings){Json list=Json::array();for(const auto& l:*c.learnings)list.push_back(Json::array({l.level,l.skillId}));row["learnings"]=std::move(list);}
        classes.push_back(std::move(row));
    }
    for(const auto& item:d.database.items)items.push_back(Json{{"id",item.id},{"name",item.name},{"description",item.description},
        {"icon",item.icon},{"price",item.price},{"consumable",item.consumable},{"scope",static_cast<int>(item.scope)},
        {"recoverHP",item.recoverHP},{"recoverMP",item.recoverMP}});
    Json skills=Json::array(),weapons=Json::array(),armors=Json::array();
    for(const auto& s:d.database.skills)skills.push_back(Json{{"id",s.id},{"name",s.name},{"description",s.description},{"icon",s.icon},
        {"mpCost",s.mpCost},{"tpCost",s.tpCost},{"power",s.power},{"scope",static_cast<int>(s.scope)},{"effect",static_cast<int>(s.effect)},{"elementId",s.elementId},{"animationId",s.animationId},{"damage",encodeDamage(s.damage)}});
    for(const auto& w:d.database.weapons)weapons.push_back(Json{{"id",w.id},{"name",w.name},{"description",w.description},{"icon",w.icon},{"price",w.price},{"bonus",w.bonus},{"typeId",w.typeId}});
    for(const auto& a:d.database.armors)armors.push_back(Json{{"id",a.id},{"name",a.name},{"description",a.description},{"icon",a.icon},{"price",a.price},{"bonus",a.bonus},{"slot",static_cast<int>(a.slot)},{"typeId",a.typeId}});
    Json enemies=Json::array(),troops=Json::array(),states=Json::array();
    for(const auto& e:d.database.enemies){
        Json drops=Json::array();for(const auto& drop:e.drops)drops.push_back(Json::array({static_cast<int>(drop.kind),drop.id,drop.denominator}));
        Json actions=Json::array();for(const auto& a:e.actions)actions.push_back(Json::array({a.skillId,a.rating,static_cast<int>(a.condition),a.threshold}));
        enemies.push_back(Json{{"id",e.id},{"name",e.name},{"parameters",e.parameters},{"exp",e.exp},{"gold",e.gold},{"skills",e.skills},{"drops",std::move(drops)},{"combat",encodeCombat(e.combat)},{"actions",std::move(actions)},{"battleSpritePng",toHex(e.battleSpritePng)}});
    }
    for(const auto& troop:d.database.troops){
        Json members=Json::array();for(const auto& m:troop.members)members.push_back(Json::array({m.enemyId,m.x,m.y,m.hidden}));
        troops.push_back(Json{{"id",troop.id},{"name",troop.name},{"members",std::move(members)}});
    }
    for(const auto& s:d.database.states)states.push_back(Json{{"id",s.id},{"name",s.name},{"icon",s.icon},{"priority",s.priority},
        {"restriction",static_cast<int>(s.restriction)},{"minTurns",s.minTurns},{"maxTurns",s.maxTurns},{"removeAtBattleEnd",s.removeAtBattleEnd},{"rates",s.rates},{"hpRegen",s.hpRegen},{"mpRegen",s.mpRegen}});
    if(d.startingParty)root["startingParty"]=*d.startingParty;
    Json audio=Json::array();
    for(const auto& clip:d.audio.clips)audio.push_back(Json{{"id",clip.id},{"name",clip.name},{"wav",toHex(clip.wav)}});
    root["audio"]=Json{{"clips",std::move(audio)},{"sceneMusic",d.audio.sceneMusic}};
    Json pictures=Json::array();
    for(const auto& p:d.pictures)pictures.push_back(Json{{"id",p.id},{"name",p.name},{"png",toHex(p.png)}});
    root["pictures"]=std::move(pictures);
    Json vehicles=Json::array();
    for(const auto& v:d.vehicles)vehicles.push_back(Json{{"kind",static_cast<int>(v.kind)},{"map",v.start.map},{"x",v.start.cell.x},{"y",v.start.cell.y},{"png",toHex(v.png)},{"motionMs",v.motionMs}});
    root["vehicles"]=std::move(vehicles);
    Json encounters=Json::array();
    for(const auto& table:d.encounters){
        Json entries=Json::array();
        for(const auto& e:table.entries)entries.push_back(Json::array({e.troopId,e.region,e.weight}));
        encounters.push_back(Json{{"map",table.map},{"steps",table.steps},{"entries",std::move(entries)}});
    }
    root["encounters"]=std::move(encounters);
    root["database"]=Json{{"actors",std::move(actors)},{"classes",std::move(classes)},{"items",std::move(items)},
        {"skills",std::move(skills)},{"weapons",std::move(weapons)},{"armors",std::move(armors)},
        {"enemies",std::move(enemies)},{"troops",std::move(troops)},{"states",std::move(states)}};
    Json animations=Json::array();
    for(const auto& a:d.database.animations)animations.push_back(Json{{"id",a.id},{"name",a.name},{"png",toHex(a.png)},
        {"columns",a.columns},{"rows",a.rows},{"frames",a.frames},{"fps",a.fps}});
    root["database"]["animations"]=std::move(animations);
    const auto encodeTypes=[](const std::vector<TypeRecord>& types){
        Json rows=Json::array();for(const auto& t:types)rows.push_back(Json{{"id",t.id},{"name",t.name}});return rows;
    };
    root["database"]["types"]=Json{{"elements",encodeTypes(d.database.elements)},{"weapons",encodeTypes(d.database.weaponTypes)},{"armors",encodeTypes(d.database.armorTypes)}};
    root["database"]["system"]=Json{{"startingGold",d.database.system.startingGold},{"encountersEnabled",d.database.system.encountersEnabled},
        {"showEnemyHP",d.database.system.showEnemyHP},{"agilityOrder",d.database.system.agilityOrder},{"sideView",d.database.system.sideView},{"battlebackPng",toHex(d.database.system.battlebackPng)},{"terms",d.database.system.terms},{"showFollowers",d.database.system.showFollowers},{"dialogueFont",d.database.system.dialogueFont},{"dialogueFontPx",d.database.system.dialogueFontPx},{"windowskin",d.database.system.windowskin},{"iconset",d.database.system.iconset}};
    if(!d.artCredits.empty()) {
        Json credits=Json::array();
        for(const auto& c:d.artCredits) {
            Json docs=Json::array();
            for(const auto& f:c.documents)docs.push_back(Json{{"name",f.name},{"bytes",toHex(f.bytes)}});
            credits.push_back(Json{{"id",c.id},{"name",c.name},{"author",c.author},{"license",c.license},
                {"sourceUrl",c.sourceUrl},{"archiveHash",c.archiveHash},{"documents",std::move(docs)}});
        }
        root["artCredits"]=std::move(credits);
    }
    auto result = root.dump();
    if (result.size() > maxBytes) throw std::invalid_argument("Project document is too large");
    return result;
}

ProjectDocument decodeProject(std::string_view text) {
    if (text.size() > maxBytes) throw std::invalid_argument("Project document is too large");
    const auto depthLimit = [](int depth, Json::parse_event_t, Json&) {
        if (depth > 12) throw std::invalid_argument("Project nesting is too deep");
        return true;
    };
    const auto root = Json::parse(text.begin(),text.end(),depthLimit);
    if (!root.is_object() || root.at("format") != "rpg-maker-il")
        throw std::invalid_argument("Unknown project format");
    Project p;
    p.schemaVersion = static_cast<int>(integer(root.at("version"),1));
    p.title = root.at("title").get<std::string>();
    p.width = static_cast<int>(integer(root.at("width"),MapGrid::maxDimension));
    p.height = static_cast<int>(integer(root.at("height"),MapGrid::maxDimension));
    p.tileSize = static_cast<int>(integer(root.at("tileSize"),48));
    const auto error = validate(p);
    if (!error.empty() || p.title.size() > maxTitleBytes)
        throw std::invalid_argument(error.empty() ? "Project title is too long" : error);
    auto map=decodeMap(root,p.width,p.height);
    TilesetSheets sheets{};
    if (root.contains("tilesets")) {
        const auto& encoded=root.at("tilesets");
        if (!encoded.is_array() || encoded.size()!=a2SheetSlot)
            throw std::invalid_argument("Expected four tileset slots");
        for (std::size_t i=0;i<a2SheetSlot;++i)
            sheets[i]=fromHex(encoded.at(i).get_ref<const std::string&>());
    }
    if (root.contains("a2Tileset")) sheets[a2SheetSlot]=fromHex(root.at("a2Tileset").get_ref<const std::string&>());
    if (root.contains("a1Tileset")) sheets[a1SheetSlot]=fromHex(root.at("a1Tileset").get_ref<const std::string&>());
    if (root.contains("a3Tileset")) sheets[a3SheetSlot]=fromHex(root.at("a3Tileset").get_ref<const std::string&>());
    if (root.contains("a4Tileset")) sheets[a4SheetSlot]=fromHex(root.at("a4Tileset").get_ref<const std::string&>());
    if (root.contains("a5Tileset")) sheets[a5SheetSlot]=fromHex(root.at("a5Tileset").get_ref<const std::string&>());
    validateSheets(sheets);
    TileProperties properties;
    if (root.contains("tileProperties")) {
        const auto& records=root.at("tileProperties");
        if (!records.is_array() || records.size()>maxTileProperties)
            throw std::invalid_argument("Invalid tile properties list");
        std::map<TileId,bool> seen;
        for(const auto& entry:records) {
            if(!entry.is_array() || entry.size()!=2)
                throw std::invalid_argument("Invalid tile property record");
            const auto id=static_cast<TileId>(integer(entry.at(0),std::numeric_limits<TileId>::max()));
            const auto flags=static_cast<TileFlags>(integer(entry.at(1),std::numeric_limits<TileFlags>::max()));
            if(!seen.emplace(id,true).second) throw std::invalid_argument("Duplicate tile property");
            properties.set(id,flags);
        }
    }
    ProjectDocument result{std::move(p),std::move(map),std::move(sheets),std::move(properties)};
    if(root.contains("initialMapName")) result.initialMapName=root.at("initialMapName").get<std::string>();
    if(root.contains("nextMapId")) result.nextMapId=static_cast<MapId>(integer(root.at("nextMapId"),maxMapId+1));
    if(root.contains("maps")) {
        const auto& maps=root.at("maps");
        if(!maps.is_array() || maps.size()>=maxMapCount) throw std::invalid_argument("Invalid map list");
        auto infos=mapInfos(result);
        for(const auto& record:maps) {
            infos.push_back({
                static_cast<MapId>(integer(record.at("id"),maxMapId)),
                static_cast<MapId>(integer(record.at("parent"),maxMapId)),
                record.at("name").get<std::string>(),
                static_cast<int>(integer(record.at("width"),MapGrid::maxDimension)),
                static_cast<int>(integer(record.at("height"),MapGrid::maxDimension))});
        }
        validateMapCatalog(infos,result.nextMapId);
        for(std::size_t i=0;i<maps.size();++i) {
            const auto& info=infos[i+1];
            result.maps.push_back({info.id,info.parent,info.name,decodeMap(maps.at(i),info.width,info.height)});
        }
    }
    if(root.contains("tilesetProfiles")){
        const auto& profiles=root.at("tilesetProfiles");
        if(!profiles.is_array()||profiles.size()>maxTilesetProfiles)throw std::invalid_argument("Invalid tileset profile list");
        std::size_t total=0;
        for(const auto& png:result.sheets)total+=png.size();
        for(const auto& record:profiles){
            TilesetProfile profile;
            profile.id=static_cast<TilesetId>(integer(record.at("id"),maxTilesetId));
            profile.name=record.at("name").get<std::string>();
            const auto& images=record.at("sheets");
            if(!images.is_array()||images.size()!=profile.sheets.size())throw std::invalid_argument("Invalid profile sheets");
            for(std::size_t i=0;i<profile.sheets.size();++i){
                auto png=fromHex(images.at(i).get_ref<const std::string&>());
                if(png.size()>maxProjectTilesetBytes-total)throw std::invalid_argument("Project tileset byte budget exceeded");
                total+=png.size();profile.sheets[i]=std::move(png);
            }
            const auto& props=record.at("properties");
            if(!props.is_array()||props.size()>maxTileProperties)throw std::invalid_argument("Invalid profile tile properties");
            std::map<TileId,bool> seen;
            for(const auto& entry:props){
                if(!entry.is_array()||entry.size()!=2)throw std::invalid_argument("Invalid profile property");
                const auto id=static_cast<TileId>(integer(entry.at(0),std::numeric_limits<TileId>::max()));
                const auto flags=static_cast<TileFlags>(integer(entry.at(1),std::numeric_limits<TileFlags>::max()));
                if(!seen.emplace(id,true).second)throw std::invalid_argument("Duplicate profile property");
                profile.properties.set(id,flags);
            }
            result.tilesetProfiles.push_back(std::move(profile));
        }
    }
    if(root.contains("mapTilesets")){
        const auto& assignments=root.at("mapTilesets");
        if(!assignments.is_array()||assignments.size()>maxMapCount)throw std::invalid_argument("Invalid map assignment list");
        for(const auto& entry:assignments){
            if(!entry.is_array()||entry.size()!=2)throw std::invalid_argument("Invalid map tileset assignment");
            const auto map=static_cast<MapId>(integer(entry.at(0),maxMapId));
            const auto id=static_cast<TilesetId>(integer(entry.at(1),maxTilesetId));
            if(!result.mapTilesets.emplace(map,id).second)throw std::invalid_argument("Duplicate map tileset assignment");
        }
    }
    validateMapTilesets(result);
    if(root.contains("playerStart")) {
        const auto& start=root.at("playerStart");
        if(!start.is_array() || start.size()!=3) throw std::invalid_argument("Invalid player start");
        result.playerStart=PlayerStart{static_cast<MapId>(integer(start.at(0),maxMapId)),
            {static_cast<int>(integer(start.at(1),MapGrid::maxDimension-1)),static_cast<int>(integer(start.at(2),MapGrid::maxDimension-1))}};
    }
    if(root.contains("characterPng")) result.characterPng=fromHex(root.at("characterPng").get_ref<const std::string&>());
            const auto signedNumber=[](const Json& v){
                if(!v.is_number_integer())throw std::invalid_argument("Expected game integer");
                if(v.is_number_unsigned() && v.get<std::uint64_t>()>maxGameNumber)throw std::invalid_argument("Game integer out of range");
                const auto n=v.get<std::int64_t>();
                if(n < -maxGameNumber || n>maxGameNumber)throw std::invalid_argument("Game integer out of range");
                return static_cast<int>(n);
            };
    const auto readCommands=[&](const Json& commands){
        if(!commands.is_array() || commands.size()>maxEventCommands)throw std::invalid_argument("Invalid event commands");
        std::vector<EventCommand> result;
        for(const auto& c:commands){
            EventCommand command;
            command.kind=static_cast<CommandKind>(integer(c.at("kind"),static_cast<int>(CommandKind::ReadGameData)));
            command.text=c.at("text").get<std::string>();
            command.index=static_cast<int>(integer(c.at("index"),maxGameValues));command.value=signedNumber(c.at("value"));if(c.contains("extra"))command.extra=static_cast<int>(integer(c.at("extra"),4));
            if(command.kind==CommandKind::IfGameData||command.kind==CommandKind::ReadGameData){
                const auto& q=c.at("gameData");
                if(!q.is_array()||q.size()!=4||!q.at(3).is_boolean())throw std::invalid_argument("Invalid game data query");
                command.gameData={static_cast<GameDataKind>(integer(q.at(0),14)),
                    static_cast<int>(integer(q.at(1),maxGameValues)),static_cast<int>(integer(q.at(2),maxGameValues)),q.at(3).get<bool>()};
            }
            if(command.kind==CommandKind::ControlVariables||command.kind==CommandKind::IfCompare||command.kind==CommandKind::IfGameData){
                const auto& v=c.at("variable");
                if(!v.is_array()||v.size()!=5)throw std::invalid_argument("Invalid variable options");
                command.variable={static_cast<int>(integer(v.at(0),5)),
                    static_cast<OperandSource>(integer(v.at(1),2)),signedNumber(v.at(2)),signedNumber(v.at(3)),
                    static_cast<int>(integer(v.at(4),maxGameValues))};
            }
            if(c.contains("dialogue")){
                const auto& o=c.at("dialogue");command.dialogue={o.at("speaker").get<std::string>(),
                    static_cast<int>(integer(o.at("portrait"),999)),static_cast<int>(integer(o.at("position"),2)),static_cast<int>(integer(o.at("background"),2)),
                    static_cast<int>(integer(o.at("speed"),200)),static_cast<int>(integer(o.at("color"),5))};
            }
            if(c.contains("effectMs"))command.effectMs=static_cast<int>(integer(c.at("effectMs"),60000));
            if(c.contains("routeMotionMs"))command.routeMotionMs=static_cast<int>(integer(c.at("routeMotionMs"),2000));
            if(c.contains("picture")){
                const auto& p=c.at("picture");if(!p.is_array()||p.size()!=11)throw std::invalid_argument("Invalid picture parameters");
                command.picture={signedNumber(p.at(0)),signedNumber(p.at(1)),signedNumber(p.at(2)),signedNumber(p.at(3)),signedNumber(p.at(4)),signedNumber(p.at(5)),signedNumber(p.at(6)),signedNumber(p.at(7)),signedNumber(p.at(8)),signedNumber(p.at(9)),signedNumber(p.at(10))};
            }
            if(c.contains("target")){
                const auto& tr=c.at("target");
                if(!tr.is_array()||tr.size()!=3)throw std::invalid_argument("Invalid command target");
                command.target=PlayerStart{static_cast<MapId>(integer(tr.at(0),maxMapId)),
                    {static_cast<int>(integer(tr.at(1),MapGrid::maxDimension-1)),static_cast<int>(integer(tr.at(2),MapGrid::maxDimension-1))}};
            }
            if(c.contains("goods")){
                const auto& goods=c.at("goods");if(!goods.is_array()||goods.size()>maxShopGoods)throw std::invalid_argument("Invalid shop goods");
                for(const auto& g:goods){
                    if(!g.is_array()||g.size()!=3)throw std::invalid_argument("Invalid shop record");
                    command.goods.push_back({static_cast<DropKind>(integer(g.at(0),2)),static_cast<RecordId>(integer(g.at(1),maxRecordId)),signedNumber(g.at(2))});
                }
            }
            result.push_back(std::move(command));
        }
        return result;
    };
    if(root.contains("commonEvents")){
        const auto& records=root.at("commonEvents");
        if(!records.is_array() || records.size()>maxCommonEvents)throw std::invalid_argument("Invalid common events list");
        for(const auto& record:records)result.commonEvents.push_back({
            static_cast<int>(integer(record.at("id"),maxGameValues)),record.at("name").get<std::string>(),readCommands(record.at("commands"))});
    }
    if(root.contains("events")){
        const auto& records=root.at("events");
        if(!records.is_array() || records.size()>maxEvents)throw std::invalid_argument("Invalid events list");
        for(const auto& record:records){
            MapEvent event{
                static_cast<EventId>(integer(record.at("id"),std::numeric_limits<EventId>::max())),
                static_cast<MapId>(integer(record.at("map"),maxMapId)),
                {static_cast<int>(integer(record.at("x"),MapGrid::maxDimension-1)),static_cast<int>(integer(record.at("y"),MapGrid::maxDimension-1))},
                record.at("name").get<std::string>(),
                static_cast<EventTrigger>(integer(record.at("trigger"),3)),
                record.at("solid").get<bool>(),record.at("message").get<std::string>(),{}};
            if(record.contains("transfer")){
                const auto& tr=record.at("transfer");
                if(!tr.is_array() || tr.size()!=3)throw std::invalid_argument("Invalid transfer");
                event.transfer=PlayerStart{static_cast<MapId>(integer(tr.at(0),maxMapId)),
                    {static_cast<int>(integer(tr.at(1),MapGrid::maxDimension-1)),static_cast<int>(integer(tr.at(2),MapGrid::maxDimension-1))}};
            }
            if(record.contains("pages")){
                const auto& pages=record.at("pages");
                if(!pages.is_array() || pages.empty() || pages.size()>maxEventPages)throw std::invalid_argument("Invalid event pages");
                for(const auto& p:pages){
                    EventPage page;
                    page.trigger=static_cast<EventTrigger>(integer(p.at("trigger"),3));page.solid=p.at("solid").get<bool>();
                    page.switchId=static_cast<int>(integer(p.at("switch"),maxGameValues));
                    page.variableId=static_cast<int>(integer(p.at("variable"),maxGameValues));
                    page.variableMin=signedNumber(p.at("minimum"));
                    if(p.contains("selfSwitch"))page.selfSwitch=static_cast<int>(integer(p.at("selfSwitch"),4));
                    if(p.contains("route"))page.route=p.at("route").get<std::string>();
                    if(p.contains("routeInterval"))page.routeInterval=static_cast<int>(integer(p.at("routeInterval"),60000));
                    if(p.contains("repeatRoute"))page.repeatRoute=p.at("repeatRoute").get<bool>();
                    if(p.contains("skipBlocked"))page.skipBlocked=p.at("skipBlocked").get<bool>();
                    if(p.contains("movement"))page.movement=static_cast<NpcMovement>(integer(p.at("movement"),2));
                    if(p.contains("spritePng"))page.spritePng=fromHex(p.at("spritePng").get_ref<const std::string&>());
                    page.commands=readCommands(p.at("commands"));
                    event.pages.push_back(std::move(page));
                }
            }
            result.events.push_back(std::move(event));
        }
    }
    if(root.contains("database")){
        const auto& db=root.at("database");
        if(!db.is_object())throw std::invalid_argument("Invalid database object");
        const auto readList=[&](const char* name)->const Json&{
            const auto& list=db.at(name);
            if(!list.is_array() || list.size()>maxRecordId)throw std::invalid_argument("Invalid database table");
            return list;
        };
        const auto id=[&](const Json& row,const char* key){return static_cast<RecordId>(integer(row.at(key),maxRecordId));};
        const auto number=[&](const Json& row,const char* key,int max){return static_cast<int>(integer(row.at(key),max));};
        const auto params=[&](const Json& row,const char* key){
            const auto& list=row.at(key);Parameters values{};
            if(!list.is_array() || list.size()!=values.size())throw std::invalid_argument("Expected eight parameters");
            for(std::size_t i=0;i<values.size();++i)values[i]=static_cast<int>(integer(list.at(i),maxParameter));
            return values;
        };
        const auto readCombat=[&](const Json& row){
            CombatTraits c;if(!row.contains("combat"))return c;const auto& v=row.at("combat");
            c.hit=number(v,"hit",100);c.evasion=number(v,"evasion",100);c.critical=number(v,"critical",100);
            const auto& rates=v.at("elements");if(!rates.is_array()||rates.size()>maxRecordId)throw std::invalid_argument("Invalid element rates");
            for(const auto& rate:rates){
                if(!rate.is_array()||rate.size()!=2)throw std::invalid_argument("Invalid element rate");
                c.elements.push_back({static_cast<RecordId>(integer(rate.at(0),maxRecordId)),static_cast<int>(integer(rate.at(1),1000))});
            }
            return c;
        };
        const auto readDamage=[&](const Json& row){
            DamageSettings d;if(!row.contains("damage"))return d;const auto& v=row.at("damage");
            d.attackPercent=number(v,"attackPercent",1000);d.defensePercent=number(v,"defensePercent",1000);
            d.variance=number(v,"variance",100);d.success=number(v,"success",100);d.critical=v.at("critical").get<bool>();
            d.stateId=id(v,"stateId");d.stateChance=number(v,"stateChance",100);
            if(v.contains("repeats"))d.repeats=number(v,"repeats",9);
            if(v.contains("removeStateId"))d.removeStateId=id(v,"removeStateId");return d;
        };
        for(const auto& row:readList("actors")){
            ActorRecord actor{
            id(row,"id"),row.at("name").get<std::string>(),row.at("nickname").get<std::string>(),row.at("profile").get<std::string>(),
            id(row,"classId"),number(row,"initialLevel",maxActorLevel),number(row,"maxLevel",maxActorLevel)};
            if(row.contains("weaponId"))actor.weaponId=id(row,"weaponId");
            if(row.contains("armorIds")){
                const auto& ids=row.at("armorIds");
                if(!ids.is_array()||ids.size()!=4)throw std::invalid_argument("Expected four armor slots");
                for(std::size_t i=0;i<4;++i)actor.armorIds[i]=static_cast<RecordId>(integer(ids.at(i),maxRecordId));
            }
            if(row.contains("battleSpritePng"))actor.battleSpritePng=fromHex(row.at("battleSpritePng").get_ref<const std::string&>());
            if(row.contains("characterPng"))actor.characterPng=fromHex(row.at("characterPng").get_ref<const std::string&>());
            result.database.actors.push_back(std::move(actor));
        }
        for(const auto& row:readList("classes")){
            ClassRecord klass{id(row,"id"),row.at("name").get<std::string>(),params(row,"base"),params(row,"growth")};
            if(row.contains("learnings")){
                const auto& list=row.at("learnings");
                if(!list.is_array() || list.size()>maxRecordId)throw std::invalid_argument("Invalid learnings");
                klass.learnings.emplace();
                for(const auto& l:list){
                    if(!l.is_array() || l.size()!=2)throw std::invalid_argument("Invalid learning");
                    klass.learnings->push_back({static_cast<int>(integer(l.at(0),maxActorLevel)),static_cast<RecordId>(integer(l.at(1),maxRecordId))});
                }
            }
            klass.combat=readCombat(row);result.database.classes.push_back(std::move(klass));
        }
        for(const auto& row:readList("items"))result.database.items.push_back({
            id(row,"id"),row.at("name").get<std::string>(),row.at("description").get<std::string>(),number(row,"icon",65535),
            number(row,"price",maxItemPrice),row.at("consumable").get<bool>(),static_cast<ItemScope>(number(row,"scope",2)),
            number(row,"recoverHP",maxParameter),number(row,"recoverMP",maxParameter)});
        const auto bonus=[&](const Json& row){
            const auto& list=row.at("bonus");Parameters values{};
            if(!list.is_array()||list.size()!=8)throw std::invalid_argument("Expected eight equipment bonuses");
            for(std::size_t i=0;i<8;++i){
                const auto& v=list.at(i);
                if(!v.is_number_integer() || (v.is_number_unsigned() && v.get<std::uint64_t>()>maxParameter))throw std::invalid_argument("Invalid equipment bonus");
                const auto n=v.get<std::int64_t>();if(n < -maxParameter || n>maxParameter)throw std::invalid_argument("Invalid equipment bonus");
                values[i]=static_cast<int>(n);
            }
            return values;
        };
        if(db.contains("skills"))for(const auto& row:readList("skills"))result.database.skills.push_back({
            id(row,"id"),row.at("name").get<std::string>(),row.at("description").get<std::string>(),number(row,"icon",65535),
            number(row,"mpCost",maxParameter),number(row,"tpCost",100),number(row,"power",maxParameter),
            static_cast<SkillScope>(number(row,"scope",4)),static_cast<SkillEffect>(number(row,"effect",6)),row.contains("elementId")?id(row,"elementId"):0u,row.contains("animationId")?id(row,"animationId"):0u,readDamage(row)});
        if(db.contains("weapons"))for(const auto& row:readList("weapons"))result.database.weapons.push_back({
            id(row,"id"),row.at("name").get<std::string>(),row.at("description").get<std::string>(),number(row,"icon",65535),number(row,"price",maxItemPrice),bonus(row),row.contains("typeId")?id(row,"typeId"):0u});
        if(db.contains("armors"))for(const auto& row:readList("armors"))result.database.armors.push_back({
            id(row,"id"),row.at("name").get<std::string>(),row.at("description").get<std::string>(),number(row,"icon",65535),number(row,"price",maxItemPrice),bonus(row),
            static_cast<ArmorSlot>(number(row,"slot",3)),row.contains("typeId")?id(row,"typeId"):0u});
        if(db.contains("enemies"))for(const auto& row:readList("enemies")){
            EnemyRecord e{id(row,"id"),row.at("name").get<std::string>(),params(row,"parameters"),number(row,"exp",maxReward),number(row,"gold",maxReward)};
            const auto& skills=row.at("skills");const auto& drops=row.at("drops");
            if(!skills.is_array()||skills.size()>maxEnemySkills||!drops.is_array()||drops.size()>maxEnemyDrops)
                throw std::invalid_argument("Invalid enemy lists");
            for(const auto& skill:skills)e.skills.push_back(static_cast<RecordId>(integer(skill,maxRecordId)));
            for(const auto& drop:drops){
                if(!drop.is_array()||drop.size()!=3)throw std::invalid_argument("Invalid enemy drop");
                e.drops.push_back({static_cast<DropKind>(integer(drop.at(0),2)),static_cast<RecordId>(integer(drop.at(1),maxRecordId)),static_cast<int>(integer(drop.at(2),1000))});
            }
            if(row.contains("actions")){
                const auto& actions=row.at("actions");if(!actions.is_array()||actions.size()>maxEnemyActions)throw std::invalid_argument("Invalid enemy actions");
                for(const auto& a:actions){
                    if(!a.is_array()||a.size()!=4)throw std::invalid_argument("Invalid enemy action");
                    e.actions.push_back({static_cast<RecordId>(integer(a.at(0),maxRecordId)),static_cast<int>(integer(a.at(1),9)),static_cast<EnemyCondition>(integer(a.at(2),3)),static_cast<int>(integer(a.at(3),9999))});
                }
            }
            if(row.contains("battleSpritePng"))e.battleSpritePng=fromHex(row.at("battleSpritePng").get_ref<const std::string&>());
            e.combat=readCombat(row);result.database.enemies.push_back(std::move(e));
        }
        if(db.contains("troops"))for(const auto& row:readList("troops")){
            TroopRecord troop{id(row,"id"),row.at("name").get<std::string>()};
            const auto& members=row.at("members");
            if(!members.is_array()||members.size()>maxTroopMembers)throw std::invalid_argument("Invalid troop members");
            for(const auto& member:members){
                if(!member.is_array()||member.size()!=4)throw std::invalid_argument("Invalid troop member");
                troop.members.push_back({static_cast<RecordId>(integer(member.at(0),maxRecordId)),static_cast<int>(integer(member.at(1),815)),
                    static_cast<int>(integer(member.at(2),623)),member.at(3).get<bool>()});
            }
            result.database.troops.push_back(std::move(troop));
        }
        if(db.contains("states"))for(const auto& row:readList("states"))result.database.states.push_back({
            id(row,"id"),row.at("name").get<std::string>(),number(row,"icon",65535),number(row,"priority",100),
            static_cast<StateRestriction>(number(row,"restriction",1)),number(row,"minTurns",999),number(row,"maxTurns",999),
            row.at("removeAtBattleEnd").get<bool>(),params(row,"rates"),row.contains("hpRegen")?signedNumber(row.at("hpRegen")):0,row.contains("mpRegen")?signedNumber(row.at("mpRegen")):0});
        if(db.contains("animations"))for(const auto& row:readList("animations"))result.database.animations.push_back({
            id(row,"id"),row.at("name").get<std::string>(),fromHex(row.at("png").get_ref<const std::string&>()),
            number(row,"columns",16),number(row,"rows",16),number(row,"frames",256),number(row,"fps",60)});
        if(db.contains("types")){
            const auto& types=db.at("types");
            const auto readTypes=[&](const char* key,std::vector<TypeRecord>& result){
                const auto& rows=types.at(key);
                if(!rows.is_array()||rows.size()>maxRecordId)throw std::invalid_argument("Invalid types list");
                for(const auto& row:rows)result.push_back({id(row,"id"),row.at("name").get<std::string>()});
            };
            readTypes("elements",result.database.elements);readTypes("weapons",result.database.weaponTypes);readTypes("armors",result.database.armorTypes);
        }
        if(db.contains("system")){
            const auto& system=db.at("system");auto& settings=result.database.system;
            settings.startingGold=number(system,"startingGold",maxReward);
            if(system.contains("showFollowers"))settings.showFollowers=system.at("showFollowers").get<bool>();
            if(system.contains("dialogueFont"))settings.dialogueFont=system.at("dialogueFont").get<std::string>();
            if(system.contains("dialogueFontPx"))settings.dialogueFontPx=static_cast<int>(integer(system.at("dialogueFontPx"),28));
            if(system.contains("windowskin"))settings.windowskin=static_cast<int>(integer(system.at("windowskin"),999));
            if(system.contains("iconset"))settings.iconset=static_cast<int>(integer(system.at("iconset"),999));
            settings.encountersEnabled=system.at("encountersEnabled").get<bool>();
            settings.showEnemyHP=system.at("showEnemyHP").get<bool>();
            if(system.contains("agilityOrder"))settings.agilityOrder=system.at("agilityOrder").get<bool>();
            if(system.contains("sideView"))settings.sideView=system.at("sideView").get<bool>();
            if(system.contains("battlebackPng"))settings.battlebackPng=fromHex(system.at("battlebackPng").get_ref<const std::string&>());
            const auto& terms=system.at("terms");
            if(!terms.is_array()||terms.size()!=settings.terms.size())throw std::invalid_argument("Invalid terms list");
            for(std::size_t i=0;i<settings.terms.size();++i)settings.terms[i]=terms.at(i).get<std::string>();
        }
    }
    if(root.contains("encounters")){
        const auto& list=root.at("encounters");
        if(!list.is_array() || list.size()>128)throw std::invalid_argument("Invalid encounters");
        for(const auto& t:list){
            EncounterTable table{static_cast<MapId>(integer(t.at("map"),maxMapId)),static_cast<int>(integer(t.at("steps"),999)),{}};
            const auto& entries=t.at("entries");
            if(!entries.is_array() || entries.size()>maxEncounterEntries)throw std::invalid_argument("Invalid encounter entries");
            for(const auto& e:entries){
                if(!e.is_array() || e.size()!=3)throw std::invalid_argument("Invalid encounter entry");
                table.entries.push_back({static_cast<RecordId>(integer(e.at(0),maxRecordId)),static_cast<int>(integer(e.at(1),255)),static_cast<int>(integer(e.at(2),999))});
            }
            result.encounters.push_back(std::move(table));
        }
    }
    if(root.contains("vehicles")){
        const auto& list=root.at("vehicles");if(!list.is_array()||list.size()>3)throw std::invalid_argument("Invalid vehicles");
        for(const auto& v:list)result.vehicles.push_back({
            static_cast<VehicleKind>(integer(v.at("kind"),2)),
            {static_cast<MapId>(integer(v.at("map"),maxMapId)),{static_cast<int>(integer(v.at("x"),255)),static_cast<int>(integer(v.at("y"),255))}},
            fromHex(v.at("png").get_ref<const std::string&>()),static_cast<int>(integer(v.at("motionMs"),2000))});
    }
    if(root.contains("pictures")){
        const auto& list=root.at("pictures");if(!list.is_array()||list.size()>maxPictureAssets)throw std::invalid_argument("Invalid picture library");
        std::size_t total=0;
        for(const auto& p:list){
            auto png=fromHex(p.at("png").get_ref<const std::string&>(),maxPictureAssetBytes);
            if(png.size()>maxPictureBytes-total)throw std::invalid_argument("Picture library too large");
            total+=png.size();
            result.pictures.push_back({static_cast<int>(integer(p.at("id"),999)),p.at("name").get<std::string>(),std::move(png)});
        }
    }
    if(root.contains("audio")){
        const auto& audio=root.at("audio");const auto& clips=audio.at("clips");
        if(!clips.is_array() || clips.size()>maxAudioClips)throw std::invalid_argument("Invalid audio library");
        std::size_t total=0;
        for(const auto& clip:clips){
            auto wav=fromHex(clip.at("wav").get_ref<const std::string&>(),maxAudioClipBytes);
            if(wav.size()>maxAudioLibraryBytes-total)throw std::invalid_argument("Audio library too large");
            total+=wav.size();
            result.audio.clips.push_back({static_cast<int>(integer(clip.at("id"),999)),clip.at("name").get<std::string>(),std::move(wav)});
        }
        const auto& music=audio.at("sceneMusic");
        if(!music.is_array() || music.size()!=4)throw std::invalid_argument("Invalid scene music");
        for(std::size_t i=0;i<4;++i)result.audio.sceneMusic[i]=static_cast<int>(integer(music.at(i),999));
    }
    if(root.contains("startingParty")){
        const auto& list=root.at("startingParty");
        if(!list.is_array() || list.size()>4)throw std::invalid_argument("Invalid starting party");
        std::vector<RecordId> ids;
        for(const auto& id:list)ids.push_back(static_cast<RecordId>(integer(id,maxRecordId)));
        result.startingParty=std::move(ids);
    }
    if(root.contains("artCredits")) {
        const auto& credits=root.at("artCredits");
        if(!credits.is_array()||credits.size()>maxArtLibraries)throw std::invalid_argument("Invalid art credits");
        std::size_t total=0;
        for(const auto& c:credits) {
            ArtCredit credit{c.at("id").get<std::string>(),c.at("name").get<std::string>(),c.at("author").get<std::string>(),
                c.at("license").get<std::string>(),c.at("sourceUrl").get<std::string>(),c.at("archiveHash").get<std::string>(),{}};
            const auto& docs=c.at("documents");
            if(!docs.is_array()||docs.size()>16)throw std::invalid_argument("Invalid art license list");
            for(const auto& f:docs) {
                auto bytes=fromHex(f.at("bytes").get_ref<const std::string&>(),maxArtLicenseFile);
                if(bytes.size()>maxArtCreditBytes-total)throw std::invalid_argument("Art license budget exceeded");
                total+=bytes.size();
                credit.documents.push_back({f.at("name").get<std::string>(),std::move(bytes)});
            }
            result.artCredits.push_back(std::move(credit));
        }
    }
    validateDocument(result);
    return result;
}

std::vector<RecordId> initialParty(const ProjectDocument& document){
    if(document.startingParty)return *document.startingParty;
    std::vector<RecordId> ids;
    for(const auto& actor:document.database.actors){if(ids.size()==4)break;ids.push_back(actor.id);}
    return ids;
}
void validateRpgReferences(const ProjectDocument& document){
    const auto ids=initialParty(document);
    if(ids.size()>4)throw std::invalid_argument("Starting party exceeds four actors");
    for(std::size_t i=0;i<ids.size();++i)
        if(!findActor(document.database,ids[i]) || std::find(ids.begin(),ids.begin()+i,ids[i])!=ids.begin()+i)
            throw std::invalid_argument("Invalid or duplicate starting actor");
    validateEncounters(document.encounters,mapInfos(document),document.database);
    validateAudio(document.audio);
    validatePictures(document.pictures);
    if(document.database.system.windowskin){
        const auto* skin=findPicture(document.pictures,document.database.system.windowskin);
        if(!skin)throw std::invalid_argument("Missing windowskin picture");
        const auto size=pngImageSize(skin->png);if(size.width!=192||size.height!=192)throw std::invalid_argument("Windowskin must be 192 x 192 PNG");
    }
    if(document.database.system.iconset){
        const auto* icons=findPicture(document.pictures,document.database.system.iconset);
        if(!icons)throw std::invalid_argument("Missing iconset picture");
        const auto size=pngImageSize(icons->png);
        if(size.width!=512||size.height<32||size.height%32)throw std::invalid_argument("Iconset must be 512 pixels wide, with 32-pixel rows");
    }
    validateVehicles(document.vehicles,mapInfos(document));
    const auto check=[&](const std::vector<EventCommand>& commands){
        for(const auto& c:commands){
            if(c.kind==CommandKind::NameInput && !findActor(document.database,static_cast<RecordId>(c.index)))throw std::invalid_argument("Name Input references missing actor");
            if(c.kind==CommandKind::ShowAnimation && !findAnimation(document.database,static_cast<RecordId>(c.value)))throw std::invalid_argument("Missing map animation");
            if(c.kind==CommandKind::Text && c.dialogue.portrait && !findPicture(document.pictures,c.dialogue.portrait))throw std::invalid_argument("Missing dialogue portrait");
            if(c.kind==CommandKind::ShowPicture && !findPicture(document.pictures,c.picture.asset))throw std::invalid_argument("Missing picture asset");
            if(c.kind>=CommandKind::PlayBGM && c.kind<=CommandKind::PlaySE && c.index!=0 && !findAudio(document.audio,c.index))throw std::invalid_argument("Missing event audio clip");
            if(c.kind==CommandKind::Battle && !findTroop(document.database,static_cast<RecordId>(c.index)))
                throw std::invalid_argument("Battle Processing references a missing troop");
            if(c.kind==CommandKind::Shop)validateShopGoods(document.database,c.goods);
            const auto& db=document.database;
            if(c.kind==CommandKind::IfGameData||c.kind==CommandKind::ReadGameData){
                const auto& q=c.gameData;const auto id=static_cast<RecordId>(q.id),detail=static_cast<RecordId>(q.detail);
                bool exists=true;
                switch(q.kind){
                    case GameDataKind::Gold:case GameDataKind::PartySize:break;
                    case GameDataKind::ItemCount:exists=findItem(db,id)!=nullptr;break;
                    case GameDataKind::WeaponCount:exists=findWeapon(db,id)!=nullptr;break;
                    case GameDataKind::ArmorCount:exists=findArmor(db,id)!=nullptr;break;
                    default:
                        exists=findActor(db,id)!=nullptr;
                        if(q.kind==GameDataKind::ActorState)exists=exists&&findState(db,detail);
                        if(q.kind==GameDataKind::ActorWeapon)exists=exists&&findWeapon(db,detail);
                        if(q.kind==GameDataKind::ActorArmor)exists=exists&&findArmor(db,detail);
                        break;
                }
                if(!exists)throw std::invalid_argument("Game data references missing database record");
            }
            if(c.kind>=CommandKind::ChangePartyMember && c.kind<=CommandKind::ChangeEquipment){
                if(c.index && !findActor(db,static_cast<RecordId>(c.index)))throw std::invalid_argument("Party command references missing actor");
                if(c.kind==CommandKind::ChangeState){
                    if(c.value < -maxGameValues||c.value>maxGameValues||!findState(db,static_cast<RecordId>(c.value<0?-c.value:c.value)))throw std::invalid_argument("Missing state");
                }
                if(c.kind==CommandKind::ChangeEquipment && c.value){
                    if(c.extra==0){if(!findWeapon(db,static_cast<RecordId>(c.value)))throw std::invalid_argument("Missing equipment weapon");}
                    else{const auto* armor=findArmor(db,static_cast<RecordId>(c.value));if(!armor || static_cast<int>(armor->slot)!=c.extra-1)throw std::invalid_argument("Invalid equipment armor slot");}
                }
            }
            if(c.kind==CommandKind::ChangeWeapon && !findWeapon(db,static_cast<RecordId>(c.index)))throw std::invalid_argument("Missing inventory weapon");
            if(c.kind==CommandKind::ChangeArmor && !findArmor(db,static_cast<RecordId>(c.index)))throw std::invalid_argument("Missing inventory armor");
            if(c.kind==CommandKind::ChangeItem && !findItem(document.database,static_cast<RecordId>(c.index)))
                throw std::invalid_argument("Change Item references a missing item");
        }
    };
    for(const auto& e:document.events)for(const auto& p:e.pages)check(p.commands);
    for(const auto& e:document.commonEvents)check(e.commands);
}
ProjectDocument loadProject(const std::filesystem::path& path) {
    std::ifstream input(path,std::ios::binary);
    if (!input) throw std::runtime_error("Cannot open project");
    std::string data;
    std::array<char,8192> buffer{};
    while (input) {
        input.read(buffer.data(),static_cast<std::streamsize>(buffer.size()));
        const auto count = static_cast<std::size_t>(input.gcount());
        if (count > maxBytes - data.size())
            throw std::invalid_argument("Project document is too large");
        data.append(buffer.data(),count);
    }
    if (input.bad() || !input.eof()) throw std::runtime_error("Cannot read project");
    return decodeProject(data);
}

void saveProject(const std::filesystem::path& path,const ProjectDocument& document) {
    const auto text = encodeProject(document);
    if (path.filename().empty()) throw std::invalid_argument("Missing project file name");
    const auto absolute = std::filesystem::absolute(path);
    TempDirectory temp(absolute.parent_path());
    const auto temporary = temp.path / "project.tmp";
    {
        std::ofstream output(temporary,std::ios::binary | std::ios::trunc);
        if (!output) throw std::runtime_error("Cannot open temporary project");
        output.write(text.data(),static_cast<std::streamsize>(text.size()));
        output.close();
        if (!output) throw std::runtime_error("Cannot write project");
    }
    // std::filesystem::rename replaces an existing regular file on supported systems.
    // If replacement fails, the old project is not explicitly deleted.
    std::filesystem::rename(temporary,absolute);
}
}

