#include "event_scheduler.hpp"
#include <iostream>
#include <stdexcept>
#define CHECK(e) do{if(!(e)){std::cerr<<"Failed at "<<__LINE__<<'\n';return 1;}}while(false)
int main(){
    using namespace il;
    std::vector<MapInfo> maps{{1,0,"World",5,5},{2,1,"House",3,3}};
    MapEvent timer{1,1,{0,0},"Timer"};
    EventPage page;page.trigger=EventTrigger::Parallel;page.solid=false;
    page.commands={{CommandKind::AddVariable,"",{},1,1},{CommandKind::Wait,"",{},1,100},
                   {CommandKind::Switch,"",{},2,1}};
    timer.pages={page};
    MapEvent npc{2,1,{1,1},"Guard"};
    EventPage route;route.route="RD";route.routeInterval=200;route.repeatRoute=false;
    npc.pages={route};
    std::vector<MapEvent> events{timer,npc};
    validateEvents(events,maps);
    GameState state;ParallelEvents parallel(state);
    parallel.tick(events,1,0);CHECK(parallel.count()==1 && state.variables[1]==1);
    parallel.tick(events,1,99);CHECK(!state.switches[2]);
    parallel.tick(events,1,1);CHECK(state.switches[2]);
    parallel.tick(events,1,1);CHECK(state.variables[1]==2);
    parallel.tick(events,2,200);CHECK(parallel.count()==0 && state.variables[1]==2);
    parallel.tick(events,1,0);CHECK(state.variables[1]==3);
    MapGrid grid(5,5);TileProperties properties;
    for(int y=0;y<5;++y)for(int x=0;x<5;++x)grid.setTile(x,y,0,1);
    NpcRoutes movement;
    movement.tick(events,1,grid,properties,state,Cell{2,1},200,false);
    CHECK(events[1].cell.x==1 && events[1].cell.y==1);
    movement.tick(events,1,grid,properties,state,{},200,true);
    CHECK(events[1].cell.x==1);
    movement.tick(events,1,grid,properties,state,{},200,false);
    CHECK(events[1].cell.x==2 && movement.facing(2)==Direction::Right);
    movement.tick(events,1,grid,properties,state,{},200,false);
    CHECK(events[1].cell.y==2);
    movement.tick(events,1,grid,properties,state,{},200,false);
    CHECK(events[1].cell.x==2 && events[1].cell.y==2);
    auto bad=events;bad[0].pages[0].commands.push_back({CommandKind::Text,"Forbidden"});
    bool rejected=false;try{validateEvents(bad,maps);}catch(const std::invalid_argument&){rejected=true;}CHECK(rejected);
    bad=events;bad[1].pages[0].route="Q";
    rejected=false;try{validateEvents(bad,maps);}catch(const std::invalid_argument&){rejected=true;}CHECK(rejected);
    MapEvent chaser{3,1,{0,4},"Chaser"};
    EventPage chase;chase.movement=NpcMovement::Approach;chase.routeInterval=160;chaser.pages={chase};
    std::vector<MapEvent> actors{chaser};NpcRoutes smooth;
    smooth.tick(actors,1,grid,properties,state,Cell{3,4},160,false);
    CHECK(actors[0].cell.x==1 && smooth.visualX(actors[0])==0 && smooth.animationColumn(3)==0);
    CHECK(smooth.occupiesPrevious(actors,1,{0,4},state));
    smooth.tick(actors,1,grid,properties,state,Cell{3,4},80,true);
    CHECK(smooth.visualX(actors[0])==0.5f && smooth.animationColumn(3)==2);
    smooth.tick(actors,1,grid,properties,state,Cell{3,4},80,true);
    CHECK(smooth.visualX(actors[0])==1 && smooth.animationColumn(3)==1);
    CHECK(!smooth.occupiesPrevious(actors,1,{0,4},state));
    smooth.tick(actors,1,grid,properties,state,Cell{3,4},160,false);
    CHECK(actors[0].cell.x==2);
    smooth.tick(actors,1,grid,properties,state,Cell{3,4},160,false);
    CHECK(actors[0].cell.x==2 && actors[0].cell.y==4);
    actors[0].pages[0].movement=NpcMovement::Random;
    smooth.tick(actors,1,grid,properties,state,{},160,false);
    CHECK(actors[0].cell.x!=2 || actors[0].cell.y!=4);
    std::cout<<"Parallel and route tests passed\n";
}
