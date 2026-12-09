#include "project_io.hpp"
#include <iostream>
#define CHECK(e) do{if(!(e)){std::cerr<<"Failed at "<<__LINE__<<'\n';return 1;}}while(false)
int main(){
    using namespace il;
    CHECK(numberInputMax(1)==9&&numberInputMax(9)==999999999&&numberInputMax(0)==0);
    CHECK(validInputName("Jo\xc3\xa3o",4)&&!validInputName("Jo\xc3\xa3o",3)&&!validInputName("   ",32)&&!validInputName("\xc0\xaf",32));
    ProjectDocument doc{Project{"Inputs",3,3},MapGrid(3,3)};
    doc.database.classes.push_back({1,"Class"});doc.database.actors.push_back({1,"Hero","","",1});
    MapEvent e{1,1,{0,0},"Input"};EventPage p;
    p.commands={{CommandKind::InputNumber,"",{},2,3},{CommandKind::NameInput,"",{},1,12},{CommandKind::SelectItem,"",{},3,0},{CommandKind::Text,"Done"}};
    e.pages={p};doc.events={e};
    auto round=decodeProject(encodeProject(doc));EventSequence seq;std::string name;
    seq.nameHandler=[&](int id,const std::string& n){if(id!=1)return false;name=n;return true;};
    seq.itemSelectionHandler=[](int id){return id==7;};
    seq.begin(round.events[0]);CHECK(seq.inputRequest&&seq.inputRequest->kind==InputKind::Number&&!seq.finishInput(1000));
    seq.tick(1000);CHECK(seq.inputRequest&&seq.finishInput(123)&&seq.state.variables[2]==123);
    CHECK(seq.inputRequest->kind==InputKind::Name&&!seq.finishName("")&&seq.finishName("Alex")&&name=="Alex");
    CHECK(seq.inputRequest->kind==InputKind::Item&&!seq.finishInput(6)&&seq.finishInput(7)&&seq.state.variables[3]==7&&seq.message=="Done");
    seq.dismissMessage();seq.begin(round.events[0]);CHECK(seq.cancelInput()&&seq.state.variables[2]==123);CHECK(seq.cancelInput()&&seq.cancelInput()&&seq.state.variables[3]==0);
    std::cout<<"Event input tests passed\n";
}
