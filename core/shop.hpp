#pragma once
#include "battle.hpp"
namespace il {
struct ShopGood {
    DropKind kind=DropKind::Item;
    RecordId id=0;
    int price=-1; // -1 uses database price
};
constexpr std::size_t maxShopGoods=64;
std::optional<int> merchandisePrice(const Database&,DropKind,RecordId);
std::optional<int> purchasePrice(const Database&,const ShopGood&);
std::string merchandiseName(const Database&,DropKind,RecordId);
void validateShopGoods(const Database&,const std::vector<ShopGood>&);
int maxBuy(const Database&,const Party&,const ShopGood&);
int maxSell(const Database&,const Party&,DropKind,RecordId);
bool buyGoods(const Database&,Party&,const ShopGood&,int quantity);
bool sellGoods(const Database&,Party&,DropKind,RecordId,int quantity);
}
