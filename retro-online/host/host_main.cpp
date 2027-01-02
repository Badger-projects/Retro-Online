// Desktop-only test entry point (not part of the Switch NRO build).
// Runs the real App with the SDL "dummy" video driver and the software
// renderer so the UI can be exercised headlessly.
#define SDL_MAIN_HANDLED
#ifdef _WIN32
#include <winsock2.h>
#include <ws2tcpip.h>
#endif
#include <SDL.h>

#include <cstdlib>
#include <cstdio>

#include "app.h"
#include "fs_utils.h"

int main(int argc, char** argv) {
    (void)argc;
    (void)argv;
#ifdef _WIN32
    WSADATA wsa;
    if (WSAStartup(MAKEWORD(2, 2), &wsa) != 0) {
        fprintf(stderr, "WSAStartup failed\n");
    }
#endif
    SDL_SetMainReady();
    _putenv_s("SDL_VIDEODRIVER", "dummy");
    _putenv_s("SDL_AUDIODRIVER", "dummy");

    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO | SDL_INIT_GAMECONTROLLER | SDL_INIT_JOYSTICK) != 0) {
        fprintf(stderr, "SDL_Init failed: %s\n", SDL_GetError());
        return 1;
    }
    SDL_Window* win = SDL_CreateWindow("Retro Online (host test)", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
                                       1280, 720, 0);
    if (!win) {
        fprintf(stderr, "SDL_CreateWindow failed: %s\n", SDL_GetError());
        return 1;
    }
    SDL_Renderer* ren = SDL_CreateRenderer(win, -1, SDL_RENDERER_SOFTWARE);
    if (!ren) {
        fprintf(stderr, "SDL_CreateRenderer failed: %s\n", SDL_GetError());
        return 1;
    }

    int rc = 0;
    {
        App app;
        rc = app.run(win, ren, argc > 0 && argv[0] ? argv[0] : "");
    }
    SDL_DestroyRenderer(ren);
    SDL_DestroyWindow(win);
    SDL_Quit();
#ifdef _WIN32
    WSACleanup();
#endif
    return rc;
}
