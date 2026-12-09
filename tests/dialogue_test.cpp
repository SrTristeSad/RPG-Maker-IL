#include "project_io.hpp"
#include <iostream>
#define CHECK(e) do{if(!(e)){std::cerr<<"Failed at "<<__LINE__<<'\n';return 1;}}while(false)
int main(){
    using namespace il;
    CHECK(expandDialogue("Value: \\V[1], \\V[999], \\V[0], \\\\V[1]",[](int n){return n*2;})=="Value: 2, 1998, \\V[0], \\V[1]");
    const auto runs=formatDialogue("Hi \\C[2]red\\I[3] \\\\C[1]",0);
    CHECK(runs.size()==4&&runs[0].text=="Hi "&&runs[1].color==2&&runs[1].text=="red"&&runs[2].icon==3&&runs[3].text==" \\C[1]");
    CHECK(formatDialogue(expandDialogue("\\\\C[1] \\V[1]",[](int){return 42;},true),0)[0].text=="\\C[1] 42");
    DialogueOptions options{"Guide",0,1,2,0,3};CHECK(validDialogue(options));
    auto bad=options;bad.speed=201;CHECK(!validDialogue(bad));
    ProjectDocument doc{Project{"Dialogue",3,3},MapGrid(3,3)};
    doc.database.system.dialogueFont="Arial";doc.database.system.dialogueFontPx=24;
    MapEvent e{1,1,{0,0},"Guide"};EventPage page;
    EventCommand line;line.text="Hello \\V[2]";line.dialogue=options;page.commands={line,line};e.pages={page};doc.events={e};
    auto decoded=decodeProject(encodeProject(doc));CHECK(decoded.events[0].pages[0].commands[0].dialogue==options);
    CHECK(decoded.database.system.dialogueFont=="Arial"&&decoded.database.system.dialogueFontPx==24);
    EventSequence seq;seq.state.variables[2]=42;seq.begin(decoded.events[0]);CHECK(seq.message=="Hello 42"&&seq.dialogue==options);
    const auto serial=seq.messageSerial;seq.dismissMessage();CHECK(seq.message=="Hello 42"&&seq.messageSerial>serial);
    seq.dismissMessage();CHECK(!seq.active()&&seq.dialogue.speaker.empty());
    std::cout<<"Dialogue tests passed\n";
}
