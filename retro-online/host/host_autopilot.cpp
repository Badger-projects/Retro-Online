// Desktop-only automation: simulates key presses through SDL events and
// saves screenshots of the real UI at interesting moments.
#include <SDL.h>

#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#include "app.h"
#include "fs_utils.h"

namespace {

void keyEvent(SDL_Keycode k, bool down) {
    SDL_Event e;
    SDL_zero(e);
    e.type = down ? SDL_KEYDOWN : SDL_KEYUP;
    e.key.timestamp = SDL_GetTicks();
    e.key.state = down ? SDL_PRESSED : SDL_RELEASED;
    e.key.repeat = 0;
    e.key.keysym.sym = k;
    e.key.keysym.scancode = SDL_GetScancodeFromKey(k);
    SDL_PushEvent(&e);
}

void pushQuit() {
    SDL_Event e;
    SDL_zero(e);
    e.type = SDL_QUIT;
    SDL_PushEvent(&e);
}

}  // namespace

void App::hostAutopilot(int f) {
    if (f == 0) {
        const char* d = getenv("RETRO_SHOT_DIR");
        hostShotDir_ = d && *d ? d : ".";
        fsx::ensure_dir(hostShotDir_);
        fsx::log_msg("autopilot: inicio, capturas en %s", hostShotDir_.c_str());
    }
    auto shot = [this, f](int at, const char* name) {
        if (f == at) hostPendingShot_ = name;
    };
    auto tap = [f](int at, SDL_Keycode k, int hold = 1) {
        if (f == at) keyEvent(k, true);
        if (f == at + hold) keyEvent(k, false);
    };
    // Simulated touch screen tap (SDL finger events, normalized coordinates).
    auto fingerTap = [f](int at, float vx, float vy) {
        if (f == at) {
            SDL_Event e;
            SDL_zero(e);
            e.type = SDL_FINGERDOWN;
            e.tfinger.type = SDL_FINGERDOWN;
            e.tfinger.timestamp = SDL_GetTicks();
            e.tfinger.touchId = 1;
            e.tfinger.fingerId = 1;
            e.tfinger.x = vx / 1280.0f;
            e.tfinger.y = vy / 720.0f;
            e.tfinger.pressure = 1.0f;
            SDL_PushEvent(&e);
        } else if (f == at + 2) {
            SDL_Event e;
            SDL_zero(e);
            e.type = SDL_FINGERUP;
            e.tfinger.type = SDL_FINGERUP;
            e.tfinger.timestamp = SDL_GetTicks();
            e.tfinger.touchId = 1;
            e.tfinger.fingerId = 1;
            e.tfinger.x = vx / 1280.0f;
            e.tfinger.y = vy / 720.0f;
            SDL_PushEvent(&e);
        }
    };

    // Simulated touch drag (finger down at y0, slides to y1 over `dur` frames, up).
    auto fingerDrag = [f](int at, int dur, float x, float y0, float y1) {
        if (f < at || f > at + dur) return;
        SDL_Event e;
        SDL_zero(e);
        if (f == at) {
            e.type = SDL_FINGERDOWN;
            e.tfinger.type = SDL_FINGERDOWN;
        } else if (f == at + dur) {
            e.type = SDL_FINGERUP;
            e.tfinger.type = SDL_FINGERUP;
        } else {
            e.type = SDL_FINGERMOTION;
            e.tfinger.type = SDL_FINGERMOTION;
        }
        e.tfinger.timestamp = SDL_GetTicks();
        e.tfinger.touchId = 1;
        e.tfinger.fingerId = 1;
        float t = dur > 0 ? static_cast<float>(f - at) / static_cast<float>(dur) : 1.0f;
        e.tfinger.x = x / 1280.0f;
        e.tfinger.y = (y0 + (y1 - y0) * t) / 720.0f;
        e.tfinger.pressure = 1.0f;
        SDL_PushEvent(&e);
    };

    // Pause menu = ZL + ZR pressed together (keys 1 = ZL, 2 = ZR).
    auto pauseTap = [f](int at) {
        if (f == at) {
            keyEvent(SDLK_1, true);
            keyEvent(SDLK_2, true);
        }
        if (f == at + 2) {
            keyEvent(SDLK_1, false);
            keyEvent(SDLK_2, false);
        }
    };

    // Keyboard: z=A, x=B, a=X, s=Y, return=+, backspace=-, q=L, e=R, 1=ZL, 2=ZR.
    static int autoMode = -1;
    static SDL_Joystick* vjoy1 = nullptr;
    static SDL_Joystick* vjoy2 = nullptr;
    if (f == 0) {
        const char* mode = getenv("RETRO_AUTOPILOT");
        autoMode = (mode && strcmp(mode, "nes") == 0)      ? 1
                   : (mode && strcmp(mode, "2p") == 0)     ? 2
                   : (mode && strcmp(mode, "cores") == 0)  ? 3
                   : (mode && strcmp(mode, "touch") == 0)  ? 4
                   : (mode && strcmp(mode, "mdvb") == 0)   ? 5
                   : (mode && strcmp(mode, "consoles") == 0) ? 6
                   : (mode && strcmp(mode, "rewind") == 0) ? 7
                   : (mode && strcmp(mode, "diagrams") == 0) ? 8
                   : (mode && strcmp(mode, "ftp") == 0) ? 9
                   : (mode && strcmp(mode, "mtp") == 0) ? 10
                   : (mode && strcmp(mode, "ldnlocal") == 0) ? 11
                   : (mode && strcmp(mode, "ldnjoin") == 0) ? 12
                   : (mode && strcmp(mode, "newconsoles") == 0) ? 13
                   : (mode && strcmp(mode, "newdiagrams") == 0) ? 14
                   : (mode && strcmp(mode, "netplay_host") == 0) ? 15
                   : (mode && strcmp(mode, "netplay_client") == 0) ? 16
                   : (mode && strcmp(mode, "gc") == 0) ? 17
                   : (mode && strcmp(mode, "fourpads") == 0) ? 18
                   : (mode && strcmp(mode, "update") == 0) ? 19
                   : (mode && strcmp(mode, "ra") == 0) ? 20
                   : (mode && strcmp(mode, "ra_settings") == 0) ? 21
                   : (mode && strcmp(mode, "ra_hardcore") == 0) ? 22
                   : (mode && strcmp(mode, "ra_enable_midgame") == 0) ? 23
                   : (mode && strcmp(mode, "ra_offline") == 0) ? 24
                                                            : 0;
    }
    if (autoMode == 8) {
        // Controls diagram tour (v1.4.0): needs all 8 consoles in the test dirs.
        // Starts on "Todas" (generic pad): move selection, remap B to Y, pick a
        // function chip, switch to the list view with X, tap the A button to
        // remap by touch, then visit every console profile and capture its pad.
        const int kFirst = 224, kPeriod = 60;
        const char* names[8] = {"gb", "gbc", "nes", "snes", "gba", "md", "vb", "n64"};
        shot(0, "00_splash");
        tap(1, SDLK_z, 1);
        shot(25, "01_library_all");
        tap(30, SDLK_RETURN, 1);
        tap(36, SDLK_DOWN, 1);
        tap(39, SDLK_DOWN, 1);
        tap(42, SDLK_DOWN, 1); // tab 3: Controles
        tap(47, SDLK_RIGHT, 1); // enter rows -> diagram view
        shot(58, "02_diagram_todas");
        tap(62, SDLK_LEFT, 1); // A -> Y
        shot(72, "03_diagram_todas_y");
        tap(76, SDLK_DOWN, 1); // Y -> B
        shot(86, "04_diagram_todas_b");
        tap(90, SDLK_z, 1); // A: remap B
        shot(100, "05_remap_capture_todas");
        tap(104, SDLK_s, 1); // press Y -> assigned
        shot(116, "06_remap_done_todas");
        tap(118, SDLK_DOWN, 1); // down to the function chips (fast forward)
        shot(128, "07_chip_selected_todas");
        tap(132, SDLK_a, 1); // X: list view
        shot(144, "08_controls_list_todas");
        tap(148, SDLK_a, 1); // X: back to the diagram
        shot(160, "09_diagram_todas_again");
        fingerTap(164, 1056, 318); // touch on the A button -> remap capture
        shot(178, "10_remap_capture_touch");
        tap(182, SDLK_s, 1); // assign Y
        shot(194, "11_remap_done_touch");
        tap(198, SDLK_x, 1); // B -> sidebar
        tap(202, SDLK_x, 1); // B -> library
        shot(216, "12_library_after_controls");
        for (int i = 0; i < 8; ++i) {
            const int b = kFirst + i * kPeriod;
            tap(b + 0, SDLK_s, 1);       // Y: console dropdown (next console)
            tap(b + 4, SDLK_DOWN, 1);
            tap(b + 8, SDLK_z, 1);       // accept
            tap(b + 13, SDLK_RETURN, 1); // Start: Settings
            tap(b + 18, SDLK_DOWN, 1);
            tap(b + 21, SDLK_DOWN, 1);
            tap(b + 24, SDLK_DOWN, 1);  // tab 3: Controles
            tap(b + 28, SDLK_RIGHT, 1); // enter rows -> diagram
            shot(b + 36, (std::string("13_diagram_") + names[i]).c_str());
            tap(b + 40, (i == 6) ? SDLK_RIGHT : SDLK_LEFT, 1); // move the selection
            shot(b + 48, (std::string("14_diagram_") + names[i] + "_sel").c_str());
            tap(b + 52, SDLK_x, 1); // B -> sidebar
            tap(b + 55, SDLK_x, 1); // B -> library
        }
        shot(kFirst + 8 * kPeriod, "15_library_end");
        if (f == kFirst + 8 * kPeriod + 8) {
            fsx::log_msg("autopilot: enviando SDL_QUIT");
            pushQuit();
        }
        return;
    }
    if (autoMode == 13) {
        // New systems flow: Master System, Game Gear, Saturn, Game & Watch and
        // Pokemon Mini (one test ROM per dir; only those dirs are scanned).
        // From Todos each console is the next one in the dropdown: Y, Down, A.
        shot(0, "00_splash");
        tap(1, SDLK_z, 1);
        shot(25, "01_library_all");
        const char* names[5] = {"sms", "gg", "sat", "gw", "pmini"};
        const int base = 30, step = 232;
        for (int i = 0; i < 5; ++i) {
            const int x = base + i * step;
            tap(x + 0, SDLK_s, 1);            // Y: console dropdown
            tap(x + 3, SDLK_DOWN, 1);         // next console
            shot(x + 14, (std::string("02_menu_") + names[i]).c_str());
            tap(x + 20, SDLK_z, 1);           // A: choose console
            shot(x + 32, (std::string("03_library_") + names[i]).c_str());
            tap(x + 38, SDLK_z, 1);           // A: launch first game
            shot(x + 174, (std::string("04_game_") + names[i]).c_str());
            pauseTap(x + 178);
            shot(x + 190, (std::string("05_pause_") + names[i]).c_str());
            for (int d = 1; d <= 5; ++d) tap(x + 192 + d * 2, SDLK_DOWN, 1); // Salir
            tap(x + 206, SDLK_z, 1);
            shot(x + 218, (std::string("06_library_after_") + names[i]).c_str());
        }
        if (f == base + 5 * step + 6) {
            fsx::log_msg("autopilot: enviando SDL_QUIT");
            pushQuit();
        }
        return;
    }
    if (autoMode == 14) {
        // Controls diagram tour for the new systems (same test dirs as mode 13):
        // from Todos choose the next console (Y, Down, A), open Settings with
        // Start, go to the Controles tab and enter the diagram view.
        shot(0, "00_splash");
        tap(1, SDLK_z, 1);
        shot(25, "01_library_all");
        const char* names[5] = {"sms", "gg", "sat", "gw", "pmini"};
        const int base = 30, step = 64;
        for (int i = 0; i < 5; ++i) {
            const int x = base + i * step;
            tap(x + 0, SDLK_s, 1);          // Y: console dropdown
            tap(x + 3, SDLK_DOWN, 1);       // next console
            tap(x + 7, SDLK_z, 1);          // A: choose
            tap(x + 13, SDLK_RETURN, 1);    // Start: Settings
            tap(x + 17, SDLK_DOWN, 1);
            tap(x + 20, SDLK_DOWN, 1);
            tap(x + 23, SDLK_DOWN, 1);      // tab 3: Controles
            tap(x + 28, SDLK_RIGHT, 1);     // rows -> diagram view
            shot(x + 42, (std::string("02_diagram_") + names[i]).c_str());
            tap(x + 46, SDLK_RIGHT, 1);     // move selection
            shot(x + 56, (std::string("03_diagram_") + names[i] + "_sel").c_str());
            tap(x + 59, SDLK_x, 1);         // B -> sidebar
            tap(x + 61, SDLK_x, 1);         // B -> library
        }
        if (f == base + 5 * step + 4) {
            fsx::log_msg("autopilot: enviando SDL_QUIT");
            pushQuit();
        }
        return;
    }
    if (autoMode == 15 || autoMode == 16) {
        // Online 2-player netplay on localhost: one instance is the host
        // (link mode 1, player 1), the other the client (link mode 2, 127.0.0.1).
        // Both launch the only NES ROM at frame 30. The host pauses/resumes
        // at 160/190 (the client must freeze and resume), then leaves the game
        // at ~256 (the client must detect the disconnection and return to the
        // library by itself).
        const bool host = autoMode == 15;
        shot(0, host ? "h00_splash" : "c00_splash");
        tap(1, SDLK_z, 1);
        shot(25, host ? "h01_library" : "c01_library");
        tap(30, SDLK_z, 1);            // launch the first game
        shot(90, host ? "h02_game_host" : "c02_game_client");
        if (host) tap(100, SDLK_RIGHT, 10); else tap(100, SDLK_LEFT, 10);
        if (host) tap(118, SDLK_z, 6); else tap(118, SDLK_x, 6);
        if (host) pauseTap(160);
        shot(host ? 175 : 135, host ? "h03_pause_host" : "c03_remote_paused_client");
        if (host) tap(190, SDLK_x, 1); // B: resume from pause (sends RESUME)
        shot(215, host ? "h04_game_host_resumed" : "c04_game_client_resumed");
        if (host) {
            pauseTap(240);
            for (int d = 1; d <= 5; ++d) tap(242 + d * 2, SDLK_DOWN, 1);
            tap(257, SDLK_z, 1);       // Salir al menu de juegos
        }
        shot(host ? 275 : 300, host ? "h05_library_host" : "c05_library_client_peer_left");
        if (f == 345) {
            fsx::log_msg("autopilot: enviando SDL_QUIT");
            pushQuit();
        }
        return;
    }
    if (autoMode == 19) {
        // Pending-update check: leave the splash, wait for the confirmation
        // dialog, accept it; host build swaps the files and exits.
        shot(0, "00_splash");
        tap(1, SDLK_z, 1);
        shot(120, "01_update_confirm");
        tap(125, SDLK_z, 1);
        shot(160, "02_after_update");
        if (f == 170) {
            fsx::log_msg("autopilot: enviando SDL_QUIT");
            pushQuit();
        }
        return;
    }
    if (autoMode == 24) {
        // Long offline-session run for testing the RA cache and pending unlock queue.
        shot(0, "00_splash");
        tap(1, SDLK_z, 1);
        tap(30, SDLK_z, 1);
        shot(650, "01_offline_game");
        shot(1000, "02_offline_game_late");
        if (f == 1050) {
            fsx::log_msg("autopilot: enviando SDL_QUIT");
            pushQuit();
        }
        return;
    }
    if (autoMode == 23) {
        // Enable RetroAchievements while a game is already running: launch with
        // RA disabled, pause -> Settings -> RA tab -> toggle On, wait for login
        // + game load and return to the game.
        shot(0, "00_splash");
        tap(1, SDLK_z, 1);
        shot(25, "01_library");
        tap(30, SDLK_z, 1);
        shot(85, "02_game_ra_off");
        pauseTap(95);
        for (int d = 1; d <= 5; ++d) tap(98 + d * 2, SDLK_DOWN, 1); // Ajustes
        tap(112, SDLK_z, 1);
        tap(118, SDLK_UP, 1);    // sidebar: tab 7 RetroAchievements
        tap(121, SDLK_RIGHT, 1); // enter rows
        shot(130, "03_ra_off_settings");
        tap(134, SDLK_z, 1);     // toggle On
        shot(205, "04_ra_enabled_midgame");
        tap(210, SDLK_x, 1);     // B: sidebar
        tap(213, SDLK_x, 1);     // B: close Settings -> Pause
        tap(218, SDLK_x, 1);     // B: resume game
        shot(330, "05_game_ra_active");
        if (f == 350) {
            fsx::log_msg("autopilot: enviando SDL_QUIT");
            pushQuit();
        }
        return;
    }
    if (autoMode == 22) {
        // Hardcore flow: launch a game, enable hardcore from Settings >
        // RetroAchievements (rcheevos raises RESET), then return to the pause
        // menu and confirm suspend points are blocked.
        shot(0, "00_splash");
        tap(1, SDLK_z, 1);
        shot(25, "01_library");
        tap(30, SDLK_z, 1);
        shot(85, "02_game");
        pauseTap(95);
        shot(108, "03_pause");
        for (int d = 1; d <= 5; ++d) tap(110 + d * 2, SDLK_DOWN, 1); // Ajustes
        tap(124, SDLK_z, 1);
        tap(130, SDLK_UP, 1);    // sidebar: tab 7 RetroAchievements
        tap(133, SDLK_RIGHT, 1); // enter rows
        shot(142, "04_ra_settings_game");
        tap(145, SDLK_DOWN, 1);
        tap(148, SDLK_DOWN, 1);
        tap(151, SDLK_DOWN, 1);  // row 3: Modo hardcore
        tap(154, SDLK_z, 1);     // toggle to Yes -> RESET event
        shot(172, "05_hardcore_enabled");
        tap(176, SDLK_x, 1);     // B: sidebar
        tap(179, SDLK_x, 1);     // B: close Settings -> Pause
        tap(184, SDLK_UP, 1);
        tap(187, SDLK_UP, 1);
        tap(190, SDLK_UP, 1);    // pause index 2: Crear
        tap(194, SDLK_z, 1);     // blocked by hardcore -> toast
        shot(204, "06_hardcore_blocked");
        tap(208, SDLK_x, 1);     // resume game
        shot(228, "07_game_after_reset");
        if (f == 245) {
            fsx::log_msg("autopilot: enviando SDL_QUIT");
            pushQuit();
        }
        return;
    }
    if (autoMode == 21) {
        // RetroAchievements settings tab: open Settings, cycle to the last tab
        // (RetroAchievements) and toggle it off/on with the mock server running.
        shot(0, "00_splash");
        tap(1, SDLK_z, 1);
        shot(25, "01_library");
        tap(30, SDLK_RETURN, 1); // Start: Settings
        shot(45, "02_settings_open");
        tap(50, SDLK_UP, 1);     // sidebar: last tab (RetroAchievements)
        tap(54, SDLK_RIGHT, 1);  // enter rows
        shot(72, "03_ra_settings");
        tap(78, SDLK_z, 1);      // toggle off
        shot(95, "04_ra_disabled");
        tap(105, SDLK_z, 1);     // toggle on -> reconnect/login
        shot(145, "05_ra_reenabled");
        if (f == 160) {
            fsx::log_msg("autopilot: enviando SDL_QUIT");
            pushQuit();
        }
        return;
    }
    if (autoMode == 20) {
        // RetroAchievements flow (mock server via RETRO_RA_HOST): log in, launch
        // the first NES game, open Pause > Logros, return to the game and wait
        // for the achievements to unlock, then view the unlocked list.
        shot(0, "00_splash");
        tap(1, SDLK_z, 1);
        shot(25, "01_library");
        tap(30, SDLK_z, 1); // launch the first game
        shot(85, "02_game_ra_loaded");
        pauseTap(100);
        shot(115, "03_pause_menu");
        for (int d = 1; d <= 4; ++d) tap(118 + d * 2, SDLK_DOWN, 1);
        tap(128, SDLK_z, 1);
        shot(145, "04_achievements_locked");
        tap(150, SDLK_x, 1); // B -> pause
        tap(155, SDLK_x, 1); // B -> resume game
        shot(425, "05_achievement_unlocked");
        pauseTap(435);
        for (int d = 1; d <= 4; ++d) tap(440 + d * 2, SDLK_DOWN, 1);
        tap(452, SDLK_z, 1);
        shot(470, "06_achievements_unlocked");
        tap(475, SDLK_x, 1);
        tap(480, SDLK_x, 1);
        if (f == 500) {
            fsx::log_msg("autopilot: enviando SDL_QUIT");
            pushQuit();
        }
        return;
    }
    if (autoMode == 18) {
        // Four-player test: attach four virtual controllers and press A on
        // pads 2, 3 and 4 after launching the first NES game.
        static SDL_Joystick* vj[4] = {};
        if (f == 4) {
            for (int i = 0; i < 4; ++i) {
                int idx = SDL_JoystickAttachVirtual(SDL_JOYSTICK_TYPE_GAMECONTROLLER, 6, 16, 0);
                vj[i] = SDL_JoystickOpen(idx);
            }
            fsx::log_msg("autopilot: cuatro mandos virtuales adjuntos");
        }
        shot(0, "00_splash");
        tap(1, SDLK_z, 1);
        shot(25, "01_library");
        tap(30, SDLK_z, 1);
        shot(90, "02_game");
        if (f == 120 && vj[1]) SDL_JoystickSetVirtualButton(vj[1], 0, 1);
        if (f == 130 && vj[2]) SDL_JoystickSetVirtualButton(vj[2], 0, 1);
        if (f == 140 && vj[3]) SDL_JoystickSetVirtualButton(vj[3], 0, 1);
        shot(165, "03_four_players");
        if (f == 185) {
            fsx::log_msg("autopilot: enviando SDL_QUIT");
            pushQuit();
        }
        return;
    }
    if (autoMode == 17) {
        // GameCube launcher flow: only a GC test image is present in the test
        // ROM dir. From "Todos": Y opens the console dropdown, Down selects
        // GameCube, A filters the library and A on the tile launches Dolphin NX.
        shot(0, "00_splash");
        tap(1, SDLK_z, 1);
        shot(25, "01_library_all");
        tap(30, SDLK_s, 1);   // Y: console dropdown
        tap(33, SDLK_DOWN, 1); // next console: GameCube
        shot(42, "02_menu_gc");
        tap(46, SDLK_z, 1);   // A: choose GameCube
        shot(60, "03_library_gc");
        tap(64, SDLK_z, 1);   // A: launch (host build logs the Dolphin NX request)
        shot(80, "04_launch_gc");
        if (f == 100) {
            fsx::log_msg("autopilot: enviando SDL_QUIT");
            pushQuit();
        }
        return;
    }
    if (autoMode == 9) {
        // FTP server toggle in Settings > Sistema. The external Python client
        // (tools not needed: see test notes) connects to port 5000 while the
        // main thread is paused for 14 s at frame 100.
        shot(0, "00_splash");
        tap(1, SDLK_z, 1);
        shot(25, "01_library");
        tap(30, SDLK_RETURN, 1);
        tap(36, SDLK_DOWN, 1);
        tap(39, SDLK_DOWN, 1);
        tap(42, SDLK_DOWN, 1);
        tap(45, SDLK_DOWN, 1);
        tap(48, SDLK_DOWN, 1); // tab 5: Sistema
        shot(58, "02_settings_system");
        tap(62, SDLK_RIGHT, 1); // enter rows (Idioma)
        tap(66, SDLK_DOWN, 1);
        tap(69, SDLK_DOWN, 1); // Servidor FTP
        shot(80, "03_settings_ftp_off");
        tap(84, SDLK_z, 1); // toggle FTP on
        shot(96, "04_settings_ftp_on");
        if (f == 100) {
            fsx::log_msg("autopilot: esperando cliente FTP externo (14 s)");
            SDL_Delay(14000);
        }
        tap(104, SDLK_DOWN, 1); // Ver registro (row 4)
        tap(107, SDLK_DOWN, 1); // Borrar registro (row 5)
        tap(110, SDLK_DOWN, 1); // Ultima sesion (row 6)
        tap(113, SDLK_DOWN, 1); // Direccion FTP (row 7)
        tap(116, SDLK_DOWN, 1); // Estado MTP (row 8)
        shot(128, "05_settings_ftp_address");
        tap(132, SDLK_UP, 1);
        tap(135, SDLK_UP, 1);
        tap(138, SDLK_UP, 1);
        tap(141, SDLK_UP, 1);
        tap(144, SDLK_UP, 1); // back to Servidor FTP (row 2)
        tap(149, SDLK_z, 1);  // toggle FTP off
        shot(161, "06_settings_ftp_off_again");
        if (f == 171) {
            fsx::log_msg("autopilot: enviando SDL_QUIT");
            pushQuit();
        }
        return;
    }
    if (autoMode == 10) {
        // MTP server toggle in Settings > Sistema (v1.5.0). The host build uses
        // the loopback transport: with RETRO_MTP_FAKE_USB=1 it reports a PC
        // connected over USB 3; without it the server stays "waiting for PC".
        shot(0, "00_splash");
        tap(1, SDLK_z, 1);
        shot(25, "01_library");
        tap(30, SDLK_RETURN, 1);
        tap(36, SDLK_DOWN, 1);
        tap(39, SDLK_DOWN, 1);
        tap(42, SDLK_DOWN, 1);
        tap(45, SDLK_DOWN, 1);
        tap(48, SDLK_DOWN, 1); // tab 5: Sistema
        shot(58, "02_settings_system");
        tap(62, SDLK_RIGHT, 1); // enter rows (Idioma)
        tap(66, SDLK_DOWN, 1);
        tap(69, SDLK_DOWN, 1);
        tap(72, SDLK_DOWN, 1); // Servidor MTP (row 3)
        shot(84, "03_settings_mtp_off");
        tap(88, SDLK_z, 1); // toggle MTP on
        shot(100, "04_settings_mtp_on");
        shot(118, "05_settings_mtp_connected");
        tap(122, SDLK_DOWN, 1); // Ver registro (4)
        tap(125, SDLK_DOWN, 1); // Borrar registro (5)
        tap(128, SDLK_DOWN, 1); // Ultima sesion (6)
        tap(131, SDLK_DOWN, 1); // Direccion FTP (7)
        tap(134, SDLK_DOWN, 1); // Estado MTP (8)
        shot(146, "06_settings_mtp_status");
        tap(150, SDLK_UP, 1);
        tap(153, SDLK_UP, 1);
        tap(156, SDLK_UP, 1);
        tap(159, SDLK_UP, 1);
        tap(162, SDLK_UP, 1); // back to Servidor MTP
        tap(167, SDLK_z, 1);  // toggle MTP off
        shot(179, "07_settings_mtp_off_again");
        if (f == 189) {
            fsx::log_msg("autopilot: enviando SDL_QUIT");
            pushQuit();
        }
        return;
    }
    if (autoMode == 11 || autoMode == 12) {
        // Local wireless Game Link (v1.6.0), host/join UI path. The host build
        // simulates LDN with RETRO_LDN_FAKE=host|join: ldnlocal selects
        // "Local · crear sala" (mode 3) and launches a GB game; ldnjoin selects
        // "Local · buscar sala" (mode 4) and launches the same game. Run both
        // against each other (RETRO_LDN_FAKE_HOST=127.0.0.1 for the joiner) and
        // the real Gambatte TCP Game Link connects over localhost.
        const bool join = (autoMode == 12);
        const int targetMode = join ? 4 : 3;
        shot(0, "00_splash");
        tap(1, SDLK_z, 1);
        shot(25, "01_library");
        tap(30, SDLK_RETURN, 1);
        tap(36, SDLK_DOWN, 1);
        tap(39, SDLK_DOWN, 1);
        tap(42, SDLK_DOWN, 1);
        tap(45, SDLK_DOWN, 1);
        tap(48, SDLK_DOWN, 1);
        tap(51, SDLK_DOWN, 1); // tab 6: Enlace
        shot(62, (std::string(join ? "02_settings_link_join" : "02_settings_link_host")).c_str());
        tap(66, SDLK_RIGHT, 1); // enter rows (Modo de enlace)
        for (int k = 0; k < targetMode; ++k) tap(70 + k * 3, SDLK_RIGHT, 1); // 0 -> 3 / 4
        shot(84, (std::string(join ? "03_link_mode_local_find" : "03_link_mode_local_create")).c_str());
        tap(88, SDLK_DOWN, 1); // Puerto
        tap(91, SDLK_DOWN, 1); // IP 1/4 (hidden in local modes)
        shot(102, (std::string(join ? "04_link_join_octets_hidden" : "04_link_host_octets_hidden")).c_str());
        tap(106, SDLK_DOWN, 1);
        tap(109, SDLK_DOWN, 1);
        tap(112, SDLK_DOWN, 1);
        tap(115, SDLK_DOWN, 1); // IP local (row 6)
        tap(118, SDLK_DOWN, 1); // Estado local (row 7)
        shot(130, (std::string(join ? "05_link_join_state_idle" : "05_link_host_state_idle")).c_str());
        tap(134, SDLK_x, 1); // B -> sidebar
        tap(137, SDLK_x, 1); // B -> library
        tap(142, SDLK_z, 1); // A: launch the first GB/GBC game with the local room
        shot(310, (std::string(join ? "06_game_link_join" : "06_game_link_host")).c_str());
        shot(420, (std::string(join ? "07_game_link_join_later" : "07_game_link_host_later")).c_str());
        // Pause -> Ajustes -> Enlace: Estado local while the room/link is active.
        pauseTap(432);
        tap(438, SDLK_DOWN, 1);
        tap(441, SDLK_DOWN, 1);
        tap(444, SDLK_DOWN, 1);
        tap(447, SDLK_DOWN, 1);
        tap(452, SDLK_z, 1); // Ajustes (from Pause)
        tap(458, SDLK_UP, 1); // sidebar: tab 0 -> Enlace (6)
        tap(462, SDLK_RIGHT, 1); // enter rows
        tap(466, SDLK_DOWN, 1);
        tap(469, SDLK_DOWN, 1);
        tap(472, SDLK_DOWN, 1);
        tap(475, SDLK_DOWN, 1);
        tap(478, SDLK_DOWN, 1);
        tap(481, SDLK_DOWN, 1); // IP local (row 6)
        tap(484, SDLK_DOWN, 1); // Estado local (row 7)
        shot(496, (std::string(join ? "08_link_join_state_active" : "08_link_host_state_active")).c_str());
        tap(500, SDLK_x, 1); // B -> sidebar
        tap(503, SDLK_x, 1); // B -> Pause
        tap(508, SDLK_x, 1); // B -> resume game
        shot(650, (std::string(join ? "09_game_link_join_end" : "09_game_link_host_end")).c_str());
        if (f == 660) {
            fsx::log_msg("autopilot: enviando SDL_QUIT");
            pushQuit();
        }
        return;
    }
    if (autoMode == 7) {
        // X toggles sort in the library; ZL opens the NSO-style rewind timeline
        // with periodic snapshots, Left chooses an older one, A restores, B cancels.
        shot(0, "00_splash");
        tap(1, SDLK_z, 1);
        shot(25, "01_library_az");
        tap(28, SDLK_a, 1); // X: sort A-Z -> Recientes
        shot(40, "02_library_recent");
        tap(44, SDLK_a, 1); // X: back to A-Z
        tap(50, SDLK_z, 1); // launch first game
        shot(160, "03_game_playing");
        // Wait ~6 s of gameplay for several 2-second snapshots.
        tap(445, SDLK_1, 1); // ZL: open rewind timeline
        shot(460, "04_rewind_overlay");
        tap(466, SDLK_LEFT, 1);
        tap(470, SDLK_LEFT, 1);
        shot(482, "05_rewind_selected_older");
        tap(486, SDLK_z, 1); // A: restore
        shot(525, "06_rewind_restored");
        tap(532, SDLK_1, 1); // ZL: open again
        shot(546, "07_rewind_overlay_again");
        tap(550, SDLK_x, 1); // B: cancel
        shot(564, "08_rewind_cancelled");
        if (f == 572) {
            fsx::log_msg("autopilot: enviando SDL_QUIT");
            pushQuit();
        }
        return;
    }
    if (autoMode == 3) {
        // SNES + GBA cores, console dropdown and dynamic availability.
        // Test dirs only contain SNES + GBA ROMs, so the dropdown must list
        // just Todos, SNES and GBA (empty consoles are hidden).
        shot(0, "00_splash");
        tap(1, SDLK_z, 1);
        shot(25, "01_library");
        tap(30, SDLK_LEFT, 2);
        tap(35, SDLK_UP, 2); // badge focused
        tap(42, SDLK_z, 1);  // A opens the dropdown (does not cycle)
        shot(54, "02_console_menu");
        tap(58, SDLK_DOWN, 1); // SNES
        shot(68, "03_console_menu_snes");
        tap(72, SDLK_z, 1); // accept SNES -> focus returns to the grid
        shot(84, "04_library_snes");
        tap(90, SDLK_z, 1); // launch first SNES game
        shot(150, "05_game_snes");
        pauseTap(156);
        shot(168, "06_pause_snes");
        tap(172, SDLK_DOWN);
        tap(175, SDLK_DOWN);
        tap(180, SDLK_z, 1); // slots
        tap(184, SDLK_z, 1); // save slot 1
        shot(194, "07_pause_snes_saved");
        tap(198, SDLK_x, 1);
        tap(202, SDLK_x, 1);
        shot(212, "08_game_snes_back");
        pauseTap(218);
        tap(224, SDLK_DOWN);
        tap(227, SDLK_DOWN);
        tap(230, SDLK_DOWN);
        tap(233, SDLK_DOWN);
        tap(236, SDLK_DOWN);
        tap(240, SDLK_z, 1); // leave -> auto + resume
        shot(252, "09_library_snes_auto");
        tap(256, SDLK_z, 1); // relaunch SNES: auto resume
        shot(312, "10_game_snes_auto_resumed");
        pauseTap(318);
        tap(324, SDLK_DOWN);
        tap(327, SDLK_DOWN);
        tap(330, SDLK_DOWN);
        tap(333, SDLK_DOWN);
        tap(336, SDLK_DOWN);
        tap(340, SDLK_z, 1);
        shot(352, "11_library_snes_auto2");
        // Switch to GBA with the Y shortcut: opens the dropdown on the
        // current console (SNES), Down -> GBA, A accepts.
        tap(356, SDLK_s, 1);
        shot(368, "12_console_menu_y");
        tap(372, SDLK_DOWN, 1); // SNES -> GBA
        tap(378, SDLK_z, 1);    // accept GBA
        shot(390, "13_library_gba");
        tap(396, SDLK_z, 1); // launch GBA
        shot(456, "14_game_gba");
        pauseTap(462);
        shot(474, "15_pause_gba");
        tap(478, SDLK_DOWN);
        tap(481, SDLK_DOWN);
        tap(486, SDLK_z, 1); // slots
        tap(490, SDLK_z, 1); // save slot 1
        shot(500, "16_pause_gba_saved");
        tap(504, SDLK_x, 1);
        tap(508, SDLK_x, 1);
        shot(518, "17_game_gba_back");
        pauseTap(524);
        tap(530, SDLK_DOWN);
        tap(533, SDLK_DOWN);
        tap(536, SDLK_DOWN);
        tap(539, SDLK_DOWN);
        tap(542, SDLK_DOWN);
        tap(546, SDLK_z, 1);
        shot(558, "18_library_gba_auto");
        tap(562, SDLK_z, 1); // relaunch GBA: auto resume
        shot(620, "19_game_gba_auto_resumed");
        if (f == 628) {
            fsx::log_msg("autopilot: enviando SDL_QUIT");
            pushQuit();
        }
        return;
    }
    if (autoMode == 4) {
        // Touch screen flow (simulated SDL finger events, virtual 1280x720 coords).
        // Splash: tap anywhere.
        fingerTap(2, 640, 360);
        shot(25, "00_library_touch");
        // Badge (52,52): tap opens the visual console dropdown; tap a row to pick.
        // Available here: Todos (y=82), GB (130), GBC (178), NES (226).
        fingerTap(27, 52, 52);
        shot(34, "01_console_menu_touch");
        fingerTap(38, 300, 130); // GB
        shot(45, "02_console_gb_touch");
        fingerTap(48, 52, 52);
        fingerTap(52, 300, 178); // GBC
        shot(58, "03_console_gbc_touch");
        fingerTap(61, 52, 52);
        fingerTap(65, 300, 226); // NES
        shot(72, "04_console_nes_touch");
        fingerTap(75, 52, 52);
        fingerTap(79, 300, 82); // Todos
        shot(86, "05_console_all_touch");
        // Tap the selected first tile -> launches it (NES game on Todos).
        fingerTap(126, 251, 167);
        shot(187, "07_game_launched_touch");
        // Pause -> tap "Crear punto de suspension" (index 2) -> slot 1 card.
        pauseTap(192);
        shot(206, "08_pause_touch");
        fingerTap(210, 500, 352);
        shot(222, "09_pause_slots_touch");
        fingerTap(226, 900, 137);
        shot(240, "10_pause_saved_touch");
        // Tap top-left (P1) to resume.
        fingerTap(244, 100, 60);
        shot(256, "11_game_resumed_touch");
        // Pause -> tap Ajustes (index 4) -> category Biblioteca -> rows.
        pauseTap(262);
        fingerTap(268, 500, 478);
        shot(282, "12_settings_touch");
        fingerTap(286, 200, 466); // category Biblioteca (v1.4.0 nav: y=216+4*56+26)
        shot(298, "13_settings_library_touch");
        fingerTap(302, 900, 156); // row 0 right (y=132+24): sort -> Recientes
        shot(314, "14_settings_sort_touch");
        fingerTap(318, 560, 156); // row 0 left: sort -> A-Z
        fingerTap(322, 900, 208); // row 1 right (y=184+24): Solo favoritos -> Si
        shot(336, "15_settings_onlyfav_touch");
        fingerTap(340, 900, 208); // back to No
        fingerTap(344, 1200, 685); // back -> sidebar
        shot(356, "16_settings_sidebar_touch");
        fingerTap(360, 1200, 685); // back -> Pause
        shot(372, "17_pause_after_settings_touch");
        // Tap "Reiniciar juego" (index 3) -> confirm -> tap "No".
        fingerTap(376, 500, 414);
        shot(388, "18_confirm_touch");
        fingerTap(392, 800, 460);
        shot(404, "19_pause_after_no_touch");
        // Tap "Salir a la seleccion de juegos" (index 5).
        fingerTap(408, 500, 542);
        shot(422, "20_library_after_exit_touch");
        // Sidebar icons: Puntos de suspension (52,540), then Biblioteca (52,474).
        fingerTap(426, 52, 540);
        shot(438, "21_library_suspend_touch");
        fingerTap(442, 52, 474);
        shot(454, "22_library_all_touch");
        // Tap the second tile (selects), then tap it again (launches).
        fingerTap(458, 545, 167);
        shot(470, "23_library_second_selected_touch");
        fingerTap(474, 545, 167);
        shot(528, "24_game_second_touch");
        // Pause -> Crear (index 2) -> slot 1 (saves this game) -> Cargar (index 1) -> slot 1.
        pauseTap(532);
        fingerTap(540, 500, 352);
        shot(552, "25_pause_create_touch");
        fingerTap(556, 900, 137);
        shot(568, "26_pause_saved_second_touch");
        fingerTap(572, 500, 286);
        shot(584, "27_pause_load_touch");
        fingerTap(588, 900, 137);
        shot(614, "28_game_loaded_touch");
        // Back to the library, then drag the cover grid with the finger.
        pauseTap(624);
        tap(632, SDLK_DOWN);
        tap(635, SDLK_DOWN);
        tap(638, SDLK_DOWN);
        tap(641, SDLK_DOWN);
        tap(644, SDLK_DOWN);
        tap(648, SDLK_z, 1); // Salir a la seleccion de juegos
        shot(664, "29_library_before_drag_touch");
        // Drag up ~350 px over 14 frames: grid follows finger + inertia + snap.
        fingerDrag(672, 14, 700, 500, 150);
        shot(680, "30_library_dragging_touch");
        shot(825, "31_library_after_drag_touch");
        // Short drag (20 px, below Input's 0.03 tap threshold): must scroll a
        // little and must NOT be treated as a tap (no launch).
        fingerDrag(838, 6, 700, 500, 480);
        shot(905, "32_library_after_short_drag_touch");
        if (f == 915) {
            fsx::log_msg("autopilot: enviando SDL_QUIT");
            pushQuit();
        }
        return;
    }
    if (autoMode == 5) {
        // Mega Drive (Genesis Plus GX) + Virtual Boy (Beetle VB) flow.
        // Test dirs: one .bin Mega Drive ROM and one .vb Virtual Boy ROM.
        shot(0, "00_splash");
        tap(1, SDLK_z, 1);
        shot(25, "01_library_md_vb");
        tap(30, SDLK_s, 1); // Y opens dropdown on Todos: Todos, MD, VB
        shot(42, "02_menu_md_vb");
        tap(46, SDLK_DOWN, 1); // MD
        shot(56, "03_menu_md");
        tap(60, SDLK_z, 1); // select MD
        shot(72, "04_library_md");
        tap(78, SDLK_z, 1); // launch Mega Drive
        shot(160, "05_game_md");
        pauseTap(166);
        shot(178, "06_pause_md");
        tap(182, SDLK_DOWN);
        tap(185, SDLK_DOWN);
        tap(190, SDLK_z, 1); // slots
        tap(194, SDLK_z, 1); // save slot 0
        shot(204, "07_pause_md_saved");
        tap(208, SDLK_x, 1);
        tap(212, SDLK_x, 1);
        shot(222, "08_game_md_back");
        pauseTap(228);
        tap(234, SDLK_DOWN);
        tap(237, SDLK_DOWN);
        tap(240, SDLK_DOWN);
        tap(243, SDLK_DOWN);
        tap(246, SDLK_DOWN);
        tap(250, SDLK_z, 1); // leave -> auto + resume
        shot(262, "09_library_md_auto");
        tap(266, SDLK_z, 1); // relaunch MD: auto resume
        shot(326, "10_game_md_resumed");
        pauseTap(332);
        tap(338, SDLK_DOWN);
        tap(341, SDLK_DOWN);
        tap(344, SDLK_DOWN);
        tap(347, SDLK_DOWN);
        tap(350, SDLK_DOWN);
        tap(354, SDLK_z, 1);
        shot(366, "11_library_md_auto2");
        // Y menu (opens on MD) -> Down -> VB -> accept
        tap(370, SDLK_s, 1);
        tap(376, SDLK_DOWN, 1);
        shot(384, "12_menu_vb");
        tap(388, SDLK_z, 1);
        shot(400, "13_library_vb");
        tap(406, SDLK_z, 1); // launch Virtual Boy
        shot(530, "14_game_vb");
        pauseTap(536);
        shot(548, "15_pause_vb");
        tap(552, SDLK_DOWN);
        tap(555, SDLK_DOWN);
        tap(560, SDLK_z, 1); // slots
        tap(564, SDLK_z, 1); // save slot 0
        shot(574, "16_pause_vb_saved");
        tap(578, SDLK_x, 1);
        tap(582, SDLK_x, 1);
        shot(592, "17_game_vb_back");
        pauseTap(598);
        tap(604, SDLK_DOWN, 1); // Cargar
        tap(608, SDLK_z, 1);    // slots
        tap(612, SDLK_z, 1);    // load slot 0
        shot(648, "18_game_vb_loaded");
        pauseTap(654);
        tap(660, SDLK_DOWN);
        tap(663, SDLK_DOWN);
        tap(666, SDLK_DOWN);
        tap(669, SDLK_DOWN);
        tap(672, SDLK_DOWN);
        tap(676, SDLK_z, 1); // leave -> auto + resume
        shot(688, "19_library_vb_auto");
        tap(692, SDLK_z, 1); // relaunch VB: auto resume
        shot(766, "20_game_vb_resumed");
        // Pause -> Ajustes -> change shader: edits the VB profile only.
        pauseTap(772);
        tap(778, SDLK_DOWN);
        tap(781, SDLK_DOWN);
        tap(784, SDLK_DOWN);
        tap(787, SDLK_DOWN);
        tap(792, SDLK_z, 1); // Ajustes (index 4, opened from Pause)
        shot(804, "21_settings_vb_from_pause");
        tap(808, SDLK_RIGHT, 1); // enter rows (scale)
        tap(812, SDLK_DOWN, 1);  // shader
        tap(816, SDLK_RIGHT, 1); // shader -> Suave
        shot(826, "22_settings_vb_shader");
        tap(830, SDLK_x, 1); // B -> sidebar
        tap(834, SDLK_x, 1); // B -> close settings -> Pause
        shot(846, "23_pause_vb_after_settings");
        tap(850, SDLK_x, 1); // B resumes the game
        shot(862, "24_game_vb_after_settings");
        if (f == 870) {
            fsx::log_msg("autopilot: enviando SDL_QUIT");
            pushQuit();
        }
        return;
    }
    if (autoMode == 6) {
        // Console dropdown (A on badge / Y), hiding empty consoles, per-console
        // settings profiles and N64 placeholder. Test dirs: gb, gbc, nes, md, vb
        // and a dummy n64 ROM (no snes/gba dirs -> those consoles are hidden).
        shot(0, "00_splash");
        tap(1, SDLK_z, 1);
        shot(25, "01_library_all");
        tap(30, SDLK_LEFT, 2);
        tap(35, SDLK_UP, 2); // badge focused
        shot(44, "02_badge_focused");
        tap(48, SDLK_z, 1); // A opens the dropdown
        shot(62, "03_console_menu_all");
        tap(66, SDLK_DOWN, 1); // GB
        shot(76, "04_console_menu_gb");
        tap(80, SDLK_z, 1); // select GB
        shot(92, "05_library_gb");
        // Per-console settings for GB: shader -> Suave, sort -> Recientes.
        tap(98, SDLK_RETURN, 1); // Start -> Settings (profile GB)
        shot(110, "06_settings_gb_profile");
        tap(116, SDLK_RIGHT, 1); // enter rows (scale)
        tap(120, SDLK_DOWN, 1);  // shader
        tap(124, SDLK_RIGHT, 1); // shader -> Suave
        shot(134, "07_settings_gb_shader");
        tap(138, SDLK_x, 1); // B -> sidebar (tab Pantalla)
        tap(142, SDLK_DOWN, 1);
        tap(145, SDLK_DOWN, 1);
        tap(148, SDLK_DOWN, 1);
        tap(151, SDLK_DOWN, 1); // tab Biblioteca
        tap(156, SDLK_RIGHT, 1); // enter rows (sort)
        tap(160, SDLK_RIGHT, 1); // sort -> Recientes
        shot(170, "08_settings_gb_library");
        tap(174, SDLK_x, 1);
        tap(178, SDLK_x, 1); // close settings -> library
        shot(190, "09_library_gb_edited");
        // Y menu opens on GB; Down x2 -> NES; accept.
        tap(196, SDLK_s, 1);
        shot(208, "10_menu_y_gb");
        tap(212, SDLK_DOWN, 1); // GBC
        tap(215, SDLK_DOWN, 1); // NES
        tap(220, SDLK_z, 1);
        shot(232, "11_library_nes");
        // Settings for NES: profile starts from global values (Nitido, A-Z).
        tap(238, SDLK_RETURN, 1);
        shot(250, "12_settings_nes_profile");
        tap(256, SDLK_RIGHT, 1);
        tap(260, SDLK_DOWN, 1); // shader row
        shot(270, "13_settings_nes_shader");
        tap(274, SDLK_x, 1);
        tap(278, SDLK_x, 1);
        shot(290, "14_library_nes_back");
        // Y menu -> MD -> VB -> N64.
        tap(296, SDLK_s, 1);
        tap(300, SDLK_DOWN, 1); // MD
        tap(303, SDLK_DOWN, 1); // VB
        tap(306, SDLK_DOWN, 1); // N64
        shot(318, "15_console_menu_n64");
        tap(322, SDLK_z, 1);
        shot(334, "16_library_n64");
        tap(340, SDLK_z, 1); // N64 has no core yet: toast, stays in library
        shot(356, "17_n64_unsupported_toast");
        // Arrow cycling only visits consoles with games.
        tap(362, SDLK_LEFT, 2);
        tap(367, SDLK_UP, 2); // badge focused
        tap(372, SDLK_RIGHT, 1); // N64 -> Todos
        shot(384, "18_cycle_todos");
        tap(388, SDLK_RIGHT, 1); // GB
        shot(400, "19_cycle_gb");
        tap(404, SDLK_RIGHT, 1); // GBC
        tap(408, SDLK_RIGHT, 1); // NES
        tap(412, SDLK_RIGHT, 1); // MD
        tap(416, SDLK_RIGHT, 1); // VB
        tap(420, SDLK_RIGHT, 1); // N64
        shot(432, "20_cycle_n64");
        tap(436, SDLK_z, 1); // A opens menu on N64
        shot(448, "21_menu_on_n64");
        tap(452, SDLK_x, 1); // B closes without changes
        shot(464, "22_library_after_close");
        // N64 profile: Settings > Controles must list the N64 buttons
        // (A, B, Z, L, R, Start, C-Up, C-Down), not the Game Boy ones.
        tap(468, SDLK_x, 1); // B: leave the sidebar badge focus -> grid
        tap(474, SDLK_RETURN, 1); // Start: open Settings (N64 profile)
        shot(486, "23_settings_n64_profile");
        tap(492, SDLK_DOWN, 1);
        tap(495, SDLK_DOWN, 1);
        tap(498, SDLK_DOWN, 1); // tab 3: Controles
        tap(503, SDLK_RIGHT, 1); // enter rows
        shot(515, "24_settings_n64_controls");
        tap(519, SDLK_x, 1);
        tap(523, SDLK_x, 1);
        if (f == 534) {
            fsx::log_msg("autopilot: enviando SDL_QUIT");
            pushQuit();
        }
        return;
    }
    if (autoMode == 2) {
        // Two-player NES test: attach two virtual controllers (pad 0 unused,
        // pad 1 = player 2), launch an NES game and press pad 2 buttons.
        if (f == 4) {
            int i1 = SDL_JoystickAttachVirtual(SDL_JOYSTICK_TYPE_GAMECONTROLLER, 6, 16, 0);
            int i2 = SDL_JoystickAttachVirtual(SDL_JOYSTICK_TYPE_GAMECONTROLLER, 6, 16, 0);
            vjoy1 = SDL_JoystickOpen(i1);
            vjoy2 = SDL_JoystickOpen(i2);
            fsx::log_msg("autopilot: mandos virtuales adjuntos idx=%d,%d", i1, i2);
        }
        shot(0, "00_splash");
        tap(1, SDLK_z, 1);
        shot(25, "01_library");
        tap(30, SDLK_z, 1);   // launch first game (NES filter via config.ini)
        shot(120, "02_game_before_2p");
        if (f == 130 && vjoy2) SDL_JoystickSetVirtualAxis(vjoy2, 1, -30000); // pad 2 stick up
        if (f == 130 && vjoy2) SDL_JoystickSetVirtualButton(vjoy2, 0, 1);    // pad 2 A
        if (f == 131 && vjoy2) SDL_JoystickSetVirtualButton(vjoy2, 1, 1);    // pad 2 B
        shot(160, "03_game_2p_active");
        if (f == 170 && vjoy2) {
            SDL_JoystickSetVirtualAxis(vjoy2, 1, 0);
            SDL_JoystickSetVirtualButton(vjoy2, 0, 0);
            SDL_JoystickSetVirtualButton(vjoy2, 1, 0);
        }
        if (f == 180) {
            fsx::log_msg("autopilot: enviando SDL_QUIT");
            pushQuit();
        }
        return;
    }
    if (autoMode == 1) {
        // NES / console selector scripted flow.
        shot(0, "00_splash");
        tap(1, SDLK_z, 1);
        shot(25, "01_library_all");
        // Open the sidebar from the first tile and move up to the console badge.
        tap(30, SDLK_LEFT, 2);
        tap(35, SDLK_UP, 2);
        shot(44, "02_console_selector_all");
        tap(48, SDLK_RIGHT, 1); // -> GB
        shot(58, "03_console_gb");
        tap(62, SDLK_RIGHT, 1); // -> GBC
        shot(72, "04_console_gbc");
        tap(76, SDLK_RIGHT, 1); // -> NES
        shot(86, "05_console_nes");
        tap(90, SDLK_x, 1);     // B: back to the grid (NES filter active)
        tap(96, SDLK_z, 1);     // A: launch first NES game
        shot(165, "06_nes_game");
        // Pause, create a suspend point in slot 1 (uses a 160x144 thumbnail).
        pauseTap(172);
        shot(184, "07_nes_pause");
        tap(188, SDLK_DOWN);
        tap(191, SDLK_DOWN);
        tap(196, SDLK_z, 1);
        shot(204, "08_nes_pause_slots");
        tap(208, SDLK_z, 1);
        shot(220, "09_nes_pause_saved");
        tap(224, SDLK_x, 1);    // B: back to the pause column
        tap(228, SDLK_x, 1);    // B: resume
        shot(240, "10_nes_back_to_game");
        // Pause -> "Salir a la seleccion de juegos" (index 5): auto + resume.
        pauseTap(246);
        tap(252, SDLK_DOWN);
        tap(255, SDLK_DOWN);
        tap(258, SDLK_DOWN);
        tap(261, SDLK_DOWN);
        tap(264, SDLK_DOWN);
        tap(268, SDLK_z, 1);
        shot(280, "11_nes_library_after_exit");
        // A: auto-resume the NES game.
        tap(286, SDLK_z, 1);
        shot(330, "12_nes_auto_resumed");
        // Pause -> Ajustes from the pause menu (NES game loaded), then back.
        pauseTap(336);
        tap(342, SDLK_DOWN);
        tap(345, SDLK_DOWN);
        tap(348, SDLK_DOWN);
        tap(351, SDLK_DOWN);
        tap(356, SDLK_z, 1);
        shot(368, "13_nes_settings_from_pause");
        tap(372, SDLK_x, 1);
        shot(382, "14_nes_pause_after_settings");
        if (f == 388) {
            fsx::log_msg("autopilot: enviando SDL_QUIT");
            pushQuit();
        }
        return;
    }

    // Splash -> press A to skip it.
    shot(0, "00_splash");
    tap(1, SDLK_z, 1);
    shot(25, "01_library_es");

    // Select the 2nd card and launch it (it becomes the most recent game).
    tap(28, SDLK_RIGHT, 2);
    tap(33, SDLK_z, 1);
    shot(150, "02_game");

    // Pause menu (6 entries) and back to the game.
    pauseTap(155);
    shot(170, "03_pause_es");
    tap(176, SDLK_x, 1);

    // Pause -> "Salir a la seleccion de juegos" (index 5): saves auto + resume.
    pauseTap(184);
    tap(190, SDLK_DOWN);
    tap(193, SDLK_DOWN);
    tap(196, SDLK_DOWN);
    tap(199, SDLK_DOWN);
    tap(202, SDLK_DOWN);
    tap(206, SDLK_z, 1);
    shot(216, "04_library_back_from_game");

    // Move down 3 rows (to the 14th game) and mark it as favourite with ZL.
    tap(222, SDLK_DOWN);
    tap(225, SDLK_DOWN);
    tap(228, SDLK_DOWN);
    shot(234, "05_library_scrolled");
    tap(238, SDLK_1, 1);
    shot(248, "06_library_favorite_es");

    // Settings: tab 4 "Biblioteca" -> sort by recent, "Solo favoritos" on/off.
    tap(254, SDLK_RETURN, 1);
    tap(266, SDLK_DOWN);
    tap(269, SDLK_DOWN);
    tap(272, SDLK_DOWN);
    tap(275, SDLK_DOWN);
    tap(280, SDLK_RIGHT, 1);
    shot(290, "07_settings_library_es");
    tap(294, SDLK_RIGHT, 1);
    shot(304, "08_settings_sort_recent_es");
    tap(308, SDLK_DOWN, 1);
    tap(312, SDLK_z, 1);
    shot(322, "09_settings_onlyfav_yes_es");
    tap(326, SDLK_z, 1);

    // Settings: tab 5 "Sistema" -> switch language to English.
    tap(330, SDLK_x, 1);
    tap(334, SDLK_DOWN, 1);
    tap(338, SDLK_RIGHT, 1);
    shot(348, "10_settings_system_es");
    tap(352, SDLK_RIGHT, 1);
    shot(364, "11_settings_language_en");
    tap(368, SDLK_DOWN, 1);
    shot(376, "12_settings_system_en");

    // Settings: tab 6 "Link" -> cycle mode Off -> Server -> Client -> Off.
    tap(380, SDLK_x, 1);      // back to the red sidebar (tab 5 selected)
    tap(384, SDLK_DOWN, 1);   // tab 6: Link
    tap(388, SDLK_RIGHT, 1);  // enter rows (row 0: Link mode)
    shot(398, "13_settings_link_en");
    tap(402, SDLK_RIGHT, 1);  // Server
    shot(412, "14_settings_link_server_en");
    tap(416, SDLK_RIGHT, 1);  // Client
    shot(426, "15_settings_link_client_en");
    tap(430, SDLK_RIGHT, 1);  // Off -> Local · crear sala (mode 3, v1.6.0)
    shot(440, "15b_settings_link_local_host_en");
    tap(444, SDLK_RIGHT, 1);  // -> Local · buscar sala (mode 4)
    shot(454, "15c_settings_link_local_find_en");
    tap(458, SDLK_RIGHT, 1);  // -> Off (0)

    // Back to the library (English): favourite first, then most recent.
    tap(462, SDLK_x, 1);
    tap(466, SDLK_x, 1);
    shot(480, "16_library_en_fav_recent");
    tap(486, SDLK_z, 1);
    shot(526, "17_game_en");

    // Pause -> Settings from the pause menu (English), then back to the pause.
    pauseTap(532);
    tap(538, SDLK_DOWN);
    tap(541, SDLK_DOWN);
    tap(544, SDLK_DOWN);
    tap(547, SDLK_DOWN);
    tap(552, SDLK_z, 1);
    shot(564, "18_settings_from_pause_en");
    tap(568, SDLK_x, 1); // B in sidebar closes settings and returns to Pause
    shot(578, "19_pause_after_settings_en");
    if (f == 586) {
        fsx::log_msg("autopilot: enviando SDL_QUIT");
        pushQuit();
    }
}

void App::hostPostFrame(int f) {
    (void)f;
    if (hostPendingShot_.empty() || !ren_) return;
    int w = 0, h = 0;
    SDL_GetRendererOutputSize(ren_, &w, &h);
    if (w <= 0 || h <= 0) {
        hostPendingShot_.clear();
        return;
    }
    std::vector<uint32_t> px(static_cast<size_t>(w) * h);
    if (SDL_RenderReadPixels(ren_, nullptr, SDL_PIXELFORMAT_ARGB8888, px.data(), w * 4) != 0) {
        fsx::log_msg("autopilot: RenderReadPixels fallo: %s", SDL_GetError());
        hostPendingShot_.clear();
        return;
    }
    SDL_Surface* s = SDL_CreateRGBSurfaceWithFormatFrom(px.data(), w, h, 32, w * 4, SDL_PIXELFORMAT_ARGB8888);
    std::string path = fsx::path_join(hostShotDir_, hostPendingShot_ + ".bmp");
    if (s) {
        if (SDL_SaveBMP(s, path.c_str()) != 0) {
            fsx::log_msg("autopilot: SaveBMP fallo: %s", SDL_GetError());
        } else {
            fsx::log_msg("autopilot: guardada %s", path.c_str());
        }
        SDL_FreeSurface(s);
    }
    hostPendingShot_.clear();
}
