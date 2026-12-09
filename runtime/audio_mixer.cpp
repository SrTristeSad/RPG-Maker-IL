#include "audio_mixer.hpp"
#include <algorithm>
#include <iostream>
namespace il {
AudioMixer::AudioMixer(const AudioLibrary& library,bool enabled):library_(library){
    enabled_=enabled && SDL_InitSubSystem(SDL_INIT_AUDIO);
    if(enabled && !enabled_)std::cerr<<"Audio unavailable: "<<SDL_GetError()<<'\n';
}
AudioMixer::~AudioMixer(){stopAll();if(enabled_)SDL_QuitSubSystem(SDL_INIT_AUDIO);}
void AudioMixer::gain(Voice& v){
    if(!v.stream)return;
    float gain=volumes_[static_cast<int>(v.channel)]*v.volume/10000.f;
    if(v.channel==AudioChannel::BGM && channels_[2].stream)gain*=0.2f;
    SDL_SetAudioStreamGain(v.stream.get(),gain);
}
AudioMixer::Voice AudioMixer::make(AudioChannel channel,int id,int volume,bool loop){
    Voice v;v.channel=channel;v.volume=std::clamp(volume,0,100);v.loop=loop;
    if(!enabled_ || !id || !(v.clip=findAudio(library_,id)))return v;
    v.info=wavInfo(v.clip->wav);
    const SDL_AudioSpec spec{SDL_AUDIO_S16LE,v.info.channels,v.info.frequency};
    v.stream.reset(SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK,&spec,nullptr,nullptr));
    if(!v.stream){std::cerr<<"Audio stream unavailable: "<<SDL_GetError()<<'\n';return v;}
    gain(v);
    if(!SDL_PutAudioStreamData(v.stream.get(),v.clip->wav.data()+v.info.offset,static_cast<int>(v.info.bytes)) ||
       (!loop && !SDL_FlushAudioStream(v.stream.get())) || !SDL_ResumeAudioStreamDevice(v.stream.get())){
        std::cerr<<"Audio playback unavailable: "<<SDL_GetError()<<'\n';v.stream.reset();
    }
    return v;
}
void AudioMixer::play(AudioChannel channel,int id,int volume){
    const int index=static_cast<int>(channel);
    if(index==3){
        if(!id){effects_.clear();return;}
        auto voice=make(channel,id,volume,false);
        if(voice.stream){if(effects_.size()>=8)effects_.erase(effects_.begin());effects_.push_back(std::move(voice));}
    }else{
        auto& voice=channels_[index];
        if(index<2 && voice.stream && voice.clip && voice.clip->id==id){voice.volume=volume;gain(voice);return;}
        voice=make(channel,id,volume,index<2);
    }
    gain(channels_[0]);
}
void AudioMixer::setVolume(AudioChannel channel,int value){
    volumes_[static_cast<int>(channel)]=std::clamp(value,0,100);
    for(auto& v:channels_)gain(v);for(auto& v:effects_)gain(v);
}
void AudioMixer::stopAll(){for(auto& v:channels_)v=Voice{};effects_.clear();}
void AudioMixer::pump(Voice& v){
    if(!v.stream)return;
    if(v.loop){
        const int target=std::max(static_cast<int>(v.info.bytes/2),v.info.frequency*v.info.channels*2/5);
        for(int i=0;i<128 && SDL_GetAudioStreamQueued(v.stream.get())<target;++i){
            if(!SDL_PutAudioStreamData(v.stream.get(),v.clip->wav.data()+v.info.offset,static_cast<int>(v.info.bytes))){v.stream.reset();break;}
        }
    }else if(SDL_GetAudioStreamQueued(v.stream.get())<=0 && SDL_GetAudioStreamAvailable(v.stream.get())<=0)v.stream.reset();
}
void AudioMixer::update(){
    for(auto& v:channels_)pump(v);
    for(auto& v:effects_)pump(v);
    effects_.erase(std::remove_if(effects_.begin(),effects_.end(),[](const auto& v){return !v.stream;}),effects_.end());
    gain(channels_[0]);
}
}
