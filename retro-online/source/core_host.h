// Minimal libretro frontend hosting the statically linked emulation cores.
#pragma once

#include <cstddef>
#include <cstdint>
#include <map>
#include <string>
#include <vector>

#include <libretro.h>

struct CoreBridge;

// Which libretro core hosts the loaded game.
enum CoreKind {
    CORE_GAMBATTE = 0,
    CORE_FCEUMM = 1,
    CORE_SNES9X = 2,
    CORE_MGBA = 3,
    CORE_GENESIS = 4,   // Mega Drive / Genesis / Master System / Game Gear
    CORE_BEETLE_VB = 5, // Virtual Boy
    CORE_N64 = 6,       // Nintendo 64 (Mupen64Plus-Next + GLideN64, Switch only)
    CORE_GW = 7,        // Game & Watch (gw-libretro)
    CORE_POKEMINI = 8,  // Pokemon Mini (PokeMini)
    CORE_SATURN = 9,    // Sega Saturn (Yabause)
    CORE_COUNT = 10
};

// True when this build includes the Nintendo 64 core (both Switch builds).
#if defined(__SWITCH__)
constexpr bool kN64CoreBuilt = true;
#else
constexpr bool kN64CoreBuilt = false;
#endif

class CoreHost {
public:
    using AudioSink = void (*)(const int16_t* frames, size_t count, void* user);

    CoreHost();
    ~CoreHost();

    // coreKind selects the emulation core. The controller layout is chosen
    // before load() from the console id and the number of connected pads.
    void setControllerLayout(int consoleId, int players) {
        consoleId_ = consoleId;
        playerCount_ = players;
    }
    bool load(const std::vector<uint8_t>& rom, const std::string& romPath, int coreKind, std::string& error);
    void unload();
    bool loaded() const { return loaded_; }
    int coreKind() const { return coreKind_; }
    bool isNes() const { return coreKind_ == CORE_FCEUMM; }
    bool isSnes() const { return coreKind_ == CORE_SNES9X; }
    bool isGba() const { return coreKind_ == CORE_MGBA; }
    bool isMd() const { return coreKind_ == CORE_GENESIS; }
    bool isVb() const { return coreKind_ == CORE_BEETLE_VB; }
    bool isN64() const { return coreKind_ == CORE_N64; }
    bool isGw() const { return coreKind_ == CORE_GW; }
    bool isPokeMini() const { return coreKind_ == CORE_POKEMINI; }
    bool isSaturn() const { return coreKind_ == CORE_SATURN; }
    // True while the N64 core's off-screen GLES3 context is active.
    bool hwGl() const { return coreKind_ == CORE_N64; }

    void reset();
    void runFrame();

    size_t stateSize();
    bool serialize(std::vector<uint8_t>& out);
    bool unserialize(const uint8_t* data, size_t size);

    // Pointers into the core's own buffers (may be null / size 0).
    uint8_t* saveRam(size_t& size);
    uint8_t* rtc(size_t& size);
    // Raw libretro memory blocks by RETRO_MEMORY_* id (for RetroAchievements).
    void* getMemoryData(unsigned id) const;
    size_t getMemorySize(unsigned id) const;
    // Last RETRO_ENVIRONMENT_SET_MEMORY_MAPS descriptor set (or null).
    const struct retro_memory_map* memoryMap() const { return memoryMapValid_ ? &memoryMap_ : nullptr; }

    double fps() const { return fps_; }
    double sampleRate() const { return sampleRate_; }
    int frameWidth() const { return frameW_; }
    int frameHeight() const { return frameH_; }
    int framePitch() const { return framePitch_; } // bytes
    // Current frame converted to ARGB8888 (0x00RRGGBB). Null before the first frame.
    const uint32_t* pixels() const { return converted_.empty() ? nullptr : converted_.data(); }

    void setButton(unsigned id, bool down) { setButton(0, id, down); }
    void setButton(int port, unsigned id, bool down);
    // Analog axes for RETRO_DEVICE_ANALOG (index 0 = left stick, 1 = right
    // stick; id 0 = X, 1 = Y; -32768..32767, Y positive = down).
    void setAxis(unsigned index, unsigned id, int value) { setAxis(0, index, id, value); }
    void setAxis(int port, unsigned index, unsigned id, int value);
    void clearButtons() {
        for (int p = 0; p < kMaxPorts; ++p) {
            buttons_[p] = 0;
            for (int i = 0; i < 4; ++i) axes_[p][i] = 0;
        }
    }

    void setAudioSink(AudioSink sink, void* user) {
        audioSink_ = sink;
        audioUser_ = user;
    }
    void setSystemDir(const std::string& d) { systemDir_ = d; }
    void setSaveDir(const std::string& d) { saveDir_ = d; }
    void setVariable(const std::string& key, const std::string& value);
    void clearVariables();
    bool isCgbGame() const { return cgbGame_; }
    const std::string& lastLog() const { return lastLog_; }
    // Game Link over network: true between "connected" and a socket error.
    bool linkConnected() const { return linkConnected_; }

private:
    friend struct CoreBridge;
    bool loaded_ = false;
    int coreKind_ = CORE_GAMBATTE;
    double fps_ = 59.7275;
    double sampleRate_ = 32768.0;
    int frameW_ = 160, frameH_ = 144;
    int framePitch_ = 160 * 4;
    std::vector<uint32_t> converted_; // ARGB8888 frame converted from the core's RGB565 (or N64 GL readback)
    static constexpr int kMaxPorts = 8;
    uint32_t buttons_[kMaxPorts] = {}; // per libretro joypad port (players + multitap slots)
    int16_t axes_[kMaxPorts][4] = {};  // per port: [left X, left Y, right X, right Y]
    int consoleId_ = -1;
    int playerCount_ = 2;
    // Copy of the core's libretro memory map (pointers still reference the core).
    std::vector<retro_memory_descriptor> memoryDescriptors_;
    retro_memory_map memoryMap_{};
    bool memoryMapValid_ = false;
    // Hardware-rendering callback registered by the N64 core (GLES3/FBO).
    retro_hw_render_callback hwRender_{};
    bool hwRenderSet_ = false;
    bool hwFramePending_ = false; // video_cb reported a fresh HW frame during retro_run
    bool n64GlAcquired_ = false;  // this load owns the N64Gl context
    bool readbackWarned_ = false;
    AudioSink audioSink_ = nullptr;
    void* audioUser_ = nullptr;
    std::string systemDir_, saveDir_;
    std::map<std::string, std::string> vars_;
    bool varsDirty_ = false;
    bool cgbGame_ = false;
    bool linkConnected_ = false;
    std::string lastLog_;
};

struct CoreBridge {
    static CoreHost* host;
    static void log(enum retro_log_level level, const char* fmt, ...);
    static bool env(unsigned cmd, void* data);
    static void video(const void* data, unsigned width, unsigned height, size_t pitch);
    static void audioSample(int16_t left, int16_t right);
    static size_t audioBatch(const int16_t* data, size_t frames);
    static void inputPoll();
    static int16_t inputState(unsigned port, unsigned device, unsigned index, unsigned id);
};
