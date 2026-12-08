#pragma once
#include <array>
#include <string>
#include <vector>
#include <cstdint>
namespace il {
using RecordId=std::uint32_t;
constexpr RecordId maxRecordId=999;
constexpr int maxActorLevel=99,maxParameter=999999,maxItemPrice=99999999;
enum class Parameter : std::size_t { MaxHP, MaxMP, Attack, Defense, MagicAttack, MagicDefense, Agility, Luck };
using Parameters=std::array<int,8>;
struct ActorRecord {
    RecordId id=0;
    std::string name,nickname,profile;
    RecordId classId=0;
    int initialLevel=1,maxLevel=99;
    RecordId weaponId=0;
    std::array<RecordId,4> armorIds{}; // shield, head, body, accessory
};
struct ClassRecord {
    RecordId id=0;
    std::string name;
    Parameters base{100,20,10,10,10,10,10,10};
    Parameters growth{20,4,2,2,2,2,2,2};
};
enum class ItemScope { None, OneAlly, AllAllies };
struct ItemRecord {
    RecordId id=0;
    std::string name,description;
    int icon=0,price=0;
    bool consumable=true;
    ItemScope scope=ItemScope::OneAlly;
    int recoverHP=0,recoverMP=0;
};
enum class SkillScope { OneEnemy, AllEnemies, OneAlly, AllAllies, User };
enum class SkillEffect { PhysicalDamage, MagicDamage, RecoverHP, RecoverMP };
struct SkillRecord {
    RecordId id=0;
    std::string name,description;
    int icon=0,mpCost=0,tpCost=0,power=0;
    SkillScope scope=SkillScope::OneEnemy;
    SkillEffect effect=SkillEffect::PhysicalDamage;
};
struct WeaponRecord {
    RecordId id=0;
    std::string name,description;
    int icon=0,price=0;
    Parameters bonus{};
};
enum class ArmorSlot { Shield, Head, Body, Accessory };
struct ArmorRecord {
    RecordId id=0;
    std::string name,description;
    int icon=0,price=0;
    Parameters bonus{};
    ArmorSlot slot=ArmorSlot::Body;
};
struct Database {
    std::vector<ActorRecord> actors;
    std::vector<ClassRecord> classes;
    std::vector<ItemRecord> items;
    std::vector<SkillRecord> skills;
    std::vector<WeaponRecord> weapons;
    std::vector<ArmorRecord> armors;
};
void validateDatabase(const Database& database);
const ActorRecord* findActor(const Database& database,RecordId id) noexcept;
const ClassRecord* findClass(const Database& database,RecordId id) noexcept;
const ItemRecord* findItem(const Database& database,RecordId id) noexcept;
const SkillRecord* findSkill(const Database&,RecordId) noexcept;
const WeaponRecord* findWeapon(const Database&,RecordId) noexcept;
const ArmorRecord* findArmor(const Database&,RecordId) noexcept;
Parameters actorParameters(const Database&,const ActorRecord&,int level);
Parameters classParameters(const ClassRecord& record,int level);
}
