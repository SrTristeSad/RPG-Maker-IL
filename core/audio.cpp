#include "audio.hpp"
#include <set>
#include <stdexcept>
namespace il {
WavInfo wavInfo(std::string_view wav){
    auto fail=[](){throw std::invalid_argument("Expected PCM 16-bit mono/stereo WAV, 8000-48000 Hz");};
    if(wav.size()<44 || wav.size()>maxAudioClipBytes || wav.substr(0,4)!="RIFF" || wav.substr(8,4)!="WAVE")fail();
    auto u16=[&](std::size_t p){return static_cast<unsigned>(static_cast<unsigned char>(wav[p]))|(static_cast<unsigned>(static_cast<unsigned char>(wav[p+1]))<<8);};
    auto u32=[&](std::size_t p){return static_cast<std::uint32_t>(u16(p))|(static_cast<std::uint32_t>(u16(p+2))<<16);};
    if(u32(4)!=wav.size()-8)fail();
    WavInfo result;bool fmt=false,data=false;
    for(std::size_t p=12;p<wav.size();){
        if(wav.size()-p<8)fail();
        const auto size=static_cast<std::size_t>(u32(p+4));const auto start=p+8;
        if(size>wav.size()-start || size+(size%2)>wav.size()-start)fail();
        const auto tag=wav.substr(p,4);
        if(tag=="fmt "){
            if(fmt || size<16 || u16(start)!=1 || u16(start+14)!=16)fail();
            const auto channels=u16(start+2),frequency=u32(start+4);
            if((channels!=1 && channels!=2) || frequency<8000 || frequency>48000 ||
                u16(start+12)!=channels*2 || u32(start+8)!=frequency*channels*2)fail();
            result.channels=static_cast<int>(channels);result.frequency=static_cast<int>(frequency);fmt=true;
        }else if(tag=="data"){
            if(data || !size)fail();
            result.offset=start;result.bytes=size;data=true;
        }
        p=start+size+size%2;
    }
    if(!fmt || !data || result.bytes%(result.channels*2))fail();
    return result;
}
const AudioClip* findAudio(const AudioLibrary& library,int id) noexcept{
    for(const auto& clip:library.clips)if(clip.id==id)return &clip;return nullptr;
}
void validateAudio(const AudioLibrary& library){
    if(library.clips.size()>maxAudioClips)throw std::invalid_argument("Too many audio clips");
    std::set<int> ids;std::size_t total=0;
    for(const auto& clip:library.clips){
        if(clip.id<1 || clip.id>999 || !ids.insert(clip.id).second || clip.name.empty() || clip.name.size()>256 ||
            clip.wav.size()>maxAudioLibraryBytes-total)throw std::invalid_argument("Invalid audio ID, name or library size");
        wavInfo(clip.wav);total+=clip.wav.size();
    }
    for(int id:library.sceneMusic)if(id!=0 && !findAudio(library,id))throw std::invalid_argument("Missing scene music");
}
}
