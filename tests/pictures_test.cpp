#include "pictures.hpp"
#include "events.hpp"
#include <iostream>
#define CHECK(e) do{if(!(e)){std::cerr<<"Failed at "<<__LINE__<<'\n';return 1;}}while(false)
int main(){
    using namespace il;
    Pictures pictures;PictureCommand p;p.asset=1;p.x=20;p.y=40;
    pictures.apply(PictureOp::Show,3,p);pictures.apply(PictureOp::Show,1,p);
    CHECK(pictures.visible().size()==2 && pictures.visible()[0].first==1);
    p.x=120;p.opacity=55;p.scaleX=200;p.duration=200;
    pictures.apply(PictureOp::Move,3,p);pictures.tick(100);
    auto v=pictures.visible()[1].second;CHECK(v.x==70 && v.opacity==155 && v.scaleX==150);
    p.tint=1;p.duration=200;pictures.apply(PictureOp::Tint,3,p);
    p.rotation=90;pictures.apply(PictureOp::Rotate,3,p);pictures.tick(100);
    v=pictures.visible()[1].second;CHECK(v.x==120 && v.angle==9 && v.tint[0]<1);
    pictures.apply(PictureOp::Erase,1,{});CHECK(pictures.visible().size()==1);
    CHECK(!validPictureCommand(PictureOp::Show,101,p));pictures.reset();CHECK(pictures.visible().empty());
    EventSequence seq;seq.pictureHandler=[&](const EventCommand& cmd){pictures.apply(static_cast<PictureOp>(static_cast<int>(cmd.kind)-static_cast<int>(CommandKind::ShowPicture)),cmd.index,cmd.picture);};
    MapEvent event{1,1,{0,0},"Pictures"};EventPage page;EventCommand show;show.kind=CommandKind::ShowPicture;show.picture.asset=1;
    EventCommand move;move.kind=CommandKind::MovePicture;move.picture.x=40;move.picture.duration=100;move.picture.wait=1;
    page.commands={show,move,{CommandKind::Text,"Done"}};event.pages={page};
    validateEvents({event},{{1,0,"Map",2,2}});
    seq.begin(event);CHECK(seq.waitMs==100 && seq.message.empty());pictures.tick(100);seq.tick(100);CHECK(seq.message=="Done" && pictures.visible()[0].second.x==40);
    std::cout<<"Pictures tests passed\n";
}
