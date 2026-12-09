#pragma once
#include "audio.hpp"
#include <SDL3/SDL.h>
#include <array>
#include <vector>
#include <memory>
namespace il {
class AudioMixer {
public:
    explicit AudioMixer(const AudioLibrary& library,bool enabled);
    ~AudioMixer();
    AudioMixer(const AudioMixer&)=delete;
    AudioMixer& operator=(const AudioMixer&)=delete;
    void play(AudioChannel channel,int id,int volume=100);
    void setVolume(AudioChannel channel,int value);
    void stopAll();
    void update();
    const std::array<int,4>& volumes()const noexcept{return volumes_;}
private:
    using Stream=std::unique_ptr<SDL_AudioStream,decltype(&SDL_DestroyAudioStream)>;
    struct Voice {
        Stream stream{nullptr,SDL_DestroyAudioStream};
        const AudioClip* clip=nullptr;
        WavInfo info{};
        int volume=100;
        bool loop=false;
        AudioChannel channel=AudioChannel::BGM;
    };
    const AudioLibrary& library_;
    bool enabled_=false;
    std::array<int,4> volumes_{100,100,100,100};
    std::array<Voice,3> channels_;
    std::vector<Voice> effects_;
    Voice make(AudioChannel,int,int,bool);
    void gain(Voice&);
    void pump(Voice&);
};
}
