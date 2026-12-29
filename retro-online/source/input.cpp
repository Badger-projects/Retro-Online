#include "input.h"

#include <cstring>

#include "fs_utils.h"

namespace {

void logActiveMapping(SDL_GameController* pad) {
    if (!pad) return;
    char* map = SDL_GameControllerMapping(pad);
    fsx::log_msg("input: mapping activo: %s", map ? map : "(ninguno)");
    if (map) SDL_free(map);
}

}  // namespace

void Input::init() {
    // On Switch, devkitPro's SDL joystick driver exposes every controller as
    // "Switch Controller" with GUID 000038f853776974636820436f6e7400 and a
    // built-in *positional* mapping (a:b1, b:b0, x:b3, y:b2): the physical A
    // button (right) arrives as logical B and vice versa. Register a
    // label-based mapping instead, so the on-screen prompts match the button
    // labels the player actually sees on the pad.
    int rc = SDL_GameControllerAddMapping(
        "000038f853776974636820436f6e7400,Switch Controller,"
        "a:b0,b:b1,back:b11,dpdown:b15,dpleft:b12,dpright:b14,dpup:b13,"
        "leftshoulder:b6,leftstick:b4,lefttrigger:b8,leftx:a0,lefty:a1,"
        "rightshoulder:b7,rightstick:b5,righttrigger:b9,rightx:a2,righty:a3,"
        "start:b10,x:b2,y:b3,");
    fsx::log_msg("input: mapping 'Switch Controller' por etiqueta (A=a,B=b,X=x,Y=y) -> %d", rc);

    for (int p = 0; p < kMaxPads; ++p) {
        pads_[p] = nullptr;
        padInstance_[p] = -1;
    }
    memset(heldRaw_, 0, sizeof(heldRaw_));
    memset(keyHeld_, 0, sizeof(keyHeld_));
    memset(held_, 0, sizeof(held_));
    memset(prev_, 0, sizeof(prev_));
    memset(pressed_, 0, sizeof(pressed_));
    for (int p = 0; p < kMaxPads; ++p) {
        lx_[p] = ly_[p] = rx_[p] = ry_[p] = lt_[p] = rt_[p] = 0.0f;
        triggerL_[p] = triggerR_[p] = false;
    }
    lastPressed_ = -1;
    touchId_ = -1;
    touchDown_ = false;
    touchMoved_ = false;
    touchStartX_ = touchStartY_ = touchLastX_ = touchLastY_ = 0.0f;
    tapPending_ = false;
    tapX_ = tapY_ = 0.0f;
    tryOpenAll();
}

bool Input::takeTap(float& nx, float& ny) {
    if (!tapPending_) return false;
    tapPending_ = false;
    nx = tapX_;
    ny = tapY_;
    return true;
}

void Input::shutdown() {
    for (int p = 0; p < kMaxPads; ++p) closeSlot(p);
}

int Input::findSlot(SDL_JoystickID id) const {
    if (id < 0) return -1;
    for (int p = 0; p < kMaxPads; ++p) {
        if (pads_[p] && padInstance_[p] == id) return p;
    }
    return -1;
}

int Input::freeSlot() const {
    for (int p = 0; p < kMaxPads; ++p) {
        if (!pads_[p]) return p;
    }
    return -1;
}

int Input::padCount() const {
    int n = 0;
    for (int p = 0; p < kMaxPads; ++p) {
        if (pads_[p]) ++n;
    }
    return n;
}

void Input::tryOpenAll() {
    if (freeSlot() < 0) return;
    int n = SDL_NumJoysticks();
    // First pass: proper game controllers (mapped).
    for (int i = 0; i < n && freeSlot() >= 0; ++i) {
        if (!SDL_IsGameController(i)) continue;
        SDL_JoystickID id = SDL_JoystickGetDeviceInstanceID(i);
        if (findSlot(id) >= 0) continue;
        openIndex(i);
    }
    // Second pass: raw joysticks that SDL can still open as game controllers.
    for (int i = 0; i < n && freeSlot() >= 0; ++i) {
        if (SDL_IsGameController(i)) continue;
        SDL_JoystickID id = SDL_JoystickGetDeviceInstanceID(i);
        if (findSlot(id) >= 0) continue;
        openIndex(i);
    }
}

bool Input::openIndex(int deviceIndex) {
    int slot = freeSlot();
    if (slot < 0) return false;
    SDL_JoystickID devId = SDL_JoystickGetDeviceInstanceID(deviceIndex);
    if (devId >= 0 && findSlot(devId) >= 0) return false;
    SDL_GameController* c = SDL_GameControllerOpen(deviceIndex);
    if (!c) {
        fsx::log_msg("input: SDL_GameControllerOpen(%d) failed: %s", deviceIndex, SDL_GetError());
        return false;
    }
    SDL_JoystickID id = SDL_JoystickInstanceID(SDL_GameControllerGetJoystick(c));
    if (findSlot(id) >= 0) {
        SDL_GameControllerClose(c);
        return false;
    }
    pads_[slot] = c;
    padInstance_[slot] = id;
    lx_[slot] = ly_[slot] = rx_[slot] = ry_[slot] = lt_[slot] = rt_[slot] = 0.0f;
    triggerL_[slot] = triggerR_[slot] = false;
    memset(heldRaw_[slot], 0, sizeof(heldRaw_[slot]));
    const char* name = SDL_GameControllerName(c);
    fsx::log_msg("input: opened controller #%d '%s' instance=%d", slot + 1, name ? name : "?", (int)id);
    if (slot == 0) logActiveMapping(c);
    return true;
}

void Input::closeSlot(int slot) {
    if (slot < 0 || slot >= kMaxPads) return;
    if (pads_[slot]) {
        SDL_GameControllerClose(pads_[slot]);
        pads_[slot] = nullptr;
    }
    padInstance_[slot] = -1;
    lx_[slot] = ly_[slot] = rx_[slot] = ry_[slot] = lt_[slot] = rt_[slot] = 0.0f;
    triggerL_[slot] = triggerR_[slot] = false;
    memset(heldRaw_[slot], 0, sizeof(heldRaw_[slot]));
}

void Input::removeInstance(SDL_JoystickID id) {
    int slot = findSlot(id);
    if (slot < 0) return;
    fsx::log_msg("input: controller #%d removed", slot + 1);
    closeSlot(slot);
    // Compact the remaining pads so that the primary controller is always
    // slot 0 (if the first pad was removed, the second one takes over the UI).
    for (int p = slot; p + 1 < kMaxPads; ++p) {
        pads_[p] = pads_[p + 1];
        padInstance_[p] = padInstance_[p + 1];
        memcpy(heldRaw_[p], heldRaw_[p + 1], sizeof(heldRaw_[p]));
        lx_[p] = lx_[p + 1];
        ly_[p] = ly_[p + 1];
        rx_[p] = rx_[p + 1];
        ry_[p] = ry_[p + 1];
        lt_[p] = lt_[p + 1];
        rt_[p] = rt_[p + 1];
        triggerL_[p] = triggerL_[p + 1];
        triggerR_[p] = triggerR_[p + 1];
        pads_[p + 1] = nullptr;
        padInstance_[p + 1] = -1;
        memset(heldRaw_[p + 1], 0, sizeof(heldRaw_[p + 1]));
        lx_[p + 1] = ly_[p + 1] = rx_[p + 1] = ry_[p + 1] = lt_[p + 1] = rt_[p + 1] = 0.0f;
        triggerL_[p + 1] = triggerR_[p + 1] = false;
    }
    // A controller may have appeared while the pads were being rearranged.
    tryOpenAll();
}

const char* Input::padName(int pad) const {
    if (pad < 0 || pad >= kMaxPads || !pads_[pad]) return "(ninguno)";
    const char* n = SDL_GameControllerName(pads_[pad]);
    return n ? n : "?";
}

void Input::beginFrame() {
    memcpy(prev_, held_, sizeof(prev_));
    lastPressed_ = -1;
}

void Input::endFrame() { recompute(); }

void Input::recompute() {
    // UI + player 1 use pad 0 (and the keyboard fallback).
    auto raw0 = [this](int b) {
        return b >= 0 && b < BTN_COUNT_EXT && (heldRaw_[0][b] || keyHeld_[b]);
    };
    held_[UB_UP] = raw0(SDL_CONTROLLER_BUTTON_DPAD_UP) || ly_[0] < -0.55f;
    held_[UB_DOWN] = raw0(SDL_CONTROLLER_BUTTON_DPAD_DOWN) || ly_[0] > 0.55f;
    held_[UB_LEFT] = raw0(SDL_CONTROLLER_BUTTON_DPAD_LEFT) || lx_[0] < -0.55f;
    held_[UB_RIGHT] = raw0(SDL_CONTROLLER_BUTTON_DPAD_RIGHT) || lx_[0] > 0.55f;
    held_[UB_A] = raw0(SDL_CONTROLLER_BUTTON_A);
    held_[UB_B] = raw0(SDL_CONTROLLER_BUTTON_B);
    held_[UB_X] = raw0(SDL_CONTROLLER_BUTTON_X);
    held_[UB_Y] = raw0(SDL_CONTROLLER_BUTTON_Y);
    held_[UB_START] = raw0(SDL_CONTROLLER_BUTTON_START);
    held_[UB_BACK] = raw0(SDL_CONTROLLER_BUTTON_BACK);
    held_[UB_L] = raw0(SDL_CONTROLLER_BUTTON_LEFTSHOULDER);
    held_[UB_R] = raw0(SDL_CONTROLLER_BUTTON_RIGHTSHOULDER);
    held_[UB_ZL] = raw0(BTN_ZL);
    held_[UB_ZR] = raw0(BTN_ZR);
    for (int i = 0; i < UB_COUNT; ++i) pressed_[i] = held_[i] && !prev_[i];
}

bool Input::rawHeldPad(int pad, int sdlButton) const {
    if (pad < 0 || pad >= kMaxPads || sdlButton < 0 || sdlButton >= BTN_COUNT_EXT) return false;
    if (heldRaw_[pad][sdlButton]) return true;
    // D-pad queries also accept the left stick of that pad.
    if (sdlButton == SDL_CONTROLLER_BUTTON_DPAD_UP) return ly_[pad] < -0.55f;
    if (sdlButton == SDL_CONTROLLER_BUTTON_DPAD_DOWN) return ly_[pad] > 0.55f;
    if (sdlButton == SDL_CONTROLLER_BUTTON_DPAD_LEFT) return lx_[pad] < -0.55f;
    if (sdlButton == SDL_CONTROLLER_BUTTON_DPAD_RIGHT) return lx_[pad] > 0.55f;
    return false;
}

bool Input::rawHeld(int sdlButton) const {
    if (sdlButton < 0 || sdlButton >= BTN_COUNT_EXT) return false;
    return rawHeldPad(0, sdlButton) || keyHeld_[sdlButton];
}

void Input::keyEvent(int key, bool down) {
    int b = -1;
    switch (key) {
        case SDLK_UP: b = SDL_CONTROLLER_BUTTON_DPAD_UP; break;
        case SDLK_DOWN: b = SDL_CONTROLLER_BUTTON_DPAD_DOWN; break;
        case SDLK_LEFT: b = SDL_CONTROLLER_BUTTON_DPAD_LEFT; break;
        case SDLK_RIGHT: b = SDL_CONTROLLER_BUTTON_DPAD_RIGHT; break;
        case SDLK_z: b = SDL_CONTROLLER_BUTTON_A; break;
        case SDLK_x: b = SDL_CONTROLLER_BUTTON_B; break;
        case SDLK_a: b = SDL_CONTROLLER_BUTTON_X; break;
        case SDLK_s: b = SDL_CONTROLLER_BUTTON_Y; break;
        case SDLK_RETURN: b = SDL_CONTROLLER_BUTTON_START; break;
        case SDLK_BACKSPACE: b = SDL_CONTROLLER_BUTTON_BACK; break;
        case SDLK_q: b = SDL_CONTROLLER_BUTTON_LEFTSHOULDER; break;
        case SDLK_e: b = SDL_CONTROLLER_BUTTON_RIGHTSHOULDER; break;
        case SDLK_1: b = BTN_ZL; break;
        case SDLK_2: b = BTN_ZR; break;
        default: break;
    }
    if (b < 0) return;
    keyHeld_[b] = down;
    if (down) lastPressed_ = b;
}

void Input::handleEvent(const SDL_Event& e) {
    switch (e.type) {
        case SDL_CONTROLLERDEVICEADDED:
            openIndex(e.cdevice.which);
            break;
        case SDL_CONTROLLERDEVICEREMOVED:
            removeInstance(e.cdevice.which);
            break;
        case SDL_JOYDEVICEADDED:
            // Some pads only appear as raw joysticks; retry opening.
            tryOpenAll();
            break;
        case SDL_CONTROLLERBUTTONDOWN: {
            int slot = findSlot(e.cbutton.which);
            if (slot < 0) break;
            int b = e.cbutton.button;
            if (b >= 0 && b < SDL_CONTROLLER_BUTTON_MAX) heldRaw_[slot][b] = true;
            if (slot == 0) lastPressed_ = b;
            break;
        }
        case SDL_CONTROLLERBUTTONUP: {
            int slot = findSlot(e.cbutton.which);
            if (slot < 0) break;
            int b = e.cbutton.button;
            if (b >= 0 && b < SDL_CONTROLLER_BUTTON_MAX) heldRaw_[slot][b] = false;
            break;
        }
        case SDL_CONTROLLERAXISMOTION: {
            int slot = findSlot(e.caxis.which);
            if (slot < 0) break;
            float v = e.caxis.value / 32767.0f;
            if (e.caxis.axis == SDL_CONTROLLER_AXIS_LEFTX) {
                lx_[slot] = v;
            } else if (e.caxis.axis == SDL_CONTROLLER_AXIS_LEFTY) {
                ly_[slot] = v;
            } else if (e.caxis.axis == SDL_CONTROLLER_AXIS_RIGHTX) {
                rx_[slot] = v;
            } else if (e.caxis.axis == SDL_CONTROLLER_AXIS_RIGHTY) {
                ry_[slot] = v;
            } else if (e.caxis.axis == SDL_CONTROLLER_AXIS_TRIGGERLEFT) {
                lt_[slot] = v;
                if (!triggerL_[slot] && lt_[slot] > 0.6f) {
                    triggerL_[slot] = true;
                    heldRaw_[slot][BTN_ZL] = true;
                    if (slot == 0) lastPressed_ = BTN_ZL;
                } else if (triggerL_[slot] && lt_[slot] < 0.3f) {
                    triggerL_[slot] = false;
                    heldRaw_[slot][BTN_ZL] = false;
                }
            } else if (e.caxis.axis == SDL_CONTROLLER_AXIS_TRIGGERRIGHT) {
                rt_[slot] = v;
                if (!triggerR_[slot] && rt_[slot] > 0.6f) {
                    triggerR_[slot] = true;
                    heldRaw_[slot][BTN_ZR] = true;
                    if (slot == 0) lastPressed_ = BTN_ZR;
                } else if (triggerR_[slot] && rt_[slot] < 0.3f) {
                    triggerR_[slot] = false;
                    heldRaw_[slot][BTN_ZR] = false;
                }
            }
            break;
        }
        case SDL_FINGERDOWN:
            if (touchId_ < 0) {
                touchId_ = e.tfinger.fingerId;
                touchDown_ = true;
                touchMoved_ = false;
                touchStartX_ = touchLastX_ = e.tfinger.x;
                touchStartY_ = touchLastY_ = e.tfinger.y;
            }
            break;
        case SDL_FINGERMOTION:
            if (e.tfinger.fingerId == touchId_) {
                touchLastX_ = e.tfinger.x;
                touchLastY_ = e.tfinger.y;
                float dx = touchLastX_ - touchStartX_;
                float dy = touchLastY_ - touchStartY_;
                if (dx * dx + dy * dy > 0.03f * 0.03f) touchMoved_ = true;
            }
            break;
        case SDL_FINGERUP:
            if (e.tfinger.fingerId == touchId_) {
                touchLastX_ = e.tfinger.x;
                touchLastY_ = e.tfinger.y;
                if (!touchMoved_) {
                    tapPending_ = true;
                    tapX_ = touchLastX_;
                    tapY_ = touchLastY_;
                }
                touchId_ = -1;
                touchDown_ = false;
            }
            break;
        case SDL_KEYDOWN:
            if (!e.key.repeat) keyEvent(e.key.keysym.sym, true);
            break;
        case SDL_KEYUP:
            keyEvent(e.key.keysym.sym, false);
            break;
        default:
            break;
    }
}
