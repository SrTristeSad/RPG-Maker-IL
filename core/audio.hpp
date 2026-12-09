#pragma once
#include <array>
#include <string>
#include <string_view>
#include <vector>
#include <cstdint>
namespace il {
enum class AudioChannel { BGM,BGS,ME,SE };
constexpr std::size_t maxAudioClipBytes=2*1024*1024,maxAudioLibraryBytes=4*1024*1024,maxAudioClips=128;
struct WavInfo {int frequency=0,channels=0;std::size_t offset=0,bytes=0;};
struct AudioClip {int id=0;std::string name,wav;};
struct AudioLibrary {
    std::vector<AudioClip> clips;
    std::array<int,4> sceneMusic{}; // title, map, battle, game over
};
WavInfo wavInfo(std::string_view wav);
const AudioClip* findAudio(const AudioLibrary&,int id) noexcept;
void validateAudio(const AudioLibrary&);
}
