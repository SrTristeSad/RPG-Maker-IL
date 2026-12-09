#include "followers.hpp"
#include "events.hpp"
#include <iostream>
#include <cmath>
#define CHECK(e) do{if(!(e)){std::cerr<<"Failed at "<<__LINE__<<'\n';return 1;}}while(false)
int main(){
    using namespace il;
    MapGrid map(8,8);TileProperties props;
    for(int y=0;y<8;++y)for(int x=0;x<8;++x)map.setTile(x,y,0,1);
    Player hero({1,1});Followers followers;std::vector<RecordId> ids{1,2,3,4};
    followers.update(hero,ids);CHECK(followers.members().size()==3 && followers.members()[0].cell.x==1);
    CHECK(hero.step(map,props,Direction::Right));followers.update(hero,ids);hero.update(1.f);followers.update(hero,ids);
    CHECK(followers.members()[0].cell.x==1);
    CHECK(hero.step(map,props,Direction::Right));followers.update(hero,ids);hero.update(.08f);followers.update(hero,ids);
    CHECK(std::abs(followers.members()[0].x-1.5f)<0.01f && followers.members()[0].facing==Direction::Right);
    hero.update(1.f);followers.update(hero,ids);
    CHECK(hero.step(map,props,Direction::Down));followers.update(hero,ids);hero.update(1.f);followers.update(hero,ids);
    CHECK(followers.members()[0].cell.x==3 && followers.members()[0].cell.y==1 && followers.members()[1].cell.x==2);
    followers.setVisible(false);CHECK(!followers.visible());followers.setVisible(true);
    followers.gather(hero,ids);CHECK(followers.members()[2].cell.y==2);
    ids={4,2,1};followers.update(hero,ids);CHECK(followers.members().size()==2 && followers.members()[1].actor==1);
    EventSequence seq;bool visible=true;int gathered=0;
    seq.followerHandler=[&](const EventCommand& c){if(c.kind==CommandKind::ChangeFollowers)visible=c.value!=0;else ++gathered;};
    MapEvent event{1,1,{0,0},"Followers"};EventPage page;page.commands={{CommandKind::ChangeFollowers,"",{},1,0},{CommandKind::GatherFollowers}};event.pages={page};
    validateEvents({event},{{1,0,"Map",8,8}});seq.begin(event);CHECK(!visible && gathered==1 && !seq.active());
    std::cout<<"Follower tests passed\n";
}
