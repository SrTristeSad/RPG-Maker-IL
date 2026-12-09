#include "event_input.hpp"
#include <cstdint>
namespace il {
int numberInputMax(int digits) noexcept{
    if(digits<1||digits>9)return 0;
    int n=0;for(int i=0;i<digits;++i)n=n*10+9;return n;
}
bool validInputName(std::string_view s,int limit) noexcept{
    if(s.empty()||s.size()>128||limit<1||limit>32)return false;
    int count=0;bool nonspace=false;
    for(std::size_t i=0;i<s.size();){
        const auto a=static_cast<unsigned char>(s[i++]);std::uint32_t cp=0;int more=0;std::uint32_t min=0;
        if(a<0x80)cp=a;
        else if(a>=0xc2&&a<=0xdf){cp=a&0x1f;more=1;min=0x80;}
        else if(a>=0xe0&&a<=0xef){cp=a&0xf;more=2;min=0x800;}
        else if(a>=0xf0&&a<=0xf4){cp=a&7;more=3;min=0x10000;}
        else return false;
        if(i+more>s.size())return false;
        for(int j=0;j<more;++j){const auto b=static_cast<unsigned char>(s[i++]);if((b&0xc0)!=0x80)return false;cp=(cp<<6)|(b&0x3f);}
        if(cp<min||cp>0x10ffff||(cp>=0xd800&&cp<=0xdfff)||cp<32||(cp>=127&&cp<=159))return false;
        if(cp!=32&&cp!=0xa0&&!(cp>=0x2000&&cp<=0x200a)&&cp!=0x3000)nonspace=true;
        if(++count>limit)return false;
    }
    return nonspace;
}
}
