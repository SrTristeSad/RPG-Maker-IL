#pragma once
#include <string>
#include <functional>
#include <string_view>
namespace il {
struct DialogueOptions {
    std::string speaker;
    int portrait=0,position=2,background=0,speed=30,color=0;
    bool operator==(const DialogueOptions& b)const noexcept{
        return speaker==b.speaker&&portrait==b.portrait&&position==b.position&&background==b.background&&speed==b.speed&&color==b.color;
    }
};
bool validDialogue(const DialogueOptions&) noexcept;
// Expand variable escapes, preserving all other UTF-8 bytes and unknown escapes.
std::string expandDialogue(std::string_view,const std::function<int(int)>&);
}
