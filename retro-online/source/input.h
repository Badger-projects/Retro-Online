// Controller input abstraction (SDL GameController).
// Supports up to kMaxPads controllers: pad 0 drives the UI and player 1, pad 1
// feeds player 2 in NES games. The keyboard is a fallback for pad 0 (also used
// by the desktop host tests).
#pragma once

#include <SDL.h>

// SDL2 exposes the triggers (ZL/ZR) as axes, not buttons. These virtual button
// codes let them take part in the same remapping table as the real buttons.
constexpr int BTN_ZL = SDL_CONTROLLER_BUTTON_MAX;
constexpr int BTN_ZR = SDL_CONTROLLER_BUTTON_MAX + 1;
constexpr int BTN_COUNT_EXT = SDL_CONTROLLER_BUTTON_MAX + 2;

enum UiButton {
    UB_UP = 0,
    UB_DOWN,
    UB_LEFT,
    UB_RIGHT,
    UB_A,
    UB_B,
    UB_X,
    UB_Y,
    UB_START, // +
    UB_BACK,  // -
    UB_L,
    UB_R,
    UB_ZL,
    UB_ZR,
    UB_COUNT
};

class Input {
public:
    static const int kMaxPads = 2;

    void init();
    void shutdown();

    // Call once per frame before polling SDL events.
    void beginFrame();
    // Call once per frame after polling SDL events.
    void endFrame();

    void handleEvent(const SDL_Event& e);

    bool held(UiButton b) const { return held_[b]; }
    bool pressed(UiButton b) const { return pressed_[b]; }
    // Touch screen (SDL finger events with normalized 0..1 coordinates):
    // takeTap() returns true once per completed tap (press + release without drag).
    bool takeTap(float& nx, float& ny);
    bool touching() const { return touchDown_; }
    float touchX() const { return touchLastX_; }
    float touchY() const { return touchLastY_; }
    // Pad 0 (primary) + keyboard fallback: used by the UI and player 1.
    bool rawHeld(int sdlButton) const;
    // Any physical pad (0 = primary, 1 = second controller), no keyboard.
    bool rawHeldPad(int pad, int sdlButton) const;
    // Raw stick axes (-1..1, Y positive = down). Used by the N64 core
    // (left stick = N64 stick, right stick = C buttons).
    float stickX(int pad = 0) const { return (pad >= 0 && pad < kMaxPads) ? lx_[pad] : 0.0f; }
    float stickY(int pad = 0) const { return (pad >= 0 && pad < kMaxPads) ? ly_[pad] : 0.0f; }
    float rightStickX(int pad = 0) const { return (pad >= 0 && pad < kMaxPads) ? rx_[pad] : 0.0f; }
    float rightStickY(int pad = 0) const { return (pad >= 0 && pad < kMaxPads) ? ry_[pad] : 0.0f; }
    bool connected(int pad) const { return pad >= 0 && pad < kMaxPads && pads_[pad] != nullptr; }
    int padCount() const;
    int lastPressedButton() const { return lastPressed_; }
    bool hasPad() const { return connected(0); }
    const char* padName(int pad = 0) const;

private:
    void tryOpenAll();
    bool openIndex(int deviceIndex);
    void closeSlot(int slot);
    void removeInstance(SDL_JoystickID id);
    int findSlot(SDL_JoystickID id) const;
    int freeSlot() const;
    void recompute();
    void keyEvent(int key, bool down);

    SDL_GameController* pads_[kMaxPads] = {};
    SDL_JoystickID padInstance_[kMaxPads] = {-1, -1};
    bool heldRaw_[kMaxPads][BTN_COUNT_EXT] = {};
    float lx_[kMaxPads] = {}, ly_[kMaxPads] = {};
    float rx_[kMaxPads] = {}, ry_[kMaxPads] = {};
    float lt_[kMaxPads] = {}, rt_[kMaxPads] = {};
    bool triggerL_[kMaxPads] = {}, triggerR_[kMaxPads] = {};
    bool keyHeld_[BTN_COUNT_EXT] = {}; // keyboard fallback (pad 0, host tests)
    bool held_[UB_COUNT] = {};
    bool prev_[UB_COUNT] = {};
    bool pressed_[UB_COUNT] = {};
    int lastPressed_ = -1;
    // Touch state (primary finger).
    SDL_FingerID touchId_ = -1;
    bool touchDown_ = false;
    bool touchMoved_ = false;
    float touchStartX_ = 0.0f, touchStartY_ = 0.0f;
    float touchLastX_ = 0.0f, touchLastY_ = 0.0f;
    bool tapPending_ = false;
    float tapX_ = 0.0f, tapY_ = 0.0f;
};
