#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>
#include <lua.hpp>
#include <iostream>
#include <cstring>
#include <memory>

namespace {
bool testLua() {
    std::unique_ptr<lua_State, decltype(&lua_close)> vm(luaL_newstate(), lua_close);
    if (!vm) return false;
    if (luaL_dostring(vm.get(), "return 6 * 7") != LUA_OK) {
        std::cerr << lua_tostring(vm.get(), -1) << '\n';
        return false;
    }
    return lua_isinteger(vm.get(), -1) && lua_tointeger(vm.get(), -1) == 42;
}
struct SDLSession {
    ~SDLSession() { SDL_Quit(); }
};
}
int main(int argc, char** argv) {
    if (!testLua()) return 1;
    if (argc > 1 && std::strcmp(argv[1], "--self-test") == 0) return 0;
    const bool smoke = argc > 1 && std::strcmp(argv[1], "--smoke-test") == 0;
    if (smoke) {
        SDL_SetHint(SDL_HINT_VIDEO_DRIVER, "dummy");
        SDL_SetHint(SDL_HINT_RENDER_DRIVER, "software");
    }
    if (!SDL_Init(SDL_INIT_VIDEO)) { std::cerr << SDL_GetError(); return 2; }
    SDLSession session;
    SDL_Window* rawWindow = nullptr;
    SDL_Renderer* rawRenderer = nullptr;
    const bool created = SDL_CreateWindowAndRenderer("RPG Maker IL - Runtime test", 816, 624,
        smoke ? SDL_WINDOW_HIDDEN : 0, &rawWindow, &rawRenderer);
    std::unique_ptr<SDL_Window, decltype(&SDL_DestroyWindow)> window(rawWindow, SDL_DestroyWindow);
    std::unique_ptr<SDL_Renderer, decltype(&SDL_DestroyRenderer)> renderer(rawRenderer, SDL_DestroyRenderer);
    if (!created) { std::cerr << SDL_GetError(); return 3; }
    bool running = true;
    do {
        SDL_Event event;
        while (SDL_PollEvent(&event)) {
            if (event.type == SDL_EVENT_QUIT) running = false;
            if (event.type == SDL_EVENT_KEY_DOWN && event.key.key == SDLK_ESCAPE) running = false;
        }
        if (!SDL_SetRenderDrawColor(renderer.get(), 24, 28, 32, 255) ||
            !SDL_RenderClear(renderer.get()) || !SDL_RenderPresent(renderer.get())) {
            std::cerr << SDL_GetError(); return 4;
        }
        if (!smoke) SDL_Delay(16);
    } while (running && !smoke);
    return 0;
}
