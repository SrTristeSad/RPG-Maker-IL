#include "dialogue.hpp"
#include <cctype>
namespace il {
bool validDialogue(const DialogueOptions& d) noexcept{
    return d.speaker.size()<=128&&d.speaker.find_first_of("\r\n")==std::string::npos&&d.portrait>=0&&d.portrait<=999&&
        d.position>=0&&d.position<=2&&d.background>=0&&d.background<=2&&d.speed>=0&&d.speed<=200&&d.color>=0&&d.color<=5;
}
std::string expandDialogue(std::string_view text,const std::function<int(int)>& value,bool preserveEscapes){
    std::string result;
    for(std::size_t i=0;i<text.size();){
        if(text[i]=='\\'&&i+1<text.size()&&text[i+1]=='\\'){result+='\\';if(preserveEscapes)result+='\\';i+=2;continue;}
        if(i+3<text.size()&&text[i]=='\\'&&(text[i+1]=='V'||text[i+1]=='v')&&text[i+2]=='['){
            std::size_t j=i+3;int id=0;
            while(j<text.size()&&j<i+6&&text[j]>='0'&&text[j]<='9'){id=id*10+text[j]-'0';++j;}
            if(j<text.size()&&text[j]==']'&&id>=1&&id<=999){result+=std::to_string(value(id));i=j+1;continue;}
        }
        result+=text[i++];
    }
    return result;
}
std::vector<DialogueRun> formatDialogue(std::string_view text,int color){
    std::vector<DialogueRun> runs;std::string buffer;
    auto flush=[&]{if(!buffer.empty()){runs.push_back({std::move(buffer),color,-1});buffer.clear();}};
    for(std::size_t i=0;i<text.size();){
        if(text[i]=='\\'&&i+1<text.size()&&text[i+1]=='\\'){buffer+='\\';i+=2;continue;}
        if(i+3<text.size()&&text[i]=='\\'&&(text[i+1]=='C'||text[i+1]=='c'||text[i+1]=='I'||text[i+1]=='i')&&text[i+2]=='['){
            const bool icon=text[i+1]=='I'||text[i+1]=='i';
            std::size_t j=i+3;int n=0;
            while(j<text.size()&&j<i+7&&text[j]>='0'&&text[j]<='9'){n=n*10+text[j]-'0';++j;}
            if(j>i+3&&j<text.size()&&text[j]==']'&&n<=(icon?1023:31)){
                flush();if(icon)runs.push_back({"",color,n});else color=n;
                i=j+1;continue;
            }
        }
        buffer+=text[i++];
    }
    flush();return runs;
}
}
