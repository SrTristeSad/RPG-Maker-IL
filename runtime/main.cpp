#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>
#include <lua.hpp>
#include <iostream>
#include <cstring>
int main(int argc, char** argv) {
    lua_State* vm = luaL_newstate();
    if (!vm) return 1;
    lua_close(vm);
    if (argc > 1 && std::strcmp(argv[1], "--self-test") == 0) return 0;
    if (!SDL_Init(SDL_INIT_VIDEO)) { std::cerr << SDL_GetError(); return 2; }
    SDL_Window* window = nullptr;
    SDL_Renderer* renderer = nullptr;
    if (!SDL_CreateWindowAndRenderer("RPG Maker IL - Runtime test", 816, 624, 0, &window, &renderer)) {
        std::cerr << SDL_GetError(); SDL_Quit(); return 3;
    }
    bool running = true;
    while (running) {
        SDL_Event event;
        while (SDL_PollEvent(&event)) {
            if (event.type == SDL_EVENT_QUIT) running = false;
            if (event.type == SDL_EVENT_KEY_DOWN && event.key.key == SDLK_ESCAPE) running = false;
        }
        SDL_SetRenderDrawColor(renderer, 24, 28, 32, 255);
        SDL_RenderClear(renderer);
        SDL_RenderPresent(renderer);
        SDL_Delay(16);
    }
    SDL_DestroyRenderer(renderer);
    SDL_DestroyWindow(window);
    SDL_Quit();
    return 0;
}
