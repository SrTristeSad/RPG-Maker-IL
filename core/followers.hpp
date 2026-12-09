#pragma once
#include "player.hpp"
#include "database.hpp"
#include <vector>
namespace il {
struct Follower {
    RecordId actor=0;
    Cell cell{},from{};
    Direction facing=Direction::Down;
    float x=0,y=0,jump=0;
    int column=1;
};
class Followers {
public:
    void reset() noexcept {order_.clear();members_.clear();initialized_=false;}
    void gather(const Player& leader,const std::vector<RecordId>& order);
    void update(const Player& leader,const std::vector<RecordId>& order);
    void setVisible(bool value) noexcept {visible_=value;}
    bool visible() const noexcept {return visible_;}
    const std::vector<Follower>& members()const noexcept{return members_;}
private:
    bool visible_=true,initialized_=false;
    Cell leaderCell_{};
    std::vector<RecordId> order_;
    std::vector<Follower> members_;
};
}
