#include "shop.hpp"
#include <algorithm>
#include <set>
#include <stdexcept>
namespace il {
namespace {
constexpr long long maxMoney=999999999;
}
std::optional<int> merchandisePrice(const Database& db,DropKind kind,RecordId id){
    switch(kind){
        case DropKind::Item:if(const auto* v=findItem(db,id))return v->price;break;
        case DropKind::Weapon:if(const auto* v=findWeapon(db,id))return v->price;break;
        case DropKind::Armor:if(const auto* v=findArmor(db,id))return v->price;break;
    }
    return {};
}
std::string merchandiseName(const Database& db,DropKind kind,RecordId id){
    switch(kind){
        case DropKind::Item:if(const auto* v=findItem(db,id))return v->name;break;
        case DropKind::Weapon:if(const auto* v=findWeapon(db,id))return v->name;break;
        case DropKind::Armor:if(const auto* v=findArmor(db,id))return v->name;break;
    }
    return "(Unknown)";
}
std::optional<int> purchasePrice(const Database& db,const ShopGood& g){
    const auto base=merchandisePrice(db,g.kind,g.id);
    if(!base || g.price < -1 || g.price>maxItemPrice)return {};
    return g.price==-1?base:std::optional<int>{g.price};
}
void validateShopGoods(const Database& db,const std::vector<ShopGood>& goods){
    if(goods.empty()||goods.size()>maxShopGoods)throw std::invalid_argument("Invalid shop size");
    std::set<std::pair<DropKind,RecordId>> seen;
    for(const auto& g:goods)if(!purchasePrice(db,g)||!seen.emplace(g.kind,g.id).second)
        throw std::invalid_argument("Invalid or duplicate shop merchandise");
}
int maxBuy(const Database& db,const Party& party,const ShopGood& g){
    const auto price=purchasePrice(db,g);
    if(!price || party.gold<0)return 0;
    const auto room=std::max(0,maxInventoryCount-party.count(g.kind,g.id));
    return *price==0?room:static_cast<int>(std::min<long long>(room,party.gold / *price));
}
int maxSell(const Database& db,const Party& party,DropKind kind,RecordId id){
    const auto price=merchandisePrice(db,kind,id);
    if(!price || *price/2<=0 || party.gold<0 || party.gold>maxMoney)return 0;
    return static_cast<int>(std::min<long long>(party.count(kind,id),(maxMoney-party.gold)/(*price/2)));
}
bool buyGoods(const Database& db,Party& party,const ShopGood& g,int quantity){
    if(quantity<1||quantity>maxBuy(db,party,g))return false;
    const auto cost=static_cast<long long>(*purchasePrice(db,g))*quantity;
    if(!party.changeItem(g.kind,g.id,quantity))return false;
    party.changeGold(-cost);return true;
}
bool sellGoods(const Database& db,Party& party,DropKind kind,RecordId id,int quantity){
    if(quantity<1||quantity>maxSell(db,party,kind,id))return false;
    const auto amount=static_cast<long long>(*merchandisePrice(db,kind,id)/2)*quantity;
    if(!party.changeItem(kind,id,-quantity))return false;
    party.changeGold(amount);return true;
}
}
