// Retro Online - entry point.
#include <SDL.h>
#include <switch.h>

#include <cstdio>
#include <exception>
#include <string>
#include <typeinfo>
#include <unistd.h>

#include "app.h"
#include "fs_utils.h"

#ifdef __SWITCH__
// Diagnostic crash trace: if an uncaught exception or a direct abort() kills the
// process, leave a line in retro-online.log (flushed + fsync) before exiting.
// The link step wraps abort() (-Wl,--wrap=abort) so __wrap_abort catches both
// libstdc++'s std::terminate() and C assert()/abort() calls from the cores.
static void fatalTerminate() {
    try {
        std::exception_ptr e = std::current_exception();
        if (e) std::rethrow_exception(e);
        fsx::log_msg("FATAL: std::terminate sin excepcion activa");
    } catch (const std::exception& ex) {
        fsx::log_msg("FATAL: excepcion no capturada [%s]: %s", typeid(ex).name(), ex.what());
    } catch (...) {
        fsx::log_msg("FATAL: excepcion no capturada (tipo desconocido)");
    }
    fsx::log_msg("FATAL: std::terminate -> abort");
    std::abort();
}

extern "C" void __wrap_abort(void) {
    fsx::log_msg("FATAL: abort() llamado (retorno=%p)", __builtin_return_address(0));
    fsx::log_close();
    _exit(1);
    for (;;) {}
}
#endif

int main(int argc, char* argv[]) {
    const std::string selfPath = argc > 0 && argv[0] ? argv[0] : "";

#ifdef __SWITCH__
    std::set_terminate(fatalTerminate);
    // assert()/retro_assert() print "Assertion failed..." to stderr before
    // aborting; keep that text on the SD card too.
    freopen("sdmc:/switch/retro-online/stderr.log", "a", stderr);
#endif

    if (romfsInit() != 0) {
        fsx::log_msg("main: romfsInit failed");
    }
    // Network manager (RetroAchievements HTTPS) + BSD sockets for Gambatte's
    // network Game Link and netplay. nifm is optional: FTP/netplay already work
    // with sockets alone, so a nifm failure is only logged.
    bool nifmReady = false;
    const Result nifmRc = nifmInitialize(NifmServiceType_User);
    if (R_SUCCEEDED(nifmRc)) {
        nifmReady = true;
        fsx::log_msg("main: nifmInitialize OK");
    } else {
        fsx::log_msg("main: AVISO: nifmInitialize fallo (0x%08X)", static_cast<unsigned>(nifmRc));
    }
    if (R_SUCCEEDED(socketInitializeDefault())) {
        fsx::log_msg("main: socketInitializeDefault OK");
    } else {
        fsx::log_msg("main: AVISO: socketInitializeDefault fallo (el enlace por red no funcionara)");
    }

    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO | SDL_INIT_GAMECONTROLLER | SDL_INIT_JOYSTICK) != 0) {
        fsx::log_msg("main: SDL_Init failed: %s", SDL_GetError());
        romfsExit();
        return 1;
    }
    SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, "nearest");
    SDL_GameControllerEventState(SDL_ENABLE);

    SDL_Window* win = SDL_CreateWindow("Retro Online", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, 1920, 1080,
                                       SDL_WINDOW_FULLSCREEN);
    if (!win) {
        fsx::log_msg("main: SDL_CreateWindow(fullscreen) failed: %s", SDL_GetError());
        win = SDL_CreateWindow("Retro Online", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, 1280, 720, 0);
    }
    if (!win) {
        fsx::log_msg("main: SDL_CreateWindow failed: %s", SDL_GetError());
        SDL_Quit();
        romfsExit();
        return 1;
    }

    SDL_Renderer* ren = SDL_CreateRenderer(win, -1, SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC);
    if (!ren) {
        fsx::log_msg("main: renderer (accel+vsync) failed: %s", SDL_GetError());
        ren = SDL_CreateRenderer(win, -1, SDL_RENDERER_ACCELERATED);
    }
    if (!ren) {
        fsx::log_msg("main: renderer (accel) failed: %s", SDL_GetError());
        ren = SDL_CreateRenderer(win, -1, 0);
    }
    if (!ren) {
        fsx::log_msg("main: SDL_CreateRenderer failed: %s", SDL_GetError());
        SDL_DestroyWindow(win);
        SDL_Quit();
        romfsExit();
        return 1;
    }

    int rc = 0;
    {
        App app;
        rc = app.run(win, ren, selfPath);
    }

    SDL_DestroyRenderer(ren);
    SDL_DestroyWindow(win);
    SDL_Quit();
    socketExit();
    if (nifmReady) nifmExit();
    romfsExit();
    return rc;
}
