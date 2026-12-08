#include "shop.hpp"
#include <iostream>
#include <stdexcept>
#define CHECK(e) do{if(!(e)){std::cerr<<"Failed at "<<__LINE__<<'\n';return 1;}}while(false)
int main(){
    using namespace il;Database db;db.items.push_back({1,"Potion","",0,50});
    WeaponRecord w;w.id=1;w.name="Sword";w.price=100;db.weapons.push_back(w);
    Party party;party.changeGold(100);ShopGood potion{DropKind::Item,1,-1};
    validateShopGoods(db,{potion,{DropKind::Weapon,1,75}});
    CHECK(maxBuy(db,party,potion)==2 && !buyGoods(db,party,potion,3));
    CHECK(buyGoods(db,party,potion,2) && party.gold==0 && party.count(DropKind::Item,1)==2);
    CHECK(sellGoods(db,party,DropKind::Item,1,1) && party.gold==25 && party.count(DropKind::Item,1)==1);
    CHECK(!sellGoods(db,party,DropKind::Item,1,2));
    CHECK(buyGoods(db,party,{DropKind::Weapon,1,0},99) && party.gold==25);
    CHECK(!buyGoods(db,party,{DropKind::Weapon,1,0},1));
    CHECK(!buyGoods(db,party,{DropKind::Item,999,0},1));
    party.changeGold(999999999);CHECK(maxSell(db,party,DropKind::Weapon,1)==0);
    bool rejected=false;try{validateShopGoods(db,{potion,potion});}catch(const std::invalid_argument&){rejected=true;}CHECK(rejected);
    std::cout<<"Shop tests passed\n";
}
