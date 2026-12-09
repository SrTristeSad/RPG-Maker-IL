#include "audio.hpp"
#include <iostream>
#include <stdexcept>
#define CHECK(e) do{if(!(e)){std::cerr<<"Failed at "<<__LINE__<<'\n';return 1;}}while(false)
int main(){
    using namespace il;
    const unsigned char bytes[]={'R','I','F','F',40,0,0,0,'W','A','V','E','f','m','t',' ',16,0,0,0,1,0,1,0,0x40,0x1f,0,0,0x80,0x3e,0,0,2,0,16,0,'d','a','t','a',4,0,0,0,0,0,0,0};
    std::string wav(reinterpret_cast<const char*>(bytes),sizeof(bytes));
    const auto info=wavInfo(wav);CHECK(info.frequency==8000 && info.channels==1 && info.offset==44 && info.bytes==4);
    AudioLibrary library;library.clips.push_back({1,"Tone",wav});library.sceneMusic[0]=1;validateAudio(library);
    CHECK(findAudio(library,1) && !findAudio(library,2));
    bool rejected=false;try{wavInfo(wav.substr(0,45));}catch(const std::invalid_argument&){rejected=true;}CHECK(rejected);
    library.sceneMusic[0]=2;rejected=false;try{validateAudio(library);}catch(const std::invalid_argument&){rejected=true;}CHECK(rejected);
    std::cout<<"Audio validation passed\n";
}
