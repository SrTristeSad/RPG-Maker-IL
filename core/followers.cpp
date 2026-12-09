#include "followers.hpp"
#include <algorithm>
#include <cmath>
#include <stdexcept>
namespace il {
namespace {
bool same(Cell a,Cell b){return a.x==b.x&&a.y==b.y;}
Direction direction(Cell from,Cell to,Direction fallback){
    if(to.x>from.x)return Direction::Right;
    if(to.x<from.x)return Direction::Left;
    if(to.y>from.y)return Direction::Down;
    if(to.y<from.y)return Direction::Up;
    return fallback;
}
}
void Followers::gather(const Player& leader,const std::vector<RecordId>& order){
    if(order.size()>4)throw std::invalid_argument("Too many follower actors");
    order_=order;members_.clear();leaderCell_=leader.cell();initialized_=true;
    for(std::size_t i=1;i<order.size();++i){
        Follower f;f.actor=order[i];f.cell=f.from=leader.cell();f.facing=leader.facing();
        f.x=static_cast<float>(f.cell.x);f.y=static_cast<float>(f.cell.y);members_.push_back(f);
    }
}
void Followers::update(const Player& leader,const std::vector<RecordId>& order){
    if(!initialized_ || order!=order_){gather(leader,order);return;}
    if(!same(leader.cell(),leaderCell_)){
        Cell target=leaderCell_;leaderCell_=leader.cell();
        for(auto& f:members_){
            f.from=f.cell;f.cell=target;target=f.from;
            f.facing=direction(f.from,f.cell,f.facing);
        }
    }
    const float t=leader.motionProgress();
    for(auto& f:members_){
        f.x=f.from.x+(f.cell.x-f.from.x)*t;f.y=f.from.y+(f.cell.y-f.from.y)*t;
        const bool moving=leader.moving()&&!same(f.from,f.cell);
        const int distance=std::abs(f.cell.x-f.from.x)+std::abs(f.cell.y-f.from.y);
        f.jump=moving&&distance==2?4.f*t*(1.f-t)*24.f:0;
        f.column=moving?walkingColumn(true,t*0.16f):1;
    }
}
}
