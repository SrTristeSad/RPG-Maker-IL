#pragma once
#include "events.hpp"
#include "database.hpp"
#include <SDL3/SDL.h>
#include <memory>
namespace il {
class DialogueWindow {
public:
    explicit DialogueWindow(const SystemSettings&,const PictureLibrary&);
    ~DialogueWindow();
    void sync(const EventSequence&,int elapsedMs);
    // True means input was consumed by reveal or page advance.
    bool confirm();
    void draw(SDL_Renderer*,SDL_Texture* portrait);
private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
}
